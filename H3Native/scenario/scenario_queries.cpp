// Questions about the scenario: the definition of the level that is played.
//
//   - Zones and areas: parts of the level in which squads may be. An area has "firing positions", good places to stand.
//   - Objectives and tasks: what the AI has to do in a fight ("hold the bridge", "fall back"). The tasks of an objective
//     form a tree. Each running task has 56 bytes of its own (TLS 732), and each objective 10 bytes that say where those
//     of its tasks begin (TLS 368).
//   - Squads, fire teams and starting locations: who appears where.
//   - Zone sets: which parts of the level are loaded together.
//   - Reference frames: coordinates that move with something, for actors on a moving vehicle.
//   - AI handles: a number that names an actor, a squad, a task... for scripts. Its three highest bits say which kind:
//     3 an actor, 4 a starting location, 5 a task.
//
// Most of these functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures,
// not from the game's own memory. When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/behavior_names.h"

#include <bit>
#include <map>
#include <optional>
#include <utility>
#include <vector>

PPC_EXTERN_FUNC(sub_820B0178);  // objective_task_reference_valid

namespace
{
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace host = h3::native::tags::host;
    namespace objects = h3::native::objects;

    // The active zone set's index (next to the scenario's datum; see scenario_zone_sets.cpp) and two game state masks
    // the zone set checks compare with: loaded BSPs (structures/structure_bsps.h) and loaded designer zones
    // (probably).
    constexpr uint32_t kZoneSetIndex = 0x8274B79C;  // which set of the level's parts is loaded
    constexpr uint32_t kActiveBspMask = 0x828A1ECC;  // which parts of the level are loaded: a bit for each
    constexpr uint32_t kActiveDesignerZoneMask = 0x828A1ED4;  // which zones are loaded: a bit for each

    constexpr uint32_t kZoneSetBytes = 36;
    constexpr uint32_t kZoneSetRuntimeBspZoneFlags = 12;  // read from guest memory (may be set at load)

    // The scenario's zone set at index, or nullptr when it's past the block (the originals don't check).
    const host::zone_sets_block_360* ZoneSet(const host::scenario_tag* scenario, int32_t index)
    {
        const auto& zoneSets = scenario->scenario.zone_sets;
        if (index < 0 || index >= zoneSets.storedCount || index >= zoneSets.count)
            return nullptr;
        return &zoneSets[index];
    }
    uint32_t ZoneSetRuntimeBspFlags(const host::scenario_tag* scenario, int32_t index)
    {
        return objects::Load32(scenario->scenario.zone_sets.address + uint32_t(index) * kZoneSetBytes + kZoneSetRuntimeBspZoneFlags);
    }
}

// Gives which type a script's variable has.
//   In:  r3 its number; bit 0x8000 for one that the game itself has
//   Out: r3 = type
// (name unconfirmed)
H3_REPLACE_INT(820AB9C0, hs_global_get_type, {
    constexpr uint32_t kExternalGlobals = 0x82742678;  // the game's own variables for scripts: for each, where its description is
    uint32_t index = ctx.r3.u32;
    // One of the game's own
    if (index & 0x8000)
        return uint32_t(int32_t(objects::LoadS16(objects::Load32(kExternalGlobals + (index & 0x7FFF) * 4) + 2)));
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& globals = scenario->scenario.globals;
    int32_t i = int32_t(index & 0x7FFF);
    if (i >= globals.storedCount || i >= globals.count)
        return std::nullopt;
    return uint32_t(uint16_t(globals[i].type));
})

// Gives an area of a zone.
//   In:  r3 zone; r4 area
//   Out: r3 = address (108 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(820CC0C0, zone_get_area, {
    constexpr uint32_t kAreaBytes = 108;
    int32_t zone = int16_t(uint16_t(ctx.r3.u32));
    if (zone < 0)
        return 0u;
    // The level's definition, from our copy
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    // Is there such a zone?
    const auto& zones = scenario->scenario.zones;
    if (zone >= zones.storedCount)
        return 0u;
    if (zone >= zones.count)
        return std::nullopt;
    // And does it have such an area?
    int32_t area = int16_t(uint16_t(ctx.r4.u32));
    const auto& areas = zones[zone].areas;
    if (area < 0 || area >= areas.storedCount)
        return 0u;
    // Its address in the game's memory
    return areas.address + uint32_t(area) * kAreaBytes;
})

// Whether a firing position belongs to an area.
//   In:  r3 zone; r4 area; r5 firing position (upper half its number, lower half its zone)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820CC190, zone_area_contains_firing_position, {
    constexpr uint32_t kNoFiringPosition = 0x8272D278;  // u32, read-only
    uint32_t reference = ctx.r5.u32;
    // One that was worked out during the game: it belongs to no area
    if (reference & 0x8000)
        return 0u;
    if (reference == objects::Load32(kNoFiringPosition))
        return 0u;
    // The lower half of a reference is the zone, the upper half the area in it
    int32_t zone = int16_t(uint16_t(ctx.r3.u32));
    int32_t area = int16_t(uint16_t(ctx.r4.u32));
    if (zone == -1 || area == -1)
        return 0u;
    // Not even the same zone
    if (zone != int16_t(uint16_t(reference)))
        return 0u;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& zones = scenario->scenario.zones;
    if (zone < 0 || zone >= zones.storedCount || zone >= zones.count)
        return std::nullopt;  // no range checks in the original
    const auto& areas = zones[zone].areas;
    if (area < 0 || area >= areas.storedCount || area >= areas.count)
        return std::nullopt;
    // All positions of a zone are in one list; an area has a piece of it
    int32_t index = int16_t(uint16_t(reference >> 16));
    int32_t start = areas[area].firing_position_start_index;
    if (index < start)
        return 0u;
    return index < start + areas[area].firing_position_count ? 1u : 0u;
})

// Whether a squad has a task that exists.
//   In:  r3 squad's address {+96 objective, +98 task}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B0178, objective_task_reference_valid, {
    // Below 0: the squad has no objective
    int32_t objective = objects::LoadS16(ctx.r3.u32 + 96);
    if (objective < 0)
        return 0u;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    // Is there such an objective in the level?
    const auto& objectives = scenario->scenario.ai_objectives;
    if (objective >= objectives.storedCount)
        return 0u;
    // Below 0: the squad has no task
    int32_t task = objects::LoadS16(ctx.r3.u32 + 98);
    if (task == -1)
        return 0u;
    if (task < 0)
        return 0u;
    if (objective >= objectives.count)
        return std::nullopt;
    // And does the objective have such a task?
    return task < objectives[objective].tasks.storedCount ? 1u : 0u;
})

// Gives a "soft ceiling" (an invisible wall that slows down who flies too high) with a certain name, if it is on.
//   In:  r3 name (a string id)
//   Out: r3 = address, or 0
// (name unconfirmed)
H3_REPLACE_INT(82227F30, scenario_soft_ceiling_get_enabled, {
    constexpr uint32_t kTlsSoftCeilingsEnabled = 644;
    constexpr uint32_t kSoftCeilingBytes = 12;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    // The level's list of soft ceilings (borders that push a player back). Is there one with this name?
    const auto& ceilings = scenario->scenario.soft_ceilings;
    if (ceilings.storedCount <= 0)
        return 0u;
    if (ceilings.count != ceilings.storedCount)
        return std::nullopt;
    for (int32_t i = 0; i < ceilings.count; i++)
    {
        if (ceilings[i].name != ctx.r3.u32)
            continue;
        // >> 5 picks the word (32 bits in each), & 31 the bit
        uint32_t bits = objects::Load32(objects::TlsSlot(ctx, kTlsSoftCeilingsEnabled) + uint32_t(i >> 5) * 4);
        return (bits & (1u << (i & 31))) ? ceilings.address + uint32_t(i) * kSoftCeilingBytes : 0u;
    }
    return 0u;
})

// Whether a point exists that a script names.
//   In:  r3 point (upper half: which set of points; lower half: which one), or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824FD380, cs_point_reference_valid, {
    uint32_t reference = ctx.r3.u32;
    if (reference == 0xFFFFFFFF)
        return 0u;
    // The level's definition, from our copy
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& data = scenario->scenario.scripting_data;
    if (data.storedCount <= 0)
        return 0u;
    if (data.count <= 0)
        return std::nullopt;
    // The upper half says which set of points: is there one?
    int32_t pointSet = int32_t(reference >> 16);
    const auto& pointSets = data[0].point_sets;
    if (pointSet >= pointSets.storedCount)
        return 0u;
    // The lower half says which point of the set: is there one?
    int32_t point = int16_t(uint16_t(reference));
    if (point < 0)
        return 0u;
    if (pointSet >= pointSets.count)
        return std::nullopt;
    return point < pointSets[pointSet].points.storedCount ? 1u : 0u;
})

