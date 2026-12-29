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

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "game_function.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/behavior_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/way_links.h"

#include <bit>
#include <cstdint>
#include <initializer_list>
#include <optional>

H3_GAME_FUNCTION(820AAA70, scenario_tree_iterator_next);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B0858, definition_bit_pairs_fill);
H3_GAME_FUNCTION(820C1300, reference_frame_point_to_local);
H3_GAME_FUNCTION(820CC190, zone_area_contains_firing_position);
H3_GAME_FUNCTION(82320120, object_ids_equal);
H3_GAME_FUNCTION(82532D40, behavior_engage_sync_wants);
H3_GAME_FUNCTION(825409A8, behavior_wander_wants);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::vectors;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::LoadFloat;
    using h3::native::objects::LoadS16;
    using h3::native::objects::LoadS8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
    using h3::native::objects::TruncateToInt32;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace host = h3::native::tags::host;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::GuestFrame;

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
        return Load32(scenario->scenario.zone_sets.address + uint32_t(index) * kZoneSetBytes + kZoneSetRuntimeBspZoneFlags);
    }
}

// Gives which type a script's variable has.
//   In:  r3 its number; bit 0x8000 for one that the game itself has
//   Out: r3 = type
// (name unconfirmed)
H3_REPLACE_INT(820AB9C0, hs_global_get_type, {
    const uint32_t index = ctx.r3.u32;
    // One of the game's own
    if (index & 0x8000)
        return uint32_t(int32_t(LoadS16(Load32(kGameScriptGlobals + (index & 0x7FFF) * 4) + 2)));
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& globals = scenario->scenario.globals;
    // One that the scripts of this level have made
    const int32_t i = int32_t(index & 0x7FFF);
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
    const int32_t zone = int16_t(uint16_t(ctx.r3.u32));
    if (zone < 0)
        return 0u;
    // The level's definition, from our copy
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    // Is there such a zone?
    const auto& zones = scenario->scenario.zones;
    if (zone >= zones.storedCount)
        return 0u;
    if (zone >= zones.count)
        return std::nullopt;
    // And does it have such an area?
    const int32_t area = int16_t(uint16_t(ctx.r4.u32));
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
    const uint32_t reference = ctx.r5.u32;
    // One that was worked out during the game: it belongs to no area
    if (reference & 0x8000)
        return 0u;
    if (reference == Load32(kNoFiringPosition))
        return 0u;
    // The lower half of a reference is the zone, the upper half the area in it
    const int32_t zone = int16_t(uint16_t(ctx.r3.u32));
    const int32_t area = int16_t(uint16_t(ctx.r4.u32));
    if (zone == -1 || area == -1)
        return 0u;
    // Not even the same zone
    if (zone != int16_t(uint16_t(reference)))
        return 0u;
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& zones = scenario->scenario.zones;
    if (zone < 0 || zone >= zones.storedCount || zone >= zones.count)
        return std::nullopt;  // no range checks in the original
    const auto& areas = zones[zone].areas;
    if (area < 0 || area >= areas.storedCount || area >= areas.count)
        return std::nullopt;
    // All positions of a zone are in one list; an area has a piece of it
    const int32_t index = int16_t(uint16_t(reference >> 16));
    const int32_t start = areas[area].firing_position_start_index;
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
    const int32_t objective = LoadS16(ctx.r3.u32 + 96);
    if (objective < 0)
        return 0u;
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    // Is there such an objective in the level?
    const auto& objectives = scenario->scenario.ai_objectives;
    if (objective >= objectives.storedCount)
        return 0u;
    // Below 0: the squad has no task
    const int32_t task = LoadS16(ctx.r3.u32 + 98);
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
    constexpr uint32_t kSoftCeilingBytes = 12;
    const host::scenario_tag* scenario = tags::GlobalScenario();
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
        const uint32_t bits = Load32(TlsSlot(ctx, tls::kSoftSurfaces) + uint32_t(i >> 5) * 4);
        return (bits & (1u << (i & 31))) ? ceilings.address + uint32_t(i) * kSoftCeilingBytes : 0u;
    }
    return 0u;
})

// Whether a point exists that a script names.
//   In:  r3 point (upper half: which set of points; lower half: which one), or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824FD380, cs_point_reference_valid, {
    const uint32_t reference = ctx.r3.u32;
    if (reference == 0xFFFFFFFF)
        return 0u;
    // The level's definition, from our copy
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& data = scenario->scenario.scripting_data;
    if (data.storedCount <= 0)
        return 0u;
    if (data.count <= 0)
        return std::nullopt;
    // The upper half says which set of points: is there one?
    const int32_t pointSet = int32_t(reference >> 16);
    const auto& pointSets = data[0].point_sets;
    if (pointSet >= pointSets.storedCount)
        return 0u;
    // The lower half says which point of the set: is there one?
    const int32_t point = int16_t(uint16_t(reference));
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
    const int32_t index = int32_t(ctx.r3.u32);
    // It isn't the present one
    if (index != int32_t(Load32(kZoneSet)))
        return 0u;
    uint32_t bsps = 0, zones = 0;
    // -1: none is chosen, and both masks stay 0
    if (index != -1)
    {
        const host::scenario_tag* scenario = tags::GlobalScenario();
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
    return (bsps & Load32(kActiveParts)) == bsps && (zones & Load32(kActiveZonesExtra)) == zones
        ? 1u
        : 0u;
})

// Whether something has to be loaded for another zone set.
//   In:  r3 what is loaded {+4 for which zone set, +12 BSPs, +24 parts for cutscenes}; r4 the zone set that is
//        wanted
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82117FF8, zone_set_state_needs_switch, {
    const uint32_t state = ctx.r3.u32;
    const int32_t index = int32_t(ctx.r4.u32);
    if (int32_t(Load32(state + 4)) == index)
        return 0u;
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const host::zone_sets_block_360* zoneSet = ZoneSet(scenario, index);
    if (!zoneSet)
        return std::nullopt;  // the original reads before or past the block (NONE included)
    // Is any part missing?
    const uint32_t bsps = ZoneSetRuntimeBspFlags(scenario, index);
    if ((Load32(state + 12) & bsps) != bsps)
        return 1u;
    const uint32_t cinematic = zoneSet->cinematic_zones;
    if ((Load32(state + 24) & cinematic) != cinematic)
        return 1u;
    return 0u;
})