// Whether all parts of the level that a zone set needs are loaded.
//   In:  r3 zone set, or -1
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82117F70, scenario_zone_set_fully_loaded, {
    int32_t index = int32_t(ctx.r3.u32);
    // It isn't the present one
    if (index != int32_t(objects::Load32(kZoneSetIndex)))
        return 0u;
    uint32_t bsps = 0, zones = 0;
    // -1: none is chosen, and both masks stay 0
    if (index != -1)
    {
        const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
        if (!scenario)
            return std::nullopt;
        const host::zone_sets_block_360* zoneSet = ZoneSet(scenario, index);
        if (!zoneSet)
            return std::nullopt;
        // Which parts of the level it has, and which extra pieces it needs: one bit for each
        bsps = ZoneSetRuntimeBspFlags(scenario, index);
        zones = zoneSet->required_designer_zones;
    }
    // Each part has a bit. All that are wanted have to be among those that are loaded
    return (bsps & objects::Load32(kActiveBspMask)) == bsps && (zones & objects::Load32(kActiveDesignerZoneMask)) == zones
        ? 1u
        : 0u;
})

// Whether something has to be loaded for another zone set.
//   In:  r3 what is loaded {+4 for which zone set, +12 BSPs, +24 parts for cutscenes}; r4 the zone set that is
//        wanted
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82117FF8, zone_set_state_needs_switch, {
    uint32_t state = ctx.r3.u32;
    int32_t index = int32_t(ctx.r4.u32);
    if (int32_t(objects::Load32(state + 4)) == index)
        return 0u;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const host::zone_sets_block_360* zoneSet = ZoneSet(scenario, index);
    if (!zoneSet)
        return std::nullopt;  // the original reads before or past the block (NONE included)
    // Is any part missing?
    uint32_t bsps = ZoneSetRuntimeBspFlags(scenario, index);
    if ((objects::Load32(state + 12) & bsps) != bsps)
        return 1u;
    uint32_t cinematic = zoneSet->cinematic_zones;
    if ((objects::Load32(state + 24) & cinematic) != cinematic)
        return 1u;
    return 0u;
})

// Gives where the entries of a part of the level begin in a list of its openings (portals), which all parts share.
//   In:  r3 how many parts come before it; r4 where the list begins
//   Out: r3
// (name unconfirmed)
H3_REPLACE_INT(822002E8, zone_set_portal_map_offset, {
    int32_t count = int32_t(ctx.r3.u32);
    if (count <= 0)
        return ctx.r4.u32;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    // The zone set the game has loaded now, and from there the list of what can be seen from where
    const host::zone_sets_block_360* zoneSet = ZoneSet(scenario, int32_t(objects::Load32(kZoneSetIndex)));
    if (!zoneSet)
        return std::nullopt;
    const auto& sets = scenario->scenario.zone_set_potentially_visible_sets;
    int32_t pvs = zoneSet->pvs_index;
    if (pvs < 0 || pvs >= sets.storedCount || pvs >= sets.count)
        return std::nullopt;
    const auto& mappings = sets[pvs].portal_device_mapping;
    if (count > mappings.count || mappings.count != mappings.storedCount)
        return std::nullopt;
    // Add up how many entries each one before has
    uint32_t sum = 0;
    for (int32_t i = 0; i < count; i++)
        sum += uint32_t(mappings[i].game_portal_to_portal_map.storedCount);
    return sum + ctx.r4.u32;
})

namespace
{
    // An AI Objectives element's tasks, or nullptr when the objective is out of range (the originals don't check) or
    // unreadable.
    const host::Block<host::tasks_block>* ObjectiveTasks(const host::scenario_tag* scenario, int32_t objective)
    {
        const auto& objectives = scenario->scenario.ai_objectives;
        if (objective < 0 || objective >= objectives.storedCount || objective >= objectives.count)
            return nullptr;
        return &objectives[objective].tasks;
    }
}

// Gives a squad's task.
//   In:  r3 squad's address {+96 objective, +98 task}
//   Out: r3 = address of the task in the scenario (204 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(820B57F0, objective_task_get, {
    uint32_t reference = ctx.r3.u32;
    // The level's definition, from our copy
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    // Does the squad have a task that exists? (objective_task_reference_valid)
    if (h3::native::Call(ctx, base, sub_820B0178, reference) == 0)
        return 0u;
    // The list of tasks of its objective
    const auto* tasks = ObjectiveTasks(scenario, objects::LoadS16(reference + 96));
    if (!tasks)
        return std::nullopt;
    constexpr uint32_t kTaskBytes = 204;
    // Where the task is in the game's memory
    return tasks->address + uint32_t(int32_t(objects::LoadS16(reference + 98))) * kTaskBytes;
})

// Whether only squads with vehicles may take a task.
//   In:  r3 objective; r4 task
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82512108, objective_task_has_exclusive_vehicle_filter, {
    if (ctx.r3.u32 == 0xFFFFFFFF || ctx.r4.u32 == 0xFFFFFFFF)
        return 0u;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto* tasks = ObjectiveTasks(scenario, int16_t(uint16_t(ctx.r3.u32)));
    int32_t task = int16_t(uint16_t(ctx.r4.u32));
    if (!tasks || task < 0 || task >= tasks->storedCount || task >= tasks->count)
        return std::nullopt;  // no range checks in the original
    const host::tasks_block& element = (*tasks)[task];
    // 34 to 46 are the filters for vehicles
    if (element.filter < 34 || element.filter > 46)
        return 0u;
    return (element.filter_flags & 1) ? 1u : 0u;
})

// Gives how many actors have died while they worked on a task.
//   In:  r3 AI handle of a task
//   Out: r3 = the number, 0 when it doesn't run
// (name from the script function ai_body_count, which calls it)
H3_REPLACE_INT(82507EC0, ai_task_body_count_get, {
    constexpr uint32_t kTlsObjectiveStates = 368;
    constexpr uint32_t kTlsTaskStates = 732;
    uint32_t handle = ctx.r3.u32;
    // It isn't the handle of a task
    if ((handle & 0xE0000000) != 0xA0000000)
        return 0u;
    // The AI is off
    if (objects::Load8(objects::TlsSlot(ctx, h3::native::game::tls::kAiGlobals) + 1) == 0)
        return 0u;
    // The lower 16 bits say which objective, the bits above them which of its tasks
    int32_t objective = int16_t(uint16_t(handle));
    if (objective < 0)
        return 0u;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        // No copy of the level's definition: let the original function handle it
        return std::nullopt;
    if (objective >= scenario->scenario.ai_objectives.storedCount)
        return 0u;
    const auto* tasks = ObjectiveTasks(scenario, objective);
    if (!tasks)
        return std::nullopt;
    int32_t task = int32_t((handle >> 16) & 0x1FFF);
    if (task >= tasks->storedCount)
        return 0u;
    // Each objective has 10 bytes that say where its tasks begin in the long list of all tasks
    uint32_t objectiveStates = objects::Load32(objects::TlsSlot(ctx, kTlsObjectiveStates) + 68);
    uint32_t first = objects::Load16(objectiveStates + uint32_t(objective) * 10 + 2);
    // Where the entries of this objective begin, plus the task's number
    int32_t entry = int16_t(uint16_t(first + uint32_t(task)));
    uint32_t address = objects::TlsSlot(ctx, kTlsTaskStates) + uint32_t(entry) * 56;
    return uint32_t(int32_t(objects::LoadS16(address + 4)));
})

namespace
{
    // The firing position NONE values (u32, read-only): the first means none, the second the shared placeholder
    // position below.
    constexpr uint32_t kFiringPositionNone = 0x8272D274;  // "none", as a place to shoot from
    constexpr uint32_t kFiringPositionShared = 0x8272D278;  // "right where I am", as a place to shoot from
    constexpr uint32_t kSharedFiringPositionEnabled = 0x828C4956;  // whether "right where I am" is used
    constexpr uint32_t kSharedFiringPosition = 0x828A1E84;  // the place that "right where I am" stands for
    constexpr uint32_t kTlsDynamicFiringPositions = 408;
}

// Gives a firing position, a good place to stand.
//   In:  r3 which one: upper half its number, lower half its zone; with bit 0x8000 it is one that was worked out
//        during the game
//   Out: r3 = address (40 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(820C5078, firing_position_get, {
    uint32_t reference = ctx.r3.u32;
    if (reference == objects::Load32(kFiringPositionNone))
        return 0u;
    // A special one, for "right where I am"
    if (reference == objects::Load32(kFiringPositionShared))
        return objects::Load8(kSharedFiringPositionEnabled) != 0 ? kSharedFiringPosition : 0u;
    uint32_t low = reference & 0xFFFF;
    int32_t index = int16_t(uint16_t(reference >> 16));
    // Look it up in the sets that were worked out
    if (low & 0x8000)
    {
        int32_t set = int32_t(low & 0x7FFF);
        uint32_t array = objects::TlsSlot(ctx, kTlsDynamicFiringPositions);
        // Is there such a set, is it in use, and does it have so many positions?
        if (set >= int32_t(objects::Load32(array + 56)))
            return 0u;
        uint32_t element = objects::Load32(array + 68) + objects::Load32(array + 36) * uint32_t(set);
        if (objects::Load16(element) == 0)
            return 0u;
        if (index < 0 || index >= objects::LoadS16(element + 8))
            return 0u;
        // Is this one in use? >> 5 picks the word (32 bits in each), & 31 the bit
        uint32_t bits = objects::Load32(element + 64 + uint32_t(index >> 5) * 4);
        if ((bits & (1u << (index & 31))) == 0)
            return 0u;
        return element + uint32_t(index) * 40 + 68;
    }
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& zones = scenario->scenario.zones;
    int32_t zone = int32_t(low);
    if (zone >= zones.storedCount || zone >= zones.count)
        return std::nullopt;  // the original doesn't check the zone
    if (index < 0)
        return 0u;
    const auto& positions = zones[zone].firing_positions;
    if (index >= positions.storedCount)
        return 0u;
    constexpr uint32_t kFiringPositionBytes = 40;
    return positions.address + uint32_t(index) * kFiringPositionBytes;
})