// Gives where the entries of a part of the level begin in a list of its openings (portals), which all parts share.
//   In:  r3 how many parts come before it; r4 where the list begins
//   Out: r3
// (name unconfirmed)
H3_REPLACE_INT(822002E8, zone_set_portal_map_offset, {
    const int32_t count = int32_t(ctx.r3.u32);
    if (count <= 0)
        return ctx.r4.u32;
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    // The zone set the game has loaded now, and from there the list of what can be seen from where
    const host::zone_sets_block_360* zoneSet = ZoneSet(scenario, int32_t(Load32(kZoneSet)));
    if (!zoneSet)
        return std::nullopt;
    const auto& sets = scenario->scenario.zone_set_potentially_visible_sets;
    const int32_t pvs = zoneSet->pvs_index;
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
    const uint32_t reference = ctx.r3.u32;
    // The level's definition, from our copy
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    // Does the squad have a task that exists? (objective_task_reference_valid)
    if (Call(ctx, base, objective_task_reference_valid, reference) == 0)
        return 0u;
    // The list of tasks of its objective
    const auto* tasks = ObjectiveTasks(scenario, LoadS16(reference + 96));
    if (!tasks)
        return std::nullopt;
    constexpr uint32_t kTaskBytes = 204;
    // Where the task is in the game's memory
    return tasks->address + uint32_t(int32_t(LoadS16(reference + 98))) * kTaskBytes;
})

// Whether only squads with vehicles may take a task.
//   In:  r3 objective; r4 task
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82512108, objective_task_has_exclusive_vehicle_filter, {
    if (ctx.r3.u32 == 0xFFFFFFFF || ctx.r4.u32 == 0xFFFFFFFF)
        return 0u;
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto* tasks = ObjectiveTasks(scenario, int16_t(uint16_t(ctx.r3.u32)));
    const int32_t task = int16_t(uint16_t(ctx.r4.u32));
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
    const uint32_t handle = ctx.r3.u32;
    // It isn't the handle of a task
    if ((handle & 0xE0000000) != 0xA0000000)
        return 0u;
    // The AI is off
    if (Load8(TlsSlot(ctx, game::tls::kAiGlobals) + 1) == 0)
        return 0u;
    // The lower 16 bits say which objective, the bits above them which of its tasks
    const int32_t objective = int16_t(uint16_t(handle));
    if (objective < 0)
        return 0u;
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        // No copy of the level's definition: let the original function handle it
        return std::nullopt;
    if (objective >= scenario->scenario.ai_objectives.storedCount)
        return 0u;
    const auto* tasks = ObjectiveTasks(scenario, objective);
    if (!tasks)
        return std::nullopt;
    const int32_t task = int32_t((handle >> 16) & 0x1FFF);
    if (task >= tasks->storedCount)
        return 0u;
    // Each objective has 10 bytes that say where its tasks begin in the long list of all tasks
    const uint32_t objectiveStates = Load32(TlsSlot(ctx, tls::kObjectives) + 68);
    const uint32_t first = Load16(objectiveStates + uint32_t(objective) * 10 + 2);
    // Where the entries of this objective begin, plus the task's number
    const int32_t entry = int16_t(uint16_t(first + uint32_t(task)));
    const uint32_t address = TlsSlot(ctx, tls::kTaskRecords) + uint32_t(entry) * 56;
    return uint32_t(int32_t(LoadS16(address + 4)));
})

namespace
{
    // The firing position NONE values (u32, read-only): the first means none, the second the shared placeholder
    // position below.
    constexpr uint32_t kFiringPositionNone = 0x8272D274;  // "none", as a place to shoot from
    constexpr uint32_t kFiringPositionShared = 0x8272D278;  // "right where I am", as a place to shoot from
}

// Gives a firing position, a good place to stand.
//   In:  r3 which one: upper half its number, lower half its zone; with bit 0x8000 it is one that was worked out
//        during the game
//   Out: r3 = address (40 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(820C5078, firing_position_get, {
    const uint32_t reference = ctx.r3.u32;
    if (reference == Load32(kFiringPositionNone))
        return 0u;
    // A special one, for "right where I am"
    if (reference == Load32(kFiringPositionShared))
        return Load8(kOrderedPlaceIsUsed) != 0 ? kOrderedPlace : 0u;
    const uint32_t low = reference & 0xFFFF;
    const int32_t index = int16_t(uint16_t(reference >> 16));
    // Look it up in the sets that were worked out
    if (low & 0x8000)
    {
        const int32_t set = int32_t(low & 0x7FFF);
        const uint32_t array = TlsSlot(ctx, tls::kDynamicFiringPoints);
        // Is there such a set, is it in use, and does it have so many positions?
        if (set >= int32_t(Load32(array + 56)))
            return 0u;
        const uint32_t element = Load32(array + 68) + Load32(array + 36) * uint32_t(set);
        if (Load16(element) == 0)
            return 0u;
        if (index < 0 || index >= LoadS16(element + 8))
            return 0u;
        // Is this one in use? >> 5 picks the word (32 bits in each), & 31 the bit
        const uint32_t bits = Load32(element + 64 + uint32_t(index >> 5) * 4);
        if ((bits & (1u << (index & 31))) == 0)
            return 0u;
        return element + uint32_t(index) * 40 + 68;
    }
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& zones = scenario->scenario.zones;
    const int32_t zone = int32_t(low);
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
    const uint32_t handle = ctx.r3.u32;
    // The AI has to be running
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return kNone;
    // The highest three bits say what kind of reference it is; only one of them counts here
    if ((handle & 0xE0000000) != 0x80000000)
        return kNone;
    // Take the handle apart, and look whether everything exists
    const int32_t squad = int32_t((handle >> 16) & 0x1FFF);
    // 13 bits for the squad, 8 for the fire team, 8 for the starting location
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& squads = scenario->scenario.squads;
    if (squad >= squads.storedCount)
        return kNone;
    // The level has it, but our copy doesn't: let the original function handle it
    if (squad >= squads.count)
        return std::nullopt;
    // The same for the fire team...
    const int32_t fireTeam = int32_t((handle >> 8) & 0xFF);
    const auto& fireTeams = squads[squad].fire_teams;
    if (fireTeam >= fireTeams.storedCount)
        return kNone;
    if (fireTeam >= fireTeams.count)
        return std::nullopt;
    // ...and the starting location
    const int32_t location = int32_t(handle & 0xFF);
    const auto& locations = fireTeams[fireTeam].starting_locations;
    if (location >= locations.storedCount)
        return kNone;
    // The squad knows which object was made there
    uint32_t object = Load32(objects::DataArrayElement(ctx, tls::kSquads, uint32_t(squad), kSquadStateBytes) + kSquadStateFirstObject);
    if (object == kNone)
        return kNone;
    // Each location has a number of its own; the object remembers it
    const uint32_t wanted = Load32(locations.address + uint32_t(location) * kStartingLocationBytes + 4);
    // Go through the squad's list of objects
    for (int i = 0; i < 65536; i++)
    {
        const uint32_t data = objects::ObjectData(ctx, object);
        if (Load32(data + kObjectStartingLocation) == wanted)
            return object;
        object = Load32(data + kObjectNext);
        if (object == kNone)
            return kNone;
    }
    return std::nullopt;  // a cycle: the original never returns
})

// Finds the reference frame that belongs to a bone of an object.
//   In:  r3 object; r4 bone
//   Out: r3 = its number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8250CC18, reference_frame_find, {
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& frames = scenario->scenario.reference_frames;
    if (frames.storedCount > 0 && frames.count != frames.storedCount)
        return std::nullopt;
    // Which object of the level is it? All four parts of its id have to be the same
    const uint32_t id = objects::ObjectData(ctx, ctx.r3.u32) + 148;
    const int32_t uniqueId = int32_t(Load32(id));
    const int16_t originBsp = LoadS16(id + 4);
    const int8_t type = LoadS8(id + 6);
    const int8_t source = LoadS8(id + 7);
    const int16_t node = int16_t(uint16_t(ctx.r4.u32));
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
    return kNone;
})

// Whether an actor can go through a place in the map of ways, or a closed door is there.
//   In:  r3 the actors' map of the level; r4 place
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820CF038, path_machine_reference_open, {
    ppc::FlushModeOff flushModeOff(ctx);
    namespace tls = h3::native::game::tls;
    const uint32_t data = ctx.r3.u32;
    const uint32_t entry = Load32(data + 16) + (ctx.r4.u32 << 4);
    const int32_t reference = LoadS16(entry + 6);
    // Nothing is there
    if (reference == -1)
        return 1u;
    const uint32_t element = Load32(data + 76) + uint32_t(reference) * 20;
    // Only a link through a door can be closed
    if (Load16(element) != way_links::kDoor)
        return 1u;
    // Which machine of the level is it?
    const int32_t machine = int32_t(Load32(element + 8));
    if (machine < 0)
        return 1u;
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    if (machine >= scenario->scenario.machines.storedCount)
        return 1u;
    // Find the object. 161 words from the start is where the level's machines are
    const uint32_t objectGlobals = TlsSlot(ctx, tls::kObjectGlobals);
    const int32_t first = int32_t(Load32(objectGlobals + 616));
    if (first == -1)
        return 1u;
    const uint32_t object = Load32(objectGlobals + (uint32_t(first + machine + 161) << 2));
    if (object == kNone)
        return 1u;
    // Is it really a device? Bit 7 is the machines
    const uint32_t device = objects::ObjectData(ctx, object);
    if ((ShiftBit(uint32_t(int32_t(LoadS8(device + 154)))) & 0x80) == 0)
        return 1u;
    // It is open more than halfway
    if (LoadFloat(device + 372) > LoadFloat(kHalf))
        return 1u;
    // It has no power, so it won't open; or it is locked
    if (!(LoadFloat(device + 360) > LoadFloat(kZero)))  // "Not a number" (NaN) has to go the same way here as on the console
        return 0u;
    return (Load32(device + 552) & 1) ? 0u : 1u;
})

// Whether the table of how sound goes from area to area can be used. It only holds for a single BSP.
//   In:  r3 address of the BSP
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82290230, scenario_single_bsp_value_positive, {
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;  // the original takes the +712 test with no scenario
    const uint32_t value = ctx.r3.u32;
    // popcount counts the bits: how many are loaded?
    if (scenario->scenario.structure_bsps.storedCount != 1
        && std::popcount(Load32(kActiveParts)) != 1)  // sub_821B6FA8
        return 0u;
    return int32_t(Load32(value + 712)) > 0 ? 1u : 0u;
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
    const uint32_t handle = ctx.r3.u32;
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return kNone;
    // The three highest bits
    const uint32_t kind = handle >> 29;
    // An actor: does it still exist? The upper half of a handle has to be the element's number, or it is an old
    // handle
    if (kind == 3)
    {
        // The lower half is the actor's place in the array
        const int32_t index = int16_t(uint16_t(handle));
        if (index < 0)
            return kNone;
        const uint32_t actors = TlsSlot(ctx, tls::kActors);
        if (index >= int32_t(Load32(actors + 56)))
            return kNone;
        // The upper half must fit, too: it tells the actor from one that had the same place before. 0:
        // the place is empty
        const uint32_t salt = Load16(Load32(actors + 68) + Load32(actors + 36) * uint32_t(index));
        if (salt == 0)
            return kNone;
        // Put the two together. The highest three bits of the reference only say what kind it is
        const uint32_t datum = (salt << 16) | uint32_t(index);
        return ((datum & 0x1FFFFFFF) | 0x60000000) == handle ? datum : kNone;
    }
    if (kind != 4)
        return kNone;
    // A starting location: take the handle apart, and look whether everything exists
    const int32_t squad = int32_t((handle >> 16) & 0x1FFF);
    // 13 bits for the squad, 8 for the fire team, 8 for the starting location
    const host::scenario_tag* scenario = tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& squads = scenario->scenario.squads;
    if (squad >= squads.storedCount)
        return kNone;
    // The level has it, but our copy doesn't: let the original function handle it
    if (squad >= squads.count)
        return std::nullopt;
    // The same for the fire team...
    const int32_t fireTeam = int32_t((handle >> 8) & 0xFF);
    const auto& fireTeams = squads[squad].fire_teams;
    if (fireTeam >= fireTeams.storedCount)
        return kNone;
    if (fireTeam >= fireTeams.count)
        return std::nullopt;
    // ...and the starting location
    const int32_t location = int32_t(handle & 0xFF);
    const auto& locations = fireTeams[fireTeam].starting_locations;
    if (location >= locations.storedCount)
        return kNone;
    // Each location has a number of its own; the actor remembers it
    const uint32_t wanted = Load32(locations.address + uint32_t(location) * kStartingLocationBytes + 4);
    uint32_t actor = Load32(objects::DataArrayElement(ctx, tls::kSquads, uint32_t(squad), kSquadStateBytes) + kSquadStateFirstActor);
    // Go through the squad's list of actors
    for (int i = 0; i < 65536 && actor != kNone; i++)
    {
        const uint32_t element = objects::DataArrayElement(ctx, tls::kActors, actor, kActorBytes);
        if (Load32(element + kActorStartingLocation) == wanted)
            return actor;
        actor = Load32(element + kActorNext);
    }
    return actor == kNone ? std::optional<uint32_t>(kNone) : std::nullopt;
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
        if (Load8(actor + actorByte) != 0 || Load8(actor + 9) == 0)
            return 1u;
        if (checkMode && Load16(actor + 768) == 1)
            return 1u;
        uint32_t squadIndex = Load32(actor + kActorSquad);
        if (squadIndex == kNone)
            return 0u;
        uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadIndex, kSquadStateBytes);
        // Its whole squad has it
        if ((Load16(squad + 2) >> squadBit) & 1)
            return 1u;
        // Not the squad either. Does it have a task? Then look at what the task says
        const host::scenario_tag* scenario = tags::GlobalScenario();
        if (!scenario)
            return std::nullopt;
        if (Call(ctx, base, objective_task_reference_valid, squad) == 0)
            return 0u;
        const auto* tasks = ObjectiveTasks(scenario, LoadS16(squad + 96));
        int32_t task = LoadS16(squad + 98);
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
    // Find the squad (176 bytes each); it has to have a task that exists
    const uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, ctx.r3.u32, kSquadStateBytes);
    if ((Call(ctx, base, objective_task_reference_valid, squad) & 0xFF) == 0)
        return kNone;
    const uint32_t objective = Load16(squad + 96);
    const uint32_t task = Load16(squad + 98);
    // The objective knows where its tasks begin in the list of all tasks
    const uint32_t objectiveStates = Load32(TlsSlot(ctx, tls::kObjectives) + 68);
    const uint32_t first = Load16(objectiveStates + objective * 10 + 2);
    // Where the entries of this objective begin, plus the task's number
    const int32_t entry = int16_t(uint16_t(first + task));
    return Load32(TlsSlot(ctx, tls::kTaskRecords) + uint32_t(entry) * 56);
})