// Finds the object that was placed at a starting location of a squad (its vehicle, for example).
//   In:  r3 AI handle of the starting location (bits 16 to 28 squad, 8 to 15 fire team, 0 to 7 location)
//   Out: r3 = object, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82505EB0, squad_starting_location_find_object, {
    constexpr uint32_t kSquadStateBytes = 176;
    constexpr uint32_t kSquadStateFirstObject = 116;
    constexpr uint32_t kObjectNext = 1284;
    constexpr uint32_t kObjectStartingLocation = 1288;
    constexpr uint32_t kStartingLocationBytes = 136;
    namespace tls = h3::native::game::tls;
    uint32_t handle = ctx.r3.u32;
    // The AI has to be running
    if (objects::Load8(objects::TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return objects::kNone;
    // The highest three bits say what kind of reference it is; only one of them counts here
    if ((handle & 0xE0000000) != 0x80000000)
        return objects::kNone;
    // Take the handle apart, and look whether everything exists
    int32_t squad = int32_t((handle >> 16) & 0x1FFF);
    // 13 bits for the squad, 8 for the fire team, 8 for the starting location
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& squads = scenario->scenario.squads;
    if (squad >= squads.storedCount)
        return objects::kNone;
    // The level has it, but our copy doesn't: let the original function handle it
    if (squad >= squads.count)
        return std::nullopt;
    // The same for the fire team...
    int32_t fireTeam = int32_t((handle >> 8) & 0xFF);
    const auto& fireTeams = squads[squad].fire_teams;
    if (fireTeam >= fireTeams.storedCount)
        return objects::kNone;
    if (fireTeam >= fireTeams.count)
        return std::nullopt;
    // ...and the starting location
    int32_t location = int32_t(handle & 0xFF);
    const auto& locations = fireTeams[fireTeam].starting_locations;
    if (location >= locations.storedCount)
        return objects::kNone;
    // The squad knows which object was made there
    uint32_t object = objects::Load32(objects::DataArrayElement(ctx, tls::kSquads, uint32_t(squad), kSquadStateBytes) + kSquadStateFirstObject);
    if (object == objects::kNone)
        return objects::kNone;
    // Each location has a number of its own; the object remembers it
    uint32_t wanted = objects::Load32(locations.address + uint32_t(location) * kStartingLocationBytes + 4);
    // Go through the squad's list of objects
    for (int i = 0; i < 65536; i++)
    {
        uint32_t data = objects::ObjectData(ctx, object);
        if (objects::Load32(data + kObjectStartingLocation) == wanted)
            return object;
        object = objects::Load32(data + kObjectNext);
        if (object == objects::kNone)
            return objects::kNone;
    }
    return std::nullopt;  // a cycle: the original never returns
})

// Finds the reference frame that belongs to a bone of an object.
//   In:  r3 object; r4 bone
//   Out: r3 = its number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8250CC18, reference_frame_find, {
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& frames = scenario->scenario.reference_frames;
    if (frames.storedCount > 0 && frames.count != frames.storedCount)
        return std::nullopt;
    // Which object of the level is it? All four parts of its id have to be the same
    uint32_t id = objects::ObjectData(ctx, ctx.r3.u32) + 148;
    int32_t uniqueId = int32_t(objects::Load32(id));
    int16_t originBsp = objects::LoadS16(id + 4);
    int8_t type = objects::LoadS8(id + 6);
    int8_t source = objects::LoadS8(id + 7);
    int16_t node = int16_t(uint16_t(ctx.r4.u32));
    // Go over all the frames
    for (int32_t i = 0; i < frames.storedCount; i++)
    {
        const host::scenario_object_id_struct& frame = frames[i].object_id;
        bool same = frame.type == type && frame.source == source && frame.unique_id == uniqueId;
        // The part of the level only counts for objects that were placed in the level's file
        if (same && frame.source == 0)
            same = frame.origin_bsp_index == originBsp;
        if (same && frames[i].node_index == node)
            return uint32_t(int32_t(int16_t(i)));
    }
    return objects::kNone;
})

// Whether an actor can go through a place in the map of ways, or a closed door is there.
//   In:  r3 the actors' map of the level; r4 place
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820CF038, path_machine_reference_open, {
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    namespace tls = h3::native::game::tls;
    uint32_t data = ctx.r3.u32;
    uint32_t entry = objects::Load32(data + 16) + (ctx.r4.u32 << 4);
    int32_t reference = objects::LoadS16(entry + 6);
    // Nothing is there
    if (reference == -1)
        return 1u;
    uint32_t element = objects::Load32(data + 76) + uint32_t(reference) * 20;
    // Kind 10 is a machine: a door, for example
    if (objects::Load16(element) != 10)
        return 1u;
    // Which machine of the level is it?
    int32_t machine = int32_t(objects::Load32(element + 8));
    if (machine < 0)
        return 1u;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    if (machine >= scenario->scenario.machines.storedCount)
        return 1u;
    // Find the object. 161 words from the start is where the level's machines are
    uint32_t objectGlobals = objects::TlsSlot(ctx, tls::kObjectGlobals);
    int32_t first = int32_t(objects::Load32(objectGlobals + 616));
    if (first == -1)
        return 1u;
    uint32_t object = objects::Load32(objectGlobals + (uint32_t(first + machine + 161) << 2));
    if (object == objects::kNone)
        return 1u;
    // Is it really a device? Bit 7 is the machines
    uint32_t device = objects::ObjectData(ctx, object);
    if ((objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(device + 154)))) & 0x80) == 0)
        return 1u;
    // It is open more than halfway
    if (objects::LoadFloat(device + 372) > objects::LoadFloat(kRealHalf))
        return 1u;
    // It has no power, so it won't open; or it is locked
    if (!(objects::LoadFloat(device + 360) > objects::LoadFloat(kRealZero)))  // "Not a number" (NaN) has to go the same way here as on the console
        return 0u;
    return (objects::Load32(device + 552) & 1) ? 0u : 1u;
})

// Whether the table of how sound goes from area to area can be used. It only holds for a single BSP.
//   In:  r3 address of the BSP
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82290230, scenario_single_bsp_value_positive, {
    constexpr uint32_t kActiveBspMask = 0x828A1ECC;  // which parts of the level are loaded: a bit for each
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;  // the original takes the +712 test with no scenario
    uint32_t value = ctx.r3.u32;
    // popcount counts the bits: how many are loaded?
    if (scenario->scenario.structure_bsps.storedCount != 1
        && std::popcount(objects::Load32(kActiveBspMask)) != 1)  // sub_821B6FA8
        return 0u;
    return int32_t(objects::Load32(value + 712)) > 0 ? 1u : 0u;
})

// Gives the actor that an AI handle names.
//   In:  r3 AI handle of an actor or of a starting location
//   Out: r3 = actor, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820D4C50, ai_handle_get_actor, {
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kActorNext = 28;
    constexpr uint32_t kActorStartingLocation = 52;
    constexpr uint32_t kSquadStateBytes = 176;
    constexpr uint32_t kSquadStateFirstActor = 108;
    constexpr uint32_t kStartingLocationBytes = 136;
    uint32_t handle = ctx.r3.u32;
    if (objects::Load8(objects::TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return objects::kNone;
    // The three highest bits
    uint32_t kind = handle >> 29;
    // An actor: does it still exist? The upper half of a handle has to be the element's number, or it is an old
    // handle
    if (kind == 3)
    {
        // The lower half is the actor's place in the array
        int32_t index = int16_t(uint16_t(handle));
        if (index < 0)
            return objects::kNone;
        uint32_t actors = objects::TlsSlot(ctx, tls::kActors);
        if (index >= int32_t(objects::Load32(actors + 56)))
            return objects::kNone;
        // The upper half must fit, too: it tells the actor from one that had the same place before. 0:
        // the place is empty
        uint32_t salt = objects::Load16(objects::Load32(actors + 68) + objects::Load32(actors + 36) * uint32_t(index));
        if (salt == 0)
            return objects::kNone;
        // Put the two together. The highest three bits of the reference only say what kind it is
        uint32_t datum = (salt << 16) | uint32_t(index);
        return ((datum & 0x1FFFFFFF) | 0x60000000) == handle ? datum : objects::kNone;
    }
    if (kind != 4)
        return objects::kNone;
    // A starting location: take the handle apart, and look whether everything exists
    int32_t squad = int32_t((handle >> 16) & 0x1FFF);
    // 13 bits for the squad, 8 for the fire team, 8 for the starting location
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& squads = scenario->scenario.squads;
    if (squad >= squads.storedCount)
        return objects::kNone;
    // The level has it, but our copy doesn't: let the original function handle it
    if (squad >= squads.count)
        return std::nullopt;
    // The same for the fire team...
    int32_t fireTeam = int32_t((handle >> 8) & 0xFF);
    const auto& fireTeams = squads[squad].fire_teams;
    if (fireTeam >= fireTeams.storedCount)
        return objects::kNone;
    if (fireTeam >= fireTeams.count)
        return std::nullopt;
    // ...and the starting location
    int32_t location = int32_t(handle & 0xFF);
    const auto& locations = fireTeams[fireTeam].starting_locations;
    if (location >= locations.storedCount)
        return objects::kNone;
    // Each location has a number of its own; the actor remembers it
    uint32_t wanted = objects::Load32(locations.address + uint32_t(location) * kStartingLocationBytes + 4);
    uint32_t actor = objects::Load32(objects::DataArrayElement(ctx, tls::kSquads, uint32_t(squad), kSquadStateBytes) + kSquadStateFirstActor);
    // Go through the squad's list of actors
    for (int i = 0; i < 65536 && actor != objects::kNone; i++)
    {
        uint32_t element = objects::DataArrayElement(ctx, tls::kActors, actor, kActorBytes);
        if (objects::Load32(element + kActorStartingLocation) == wanted)
            return actor;
        actor = objects::Load32(element + kActorNext);
    }
    return actor == objects::kNone ? std::optional<uint32_t>(objects::kNone) : std::nullopt;
})