namespace
{
    // The state of the task that a squad works on. The objective says where its tasks begin, the squad says which
    // one. The caller has to check before that there is one
    uint32_t SquadTaskEntry(const PPCContext& ctx, uint32_t squad)
    {
        uint32_t objective = Load16(squad + 96);
        uint32_t task = Load16(squad + 98);
        uint32_t objectiveStates = Load32(TlsSlot(ctx, tls::kObjectives) + 68);
        uint32_t first = Load16(objectiveStates + objective * 10 + 2);
        // Where the entries of this objective begin, plus the task's number
        int32_t entry = int16_t(uint16_t(first + task));
        return TlsSlot(ctx, tls::kTaskRecords) + uint32_t(entry) * 56;
    }
}

// Whether an actor's task has begun less than 2 seconds ago.
//   In:  r3 actor; r4 what to give otherwise; when that isn't 0 it is given in any case
//   Out: r3
// (name unconfirmed)
H3_REPLACE_INT(820C4510, actor_squad_task_recently_started, {
    ppc::FlushModeOff flushModeOff(ctx);
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kActorSquad = 48;
    constexpr uint32_t kSquadStateBytes = 176;
    constexpr uint32_t kHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    const uint32_t flag = ctx.r4.u32;
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    // Which squad is the actor in? Without one, nothing changes
    const uint32_t squadIndex = Load32(actor + kActorSquad);
    if (squadIndex == kNone || (flag & 0xFF) != 0)
        return flag;
    const uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadIndex, kSquadStateBytes);
    if ((Call(ctx, base, objective_task_reference_valid, squad) & 0xFF) == 0)
        return flag;
    // When did the squad's task begin?
    const int32_t started = int32_t(Load32(SquadTaskEntry(ctx, squad) + 24));
    if (started == -1)
        return flag;
    // How long ago is that? From ticks to seconds
    const uint32_t gameTime = TlsSlot(ctx, tls::kGameTimeGlobals);
    const int32_t elapsed = int32_t(Load32(gameTime + game::game_time::kElapsedTicks) - uint32_t(started));
    const float ticksPerSecond = float(double(int64_t(LoadS16(gameTime + game::game_time::kTicksPerSecond))));
    // Seconds times ticks per second, plus a half to round to the nearest
    const float limit = float(double(ticksPerSecond) * Real(kRealTwo) + Real(kHalf));
    return elapsed < TruncateToInt32(double(limit)) ? 1u : flag;
})

// Whether an actor waits to attack together with others: by the state of its squad's task.
//   In:  r3 actor
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "engage_sync")
H3_REPLACE_INT(82532D40, behavior_engage_sync_wants, {
    namespace tls = h3::native::game::tls;
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, 2700);
    // To which squad does it belong? Some belong to none
    const uint32_t squadIndex = Load32(actor + 48);
    if (squadIndex == kNone)
        return 0u;
    const uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadIndex, 176);
    // Does the squad have a task that exists? (objective_task_reference_valid)
    if ((Call(ctx, base, objective_task_reference_valid, squad) & 0xFF) == 0)
        return 0u;
    // How far the task has come is noted at +48 of its entry
    return LoadS16(SquadTaskEntry(ctx, squad) + 48) >= 3 ? 3u : 0u;
})

// Whether an actor goes on waiting to attack together with others: as long as it wants to (behavior_engage_sync_wants).
//   In:  r3 actor
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "engage_sync")
H3_REPLACE_INT(82532E10, behavior_engage_sync_check, {
    const uint32_t value = Call(ctx, base, behavior_engage_sync_wants, ctx.r3.u32);
    return int16_t(uint16_t(value)) > 0 ? 0xFFFFFFFEu : 0xFFFFFFFFu;
})

H3_GAME_FUNCTION(820CB738, actor_get_squad_leader_relation);
H3_GAME_FUNCTION(820D2588, actor_get_search_properties);

// Whether an actor may look for its target when it has lost sight of it, by its task.
//   In:  r3 actor {+48 squad, +1196 target}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820D28B0, actor_squad_task_allows_search, {
    ppc::FlushModeOff flushModeOff(ctx);
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kHalf = 0x82022DC0;  // 0.5
    const uint32_t actorIndex = ctx.r3.u32;
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, 2700);
    const uint32_t reference = objects::DataArrayElement(ctx, tls::kPropReferences, Load32(actor + 1196), 60);
    const uint32_t prop = objects::DataArrayElement(ctx, tls::kProps, Load32(reference + 12), 196);
    // It still sees it well enough
    if (LoadS16(prop + 20) >= 6)
        return 1u;
    const uint32_t relation = uint32_t(int32_t(int16_t(uint16_t(Call(ctx, base, actor_get_squad_leader_relation, actorIndex)))));
    // It doesn't have to stay with a leader
    if (relation >= 3)
        return 1u;
    const uint32_t squadIndex = Load32(actor + 48);
    if (squadIndex == kNone)
        return 1u;
    const uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadIndex, 176);
    if ((Call(ctx, base, objective_task_reference_valid, squad) & 0xFF) == 0)
        return 1u;
    const uint32_t entry = SquadTaskEntry(ctx, squad);
    // 0: the task forbids it; 1: it may; 2: the task has begun only now
    int state = 1;
    if (Load32(entry) != kNone && ((Load16(entry + 10) >> 9) & 1) == 0)
        state = 0;
    else
    {
        // When did it begin? That is a number of a tick, or -1 for "never"
        const int32_t started = int32_t(Load32(entry + 16));
        if (started != -1)
        {
            const uint32_t gameTime = TlsSlot(ctx, tls::kGameTimeGlobals);
            const int32_t elapsed = int32_t(Load32(gameTime + game::game_time::kElapsedTicks) - uint32_t(started));
            const float ticksPerSecond = float(double(int64_t(LoadS16(gameTime + game::game_time::kTicksPerSecond))));
            const float limit = float(double(ticksPerSecond) + Real(kHalf));
            // Less than a second ago
            if (elapsed < TruncateToInt32(double(limit)))
                state = 2;
        }
    }
    if (state == 0)
        return 0u;
    if (state == 1)
        return 1u;
    // The character says it
    const uint32_t search = Call(ctx, base, actor_get_search_properties, actorIndex);
    return search != 0 && (Load32(search) & 8) != 0 ? 1u : 0u;
})

// Whether something in one area of the level could be seen from another one. The level's builder has worked that out
// for all pairs (PVS: "potentially visible set").
//   In:  r3 from where; r4 to where (BSP * 256 + cluster)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B07D8, scenario_cluster_potentially_visible, {
    const uint32_t source = ctx.r3.u32, target = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    // For each of the 16 parts of the level: where its row of bits is, one bit for each area that can be seen from there
    const uint32_t rows = frame.Address(0);
    Call(ctx, base, definition_bit_pairs_fill, Load32(kScenarioTagNumber), rows, Load32(kZoneSet), source, 0u);
    // The upper byte of the target is the part of the level, the lower one the area in it. / 32 picks the word, % 32 the bit
    const uint32_t part = Signed8(target >> 8), area = target & 0xFF;
    return Load32(Load32(rows + part * 4) + area / 32 * 4) >> (area % 32) & 1;
})

H3_GAME_FUNCTION(820CB910, actor_get_target_morph_form);
H3_GAME_FUNCTION(820CB988, actor_mobility_get);
H3_GAME_FUNCTION(820CB690, actor_get_squad_role_value);
H3_GAME_FUNCTION(820CBA08, firing_places_begin);  // squad zone/area iterator: begin (writes its 28-byte iterator only)
H3_GAME_FUNCTION(820CBDB0, ai_group_iterator_next);

// Whether a firing position is in one of the areas in which an actor's squad may be now.
//   In:  r3 actor; r4 firing position; r5 passed on
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820C4F50, actor_squad_area_contains_firing_position, {
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kSpecialFiringPosition = 0x8272D278;  // "right where I am", as a place to shoot from
    const uint32_t actorIndex = ctx.r3.u32, position = ctx.r4.u32, flags = ctx.r5.u32;
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, 2700);
    // It is on foot, and stays where it is
    if (Load32(actor + 904) == kNone && Load32(actor + 1360) != kNone &&
        Load32(actor + 1452) != kNone && (position & 0x8000) == 0 &&
        position != Load32(kSpecialFiringPosition))
        return 0u;
    const uint32_t squad = Load32(actor + 48);
    if (squad == kNone)
        return 0u;
    // Collect what is needed to look for a place
    const uint32_t morph = Call(ctx, base, actor_get_target_morph_form, actorIndex);
    const uint32_t value = Call(ctx, base, actor_mobility_get, actorIndex);
    const uint32_t role = Call(ctx, base, actor_get_squad_role_value, actorIndex);
    GuestFrame frame(ctx, base, 32);
    // Set up a cursor over all areas of its squad on the stack
    const uint32_t iterator = frame.Address(0);
    // Begin with the first; -1 means that there is none
    Call(ctx, base, firing_places_begin, iterator, uint32_t(int32_t(int16_t(uint16_t(squad)))), role, value, flags, morph);
    if (int16_t(uint16_t(Call(ctx, base, ai_group_iterator_next, iterator))) == -1)
        return 0u;
    for (;;)
    {
        // Is the place in this area? The first one that says yes ends the search
        const uint32_t result = Call(ctx, base, zone_area_contains_firing_position, uint32_t(Load16(iterator + 10)),
            uint32_t(Load16(iterator + 4)), position);
        if ((result & 0xFF) != 0)
            return result;
        if (int16_t(uint16_t(Call(ctx, base, ai_group_iterator_next, iterator))) == -1)
            return result;
    }
})

// Whether an actor wants to walk about while it fights: only if there are places for that in the area of its squad.
//   In:  r3 actor
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "wander behavior")
H3_REPLACE_INT(825409A8, behavior_wander_wants, {
    namespace tls = h3::native::game::tls;
    const uint32_t actorIndex = ctx.r3.u32;
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, 2700);
    if (Load8(actor + 822) == 0)
        return 0u;
    // Collect what is needed to look for a place
    const uint32_t morph = Call(ctx, base, actor_get_target_morph_form, actorIndex);
    const uint32_t flags = LoadS16(actor + 1448) == 3 ? 1u : 0u;
    const uint32_t value = Call(ctx, base, actor_mobility_get, actorIndex);
    const uint32_t squad = uint32_t(int32_t(int16_t(uint16_t(Load32(actor + 48)))));
    GuestFrame frame(ctx, base, 32);
    // Is there any at all?
    const uint32_t iterator = frame.Address(0);
    Call(ctx, base, firing_places_begin, iterator, squad, 5u, value, flags, morph);
    return int16_t(uint16_t(Call(ctx, base, ai_group_iterator_next, iterator))) != -1 ? 3u : 0u;
})

// Whether an actor that has gone berserk runs about, because it can't reach its enemy.
//   In:  r3 actor {+834 it has gone berserk}
//   Out: r3 = 135 (wander), or NONE
// (name from the game's own list of behaviors: "berserk_wander_impulse")
H3_REPLACE_INT(820C31C8, impulse_berserk_wander, {
    namespace tls = h3::native::game::tls;
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, 2700);
    if (Load8(actor + 834) == 0)
        return kNone;
    const uint32_t state = Call(ctx, base, behavior_wander_wants, ctx.r3.u32);
    return int16_t(uint16_t(state)) > 0 ? uint32_t(behaviors::kWanderBehavior) : kNone;
})

namespace
{
    constexpr uint32_t kNoTask = 0xFFFF;

    // What the level says about a task of an objective {.., +142 the first task below it, +144 the next one beside it, +146 the one above it}
    uint32_t TaskDefinition(uint32_t objective, uint32_t task)
    {
        constexpr uint32_t kObjectiveBytes = 20, kTaskBytes = 204;
        const uint32_t objectives = Load32(Load32(kScenario) + 1824);
        return Load32(objectives + Signed16(objective) * kObjectiveBytes + 12) + Signed16(task) * kTaskBytes;
    }