namespace
{
    // The shared body of actor_is_deaf / actor_is_blind: true when the actor's own test says so (+9 byte, active
    // presumably, clear; or the given byte set; or, for blindness, the +768 u16 is 1), or its squad's (+48; runtime
    // squad, 176 bytes) flags (+2) have squadBit, or the squad's objective task (its +96 / +98 reference, when valid)
    // has taskBit in its flags.
    std::optional<uint32_t> ActorSenseDisabled(PPCContext& ctx, uint8_t* base, uint32_t actorByte, bool checkMode,
        uint32_t squadBit, uint32_t taskBit)
    {
        namespace tls = h3::native::game::tls;
        constexpr uint32_t kActorBytes = 2700;
        constexpr uint32_t kActorSquad = 48;
        constexpr uint32_t kSquadStateBytes = 176;
        uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
        // The actor itself has it, or isn't active
        if (objects::Load8(actor + actorByte) != 0 || objects::Load8(actor + 9) == 0)
            return 1u;
        if (checkMode && objects::Load16(actor + 768) == 1)
            return 1u;
        uint32_t squadIndex = objects::Load32(actor + kActorSquad);
        if (squadIndex == objects::kNone)
            return 0u;
        uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadIndex, kSquadStateBytes);
        // Its whole squad has it
        if ((objects::Load16(squad + 2) >> squadBit) & 1)
            return 1u;
        // Not the squad either. Does it have a task? Then look at what the task says
        const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
        if (!scenario)
            return std::nullopt;
        if (h3::native::Call(ctx, base, sub_820B0178, squad) == 0)
            return 0u;
        const auto* tasks = ObjectiveTasks(scenario, objects::LoadS16(squad + 96));
        int32_t task = objects::LoadS16(squad + 98);
        if (!tasks || task < 0 || task >= tasks->count)
            return std::nullopt;
        // Or everybody who has this task
        return ((*tasks)[task].flags >> taskBit) & 1u;
    }
}

// Whether an actor hears nothing: because of a script, its squad or its task.
//   In:  r3 actor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B16F8, actor_is_deaf, { return ActorSenseDisabled(ctx, base, 824, false, 1, 7); })

// Whether an actor sees nothing: because of a script, its squad or its task.
//   In:  r3 actor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B00A8, actor_is_blind, { return ActorSenseDisabled(ctx, base, 823, true, 0, 6); })

// Gives the first number of the running task of a squad: when it was over, or NONE.
//   In:  r3 squad
//   Out: r3
// (name unconfirmed)
H3_REPLACE_INT(820CB800, squad_get_task_state_word, {
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kSquadStateBytes = 176;
    constexpr uint32_t kTlsObjectiveStates = 368;
    constexpr uint32_t kTlsTaskStates = 732;
    // Find the squad (176 bytes each); it has to have a task that exists
    uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, ctx.r3.u32, kSquadStateBytes);
    if (h3::native::Call(ctx, base, sub_820B0178, squad) == 0)
        return objects::kNone;
    uint32_t objective = objects::Load16(squad + 96);
    uint32_t task = objects::Load16(squad + 98);
    // The objective knows where its tasks begin in the list of all tasks
    uint32_t objectiveStates = objects::Load32(objects::TlsSlot(ctx, kTlsObjectiveStates) + 68);
    uint32_t first = objects::Load16(objectiveStates + objective * 10 + 2);
    // Where the entries of this objective begin, plus the task's number
    int32_t entry = int16_t(uint16_t(first + task));
    return objects::Load32(objects::TlsSlot(ctx, kTlsTaskStates) + uint32_t(entry) * 56);
})

namespace
{
    // The state of the task that a squad works on. The objective says where its tasks begin, the squad says which
    // one. The caller has to check before that there is one
    uint32_t SquadTaskEntry(const PPCContext& ctx, uint32_t squad)
    {
        constexpr uint32_t kTlsObjectiveStates = 368;
        constexpr uint32_t kTlsTaskStates = 732;
        uint32_t objective = objects::Load16(squad + 96);
        uint32_t task = objects::Load16(squad + 98);
        uint32_t objectiveStates = objects::Load32(objects::TlsSlot(ctx, kTlsObjectiveStates) + 68);
        uint32_t first = objects::Load16(objectiveStates + objective * 10 + 2);
        // Where the entries of this objective begin, plus the task's number
        int32_t entry = int16_t(uint16_t(first + task));
        return objects::TlsSlot(ctx, kTlsTaskStates) + uint32_t(entry) * 56;
    }
}

// Whether an actor's task has begun less than 2 seconds ago.
//   In:  r3 actor; r4 what to give otherwise; when that isn't 0 it is given in any case
//   Out: r3
// (name unconfirmed)
H3_REPLACE_INT(820C4510, actor_squad_task_recently_started, {
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kActorSquad = 48;
    constexpr uint32_t kSquadStateBytes = 176;
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    uint32_t flag = ctx.r4.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    // Which squad is the actor in? Without one, nothing changes
    uint32_t squadIndex = objects::Load32(actor + kActorSquad);
    if (squadIndex == objects::kNone || (flag & 0xFF) != 0)
        return flag;
    uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadIndex, kSquadStateBytes);
    if ((h3::native::Call(ctx, base, sub_820B0178, squad) & 0xFF) == 0)
        return flag;
    // When did the squad's task begin?
    int32_t started = int32_t(objects::Load32(SquadTaskEntry(ctx, squad) + 24));
    if (started == -1)
        return flag;
    // How long ago is that? From ticks to seconds
    uint32_t gameTime = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    int32_t elapsed = int32_t(objects::Load32(gameTime + h3::native::game::game_time::kElapsedTicks) - uint32_t(started));
    float ticksPerSecond = float(double(int64_t(objects::LoadS16(gameTime + h3::native::game::game_time::kTicksPerSecond))));
    // Seconds times ticks per second, plus a half to round to the nearest
    float limit = float(double(ticksPerSecond) * double(objects::LoadFloat(kRealTwo)) + double(objects::LoadFloat(kRealHalf)));
    return elapsed < objects::TruncateToInt32(double(limit)) ? 1u : flag;
})

// Whether an actor waits to attack together with others: by the state of its squad's task.
//   In:  r3 actor
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "engage_sync")
H3_REPLACE_INT(82532D40, behavior_engage_sync_wants, {
    namespace tls = h3::native::game::tls;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, 2700);
    // To which squad does it belong? Some belong to none
    uint32_t squadIndex = objects::Load32(actor + 48);
    if (squadIndex == objects::kNone)
        return 0u;
    uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadIndex, 176);
    // Does the squad have a task that exists? (objective_task_reference_valid)
    if ((h3::native::Call(ctx, base, sub_820B0178, squad) & 0xFF) == 0)
        return 0u;
    // How far the task has come is noted at +48 of its entry
    return objects::LoadS16(SquadTaskEntry(ctx, squad) + 48) >= 3 ? 3u : 0u;
})

// Whether an actor goes on waiting to attack together with others: as long as it wants to (behavior_engage_sync_wants).
//   In:  r3 actor
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "engage_sync")
H3_REPLACE_INT(82532E10, behavior_engage_sync_check, {
    uint32_t value = h3::native::Call(ctx, base, sub_82532D40, ctx.r3.u32, 0u, 0u);
    return int16_t(uint16_t(value)) > 0 ? 0xFFFFFFFEu : 0xFFFFFFFFu;
})

PPC_EXTERN_FUNC(sub_820CB738);  // actor_get_squad_leader_relation
PPC_EXTERN_FUNC(sub_820D2588);  // actor_get_search_properties

// Whether an actor may look for its target when it has lost sight of it, by its task.
//   In:  r3 actor {+48 squad, +1196 target}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820D28B0, actor_squad_task_allows_search, {
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, 2700);
    uint32_t reference = objects::DataArrayElement(ctx, tls::kPropReferences, objects::Load32(actor + 1196), 60);
    uint32_t prop = objects::DataArrayElement(ctx, tls::kProps, objects::Load32(reference + 12), 196);
    // It still sees it well enough
    if (objects::LoadS16(prop + 20) >= 6)
        return 1u;
    uint32_t relation = uint32_t(int32_t(int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CB738, actorIndex)))));
    // It doesn't have to stay with a leader
    if (relation >= 3)
        return 1u;
    uint32_t squadIndex = objects::Load32(actor + 48);
    if (squadIndex == objects::kNone)
        return 1u;
    uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadIndex, 176);
    if ((h3::native::Call(ctx, base, sub_820B0178, squad) & 0xFF) == 0)
        return 1u;
    uint32_t entry = SquadTaskEntry(ctx, squad);
    // 0: the task forbids it; 1: it may; 2: the task has begun only now
    int state = 1;
    if (objects::Load32(entry) != objects::kNone && ((objects::Load16(entry + 10) >> 9) & 1) == 0)
        state = 0;
    else
    {
        // When did it begin? That is a number of a tick, or -1 for "never"
        int32_t started = int32_t(objects::Load32(entry + 16));
        if (started != -1)
        {
            uint32_t gameTime = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
            int32_t elapsed = int32_t(objects::Load32(gameTime + h3::native::game::game_time::kElapsedTicks) - uint32_t(started));
            float ticksPerSecond = float(double(int64_t(objects::LoadS16(gameTime + h3::native::game::game_time::kTicksPerSecond))));
            float limit = float(double(ticksPerSecond) + double(objects::LoadFloat(kRealHalf)));
            // Less than a second ago
            if (elapsed < objects::TruncateToInt32(double(limit)))
                state = 2;
        }
    }
    if (state == 0)
        return 0u;
    if (state == 1)
        return 1u;
    // The character says it
    uint32_t search = h3::native::Call(ctx, base, sub_820D2588, actorIndex);
    return search != 0 && (objects::Load32(search) & 8) != 0 ? 1u : 0u;
})

// Whether something in one area of the level could be seen from another one. The level's builder has worked that out
// for all pairs (PVS: "potentially visible set").
//   In:  r3 from where; r4 to where (BSP * 256 + cluster)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B07D8, scenario_cluster_potentially_visible, {
    constexpr uint32_t kScenarioDatum = 0x8274B794;  // number of the level's file in the tag table
    uint32_t source = ctx.r3.u32;
    uint32_t target = ctx.r4.u32;
    // The upper byte is the part of the level, the lower one the cluster in it
    int32_t targetBsp = int8_t(uint8_t(target >> 8));
    uint32_t targetCluster = target & 0xFF;
    if (targetBsp < 0 || targetBsp >= 16)
        return std::nullopt;
    // Is that part loaded at all?
    uint32_t scenario = objects::RawTagAddress(objects::Load32(kScenarioDatum));
    uint32_t zoneSet = objects::Load32(scenario + 88) + objects::Load32(kZoneSetIndex) * 36;
    uint32_t loaded = objects::Load32(zoneSet + 12);
    if (((loaded >> targetBsp) & 1) == 0)
        return std::nullopt;  // the row pointer is 0: the original reads near guest address 0
    int32_t sourceBsp = int8_t(uint8_t(source >> 8));
    // Only BSPs that belong to the zone set have an entry: how many of them come before this one?
    uint32_t mask = objects::ShiftBit(uint32_t(sourceBsp + 1)) - 1;
    uint32_t pvs = objects::Load32(scenario + 64) + objects::Load32(zoneSet + 4) * 44;
    uint32_t bspPvs = objects::Load32(pvs + 24) + uint32_t(std::popcount(mask & loaded)) * 84 - 84;
    uint32_t cluster = objects::Load32(bspPvs + 4) + (source & 0xFF) * 12;
    // The per-bsp entries are packed: one per loaded bsp, in bsp order.
    uint32_t entry = uint32_t(std::popcount(loaded & ((1u << targetBsp) - 1)));
    uint32_t row = objects::Load32(objects::Load32(cluster + 4) + entry * 12 + 4);
    // Which bit of which word belongs to the area?
    uint32_t word = objects::Load32(row + ((targetCluster >> 3) & 0x1FFFFFFCu));
    return (word >> (targetCluster & 31)) & 1;
})

PPC_EXTERN_FUNC(sub_820CB910);  // actor_get_target_morph_form
PPC_EXTERN_FUNC(sub_820CB988);  // actor_mobility_get: (r3 actor) -> r3
PPC_EXTERN_FUNC(sub_820CB690);  // actor_get_squad_role_value
PPC_EXTERN_FUNC(sub_820CBA08);  // squad zone/area iterator: begin (writes its 28-byte iterator only)
PPC_EXTERN_FUNC(sub_820CBDB0);  // ai_group_iterator_next: squad zone/area iterator: next (s16, NONE at the end)

// Whether a firing position is in one of the areas in which an actor's squad may be now.
//   In:  r3 actor; r4 firing position; r5 passed on
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820C4F50, actor_squad_area_contains_firing_position, {
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kSpecialFiringPosition = 0x8272D278;  // "right where I am", as a place to shoot from
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t position = ctx.r4.u32;
    uint32_t flags = ctx.r5.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, 2700);
    // It is on foot, and stays where it is
    if (objects::Load32(actor + 904) == objects::kNone && objects::Load32(actor + 1360) != objects::kNone &&
        objects::Load32(actor + 1452) != objects::kNone && (position & 0x8000) == 0 &&
        position != objects::Load32(kSpecialFiringPosition))
        return 0u;
    uint32_t squad = objects::Load32(actor + 48);
    if (squad == objects::kNone)
        return 0u;
    // Collect what is needed to look for a place
    uint32_t morph = h3::native::Call(ctx, base, sub_820CB910, actorIndex);
    uint32_t value = h3::native::Call(ctx, base, sub_820CB988, actorIndex);
    uint32_t role = h3::native::Call(ctx, base, sub_820CB690, actorIndex);
    h3::native::GuestFrame frame(ctx, base, 32);
    // Set up a cursor over all areas of its squad on the stack
    uint32_t iterator = frame.Address(0);
    // Begin with the first; -1 means that there is none
    h3::native::Call(ctx, base, sub_820CBA08, iterator, uint32_t(int32_t(int16_t(uint16_t(squad)))), role, value, flags, morph);
    if (int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CBDB0, iterator))) == -1)
        return 0u;
    for (int step = 0; step < 65536; step++)
    {
        // Is the place in this area? The first one that says yes ends the search
        uint32_t result = h3::native::Call(ctx, base, sub_820CC190, uint32_t(objects::Load16(iterator + 10)),
            uint32_t(objects::Load16(iterator + 4)), position);
        if ((result & 0xFF) != 0)
            return result;
        if (int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CBDB0, iterator))) == -1)
            return result;
    }
    return std::nullopt;
})

// Whether an actor wants to walk about while it fights: only if there are places for that in the area of its squad.
//   In:  r3 actor
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "wander behavior")
H3_REPLACE_INT(825409A8, behavior_wander_wants, {
    namespace tls = h3::native::game::tls;
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, 2700);
    if (objects::Load8(actor + 822) == 0)
        return 0u;
    // Collect what is needed to look for a place
    uint32_t morph = h3::native::Call(ctx, base, sub_820CB910, actorIndex);
    uint32_t flags = objects::LoadS16(actor + 1448) == 3 ? 1u : 0u;
    uint32_t value = h3::native::Call(ctx, base, sub_820CB988, actorIndex);
    uint32_t squad = uint32_t(int32_t(int16_t(uint16_t(objects::Load32(actor + 48)))));
    h3::native::GuestFrame frame(ctx, base, 32);
    // Is there any at all?
    uint32_t iterator = frame.Address(0);
    h3::native::Call(ctx, base, sub_820CBA08, iterator, squad, 5u, value, flags, morph);
    return int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CBDB0, iterator))) != -1 ? 3u : 0u;
})

// Whether an actor that has gone berserk runs about, because it can't reach its enemy.
//   In:  r3 actor {+834 it has gone berserk}
//   Out: r3 = 135 (wander), or NONE
// (name from the game's own list of behaviors: "berserk_wander_impulse")
H3_REPLACE_INT(820C31C8, impulse_berserk_wander, {
    namespace tls = h3::native::game::tls;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, 2700);
    if (objects::Load8(actor + 834) == 0)
        return objects::kNone;
    uint32_t state = h3::native::Call(ctx, base, sub_825409A8, ctx.r3.u32, 0u, 0u);
    return int16_t(uint16_t(state)) > 0 ? uint32_t(behaviors::kWanderBehavior) : objects::kNone;
})

namespace
{
    constexpr uint32_t kGlobalScenarioAddress = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kTreeNodeBytes = 204;
    uint32_t TreeNode(uint32_t tree, int32_t node)
    {
        uint32_t trees = objects::Load32(objects::Load32(kGlobalScenarioAddress) + 1824);
        return objects::Load32(trees + uint32_t(tree) * 20 + 12) + uint32_t(node) * kTreeNodeBytes;
    }

    // A tree iterator (8 bytes: s16 tree, s16 depth, s16 next node, s16 the node last returned), as sub_820AAA70
    // advances it: depth first, the depth counting down as it climbs back up.
    struct TreeIterator
    {
        uint16_t tree, depth, next, current;
    };