    // Sets up a cursor over all tasks below one {objective, depth, the one that comes next, the one that was given last}
    void BeginTasksBelow(uint32_t cursor, uint32_t objective, uint32_t task)
    {
        Store16(cursor, objective);
        Store16(cursor + 2, 0);
        Store16(cursor + 4, Load16(TaskDefinition(objective, task) + 142));
        Store16(cursor + 6, kNoTask);
    }

    // Turns on the bit of a task in a set: 32 in each word
    void MarkTask(uint32_t set, uint32_t task)
    {
        const int32_t number = Signed16(task);
        const uint32_t word = set + uint32_t(number >> 5) * 4;
        Store32(word, Load32(word) | 1u << (number & 31));
    }
}

// Goes on to the next task in the tree of an objective: first down to the tasks below it, then to those beside it.
//   In:  r3 cursor {objective, depth, the one that comes next, the one that was given last}
//   Out: r3 = address of the task, 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(820AAA70, scenario_tree_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    const uint32_t next = Load16(cursor + 4);
    Store16(cursor + 6, kNoTask);
    if (next == kNoTask)
        return 0;
    // This is the one to give. Now find out which one comes after it: the first one below it...
    Store16(cursor + 6, next);
    const uint32_t task = TaskDefinition(Load16(cursor), next), below = Load16(task + 142);
    if (below != kNoTask)
    {
        Store16(cursor + 4, below);
        Store16(cursor + 2, Load16(cursor + 2) + 1);
        return task;
    }
    // ... or the next one beside it, or beside the ones above it. Above the task where it began, it ends
    uint32_t at = task;
    while (Load16(at + 144) == kNoTask)
    {
        Store16(cursor + 2, Load16(cursor + 2) - 1);
        if (int32_t(SignedShort(cursor + 2)) < 0)
        {
            Store16(cursor + 4, kNoTask);
            return task;
        }
        at = TaskDefinition(Load16(cursor), Load16(at + 146));
    }
    Store16(cursor + 4, Load16(at + 144));
    return task;
})

// Sets up a cursor over all squads that have a certain task, or one of those below it.
//   In:  r3 cursor {+0 the squad that was given last, +2 the next one, +4 task, +6 as r7, +8 the tasks below it, one bit each}; r4 objective;
//          r5 task, or NONE; r6 1 with those below it; r7 passed on
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820AAB70, scenario_tree_query_new, {
    const uint32_t cursor = ctx.r3.u32, objective = ctx.r4.u32, task = ctx.r5.u32, withThoseBelow = ctx.r6.u32, passedOn = ctx.r7.u32;
    constexpr uint32_t kObjectiveBytes = 10;
    const bool hasTask = (task & 0xFFFF) != kNoTask;
    Store16(cursor + 4, task);
    Store16(cursor, kNone);
    Store8(cursor + 6, passedOn);
    // The first squad: from the list of those with a task, or of those without one
    Store16(cursor + 2, Load16(TlsElement(ctx, tls::kObjectives, objective, kObjectiveBytes) + (hasTask ? 4 : 6)));
    FillWords(cursor + 8, 0, 4);
    if (!hasTask || !True(withThoseBelow))
        return cursor;
    // Note all tasks below it
    GuestFrame frame(ctx, base, 32);
    const uint32_t below = frame.Address(0);
    BeginTasksBelow(below, objective, task);
    while (Call(ctx, base, scenario_tree_iterator_next, below) != 0)
        MarkTask(cursor + 8, Load16(below + 6));
    return ctx.r3.u32;
})

H3_GAME_FUNCTION(820AA268, squad_iterator_next);
H3_GAME_FUNCTION(820AAB70, scenario_tree_query_new);

// Counts how many actors work on a task and on those below it.
//   In:  r3 AI handle of the task
//   Out: r3 = how many
// (name from the script function ai_task_count, which calls it)
H3_REPLACE_INT(82511FB0, ai_task_living_count_get, {
    const uint32_t index = ctx.r3.u32;
    // It isn't the handle of a task
    if ((index & 0xE0000000u) != 0xA0000000u)
        return 0u;
    // The upper half says which task, the lower half which objective
    const uint32_t node = (index >> 16) & 0x1FFF;
    const int32_t tree = int16_t(uint16_t(index));
    if (node == 8191 || tree < 0)
        return 0u;
    // The level has to have both
    const uint32_t scenario = Load32(kScenario);
    if (tree >= int32_t(Load32(scenario + 1820)))
        return 0u;
    if (int32_t(node) >= int32_t(Load32(Load32(scenario + 1824) + uint32_t(tree) * 20 + 8)))
        return 0u;
    GuestFrame frame(ctx, base, 128 - 80);
    // Set up a cursor over the squads on the stack
    const uint32_t query = frame.Address(0);
    Call(ctx, base, scenario_tree_query_new, query, uint32_t(tree), node, 1, 0);
    int32_t sum = 0;
    // Add up the squads. The sum has 2 bytes in the original
    while (const uint32_t squad = Call(ctx, base, squad_iterator_next, query))
        sum = int16_t(uint16_t(uint32_t(Load16(squad + 20)) + uint32_t(sum)));
    return uint32_t(sum);
})

// Marks a task and all below it in a set of bits.
//   In:  r3 objective; r4 task; r5 the set, one bit for each task
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8250EA98, scenario_tree_mark_subtree, {
    const uint32_t objective = ctx.r3.u32, task = ctx.r4.u32, set = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t below = frame.Address(0);
    BeginTasksBelow(below, objective, task);
    // First the task itself, and then all that are below it in the tree
    MarkTask(set, task);
    while (Call(ctx, base, scenario_tree_iterator_next, below) != 0)
        MarkTask(set, Load16(below + 6));
    return ctx.r3.u32;
})

// Gives the light of the sun of a sky: its color and where it shines to.
//   In:  r3 which of the level's skies; r4 where to put the color; r5 where to put the direction
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8216FBF8, scenario_object_palette_get_light, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t sky = ctx.r3.u32, color = ctx.r4.u32, direction = ctx.r5.u32;
    constexpr uint32_t kFifth = 0x8203385C, kDown = 0x8203AB18, kSkyBytes = 20, kLightBytes = 28;  // 0.2; (0, 0, -1)
    // Begin with white light from straight above
    for (uint32_t offset : {8u, 4u, 0u})
        StoreFloat(color + offset, Real(kOne));
    Copy(direction, kDown, 12);
    // From the sky (a kind of object) to its model, and from there to the model for drawing, which knows the lights
    const uint32_t level = Load32(kScenario);
    if (int32_t(sky) < 0 || int32_t(sky) >= int32_t(Load32(level + 48)))
        return sky;
    const uint32_t object = Load32(Load32(level + 52) + sky * kSkyBytes + 12), model = object != kNone ? Load32(TagData(object) + 64) : kNone;
    const uint32_t drawn = model != kNone ? Load32(TagData(model) + 12) : kNone;
    if (drawn == kNone)
        return sky;
    // The sun is the last of its lights {+0 direction, +12 color, +24 how strong}
    const uint32_t definition = TagData(drawn), count = Load32(definition + 232);
    if (int32_t(count) <= 0)
        return sky;
    const uint32_t sun = Load32(definition + 236) + (count - 1) * kLightBytes;
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(color + i, Single(Single(Real(sun + 12 + i) * Real(sun + 24)) * Real(kFifth)));
    Copy(direction, sun, 12);
    return sky;
})