    // sub_820AAA70's step: the node returned (guest address; 0 at the end) and the iterator's stores in order (offset,
    // value).
    uint32_t TreeIteratorNext(TreeIterator& it, std::vector<std::pair<uint32_t, uint16_t>>& written)
    {
        // Remember each change, so that the caller can make it in the game's memory
        auto set = [&](uint16_t& field, uint32_t offset, uint16_t value) {
            field = value;
            written.push_back({ offset, value });
        };
        set(it.current, 6, 0xFFFF);
        if (int16_t(it.next) == -1)
            return 0;
        // This is the one to give. Now find out which one comes after it:
        set(it.current, 6, it.next);
        uint32_t node = TreeNode(int16_t(it.tree), int16_t(it.next));
        uint16_t child = objects::Load16(node + 142);
        // First its first child...
        if (child != 0xFFFF)
        {
            set(it.next, 4, child);
            set(it.depth, 2, uint16_t(it.depth + 1));
            return node;
        }
        uint16_t sibling = objects::Load16(node + 144);
        // ... else the next one beside it...
        if (sibling != 0xFFFF)
        {
            set(it.next, 4, sibling);
            return node;
        }
        uint16_t parent = objects::Load16(node + 146);
        set(it.depth, 2, uint16_t(int16_t(it.depth - 1)));
        // ... else go up until there is one beside
        while (int16_t(it.depth) >= 0)
        {
            uint32_t up = TreeNode(int16_t(it.tree), int16_t(parent));
            if (objects::Load16(up + 144) != 0xFFFF)
            {
                set(it.next, 4, objects::Load16(up + 144));
                return node;
            }
            parent = objects::Load16(up + 146);
            set(it.depth, 2, uint16_t(int16_t(it.depth - 1)));
        }
        // None: that was the last one
        set(it.next, 4, 0xFFFF);
        return node;
    }
}

// Goes on to the next task in the tree of an objective: first down to the children, then to those beside it.
//   In:  r3 cursor {objective, depth, the one that comes next, the one that was given last}
//   Out: r3 = address of the task, 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(820AAA70, scenario_tree_iterator_next, {
    uint32_t address = ctx.r3.u32;
    // The four numbers of the cursor
    TreeIterator it{ objects::Load16(address), objects::Load16(address + 2), objects::Load16(address + 4),
        objects::Load16(address + 6) };
    // When we are being checked: compare the whole cursor, too
    if (run == h3::native::Run::Check)
        stores.Watch(address, 8);
    // Which numbers of the cursor have changed. The helper notes them here, and we store them afterwards
    std::vector<std::pair<uint32_t, uint16_t>> written;
    uint32_t node = TreeIteratorNext(it, written);
    for (const auto& [offset, value] : written)
        stores.Store16(address + offset, value);
    return node;
})

// Sets up a cursor over all squads that have a certain task, or one of those below it.
//   In:  r3 cursor; r4 objective; r5 task, or -1; r6 1 with those below it; r7 passed on
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820AAB70, scenario_tree_query_new, {
    constexpr uint32_t kTlsTrees = 368;
    uint32_t out = ctx.r3.u32, tree = ctx.r4.u32;
    int32_t node = int16_t(uint16_t(ctx.r5.u32));
    uint32_t element = objects::DataArrayElement(ctx, kTlsTrees, tree, 10);
    if (run == h3::native::Run::Check)
        stores.Watch(out, 24);
    stores.Store16(out + 4, uint16_t(ctx.r5.u32));
    stores.Store16(out + 0, 0xFFFF);
    stores.Store8(out + 6, uint8_t(ctx.r7.u32));
    // The first squad: from the list of those with a task, or of those without one
    stores.Store16(out + 2, objects::Load16(element + (node == -1 ? 6 : 4)));
    uint32_t mask[4] = {};
    for (uint32_t i = 0; i < 4; i++)
        stores.Store32(out + 8 + i * 4, 0);
    if (node == -1 || (ctx.r6.u32 & 0xFF) == 0)
        return out;
    // Note all tasks below it, one bit each
    TreeIterator it{ uint16_t(tree), 0, objects::Load16(TreeNode(int16_t(uint16_t(tree)), node) + 142), 0xFFFF };
    std::vector<std::pair<uint32_t, uint16_t>> written;
    while (TreeIteratorNext(it, written) != 0)
    {
        int32_t index = int16_t(it.current);
        if (index < 0 || index >= 128)
            return std::nullopt;  // the original sets a bit outside the mask
        // >> 5 picks the word (32 bits in each), & 31 the bit
        mask[index >> 5] |= 1u << (index & 31);
        stores.Store32(out + 8 + uint32_t(index >> 5) * 4, mask[index >> 5]);
    }
    return 0u;
})

PPC_EXTERN_FUNC(sub_820AA268);  // squad_iterator_next: squad iterator next (r3 query) -> squad element or 0
PPC_EXTERN_FUNC(sub_820AAB70);  // scenario_tree_query_new

// Counts how many actors work on a task and on those below it.
//   In:  r3 AI handle of the task
//   Out: r3 = how many
// (name from the script function ai_task_count, which calls it)
H3_REPLACE_INT(82511FB0, ai_task_living_count_get, {
    uint32_t index = ctx.r3.u32;
    // It isn't the handle of a task
    if ((index & 0xE0000000u) != 0xA0000000u)
        return 0u;
    // The upper half says which task, the lower half which objective
    uint32_t node = (index >> 16) & 0x1FFF;
    int32_t tree = int16_t(uint16_t(index));
    if (node == 8191 || tree < 0)
        return 0u;
    // The level has to have both
    uint32_t scenario = objects::Load32(kGlobalScenarioAddress);
    if (tree >= int32_t(objects::Load32(scenario + 1820)))
        return 0u;
    if (int32_t(node) >= int32_t(objects::Load32(objects::Load32(scenario + 1824) + uint32_t(tree) * 20 + 8)))
        return 0u;
    h3::native::GuestFrame frame(ctx, base, 128 - 80);
    // Set up a cursor over the squads on the stack
    uint32_t query = frame.Address(0);
    h3::native::Call(ctx, base, sub_820AAB70, query, uint32_t(tree), node, 1, 0);
    int32_t sum = 0;
    for (int steps = 0;; steps++)
    {
        // Can't be right: let the original function handle it
        if (steps > 65536)
            return std::nullopt;
        uint32_t squad = h3::native::Call(ctx, base, sub_820AA268, query);
        if (squad == 0)
            break;
        // Add up the squads
        sum = int16_t(uint16_t(uint32_t(objects::Load16(squad + 20)) + uint32_t(sum)));
    }
    return uint32_t(sum);
})

// Marks a task and all below it in a set of bits.
//   In:  r3 objective; r4 task; r5 the set, one bit for each task
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_STORES(8250EA98, scenario_tree_mark_subtree, {
    int32_t tree = int16_t(uint16_t(ctx.r3.u32)), node = int16_t(uint16_t(ctx.r4.u32));
    uint32_t bitset = ctx.r5.u32;
    std::map<uint32_t, uint32_t> words;
    // >> 5 picks the word (32 bits in each), & 31 the bit
    auto mark = [&](int32_t index) {
        uint32_t address = bitset + uint32_t(index >> 5) * 4;
        auto it = words.find(address);
        uint32_t value = (it != words.end() ? it->second : objects::Load32(address)) | (1u << (index & 31));
        words[address] = value;
        stores.Store32(address, value);
    };
    // First the node itself, and then all that are below it in the tree
    TreeIterator it{ uint16_t(tree), 0, objects::Load16(TreeNode(tree, node) + 142), 0xFFFF };
    mark(node);
    std::vector<std::pair<uint32_t, uint16_t>> written;
    for (int steps = 0; TreeIteratorNext(it, written) != 0; steps++)
    {
        if (steps > 65536)
            return std::nullopt;
        mark(int16_t(it.current));
    }
    return 0u;
})

// Gives the light of the sun of a sky: its colour and where it shines to.
//   In:  r3 which of the level's skies; r4 where to put the colour; r5 where to put the direction
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8216FBF8, scenario_object_palette_get_light, {
    constexpr uint32_t kRealFifth = 0x8203385C;  // 0.2
    constexpr uint32_t kDefaultVector = 0x8203AB18;  // (0, 0, -1): down
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kGlobalScenario = 0x827CFF08;  // the level's definition (the "scenario")
    uint32_t index = ctx.r3.u32, outColor = ctx.r4.u32, outVector = ctx.r5.u32;
    if (run == h3::native::Run::Check)
        for (uint32_t out : { outColor, outVector })
            if (out >= 0x10000)
                stores.Watch(out, 12);
    // Begin with white light from straight above
    uint32_t one = objects::FloatRegisterBits(objects::Load32(kRealOne));
    stores.Store32(outColor + 8, one);
    stores.Store32(outColor + 4, one);
    stores.Store32(outColor, one);
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(outVector + i, objects::Load32(kDefaultVector + i));
    // Is there such a light in the level?
    uint32_t scenario = objects::Load32(kGlobalScenario);
    if (int32_t(index) < 0 || int32_t(index) >= int32_t(objects::Load32(scenario + 48)))
        return index;
    uint32_t datum = objects::Load32(objects::Load32(scenario + 52) + index * 20 + 12);
    // From the sky to its model, and from there to the model for drawing, which knows the lights
    for (uint32_t offset : { 64u, 12u })
    {
        if (datum == objects::kNone)
            return index;
        datum = objects::Load32(objects::RawTagAddress(datum) + offset);
    }
    if (datum == objects::kNone)
        return index;
    // That one has a list of lights (28 bytes each)
    uint32_t tag = objects::RawTagAddress(datum);
    int32_t count = int32_t(objects::Load32(tag + 232));
    if (count <= 0)
        return index;
    uint32_t end = objects::Load32(tag + 236) + uint32_t(count) * 28;
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    // The sun is the last one. Its colour times how strong it is, times a fifth
    double scale = real(kRealFifth), intensity = real(end - 4);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outColor + i * 4,
            objects::SingleBits(objects::Single(objects::Single(real(end - 16 + i * 4) * intensity) * scale)));
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outVector + i * 4, objects::Load32(end - 28 + i * 4));
    return index;
})

PPC_EXTERN_FUNC(sub_8209FB10);  // matrix4x3_inverse_transform_point: (r3 node matrix, r4 point, r5 out) world point into the node's space
PPC_EXTERN_FUNC(sub_820ED598);  // matrix4x3_transform_vector: (r3 node matrix, r4 vector, r5 out) node-space vector out
PPC_EXTERN_FUNC(sub_8209FBF0);  // matrix4x3_inverse_transform_vector: (r3 node matrix, r4 vector, r5 out) world vector into the node's space
PPC_EXTERN_FUNC(sub_8250C9E0);  // object_is_pathfinding_mobile: (r3 object) -> bool, object type 7 / 10 / 12 checks
PPC_EXTERN_FUNC(sub_8209F668);  // object_get_collision_model_info
PPC_EXTERN_FUNC(sub_8250CC18);  // reference_frame_find

namespace
{
    // A frame that moves (on a lift, a Scarab): the level says on which node of which object it is. This finds
    // the node's matrix, or says why there is none
    struct ReferenceFrameNode
    {
        enum Kind { OutOfRange, NoNode, Found } kind;
        uint32_t entry = 0, matrix = 0;
    };

    ReferenceFrameNode FindReferenceFrameNode(const PPCContext& ctx, uint32_t frameIndex)
    {
        constexpr uint32_t kTlsReferenceFrameObjects = 524;
        uint32_t scenario = objects::Load32(0x827CFF08);
        int32_t index = int16_t(uint16_t(frameIndex));
        if (index < 0 || index >= int32_t(objects::Load32(scenario + 1808)))
            return { ReferenceFrameNode::OutOfRange };
        // 16 bytes each
        uint32_t entry = objects::Load32(scenario + 1812) + uint32_t(index) * 16;
        uint32_t object = objects::Load32(objects::TlsSlot(ctx, kTlsReferenceFrameObjects) + uint32_t(index) * 8);
        if (object == objects::kNone)
            return { ReferenceFrameNode::NoNode, entry };
        int32_t node = objects::LoadS16(entry + 8);
        uint32_t data = objects::ObjectData(ctx, object);
        if (node < 0)
            return { ReferenceFrameNode::NoNode, entry };
        // Bytes divided by 52, the size of a bone's matrix. The compiler has made a multiplication of it, which is
        // faster
        uint32_t nodes = uint32_t((uint64_t(uint32_t(int32_t(objects::LoadS16(data + 314)))) * 0x4EC4EC4Fu) >> 36);
        if (node >= int32_t(nodes))
            return { ReferenceFrameNode::NoNode, entry };
        return { ReferenceFrameNode::Found, entry, data + uint32_t(int32_t(objects::LoadS16(data + 316))) + uint32_t(node) * 52 };
    }

    // Which of a point's three numbers goes where, for the direction that is up in a reference frame. False when the
    // table has something other than 0, 1 or 2: the original would read past its three numbers then
    bool ReferenceFrameSwizzle(uint32_t entry, uint32_t table, int32_t components[3])
    {
        // A table says for each of the six directions (up can be along x, y or z, either way) which number goes
        // where
        uint32_t row = (uint32_t(int32_t(objects::LoadS16(entry + 10))) * 2 + (objects::Load16(entry + 12) & 1)) * 6;
        for (uint32_t i = 0; i < 3; i++)
        {
            components[i] = objects::LoadS16(table + row + i * 2);
            if (components[i] < 0 || components[i] > 2)
                return false;
        }
        return true;
    }

    // Copies a point (x, y, z), one number at a time as the original does
    void CopyPoint(h3::native::GuestStores& stores, uint32_t point, uint32_t out)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            stores.Store32(out + i, objects::Load32(point + i));
    }

    // sub_820C1300's body (records its stores to out, returns its r3).
    std::optional<uint32_t> ReferenceFramePointToLocal(PPCContext& ctx, uint8_t* base, h3::native::GuestStores& stores,
        uint32_t frameIndex, uint32_t point, uint32_t out, h3::native::GuestFunction transform = sub_8209FB10)
    {
        constexpr uint32_t kSwizzle = 0x8203AB30;  // which two axes are left when one is dropped, for each axis and side (6 bytes each)
        ReferenceFrameNode found = FindReferenceFrameNode(ctx, frameIndex);
        // Nothing moves: the point stays as it is
        if (found.kind != ReferenceFrameNode::Found)
        {
            CopyPoint(stores, point, out);
            return found.kind == ReferenceFrameNode::OutOfRange ? 1u : 0u;
        }
        int32_t components[3];
        if (!ReferenceFrameSwizzle(found.entry, kSwizzle, components))
            return std::nullopt;
        // As seen from the bone, and then the numbers in another order
        uint32_t local[3];
        {
            h3::native::GuestFrame frame(ctx, base, 16);
            h3::native::Call(ctx, base, transform, found.matrix, point, frame.Address(0));
            for (uint32_t i = 0; i < 3; i++)
                local[i] = objects::FloatRegisterBits(objects::Load32(frame.Address(uint32_t(components[i]) * 4)));
        }
        // Give them back
        stores.Store32(out, local[0]);
        stores.Store32(out + 8, local[2]);
        stores.Store32(out + 4, local[1]);
        return 1u;
    }

    // Do the two places in memory overlap, without being the same? Then the order of the stores would
    // matter
    bool PartlyOverlaps(uint32_t a, uint32_t aSize, uint32_t b, uint32_t bSize)
    {
        return a != b && a < b + bSize && b < a + aSize;
    }
}

// Gives a point as seen from a reference frame.
//   In:  r3 reference frame; r4 point; r5 where to put it
//   Out: r3 = 1, or 0 when the thing it belongs to is gone
// (name unconfirmed)
H3_REPLACE_STORES(820C1300, reference_frame_point_to_local, {
    uint32_t point = ctx.r4.u32, out = ctx.r5.u32;
    if (PartlyOverlaps(point, 12, out, 12))
        return std::nullopt;
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 12);
    return ReferenceFramePointToLocal(ctx, base, stores, ctx.r3.u32, point, out);
})

// Turns a direction as seen from a reference frame back into one in the world.
//   In:  r3 reference frame; r4 direction; r5 where to put it
//   Out: r3 = 1, or 0 when the thing it belongs to is gone
// (name unconfirmed)
H3_REPLACE_STORES(820CEBD8, reference_frame_vector_to_world, {
    constexpr uint32_t kSwizzle = 0x8203AB54;  // which axis comes after which (6 bytes for each)
    uint32_t vector = ctx.r4.u32, out = ctx.r5.u32;
    if (PartlyOverlaps(vector, 12, out, 12))
        return std::nullopt;
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 12);
    ReferenceFrameNode found = FindReferenceFrameNode(ctx, ctx.r3.u32);
    // Nothing moves: the direction stays as it is
    if (found.kind != ReferenceFrameNode::Found)
    {
        CopyPoint(stores, vector, out);
        return found.kind == ReferenceFrameNode::OutOfRange ? 1u : 0u;
    }
    // The numbers are in another order here
    int32_t components[3];
    if (!ReferenceFrameSwizzle(found.entry, kSwizzle, components))
        return std::nullopt;
    h3::native::GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < 3; i++)
        h3::GuestRef<uint32_t>(frame.Address(i * 4)) =
            objects::FloatRegisterBits(objects::Load32(vector + uint32_t(components[i]) * 4));
    // Put the numbers in the order of the bone, then turn them with it
    h3::native::Call(ctx, base, sub_820ED598, found.matrix, frame.Address(0), frame.Address(16));
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(out + i, objects::Load32(frame.Address(16 + i)));
    return 1u;
})

// Works out how to note a point so that it moves with what it is on: as seen from a reference frame, if there is
// one.
//   In:  r3 point; r4 object it is on, or NONE; r5 which bone; r6 where to put it {point, reference frame or -1,
//        -1}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(820B24B8, reference_frame_locate_point, {
    uint32_t point = ctx.r3.u32, object = ctx.r4.u32, node = ctx.r5.u32, out = ctx.r6.u32;
    if (PartlyOverlaps(point, 12, out, 16) || (point == out))
        return std::nullopt;
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 16);
    if (object != objects::kNone)
    {
        uint32_t frameIndex = objects::kNone;
        // Can actors walk on this object, and does it move?
        if ((h3::native::Call(ctx, base, sub_8250C9E0, object) & 0xFF) != 0 && node != objects::kNone)
        {
            bool model;
            {
                h3::native::GuestFrame frame(ctx, base, 32);
                model = (h3::native::Call(ctx, base, sub_8209F668, frame.Address(0), object) & 0xFF) != 0;
            }
            if (model)
                frameIndex = h3::native::Call(ctx, base, sub_8250CC18, object, node & 0xFF);
        }
        // There is such a frame: give the place as seen from the object
        if (int16_t(uint16_t(frameIndex)) != -1)
        {
            std::optional<uint32_t> located = ReferenceFramePointToLocal(ctx, base, stores, frameIndex, point, out);
            if (!located)
                return std::nullopt;
            if ((*located & 0xFF) != 0)
            {
                stores.Store16(out + 12, uint16_t(frameIndex));
                stores.Store16(out + 14, 0xFFFF);
                return 1u;
            }
        }
    }
    // No: note it as it is
    stores.Store32(out, objects::Load32(point));
    stores.Store32(out + 4, objects::Load32(point + 4));
    stores.Store16(out + 12, 0xFFFF);
    stores.Store16(out + 14, 0xFFFF);
    stores.Store32(out + 8, objects::Load32(point + 8));
    return 1u;
})