H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(8250C9E0, object_is_pathfinding_mobile);
H3_GAME_FUNCTION(8209F668, object_get_collision_model_info);
H3_GAME_FUNCTION(8250CC18, reference_frame_find);

namespace
{
    // A reference frame: coordinates that move with something, such as a lift or a Scarab
    struct ReferenceFrame
    {
        bool exists = false;
        uint32_t definition = 0;  // what the level says about it {.., +8 which bone, +10 and +12 which direction is up}
        uint32_t matrix = 0;  // of the bone, 0 when the object isn't there
    };

    ReferenceFrame FindReferenceFrame(const PPCContext& ctx, uint32_t which)
    {
        constexpr uint32_t kFrameBytes = 16, kObjectBytes = 8, kMatrixBytes = 52;
        const uint32_t level = Load32(kScenario), index = Signed16(which);
        if (int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(level + 1808)))
            return {};
        ReferenceFrame found{true, Load32(level + 1812) + index * kFrameBytes};
        const uint32_t object = Load32(TlsSlot(ctx, tls::kReferenceFrames) + index * kObjectBytes);
        if (object == kNone)
            return found;
        // The object knows the matrices of its bones {+314 how many bytes they have, +316 where they are}
        const uint32_t data = Data(ctx, object), bone = SignedShort(found.definition + 8);
        if (int32_t(bone) >= 0 && int32_t(bone) < int32_t(SignedShort(data + 314) / kMatrixBytes))
            found.matrix = data + SignedShort(data + 316) + bone * kMatrixBytes;
        return found;
    }

    // In a reference frame any of the three axes can be up, either way. A table says for each of these six cases which number of a point goes
    // where. Gives the line for a frame: three numbers of 2 bytes
    uint32_t OrderOfAxes(uint32_t table, uint32_t definition)
    {
        return table + (SignedShort(definition + 10) * 2 + (Load16(definition + 12) & 1)) * 6;
    }

    // Gives a point or a direction as seen from a reference frame; "turn" is the function that brings it from the world to a bone.
    // The answer is 0 when the object isn't there. Then it stays as it is, as well as when there is no such frame
    uint32_t FromWorldToFrame(PPCContext& ctx, uint8_t* base, uint32_t which, uint32_t from, uint32_t out, GuestFunction turn)
    {
        constexpr uint32_t kOrders = 0x8203AB30;
        GuestFrame frame(ctx, base, 32);
        const ReferenceFrame found = FindReferenceFrame(ctx, which);
        if (found.matrix == 0)
        {
            Copy(out, from, 12);
            return !found.exists;
        }
        // As seen from the bone, and then the numbers in another order
        const uint32_t seen = frame.Address(0), order = OrderOfAxes(kOrders, found.definition);
        Call(ctx, base, turn, found.matrix, from, seen);
        for (uint32_t i = 0; i < 3; i++)
            StoreFloat(out + i * 4, Real(seen + SignedShort(order + i * 2) * 4));
        return 1;
    }
}

// Gives a point as seen from a reference frame.
//   In:  r3 reference frame; r4 point; r5 where to put it
//   Out: r3 = 1, or 0 when the thing it belongs to is gone
// (name unconfirmed)
H3_REPLACE_INT(820C1300, reference_frame_point_to_local, {
    return FromWorldToFrame(ctx, base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, matrix4x3_inverse_transform_point);
})

// Turns a direction as seen from a reference frame back into one in the world.
//   In:  r3 reference frame; r4 direction; r5 where to put it
//   Out: r3 = 1, or 0 when the thing it belongs to is gone
// (name unconfirmed)
H3_REPLACE_INT(820CEBD8, reference_frame_vector_to_world, {
    const uint32_t which = ctx.r3.u32, direction = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kOrders = 0x8203AB54;  // the opposite of the order that is used on the way to a frame
    GuestFrame frame(ctx, base, 48);
    const ReferenceFrame found = FindReferenceFrame(ctx, which);
    // Nothing moves: the direction stays as it is
    if (found.matrix == 0)
    {
        Copy(out, direction, 12);
        return !found.exists;
    }
    // Put the numbers in the order of the bone, then turn them with it
    const uint32_t ordered = frame.Address(0), order = OrderOfAxes(kOrders, found.definition);
    for (uint32_t i = 0; i < 3; i++)
        StoreFloat(ordered + i * 4, Real(direction + SignedShort(order + i * 2) * 4));
    Call(ctx, base, matrix4x3_transform_vector, found.matrix, ordered, out);
    return 1;
})

// Works out how to note a point so that it moves with what it is on: as seen from a reference frame, if there is one.
//   In:  r3 point; r4 object it is on, or NONE; r5 which bone, or NONE; r6 where to put it {point, +12 reference frame or NONE, +14 NONE}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(820B24B8, reference_frame_locate_point, {
    const uint32_t point = ctx.r3.u32, object = ctx.r4.u32, bone = ctx.r5.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t which = kNone;
    // Can actors walk on this object, and does it move?
    if (object != kNone && True(Call(ctx, base, object_is_pathfinding_mobile, object)) && bone != kNone)
        if (True(Call(ctx, base, object_get_collision_model_info, frame.Address(0), object)))
            which = Call(ctx, base, reference_frame_find, object, bone & 0xFF);
    // There is such a frame: give the place as seen from the object
    if (Signed16(which) != kNone && True(Call(ctx, base, reference_frame_point_to_local, which, point, out)))
    {
        Store16(out + 12, which);
        Store16(out + 14, kNone);
        return 1;
    }
    // No: note it as it is
    Copy(out, point, 12);
    Store16(out + 12, kNone);
    Store16(out + 14, kNone);
    return 1;
})

// Finds what the level says about an object that it has placed.
//   In:  r3 the object's id {+0 number, +4 which part of the level, +6 type, +7 where it comes from}; r5 where to put which one it is, or 0
//   Out: r3 = address, or 0
// (name unconfirmed)
H3_REPLACE_INT(82319108, scenario_object_find_by_id, {
    const uint32_t id = ctx.r3.u32, passedOn = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kNoList = 0xFFFF;
    // (The second value is never used, but it goes over the stack of the caller)
    Store32(ctx.r1.u32 + 28, passedOn);
    GuestFrame frame(ctx, base, 80);
    // Only 0 and 1 come from the level
    if (Load8(id + 7) > 1)
        return 0;
    // Each type of object has a list of its own in the level; a table says {+10 where, +14 how large an entry is}
    const uint32_t type = Load32(kObjectTypes + Signed8(Load8(id + 6)) * 4);
    if (Load16(type + 10) == kNoList)
        return 0;
    const uint32_t list = Load32(kScenario) + SignedShort(type + 10), bytes = SignedShort(type + 14);
    const int32_t count = Load32(list);
    if (count <= 0)
        return 0;
    uint32_t entry = Load32(list + 4);
    for (int32_t i = 0; i < count; i++, entry += bytes)
    {
        if (!True(Call(ctx, base, object_ids_equal, entry + 56, id)))
            continue;
        if (out != 0)
            Store32(out, uint32_t(i));
        return entry;
    }
    return 0;
})

H3_GAME_FUNCTION(8216FBF8, scenario_object_palette_get_light);
H3_GAME_FUNCTION(82081358, math_sine);  // sine (f1)
H3_GAME_FUNCTION(82081428, math_cosine);  // cosine (f1)

namespace
{
    // Gives a color another brightness. x is red, y green and z blue.
    // For that it goes to the numbers X, Y and Z of the standard "CIE XYZ", where Y alone is the brightness, and back.
    // The steps are in the order of the original, because each of them is rounded
    Vector WithBrightness(const Vector& color, double brightness)
    {
        // What red, green and blue give to X, Y and Z
        constexpr uint32_t kToX[] = {0x82000C2C, 0x82000BF0, 0x82000C04};  // 0.412424, 0.357579, 0.180464
        constexpr uint32_t kToY[] = {0x820254C4, 0x820254C8, 0x820254CC};  // 0.212656, 0.715158, 0.0721856
        constexpr uint32_t kToZ[] = {0x82000BF4, 0x82000BF8, 0x82000BFC};  // 0.0193324, 0.119193, 0.950444
        // What X, Y and Z give to red, green and blue. Those with a minus are taken away
        constexpr uint32_t kToRed[] = {0x82000C30, 0x82000C1C, 0x82000AC8};  // 3.24048, -1.53715, -0.498535
        constexpr uint32_t kToGreen[] = {0x82000C14, 0x82000C18, 0x82000ACC};  // -0.969256, 1.87599, 0.041556
        constexpr uint32_t kToBlue[] = {0x82000C28, 0x82000C24, 0x82000AC0};  // 0.055648, -0.204043, 1.05731
        const double zero = Real(kZero), one = Real(kOne);

        const double oldY = Single(color.y * Real(kToY[1]) + Single(color.z * Real(kToY[2]) + Single(color.x * Real(kToY[0]))));
        const double oldZ = Single(color.z * Real(kToZ[2]) + Single(color.x * Real(kToZ[0]) + Single(color.y * Real(kToZ[1]))));
        const double oldX = Single(color.y * Real(kToX[1]) + Single(color.z * Real(kToX[2]) + Single(color.x * Real(kToX[0]))));
        // Divided by their sum, only the color is left, without its brightness. Black has none
        const double sum = Single(Single(oldZ + oldY) + oldX);
        double shareX = zero, shareY = zero;
        if (sum != zero)
        {
            const double over = Single(one / sum);
            shareX = Single(over * oldX);
            shareY = Single(over * oldY);
        }
        // Y is the new brightness. X and Z follow from it by their shares
        double x = zero, y = zero, z = zero;
        if (shareY != zero)
        {
            const double factor = Single(brightness / shareY);
            x = Single(factor * shareX);
            y = brightness;
            z = Single(Single(Single(one - shareX) - shareY) * factor);
        }
        // And back. (For black, red becomes -0, as in the original)
        const double red = Single(x * Real(kToRed[0]) - Single(y * Real(kToRed[1])));
        const double green = Single(y * Real(kToGreen[1]) - Single(x * Real(kToGreen[0])));
        const double blue = Single(x * Real(kToBlue[0]) - Single(y * Real(kToBlue[1])));
        return {Single(-(z * Real(kToRed[2]) - red)), Single(z * Real(kToGreen[2]) + green), Single(z * Real(kToBlue[2]) + blue)};
    }
}

// Gives the main light at a place of the level, for lighting objects.
//   In:  r3 place {which part of the level << 8 | room}; r4 the light that was worked out there when the level was made {+0 flags: 2 there is
//          one, +8 two angles, +16 color, +28 how bright}; r5 where to put the color; r6 where to put the direction
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8216C7D8, sky_light_get_color_and_direction, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t place = ctx.r3.u32, light = ctx.r4.u32, color = ctx.r5.u32, direction = ctx.r6.u32;
    constexpr uint32_t kIsThere = 2, kPartBytes = 108;
    constexpr uint32_t kHalfTurnsPerDegree = 0x82000AC4, kPi = 0x82024F00;  // 1/180 and 3.14159
    Store16(ctx.r1.u32 + 22, place);
    GuestFrame frame(ctx, base, 48);
    if ((Load16(light) & kIsThere) == 0)
    {
        // None: take the sun of the sky over this part of the level
        const uint32_t part = Signed8(place >> 8);
        if (part == kNone)
            return place;
        const uint32_t sky = SignedShort(Load32(Load32(kScenario) + 24) + part * kPartBytes + 66);
        return Call(ctx, base, scenario_object_palette_get_light, sky, color, direction);
    }
    const Vector lit = WithBrightness(ReadVector(light + 16), Real(light + 28));
    // The angles are in degrees: the first one says how far from straight up, the second one to which side
    const auto Of = [&](GuestFunction function, uint32_t angleAt) {
        ctx.f1.f64 = Single(Single(Real(angleAt) * Real(kHalfTurnsPerDegree)) * Real(kPi));
        Call(ctx, base, function);
        return Single(ctx.f1.f64);
    };
    double aside = Of(math_sine, light + 8);
    WriteVector(color, lit);
    const double x = Single(Of(math_cosine, light + 12) * aside);
    aside = Of(math_sine, light + 8);
    StoreFloat(direction, x);
    const double y = Single(Of(math_sine, light + 12) * aside), z = Of(math_cosine, light + 8);
    StoreFloat(direction + 4, y);
    StoreFloat(direction + 8, z);
    return ctx.r3.u32;
})

// Gives a direction as seen from a reference frame.
//   In:  r3 reference frame; r4 direction; r5 where to put it
//   Out: r3 = 1, or 0 when the thing it belongs to is gone
// (name unconfirmed)
H3_REPLACE_INT(8250CE58, reference_frame_vector_to_local, {
    return FromWorldToFrame(ctx, base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, matrix4x3_inverse_transform_vector);
})

#endif