// Finds what the level says about an object that it has placed.
//   In:  r3 the object's id {+0 number, +4 BSP, +6 type, +7 where it comes from}; r5 where to put which one it is,
//        or 0
//   Out: r3 = address, or 0
// (name unconfirmed)
H3_REPLACE_STORES(82319108, scenario_object_find_by_id, {
    constexpr uint32_t kTypeDescriptors = 0x8273E2DC;  // for each type of object, where its description is
    uint32_t id = ctx.r3.u32, out = ctx.r5.u32;
    stores.Store32(ctx.r1.u32 + 28, ctx.r4.u32);  // The original leaves it on the stack; so do we
    uint32_t scenario = objects::Load32(0x827CFF08);
    int32_t source = objects::LoadS8(id + 7);
    // The level didn't place it
    if (source != 1 && source != 0)
        return 0u;
    int32_t type = objects::LoadS8(id + 6);
    // Each type of object has a list of its own in the level; a table says where, and how large an entry is
    uint32_t descriptor = objects::Load32(kTypeDescriptors + uint32_t(type) * 4);
    if (objects::Load16(descriptor + 10) == 0xFFFF)
        return 0u;
    // The list of this type, and how many are in it
    uint32_t block = scenario + uint32_t(int32_t(objects::LoadS16(descriptor + 10)));
    uint32_t size = uint32_t(int32_t(objects::LoadS16(descriptor + 14)));
    int32_t count = int32_t(objects::Load32(block));
    if (count <= 0)
        return 0u;
    uint32_t element = objects::Load32(block + 4);
    uint32_t uniqueId = objects::Load32(id);
    int32_t originBsp = objects::LoadS16(id + 4);
    // Compare the ids, one after another
    for (int32_t i = 0; i < count; i++, element += size)
    {
        uint32_t other = element + 56;
        if (objects::Load32(other) != uniqueId || objects::LoadS8(other + 6) != type || objects::LoadS8(other + 7) != source)
            continue;
        // Some are numbered for each BSP anew
        if (source == 0 && objects::LoadS16(other + 4) != originBsp)
            continue;
        if (out != 0)
        {
            if (run == h3::native::Run::Check && out >= 0x10000)
                stores.Watch(out, 4);
            stores.Store32(out, uint32_t(i));
        }
        return element;
    }
    return 0u;
})

PPC_EXTERN_FUNC(sub_8216FBF8);  // scenario_object_palette_get_light
PPC_EXTERN_FUNC(sub_82081358);  // sine (f1)
PPC_EXTERN_FUNC(sub_82081428);  // cosine (f1)

// Gives the main light at a place of the level, for lighting objects.
//   In:  r3 BSP * 256 + cluster; r4 the light the level's builder has worked out there {+0 flags, +8 two angles,
//        +16 colour, +28 how bright}; r5 where to put the colour; r6 where to put the direction
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(8216C7D8, sky_light_get_color_and_direction, {
    uint32_t reference = ctx.r3.u32, light = ctx.r4.u32, outColor = ctx.r5.u32, outVector = ctx.r6.u32;
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    using objects::Single;
    stores.Store16(ctx.r1.u32 + 22, uint16_t(reference));
    // None: take the sun of the BSP's sky
    if ((objects::Load16(light) & 2) == 0)
    {
        int32_t bsp = int8_t(uint8_t(reference >> 8));
        if (bsp == -1)
            return reference;
        uint32_t entry = objects::Load32(objects::Load32(0x827CFF08) + 24) + uint32_t(bsp) * 108;
        uint32_t index = uint32_t(int32_t(objects::LoadS16(entry + 66)));
        return h3::native::Call(ctx, base, sub_8216FBF8, index, outColor, outVector);
    }
    for (uint32_t out : { outColor, outVector })
        if (out + 12 > light && out < light + 32)
            return std::nullopt;  // the stores would change what it reads
    if (run == h3::native::Run::Check)
        for (uint32_t out : { outColor, outVector })
            if (out >= 0x10000)
                stores.Watch(out, 12);
    // From red, green and blue to a way to write colours that keeps "which colour" and "how bright" apart (called
    // xyY)
    double x = real(light + 16), y = real(light + 20), z = real(light + 24);
    // Each of X, Y and Z is a mix of red, green and blue. The order of the steps is the original's
    double f4 = Single(x * real(0x820254C4));
    double f11 = Single(z * real(0x820254CC) + f4);
    double f3 = Single(y * real(0x82000BF8));
    f11 = Single(y * real(0x820254C8) + f11);
    double f5 = Single(x * real(0x82000C2C));
    double f0 = Single(x * real(0x82000BF4) + f3);
    double f10 = Single(z * real(0x82000C04) + f5);
    f0 = Single(z * real(0x82000BFC) + f0);
    double f13 = Single(y * real(0x82000BF0) + f10);
    double one = real(0x820221FC), zero = real(0x8202251C);
    // Divide by the sum X + Y + Z: what is left is the colour without its brightness. Black has none
    f0 = Single(f0 + f11);
    double f12 = Single(f0 + f13);
    double f9;
    if (f12 != zero)
    {
        f12 = Single(one / f12);
        f9 = Single(f12 * f13);
        f12 = Single(f12 * f11);
    }
    else
        f9 = zero, f12 = zero;
    // Put in the brightness from the light
    f13 = real(light + 28);
    f0 = zero;
    if (f12 != zero)
    {
        // Y is the brightness. X and Z follow from it, by the shares that they had before
        f0 = Single(one - f9);
        double f11b = Single(f13 / f12);
        f12 = Single(f0 - f12);
        f0 = Single(f11b * f9);
        f12 = Single(f12 * f11b);
    }
    else
        f13 = zero, f12 = zero;
    // And back to red, green and blue
    double f6 = Single(f13 * real(0x82000C1C));
    f5 = Single(f0 * real(0x82000C14));
    f6 = Single(f0 * real(0x82000C30) - f6);
    double f4b = Single(f13 * real(0x82000C24));
    f10 = Single(f13 * real(0x82000C18) - f5);
    f9 = Single(f0 * real(0x82000C28) - f4b);
    double red = Single(-(f12 * real(0x82000AC8) - f6));
    double green = Single(f12 * real(0x82000ACC) + f10);
    double blue = Single(f12 * real(0x82000AC0) + f9);
    // Hand it out
    stores.Store32(outColor, objects::SingleBits(red));
    stores.Store32(outColor + 4, objects::SingleBits(green));
    stores.Store32(outColor + 8, objects::SingleBits(blue));
    // The two angles are in degrees. Turn them into a direction with sine and cosine
    double degrees = real(0x82000AC4), scale = real(0x82024F00);
    uint32_t r3;
    double direction[3];
    {
        // At the original's r1 (entry - 128), as the calls see it there.
        h3::native::GuestFrame frame(ctx, base, 48);
        // Calls a function that takes a number and gives one: here sine and cosine
        auto call = [&](PPCFunc* function, double argument) {
            ctx.f1.f64 = argument;
            h3::native::Call(ctx, base, function);
            return Single(ctx.f1.f64);
        };
        // The two angles, from degrees to what the functions want
        double a = Single(Single(real(light + 8) * degrees) * scale);
        double b = Single(Single(real(light + 12) * degrees) * scale);
        double sineA = call(sub_82081358, a);
        double cosineB = call(sub_82081428, b);
        // The direction from the two angles
        direction[0] = Single(cosineB * sineA);
        sineA = call(sub_82081358, a);
        double sineB = call(sub_82081358, b);
        direction[1] = Single(sineB * sineA);
        direction[2] = call(sub_82081428, a);
        r3 = ctx.r3.u32;
    }
    // Give back the direction
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outVector + i * 4, objects::SingleBits(direction[i]));
    return r3;
})

// Gives a direction as seen from a reference frame.
//   In:  r3 reference frame; r4 direction; r5 where to put it
//   Out: r3 = 1, or 0 when the thing it belongs to is gone
// (name unconfirmed)
H3_REPLACE_STORES(8250CE58, reference_frame_vector_to_local, {
    uint32_t vector = ctx.r4.u32, out = ctx.r5.u32;
    if (PartlyOverlaps(vector, 12, out, 12))
        return std::nullopt;
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 12);
    return ReferenceFramePointToLocal(ctx, base, stores, ctx.r3.u32, vector, out, sub_8209FBF0);
})

#endif
