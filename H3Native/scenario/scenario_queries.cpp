// Scenario block lookups (globals, zones and areas, objectives, soft
// ceilings, script point sets, zone sets), decompiled to read the host tag
// cache (docs/ROADMAP.md 6.3 milestone A; replace.h for the mechanism).
// The originals read the global scenario pointer (0x827CFF08) without a
// check; GlobalScenario() is its host copy.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"

#include <bit>
#include <map>
#include <optional>
#include <utility>
#include <vector>

PPC_EXTERN_FUNC(sub_820B0178);  // objective_task_reference_valid (native, below)

namespace
{
    namespace host = h3::native::tags::host;
    namespace objects = h3::native::objects;

    // The active zone set's index (next to the scenario's datum; see
    // scenario_zone_sets.cpp) and two game state masks the zone set
    // checks compare with: loaded BSPs (structures/structure_bsps.h) and
    // loaded designer zones (probably).
    constexpr uint32_t kZoneSetIndex = 0x8274B79C;
    constexpr uint32_t kActiveBspMask = 0x828A1ECC;
    constexpr uint32_t kActiveDesignerZoneMask = 0x828A1ED4;

    constexpr uint32_t kZoneSetBytes = 36;
    constexpr uint32_t kZoneSetRuntimeBspZoneFlags = 12;  // read from guest memory (may be set at load)

    // The scenario's zone set at index, or nullptr when it's past the
    // block (the originals don't check).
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

// hs_global_get_type(r3 global index) -> the global's type: for an
// external global (bit 15) the s16 in its definition (the pointer table at
// 0x82742678), else the scenario's Globals element's Type (u16; no range
// check in the original).
H3_REPLACE_INT(820AB9C0, hs_global_get_type, {
    constexpr uint32_t kExternalGlobals = 0x82742678;
    uint32_t index = ctx.r3.u32;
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

// zone_get_area(r3 s16 zone, r4 s16 area) -> guest address of the
// scenario zone's area, or 0 for either index out of range (name
// unconfirmed).
H3_REPLACE_INT(820CC0C0, zone_get_area, {
    constexpr uint32_t kAreaBytes = 108;
    int32_t zone = int16_t(uint16_t(ctx.r3.u32));
    if (zone < 0)
        return 0u;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& zones = scenario->scenario.zones;
    if (zone >= zones.storedCount)
        return 0u;
    if (zone >= zones.count)
        return std::nullopt;
    int32_t area = int16_t(uint16_t(ctx.r4.u32));
    const auto& areas = zones[zone].areas;
    if (area < 0 || area >= areas.storedCount)
        return 0u;
    return areas.address + uint32_t(area) * kAreaBytes;
})

// zone_area_contains_firing_position(r3 s16 zone, r4 s16 area, r5
// firing position reference: high s16 index, low s16 zone) -> bool: the
// reference is set (low half without bit 15, not the NONE value at
// 0x8272D278), names this zone, and its index is in the area's firing
// position range (start, count) (name unconfirmed).
H3_REPLACE_INT(820CC190, zone_area_contains_firing_position, {
    constexpr uint32_t kNoFiringPosition = 0x8272D278;  // u32, read-only
    uint32_t reference = ctx.r5.u32;
    if (reference & 0x8000)
        return 0u;
    if (reference == objects::Load32(kNoFiringPosition))
        return 0u;
    int32_t zone = int16_t(uint16_t(ctx.r3.u32));
    int32_t area = int16_t(uint16_t(ctx.r4.u32));
    if (zone == -1 || area == -1)
        return 0u;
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
    int32_t index = int16_t(uint16_t(reference >> 16));
    int32_t start = areas[area].firing_position_start_index;
    if (index < start)
        return 0u;
    return index < start + areas[area].firing_position_count ? 1u : 0u;
})

// objective_task_reference_valid(r3 reference: +96 s16 objective, +98 s16
// task) -> bool: the objective is in the scenario's AI Objectives and the
// task (not NONE) in its tasks (name unconfirmed).
H3_REPLACE_INT(820B0178, objective_task_reference_valid, {
    int32_t objective = objects::LoadS16(ctx.r3.u32 + 96);
    if (objective < 0)
        return 0u;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& objectives = scenario->scenario.ai_objectives;
    if (objective >= objectives.storedCount)
        return 0u;
    int32_t task = objects::LoadS16(ctx.r3.u32 + 98);
    if (task == -1)
        return 0u;
    if (task < 0)
        return 0u;
    if (objective >= objectives.count)
        return std::nullopt;
    return task < objectives[objective].tasks.storedCount ? 1u : 0u;
})

// scenario_soft_ceiling_get_enabled(r3 name string id) -> guest address of
// the first scenario Soft Ceiling with that name if its bit in the game
// state's enabled soft ceilings (TLS 644) is set, else 0 (name
// unconfirmed).
H3_REPLACE_INT(82227F30, scenario_soft_ceiling_get_enabled, {
    constexpr uint32_t kTlsSoftCeilingsEnabled = 644;
    constexpr uint32_t kSoftCeilingBytes = 12;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& ceilings = scenario->scenario.soft_ceilings;
    if (ceilings.storedCount <= 0)
        return 0u;
    if (ceilings.count != ceilings.storedCount)
        return std::nullopt;
    for (int32_t i = 0; i < ceilings.count; i++)
    {
        if (ceilings[i].name != ctx.r3.u32)
            continue;
        uint32_t bits = objects::Load32(objects::TlsSlot(ctx, kTlsSoftCeilingsEnabled) + uint32_t(i >> 5) * 4);
        return (bits & (1u << (i & 31))) ? ceilings.address + uint32_t(i) * kSoftCeilingBytes : 0u;
    }
    return 0u;
})

// cs_point_reference_valid(r3 point reference: high u16 point set, low s16
// point) -> bool: false for NONE; the point set is in the scenario's
// Scripting Data's (first element) point sets and the point in its
// points (name unconfirmed).
H3_REPLACE_INT(824FD380, cs_point_reference_valid, {
    uint32_t reference = ctx.r3.u32;
    if (reference == 0xFFFFFFFF)
        return 0u;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& data = scenario->scenario.scripting_data;
    if (data.storedCount <= 0)
        return 0u;
    if (data.count <= 0)
        return std::nullopt;
    int32_t pointSet = int32_t(reference >> 16);
    const auto& pointSets = data[0].point_sets;
    if (pointSet >= pointSets.storedCount)
        return 0u;
    int32_t point = int16_t(uint16_t(reference));
    if (point < 0)
        return 0u;
    if (pointSet >= pointSets.count)
        return std::nullopt;
    return point < pointSets[pointSet].points.storedCount ? 1u : 0u;
})

// scenario_zone_set_fully_loaded(r3 zone set index) -> bool: it's the
// active zone set and the loaded BSP and designer zone masks include its
// Runtime BSP Zone Flags and Required Designer Zones (both empty for
// NONE) (name unconfirmed).
H3_REPLACE_INT(82117F70, scenario_zone_set_fully_loaded, {
    int32_t index = int32_t(ctx.r3.u32);
    if (index != int32_t(objects::Load32(kZoneSetIndex)))
        return 0u;
    uint32_t bsps = 0, zones = 0;
    if (index != -1)
    {
        const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
        if (!scenario)
            return std::nullopt;
        const host::zone_sets_block_360* zoneSet = ZoneSet(scenario, index);
        if (!zoneSet)
            return std::nullopt;
        bsps = ZoneSetRuntimeBspFlags(scenario, index);
        zones = zoneSet->required_designer_zones;
    }
    return (bsps & objects::Load32(kActiveBspMask)) == bsps && (zones & objects::Load32(kActiveDesignerZoneMask)) == zones
        ? 1u
        : 0u;
})

// zone_set_state_needs_switch(r3 zone set state: +4 zone set index, +12
// BSP mask, +24 cinematic zone mask, r4 zone set index) -> bool: the
// state is for another zone set and lacks some of the zone set's Runtime
// BSP Zone Flags or Cinematic Zones (the original also tests the
// Forbidden Designer Zones in a way that can't fail) (name unconfirmed).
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
    uint32_t bsps = ZoneSetRuntimeBspFlags(scenario, index);
    if ((objects::Load32(state + 12) & bsps) != bsps)
        return 1u;
    uint32_t cinematic = zoneSet->cinematic_zones;
    if ((objects::Load32(state + 24) & cinematic) != cinematic)
        return 1u;
    return 0u;
})

// zone_set_portal_map_offset(r3 count, r4 base) -> base plus the Game
// Portal to Portal Map counts of the first count Portal=>Device Mapping
// elements of the active zone set's PVS (name unconfirmed).
H3_REPLACE_INT(822002E8, zone_set_portal_map_offset, {
    int32_t count = int32_t(ctx.r3.u32);
    if (count <= 0)
        return ctx.r4.u32;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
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
    uint32_t sum = 0;
    for (int32_t i = 0; i < count; i++)
        sum += uint32_t(mappings[i].game_portal_to_portal_map.storedCount);
    return sum + ctx.r4.u32;
})

namespace
{
    // An AI Objectives element's tasks, or nullptr when the objective is
    // out of range (the originals don't check) or unreadable.
    const host::Block<host::tasks_block>* ObjectiveTasks(const host::scenario_tag* scenario, int32_t objective)
    {
        const auto& objectives = scenario->scenario.ai_objectives;
        if (objective < 0 || objective >= objectives.storedCount || objective >= objectives.count)
            return nullptr;
        return &objectives[objective].tasks;
    }
}

// objective_task_get(r3 reference: +96 s16 objective, +98 s16 task) ->
// guest address of the task, or 0 when objective_task_reference_valid
// says no (name unconfirmed).
H3_REPLACE_INT(820B57F0, objective_task_get, {
    uint32_t reference = ctx.r3.u32;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    if (h3::native::Call(ctx, base, sub_820B0178, reference) == 0)
        return 0u;
    const auto* tasks = ObjectiveTasks(scenario, objects::LoadS16(reference + 96));
    if (!tasks)
        return std::nullopt;
    constexpr uint32_t kTaskBytes = 204;
    return tasks->address + uint32_t(int32_t(objects::LoadS16(reference + 98))) * kTaskBytes;
})

// objective_task_has_exclusive_vehicle_filter(r3 objective, r4 task) ->
// bool: neither is NONE, the task's Filter is a vehicle one ("vehicle"
// through "mongoose", 34-46) and its filter flags have Exclusive (bit 0)
// (name unconfirmed).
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
    if (element.filter < 34 || element.filter > 46)
        return 0u;
    return (element.filter_flags & 1) ? 1u : 0u;
})

// objective_task_handle_get_state_value(r3 task handle: top 3 bits 0b101,
// bits 16-28 task, low s16 objective) -> s16 at +4 of the task's 56-byte
// runtime entry (TLS 732; first entry per objective: +2 of its 10-byte
// element in the TLS 368 array), or 0 when the handle isn't a task, AI
// is off (TLS 112 +1) or the objective or task is out of range (name
// unconfirmed).
H3_REPLACE_INT(82507EC0, objective_task_handle_get_state_value, {
    constexpr uint32_t kTlsObjectiveStates = 368;
    constexpr uint32_t kTlsTaskStates = 732;
    uint32_t handle = ctx.r3.u32;
    if ((handle & 0xE0000000) != 0xA0000000)
        return 0u;
    if (objects::Load8(objects::TlsSlot(ctx, h3::native::game::tls::kAiGlobals) + 1) == 0)
        return 0u;
    int32_t objective = int16_t(uint16_t(handle));
    if (objective < 0)
        return 0u;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    if (objective >= scenario->scenario.ai_objectives.storedCount)
        return 0u;
    const auto* tasks = ObjectiveTasks(scenario, objective);
    if (!tasks)
        return std::nullopt;
    int32_t task = int32_t((handle >> 16) & 0x1FFF);
    if (task >= tasks->storedCount)
        return 0u;
    uint32_t objectiveStates = objects::Load32(objects::TlsSlot(ctx, kTlsObjectiveStates) + 68);
    uint32_t first = objects::Load16(objectiveStates + uint32_t(objective) * 10 + 2);
    int32_t entry = int16_t(uint16_t(first + uint32_t(task)));
    uint32_t address = objects::TlsSlot(ctx, kTlsTaskStates) + uint32_t(entry) * 56;
    return uint32_t(int32_t(objects::LoadS16(address + 4)));
})

namespace
{
    // The firing position NONE values (u32, read-only): the first means
    // none, the second the shared placeholder position below.
    constexpr uint32_t kFiringPositionNone = 0x8272D274;    // lis -32141, -11660
    constexpr uint32_t kFiringPositionShared = 0x8272D278;  // lis -32141, -11656
    constexpr uint32_t kSharedFiringPositionEnabled = 0x828C4956;  // u8; lis -32116, +18774
    constexpr uint32_t kSharedFiringPosition = 0x828A1E84;  // lis -32118, +7812
    constexpr uint32_t kTlsDynamicFiringPositions = 408;
}

// firing_position_get(r3 reference: high s16 index, low u16 zone, or with
// bit 15 set a dynamic firing position set (TLS 408 data array, low 15
// bits)) -> guest address of the firing position (40 bytes; a dynamic
// set's at +68, if its bit in the set's mask at +64 is set), the shared
// position (0x828A1E84, when its flag is set) for the second NONE value,
// or 0 (name unconfirmed).
H3_REPLACE_INT(820C5078, firing_position_get, {
    uint32_t reference = ctx.r3.u32;
    if (reference == objects::Load32(kFiringPositionNone))
        return 0u;
    if (reference == objects::Load32(kFiringPositionShared))
        return objects::Load8(kSharedFiringPositionEnabled) != 0 ? kSharedFiringPosition : 0u;
    uint32_t low = reference & 0xFFFF;
    int32_t index = int16_t(uint16_t(reference >> 16));
    if (low & 0x8000)
    {
        int32_t set = int32_t(low & 0x7FFF);
        uint32_t array = objects::TlsSlot(ctx, kTlsDynamicFiringPositions);
        if (set >= int32_t(objects::Load32(array + 56)))
            return 0u;
        uint32_t element = objects::Load32(array + 68) + objects::Load32(array + 36) * uint32_t(set);
        if (objects::Load16(element) == 0)
            return 0u;
        if (index < 0 || index >= objects::LoadS16(element + 8))
            return 0u;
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

// squad_starting_location_find_object(r3 starting location handle: top 3
// bits 0b100, bits 16-28 squad, bits 8-15 fire team, low byte starting
// location) -> the first object in the squad's runtime list (squad +116,
// objects linked through +1284) whose +1288 is the starting location's
// +4 word, or NONE (also when AI is off or an index is out of range)
// (name unconfirmed).
H3_REPLACE_INT(82505EB0, squad_starting_location_find_object, {
    constexpr uint32_t kSquadStateBytes = 176;
    constexpr uint32_t kSquadStateFirstObject = 116;
    constexpr uint32_t kObjectNext = 1284;
    constexpr uint32_t kObjectStartingLocation = 1288;
    constexpr uint32_t kStartingLocationBytes = 136;
    namespace tls = h3::native::game::tls;
    uint32_t handle = ctx.r3.u32;
    if (objects::Load8(objects::TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return objects::kNone;
    if ((handle & 0xE0000000) != 0x80000000)
        return objects::kNone;
    int32_t squad = int32_t((handle >> 16) & 0x1FFF);
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& squads = scenario->scenario.squads;
    if (squad >= squads.storedCount)
        return objects::kNone;
    if (squad >= squads.count)
        return std::nullopt;
    int32_t fireTeam = int32_t((handle >> 8) & 0xFF);
    const auto& fireTeams = squads[squad].fire_teams;
    if (fireTeam >= fireTeams.storedCount)
        return objects::kNone;
    if (fireTeam >= fireTeams.count)
        return std::nullopt;
    int32_t location = int32_t(handle & 0xFF);
    const auto& locations = fireTeams[fireTeam].starting_locations;
    if (location >= locations.storedCount)
        return objects::kNone;
    uint32_t object = objects::Load32(objects::DataArrayElement(ctx, tls::kSquads, uint32_t(squad), kSquadStateBytes) + kSquadStateFirstObject);
    if (object == objects::kNone)
        return objects::kNone;
    uint32_t wanted = objects::Load32(locations.address + uint32_t(location) * kStartingLocationBytes + 4);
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

// reference_frame_find(r3 object, r4 s16 node) -> s16 index of the first
// scenario Reference Frame whose object id matches the object's (its data
// +148: same unique id, type and source, and for source 0 the same origin
// BSP) and whose node index is the node, or NONE (name unconfirmed).
H3_REPLACE_INT(8250CC18, reference_frame_find, {
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& frames = scenario->scenario.reference_frames;
    if (frames.storedCount > 0 && frames.count != frames.storedCount)
        return std::nullopt;
    uint32_t id = objects::ObjectData(ctx, ctx.r3.u32) + 148;
    int32_t uniqueId = int32_t(objects::Load32(id));
    int16_t originBsp = objects::LoadS16(id + 4);
    int8_t type = objects::LoadS8(id + 6);
    int8_t source = objects::LoadS8(id + 7);
    int16_t node = int16_t(uint16_t(ctx.r4.u32));
    for (int32_t i = 0; i < frames.storedCount; i++)
    {
        const host::scenario_object_id_struct& frame = frames[i].object_id;
        bool same = frame.type == type && frame.source == source && frame.unique_id == uniqueId;
        if (same && frame.source == 0)
            same = frame.origin_bsp_index == originBsp;
        if (same && frames[i].node_index == node)
            return uint32_t(int32_t(int16_t(i)));
    }
    return objects::kNone;
})

// path_machine_reference_open(r3 path data: +16 16-byte entries (+6 s16
// reference), +76 20-byte references (+0 u16 type, +8 machine index), r4
// entry) -> bool: false only when the entry's reference is a machine (type
// 10) in the scenario's Machines whose object (object globals +644 +
// (+616 first + index) * 4) is a machine (object type 7) with +372 not
// above 0.5 and either +360 not above 0 or bit 0 of +552 set (name
// unconfirmed).
H3_REPLACE_INT(820CF038, path_machine_reference_open, {
    constexpr uint32_t kRealZero = 0x8202251C;  // lis -32254, +9500
    constexpr uint32_t kRealHalf = 0x82022DC0;  // lis -32254, +9500 +2212
    namespace tls = h3::native::game::tls;
    uint32_t data = ctx.r3.u32;
    uint32_t entry = objects::Load32(data + 16) + (ctx.r4.u32 << 4);
    int32_t reference = objects::LoadS16(entry + 6);
    if (reference == -1)
        return 1u;
    uint32_t element = objects::Load32(data + 76) + uint32_t(reference) * 20;
    if (objects::Load16(element) != 10)
        return 1u;
    int32_t machine = int32_t(objects::Load32(element + 8));
    if (machine < 0)
        return 1u;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    if (machine >= scenario->scenario.machines.storedCount)
        return 1u;
    uint32_t objectGlobals = objects::TlsSlot(ctx, tls::kObjectGlobals);
    int32_t first = int32_t(objects::Load32(objectGlobals + 616));
    if (first == -1)
        return 1u;
    uint32_t object = objects::Load32(objectGlobals + (uint32_t(first + machine + 161) << 2));
    if (object == objects::kNone)
        return 1u;
    uint32_t device = objects::ObjectData(ctx, object);
    if ((objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(device + 154)))) & 0x80) == 0)
        return 1u;
    if (objects::LoadFloat(device + 372) > objects::LoadFloat(kRealHalf))
        return 1u;
    if (!(objects::LoadFloat(device + 360) > objects::LoadFloat(kRealZero)))  // ble: NaN returns 0
        return 0u;
    return (objects::Load32(device + 552) & 1) ? 0u : 1u;
})

// scenario_single_bsp_value_positive(r3 struct) -> bool: the scenario has
// one Structure BSP, or exactly one BSP is loaded (0x828A1ECC mask), and
// the struct's s32 at +712 is above 0 (name unconfirmed).
H3_REPLACE_INT(82290230, scenario_single_bsp_value_positive, {
    constexpr uint32_t kActiveBspMask = 0x828A1ECC;  // lis -32118, +7884
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;  // the original takes the +712 test with no scenario
    uint32_t value = ctx.r3.u32;
    if (scenario->scenario.structure_bsps.storedCount != 1
        && std::popcount(objects::Load32(kActiveBspMask)) != 1)  // sub_821B6FA8
        return 0u;
    return int32_t(objects::Load32(value + 712)) > 0 ? 1u : 0u;
})

// ai_handle_get_actor(r3 AI handle: top 3 bits the kind) -> actor datum,
// or NONE: for kind 3 (an actor) the actor if its datum (salt from the
// actors data array) with the kind bits is the handle; for kind 4 (a
// starting location: bits 16-28 squad, 8-15 fire team, 0-7 location) the
// first of the squad's actors (squad +108, linked through actor +28) whose
// +52 is the starting location's +4 word. NONE when AI is off (TLS 112
// +1) or an index is out of range (name unconfirmed).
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
    uint32_t kind = handle >> 29;
    if (kind == 3)
    {
        int32_t index = int16_t(uint16_t(handle));
        if (index < 0)
            return objects::kNone;
        uint32_t actors = objects::TlsSlot(ctx, tls::kActors);
        if (index >= int32_t(objects::Load32(actors + 56)))
            return objects::kNone;
        uint32_t salt = objects::Load16(objects::Load32(actors + 68) + objects::Load32(actors + 36) * uint32_t(index));
        if (salt == 0)
            return objects::kNone;
        uint32_t datum = (salt << 16) | uint32_t(index);
        return ((datum & 0x1FFFFFFF) | 0x60000000) == handle ? datum : objects::kNone;
    }
    if (kind != 4)
        return objects::kNone;
    int32_t squad = int32_t((handle >> 16) & 0x1FFF);
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    const auto& squads = scenario->scenario.squads;
    if (squad >= squads.storedCount)
        return objects::kNone;
    if (squad >= squads.count)
        return std::nullopt;
    int32_t fireTeam = int32_t((handle >> 8) & 0xFF);
    const auto& fireTeams = squads[squad].fire_teams;
    if (fireTeam >= fireTeams.storedCount)
        return objects::kNone;
    if (fireTeam >= fireTeams.count)
        return std::nullopt;
    int32_t location = int32_t(handle & 0xFF);
    const auto& locations = fireTeams[fireTeam].starting_locations;
    if (location >= locations.storedCount)
        return objects::kNone;
    uint32_t wanted = objects::Load32(locations.address + uint32_t(location) * kStartingLocationBytes + 4);
    uint32_t actor = objects::Load32(objects::DataArrayElement(ctx, tls::kSquads, uint32_t(squad), kSquadStateBytes) + kSquadStateFirstActor);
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
    // The shared body of actor_is_deaf / actor_is_blind: true when the
    // actor's own test says so (+9 byte, active presumably, clear; or
    // the given byte set; or, for blindness, the +768 u16 is 1), or its
    // squad's (+48; runtime squad, 176 bytes) flags (+2) have squadBit,
    // or the squad's objective task (its +96 / +98 reference, when valid)
    // has taskBit in its flags.
    std::optional<uint32_t> ActorSenseDisabled(PPCContext& ctx, uint8_t* base, uint32_t actorByte, bool checkMode,
        uint32_t squadBit, uint32_t taskBit)
    {
        namespace tls = h3::native::game::tls;
        constexpr uint32_t kActorBytes = 2700;
        constexpr uint32_t kActorSquad = 48;
        constexpr uint32_t kSquadStateBytes = 176;
        uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
        if (objects::Load8(actor + actorByte) != 0 || objects::Load8(actor + 9) == 0)
            return 1u;
        if (checkMode && objects::Load16(actor + 768) == 1)
            return 1u;
        uint32_t squadIndex = objects::Load32(actor + kActorSquad);
        if (squadIndex == objects::kNone)
            return 0u;
        uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadIndex, kSquadStateBytes);
        if ((objects::Load16(squad + 2) >> squadBit) & 1)
            return 1u;
        const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
        if (!scenario)
            return std::nullopt;
        if (h3::native::Call(ctx, base, sub_820B0178, squad) == 0)
            return 0u;
        const auto* tasks = ObjectiveTasks(scenario, objects::LoadS16(squad + 96));
        int32_t task = objects::LoadS16(squad + 98);
        if (!tasks || task < 0 || task >= tasks->count)
            return std::nullopt;
        return ((*tasks)[task].flags >> taskBit) & 1u;
    }
}

// actor_is_deaf(r3 actor) -> bool: ActorSenseDisabled with the actor's
// +824 byte, squad flag bit 1 and the task's Deaf flag (bit 7) (name
// unconfirmed).
H3_REPLACE_INT(820B16F8, actor_is_deaf, { return ActorSenseDisabled(ctx, base, 824, false, 1, 7); })

// actor_is_blind(r3 actor) -> bool: ActorSenseDisabled with the actor's
// +823 byte or +768 u16 equal to 1, squad flag bit 0 and the task's Blind
// flag (bit 6) (name unconfirmed).
H3_REPLACE_INT(820B00A8, actor_is_blind, { return ActorSenseDisabled(ctx, base, 823, true, 0, 6); })

// squad_get_task_state_word(r3 squad) -> the u32 at +0 of the squad's
// objective task's 56-byte runtime entry (TLS 732; the first per
// objective at +2 of its 10-byte TLS 368 element), or NONE when the
// squad's task reference isn't valid (objective_task_reference_valid)
// (name unconfirmed).
H3_REPLACE_INT(820CB800, squad_get_task_state_word, {
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kSquadStateBytes = 176;
    constexpr uint32_t kTlsObjectiveStates = 368;
    constexpr uint32_t kTlsTaskStates = 732;
    uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, ctx.r3.u32, kSquadStateBytes);
    if (h3::native::Call(ctx, base, sub_820B0178, squad) == 0)
        return objects::kNone;
    uint32_t objective = objects::Load16(squad + 96);
    uint32_t task = objects::Load16(squad + 98);
    uint32_t objectiveStates = objects::Load32(objects::TlsSlot(ctx, kTlsObjectiveStates) + 68);
    uint32_t first = objects::Load16(objectiveStates + objective * 10 + 2);
    int32_t entry = int16_t(uint16_t(first + task));
    return objects::Load32(objects::TlsSlot(ctx, kTlsTaskStates) + uint32_t(entry) * 56);
})

namespace
{
    // The 56-byte runtime entry (TLS 732) of the squad's objective task:
    // its first per objective at +2 of the objective's 10-byte TLS 368
    // element, plus the task (squad +96 objective, +98 task, u16; see
    // squad_get_task_state_word). The caller checks the reference first.
    uint32_t SquadTaskEntry(const PPCContext& ctx, uint32_t squad)
    {
        constexpr uint32_t kTlsObjectiveStates = 368;
        constexpr uint32_t kTlsTaskStates = 732;
        uint32_t objective = objects::Load16(squad + 96);
        uint32_t task = objects::Load16(squad + 98);
        uint32_t objectiveStates = objects::Load32(objects::TlsSlot(ctx, kTlsObjectiveStates) + 68);
        uint32_t first = objects::Load16(objectiveStates + objective * 10 + 2);
        int32_t entry = int16_t(uint16_t(first + task));
        return objects::TlsSlot(ctx, kTlsTaskStates) + uint32_t(entry) * 56;
    }
}

// actor_squad_task_recently_started(r3 actor, r4 flag) -> r4 unchanged
// when its low byte is set, the actor has no squad, the squad's task
// reference isn't valid (objective_task_reference_valid) or the task's
// runtime entry (TLS 732, see squad_get_task_state_word) has no start
// time (+24 NONE); else 1 if fewer than round(2 s) ticks passed since
// that time (ticks per second * 2.0 + 0.5, truncated: constants at
// lis -32254 = 0x82020000, + 11712 = 0x82022DC0 (0.5), + 5400 =
// 0x820242D8 (2.0)), else r4 (name unconfirmed).
H3_REPLACE_INT(820C4510, actor_squad_task_recently_started, {
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kActorSquad = 48;
    constexpr uint32_t kSquadStateBytes = 176;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealTwo = 0x820242D8;
    uint32_t flag = ctx.r4.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t squadIndex = objects::Load32(actor + kActorSquad);
    if (squadIndex == objects::kNone || (flag & 0xFF) != 0)
        return flag;
    uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadIndex, kSquadStateBytes);
    if ((h3::native::Call(ctx, base, sub_820B0178, squad) & 0xFF) == 0)
        return flag;
    int32_t started = int32_t(objects::Load32(SquadTaskEntry(ctx, squad) + 24));
    if (started == -1)
        return flag;
    uint32_t gameTime = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    int32_t elapsed = int32_t(objects::Load32(gameTime + h3::native::game::game_time::kElapsedTicks) - uint32_t(started));
    float ticksPerSecond = float(double(int64_t(objects::LoadS16(gameTime + h3::native::game::game_time::kTicksPerSecond))));
    float limit = float(double(ticksPerSecond) * double(objects::LoadFloat(kRealTwo)) + double(objects::LoadFloat(kRealHalf)));
    return elapsed < objects::TruncateToInt32(double(limit)) ? 1u : flag;
})

// actor_squad_task_state_at_least_3(r3 actor) -> 3 when the actor's squad
// task reference is valid (objective_task_reference_valid) and the s16 at
// +48 of the task's runtime entry is 3 or more, else 0 (name unconfirmed).
H3_REPLACE_INT(82532D40, actor_squad_task_state_at_least_3, {
    namespace tls = h3::native::game::tls;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, 2700);
    uint32_t squadIndex = objects::Load32(actor + 48);
    if (squadIndex == objects::kNone)
        return 0u;
    uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadIndex, 176);
    if ((h3::native::Call(ctx, base, sub_820B0178, squad) & 0xFF) == 0)
        return 0u;
    return objects::LoadS16(SquadTaskEntry(ctx, squad) + 48) >= 3 ? 3u : 0u;
})

// actor_squad_task_state_value(r3 actor) -> -2 when
// actor_squad_task_state_at_least_3 (with r4 = r5 = 0) is above 0 as an
// s16, else NONE (name unconfirmed).
H3_REPLACE_INT(82532E10, actor_squad_task_state_value, {
    uint32_t value = h3::native::Call(ctx, base, sub_82532D40, ctx.r3.u32, 0u, 0u);
    return int16_t(uint16_t(value)) > 0 ? 0xFFFFFFFEu : 0xFFFFFFFFu;
})

PPC_EXTERN_FUNC(sub_820CB738);  // actor_get_squad_leader_relation (native, ai/actor_queries.cpp)
PPC_EXTERN_FUNC(sub_820D2588);  // actor_get_search_properties (native, ai/actor_queries.cpp)

// actor_squad_task_allows_search(r3 actor) -> 1 when the prop of the
// actor's cover prop reference (+1196) has state s16 +20 at least 6, the
// squad leader relation (as unsigned) is 3 or more, the actor has no
// squad or its task reference isn't valid; else by the task's runtime
// entry (SquadTaskEntry): 0 if it's set (+0 not NONE) without u16 +10
// bit 9; 1 if its start time (+16) is NONE or at least round(ticks per
// second) ticks ago (s16 ticks per second + 0.5 at 0x82020000 + 11712 =
// 0x82022DC0, truncated); else whether the Search Properties have flag
// bit 3 (name unconfirmed).
H3_REPLACE_INT(820D28B0, actor_squad_task_allows_search, {
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, 2700);
    uint32_t reference = objects::DataArrayElement(ctx, tls::kPropReferences, objects::Load32(actor + 1196), 60);
    uint32_t prop = objects::DataArrayElement(ctx, tls::kProps, objects::Load32(reference + 12), 196);
    if (objects::LoadS16(prop + 20) >= 6)
        return 1u;
    uint32_t relation = uint32_t(int32_t(int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CB738, actorIndex)))));
    if (relation >= 3)  // cmplwi
        return 1u;
    uint32_t squadIndex = objects::Load32(actor + 48);
    if (squadIndex == objects::kNone)
        return 1u;
    uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadIndex, 176);
    if ((h3::native::Call(ctx, base, sub_820B0178, squad) & 0xFF) == 0)
        return 1u;
    uint32_t entry = SquadTaskEntry(ctx, squad);
    int state = 1;
    if (objects::Load32(entry) != objects::kNone && ((objects::Load16(entry + 10) >> 9) & 1) == 0)
        state = 0;
    else
    {
        int32_t started = int32_t(objects::Load32(entry + 16));
        if (started != -1)
        {
            uint32_t gameTime = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
            int32_t elapsed = int32_t(objects::Load32(gameTime + h3::native::game::game_time::kElapsedTicks) - uint32_t(started));
            float ticksPerSecond = float(double(int64_t(objects::LoadS16(gameTime + h3::native::game::game_time::kTicksPerSecond))));
            float limit = float(double(ticksPerSecond) + double(objects::LoadFloat(kRealHalf)));
            if (elapsed < objects::TruncateToInt32(double(limit)))
                state = 2;
        }
    }
    if (state == 0)
        return 0u;
    if (state == 1)
        return 1u;
    uint32_t search = h3::native::Call(ctx, base, sub_820D2588, actorIndex);
    return search != 0 && (objects::Load32(search) & 8) != 0 ? 1u : 0u;
})

// scenario_cluster_potentially_visible(r3 {s8 bsp, u8 cluster} source,
// r4 {s8 bsp, u8 cluster} target) -> bool: the target cluster's bit in the
// source cluster's PVS row for the target bsp. sub_820B0858 (the scenario
// datum at 0x8274B794 (lis -32139 = 0x82750000, - 18540), zone set index
// at 0x8274B79C (- 18532)) fills one row pointer per bsp into a stack
// buffer; only the target bsp's is read here: zone set entry (scenario
// +88, 36 bytes) +4 the PVS entry (+64, 44 bytes; +24 its bsp PVS block,
// 84 bytes) and +12 the loaded bsp mask (runtime, guest memory); the bsp
// PVS element is the popcount of the mask's bits up to the source bsp,
// minus 1; its +4 cluster rows (12 bytes, +4 the entries, 12 bytes, one
// per loaded bsp in bsp order, +4 the bit vector). Guest memory only, as
// the original; nullopt where it reads a row of an unloaded bsp (address
// 0) or outside the 16-entry buffer (name unconfirmed).
H3_REPLACE_INT(820B07D8, scenario_cluster_potentially_visible, {
    constexpr uint32_t kScenarioDatum = 0x8274B794;
    uint32_t source = ctx.r3.u32;
    uint32_t target = ctx.r4.u32;
    int32_t targetBsp = int8_t(uint8_t(target >> 8));
    uint32_t targetCluster = target & 0xFF;
    if (targetBsp < 0 || targetBsp >= 16)
        return std::nullopt;
    uint32_t scenario = objects::RawTagAddress(objects::Load32(kScenarioDatum));
    uint32_t zoneSet = objects::Load32(scenario + 88) + objects::Load32(kZoneSetIndex) * 36;
    uint32_t loaded = objects::Load32(zoneSet + 12);
    if (((loaded >> targetBsp) & 1) == 0)
        return std::nullopt;  // the row pointer is 0: the original reads near guest address 0
    int32_t sourceBsp = int8_t(uint8_t(source >> 8));
    uint32_t mask = objects::ShiftBit(uint32_t(sourceBsp + 1)) - 1;
    uint32_t pvs = objects::Load32(scenario + 64) + objects::Load32(zoneSet + 4) * 44;
    uint32_t bspPvs = objects::Load32(pvs + 24) + uint32_t(std::popcount(mask & loaded)) * 84 - 84;
    uint32_t cluster = objects::Load32(bspPvs + 4) + (source & 0xFF) * 12;
    // The per-bsp entries are packed: one per loaded bsp, in bsp order.
    uint32_t entry = uint32_t(std::popcount(loaded & ((1u << targetBsp) - 1)));
    uint32_t row = objects::Load32(objects::Load32(cluster + 4) + entry * 12 + 4);
    uint32_t word = objects::Load32(row + ((targetCluster >> 3) & 0x1FFFFFFCu));
    return (word >> (targetCluster & 31)) & 1;
})

PPC_EXTERN_FUNC(sub_820CB910);  // actor_get_target_morph_form (native, ai/actor_queries.cpp)
PPC_EXTERN_FUNC(sub_820CB988);  // (r3 actor) -> r3 (recompiled, pure)
PPC_EXTERN_FUNC(sub_820CB690);  // actor_get_squad_role_value (native, ai/actor_queries.cpp)
PPC_EXTERN_FUNC(sub_820CBA08);  // squad zone/area iterator: begin (writes its 28-byte iterator only)
PPC_EXTERN_FUNC(sub_820CBDB0);  // squad zone/area iterator: next (s16, NONE at the end)

// actor_squad_area_contains_firing_position(r3 actor, r4 firing position)
// -> the first nonzero zone_area_contains_firing_position(area u16 +10,
// zone u16 +4 of the iterator, r4) over the actor's squad's areas (the
// iterator sub_820CBA08 / sub_820CBDB0 with the squad, the actor's
// squad role value, sub_820CB988, r5 and its target morph form), else
// that function's last result or 0. 0 without a squad, and 0 outright
// when the actor isn't in a vehicle (+904 NONE), has +1360 and +1452
// set, r4 has no bit 15 and isn't the global at 0x8272D278 (lis -32141 =
// 0x82730000, - 11656) (name unconfirmed).
H3_REPLACE_INT(820C4F50, actor_squad_area_contains_firing_position, {
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kSpecialFiringPosition = 0x8272D278;
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t position = ctx.r4.u32;
    uint32_t flags = ctx.r5.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, 2700);
    if (objects::Load32(actor + 904) == objects::kNone && objects::Load32(actor + 1360) != objects::kNone &&
        objects::Load32(actor + 1452) != objects::kNone && (position & 0x8000) == 0 &&
        position != objects::Load32(kSpecialFiringPosition))
        return 0u;
    uint32_t squad = objects::Load32(actor + 48);
    if (squad == objects::kNone)
        return 0u;
    uint32_t morph = h3::native::Call(ctx, base, sub_820CB910, actorIndex);
    uint32_t value = h3::native::Call(ctx, base, sub_820CB988, actorIndex);
    uint32_t role = h3::native::Call(ctx, base, sub_820CB690, actorIndex);
    h3::native::GuestFrame frame(ctx, base, 32);
    uint32_t iterator = frame.Address(0);
    h3::native::Call(ctx, base, sub_820CBA08, iterator, uint32_t(int32_t(int16_t(uint16_t(squad)))), role, value, flags, morph);
    if (int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CBDB0, iterator))) == -1)
        return 0u;
    for (int step = 0; step < 65536; step++)
    {
        uint32_t result = h3::native::Call(ctx, base, sub_820CC190, uint32_t(objects::Load16(iterator + 10)),
            uint32_t(objects::Load16(iterator + 4)), position);
        if ((result & 0xFF) != 0)
            return result;
        if (int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CBDB0, iterator))) == -1)
            return result;
    }
    return std::nullopt;
})

// actor_squad_has_area_for_role_5(r3 actor) -> 3 when the actor's byte
// +822 is set and the squad zone/area iterator (sub_820CBA08 with the
// actor's squad, role 5, sub_820CB988, whether its s16 +1448 is 3, and
// its target morph form) yields an area, else 0 (name unconfirmed).
H3_REPLACE_INT(825409A8, actor_squad_has_area_for_role_5, {
    namespace tls = h3::native::game::tls;
    uint32_t actorIndex = ctx.r3.u32;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, actorIndex, 2700);
    if (objects::Load8(actor + 822) == 0)
        return 0u;
    uint32_t morph = h3::native::Call(ctx, base, sub_820CB910, actorIndex);
    uint32_t flags = objects::LoadS16(actor + 1448) == 3 ? 1u : 0u;
    uint32_t value = h3::native::Call(ctx, base, sub_820CB988, actorIndex);
    uint32_t squad = uint32_t(int32_t(int16_t(uint16_t(objects::Load32(actor + 48)))));
    h3::native::GuestFrame frame(ctx, base, 32);
    uint32_t iterator = frame.Address(0);
    h3::native::Call(ctx, base, sub_820CBA08, iterator, squad, 5u, value, flags, morph);
    return int16_t(uint16_t(h3::native::Call(ctx, base, sub_820CBDB0, iterator))) != -1 ? 3u : 0u;
})

// actor_get_area_behavior_135(r3 actor) -> 135 when the actor's byte +834
// is set and actor_squad_has_area_for_role_5 is above 0, else NONE (name
// unconfirmed).
H3_REPLACE_INT(820C31C8, actor_get_area_behavior_135, {
    namespace tls = h3::native::game::tls;
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, 2700);
    if (objects::Load8(actor + 834) == 0)
        return objects::kNone;
    uint32_t state = h3::native::Call(ctx, base, sub_825409A8, ctx.r3.u32, 0u, 0u);
    return int16_t(uint16_t(state)) > 0 ? 135u : objects::kNone;
})

namespace
{
    // The scenario's +1824 block (20-byte elements; +12 the guest address
    // of 204-byte tree nodes: +142 first child, +144 next sibling, +146
    // parent, u16 each, 0xFFFF none) (lis -32131 = 0x827D0000 - 248: the
    // global scenario's address).
    constexpr uint32_t kGlobalScenarioAddress = 0x827CFF08;
    constexpr uint32_t kTreeNodeBytes = 204;
    uint32_t TreeNode(uint32_t tree, int32_t node)
    {
        uint32_t trees = objects::Load32(objects::Load32(kGlobalScenarioAddress) + 1824);
        return objects::Load32(trees + uint32_t(tree) * 20 + 12) + uint32_t(node) * kTreeNodeBytes;
    }

    // A tree iterator (8 bytes: s16 tree, s16 depth, s16 next node, s16
    // the node last returned), as sub_820AAA70 advances it: depth first,
    // the depth counting down as it climbs back up.
    struct TreeIterator
    {
        uint16_t tree, depth, next, current;
    };

    // sub_820AAA70's step: the node returned (guest address; 0 at the end)
    // and the iterator's stores in order (offset, value).
    uint32_t TreeIteratorNext(TreeIterator& it, std::vector<std::pair<uint32_t, uint16_t>>& written)
    {
        auto set = [&](uint16_t& field, uint32_t offset, uint16_t value) {
            field = value;
            written.push_back({ offset, value });
        };
        set(it.current, 6, 0xFFFF);
        if (int16_t(it.next) == -1)
            return 0;
        set(it.current, 6, it.next);
        uint32_t node = TreeNode(int16_t(it.tree), int16_t(it.next));
        uint16_t child = objects::Load16(node + 142);
        if (child != 0xFFFF)
        {
            set(it.next, 4, child);
            set(it.depth, 2, uint16_t(it.depth + 1));
            return node;
        }
        uint16_t sibling = objects::Load16(node + 144);
        if (sibling != 0xFFFF)
        {
            set(it.next, 4, sibling);
            return node;
        }
        uint16_t parent = objects::Load16(node + 146);
        set(it.depth, 2, uint16_t(int16_t(it.depth - 1)));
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
        set(it.next, 4, 0xFFFF);
        return node;
    }
}

// scenario_tree_iterator_next(r3 iterator) -> the next node (guest
// address), 0 at the end (TreeIteratorNext; the tree block's meaning
// unknown; name unconfirmed).
H3_REPLACE_STORES(820AAA70, scenario_tree_iterator_next, {
    uint32_t address = ctx.r3.u32;
    TreeIterator it{ objects::Load16(address), objects::Load16(address + 2), objects::Load16(address + 4),
        objects::Load16(address + 6) };
    if (run == h3::native::Run::Check)
        stores.Watch(address, 8);
    std::vector<std::pair<uint32_t, uint16_t>> written;
    uint32_t node = TreeIteratorNext(it, written);
    for (const auto& [offset, value] : written)
        stores.Store16(address + offset, value);
    return node;
})

// scenario_tree_query_new(r3 out (24 bytes), r4 tree, r5 s16 node, r6 u8
// collect, r7 u8) -> r3, or 0 after collecting: { +0 -1, +2 the u16 at
// +6 (no node) or +4 of the tree's 10-byte element in the data array at
// TLS 368, +4 the node, +6 r7, +8..+23 0 }; with a node and r6, sets bit
// i of the 128-bit mask at +8 for every node i under the node
// (TreeIteratorNext from its first child) (name unconfirmed).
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
    stores.Store16(out + 2, objects::Load16(element + (node == -1 ? 6 : 4)));
    uint32_t mask[4] = {};
    for (uint32_t i = 0; i < 4; i++)
        stores.Store32(out + 8 + i * 4, 0);
    if (node == -1 || (ctx.r6.u32 & 0xFF) == 0)
        return out;
    TreeIterator it{ uint16_t(tree), 0, objects::Load16(TreeNode(int16_t(uint16_t(tree)), node) + 142), 0xFFFF };
    std::vector<std::pair<uint32_t, uint16_t>> written;
    while (TreeIteratorNext(it, written) != 0)
    {
        int32_t index = int16_t(it.current);
        if (index < 0 || index >= 128)
            return std::nullopt;  // the original sets a bit outside the mask
        mask[index >> 5] |= 1u << (index & 31);
        stores.Store32(out + 8 + uint32_t(index >> 5) * 4, mask[index >> 5]);
    }
    return 0u;
})

PPC_EXTERN_FUNC(sub_820AA268);  // squad iterator next (r3 query) -> squad element or 0 (recompiled; writes the query)
PPC_EXTERN_FUNC(sub_820AAB70);  // scenario_tree_query_new (native STORES)

// ai_index_count_squad_value(r3 ai index) -> for an index of type 5 (top
// three bits 101: u16 low the tree, 13 bits above it the node, 8191
// none) within the scenario's +1820 / +1824 trees (+8 node count), the
// sum (s16) of the u16 +20 of every squad the tree query (collecting the
// node's subtree) iterates (sub_820AA268); 0 otherwise. The query lives
// in a frame as deep as the original's (name unconfirmed).
H3_REPLACE_INT(82511FB0, ai_index_count_squad_value, {
    uint32_t index = ctx.r3.u32;
    if ((index & 0xE0000000u) != 0xA0000000u)
        return 0u;
    uint32_t node = (index >> 16) & 0x1FFF;
    int32_t tree = int16_t(uint16_t(index));
    if (node == 8191 || tree < 0)
        return 0u;
    uint32_t scenario = objects::Load32(kGlobalScenarioAddress);
    if (tree >= int32_t(objects::Load32(scenario + 1820)))
        return 0u;
    if (int32_t(node) >= int32_t(objects::Load32(objects::Load32(scenario + 1824) + uint32_t(tree) * 20 + 8)))
        return 0u;
    h3::native::GuestFrame frame(ctx, base, 128 - 80);
    uint32_t query = frame.Address(0);
    h3::native::Call(ctx, base, sub_820AAB70, query, uint32_t(tree), node, 1, 0);
    int32_t sum = 0;
    for (int steps = 0;; steps++)
    {
        if (steps > 65536)
            return std::nullopt;
        uint32_t squad = h3::native::Call(ctx, base, sub_820AA268, query);
        if (squad == 0)
            break;
        sum = int16_t(uint16_t(uint32_t(objects::Load16(squad + 20)) + uint32_t(sum)));
    }
    return uint32_t(sum);
})

// scenario_tree_mark_subtree(r3 s16 tree, r4 s16 node, r5 bitset) -> 0:
// sets the node's bit and those of every node under it (TreeIteratorNext
// from its first child) in the caller's bitset (name unconfirmed).
H3_REPLACE_STORES(8250EA98, scenario_tree_mark_subtree, {
    int32_t tree = int16_t(uint16_t(ctx.r3.u32)), node = int16_t(uint16_t(ctx.r4.u32));
    uint32_t bitset = ctx.r5.u32;
    std::map<uint32_t, uint32_t> words;
    auto mark = [&](int32_t index) {
        uint32_t address = bitset + uint32_t(index >> 5) * 4;
        auto it = words.find(address);
        uint32_t value = (it != words.end() ? it->second : objects::Load32(address)) | (1u << (index & 31));
        words[address] = value;
        stores.Store32(address, value);
    };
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

// scenario_object_palette_get_light(r3 index, r4 out color, r5 out
// vector) -> r3: color 1, 1, 1 and vector 0, 0, -1 (0x8203AB18: lis
// -32253 = 0x82030000 + 14428 = 0x8203385C, + 29344 + 28), or for an
// element of the scenario's +48 block (20 bytes; +12 tag, its +64 tag,
// that one's +12 tag) whose +232 block (28 bytes) isn't empty: its last
// element's +12..+20 x +24 x 0.2 (0x8203385C) and +0..+8 (name
// unconfirmed).
H3_REPLACE_STORES(8216FBF8, scenario_object_palette_get_light, {
    constexpr uint32_t kRealFifth = 0x8203385C;
    constexpr uint32_t kDefaultVector = 0x8203AB18;
    constexpr uint32_t kRealOne = 0x820221FC;  // lis -32254 = 0x82020000 + 8700
    constexpr uint32_t kGlobalScenario = 0x827CFF08;
    uint32_t index = ctx.r3.u32, outColor = ctx.r4.u32, outVector = ctx.r5.u32;
    if (run == h3::native::Run::Check)
        for (uint32_t out : { outColor, outVector })
            if (out >= 0x10000)
                stores.Watch(out, 12);
    uint32_t one = objects::FloatRegisterBits(objects::Load32(kRealOne));
    stores.Store32(outColor + 8, one);
    stores.Store32(outColor + 4, one);
    stores.Store32(outColor, one);
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(outVector + i, objects::Load32(kDefaultVector + i));
    uint32_t scenario = objects::Load32(kGlobalScenario);
    if (int32_t(index) < 0 || int32_t(index) >= int32_t(objects::Load32(scenario + 48)))
        return index;
    uint32_t datum = objects::Load32(objects::Load32(scenario + 52) + index * 20 + 12);
    for (uint32_t offset : { 64u, 12u })
    {
        if (datum == objects::kNone)
            return index;
        datum = objects::Load32(objects::RawTagAddress(datum) + offset);
    }
    if (datum == objects::kNone)
        return index;
    uint32_t tag = objects::RawTagAddress(datum);
    int32_t count = int32_t(objects::Load32(tag + 232));
    if (count <= 0)
        return index;
    uint32_t end = objects::Load32(tag + 236) + uint32_t(count) * 28;
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    double scale = real(kRealFifth), intensity = real(end - 4);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outColor + i * 4,
            objects::SingleBits(objects::Single(objects::Single(real(end - 16 + i * 4) * intensity) * scale)));
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outVector + i * 4, objects::Load32(end - 28 + i * 4));
    return index;
})

PPC_EXTERN_FUNC(sub_8209FB10);  // (r3 node matrix, r4 point, r5 out) world point into the node's space (recompiled; writes r5 only)
PPC_EXTERN_FUNC(sub_820ED598);  // (r3 node matrix, r4 vector, r5 out) node-space vector out (recompiled; writes r5 only)
PPC_EXTERN_FUNC(sub_8209FBF0);  // (r3 node matrix, r4 vector, r5 out) world vector into the node's space (recompiled; writes r5 only)
PPC_EXTERN_FUNC(sub_8250C9E0);  // (r3 object) -> bool, object type 7 / 10 / 12 checks (recompiled, pure)
PPC_EXTERN_FUNC(sub_8209F668);  // object_get_collision_model_info (native, objects/object_queries.cpp)
PPC_EXTERN_FUNC(sub_8250CC18);  // reference_frame_find (native, above)

namespace
{
    // A scenario Reference Frame (+1808 count, +1812 elements, 16 bytes:
    // s16 +8 node, s16 +10 axis, +12 bit 0 flip) and its object in the
    // per-frame object table (TLS 524, 8 bytes per frame): the node's
    // matrix (52 bytes, object data + s16 +316, nodes = s16 +314 / 52 as
    // the original's unsigned multiply-high), or why not.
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
        uint32_t entry = objects::Load32(scenario + 1812) + uint32_t(index) * 16;
        uint32_t object = objects::Load32(objects::TlsSlot(ctx, kTlsReferenceFrameObjects) + uint32_t(index) * 8);
        if (object == objects::kNone)
            return { ReferenceFrameNode::NoNode, entry };
        int32_t node = objects::LoadS16(entry + 8);
        uint32_t data = objects::ObjectData(ctx, object);
        if (node < 0)
            return { ReferenceFrameNode::NoNode, entry };
        uint32_t nodes = uint32_t((uint64_t(uint32_t(int32_t(objects::LoadS16(data + 314)))) * 0x4EC4EC4Fu) >> 36);
        if (node >= int32_t(nodes))
            return { ReferenceFrameNode::NoNode, entry };
        return { ReferenceFrameNode::Found, entry, data + uint32_t(int32_t(objects::LoadS16(data + 316))) + uint32_t(node) * 52 };
    }

    // The frame's axis swizzle: three s16 component indexes at table +
    // (axis x 2 + flip) x 6; false when one isn't 0-2 (the original would
    // read past its 12-byte buffer).
    bool ReferenceFrameSwizzle(uint32_t entry, uint32_t table, int32_t components[3])
    {
        uint32_t row = (uint32_t(int32_t(objects::LoadS16(entry + 10))) * 2 + (objects::Load16(entry + 12) & 1)) * 6;
        for (uint32_t i = 0; i < 3; i++)
        {
            components[i] = objects::LoadS16(table + row + i * 2);
            if (components[i] < 0 || components[i] > 2)
                return false;
        }
        return true;
    }

    // Records the copy of 3 words from point to out (lwz / stw pairs).
    void CopyPoint(h3::native::GuestStores& stores, uint32_t point, uint32_t out)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            stores.Store32(out + i, objects::Load32(point + i));
    }

    // sub_820C1300's body (records its stores to out, returns its r3).
    std::optional<uint32_t> ReferenceFramePointToLocal(PPCContext& ctx, uint8_t* base, h3::native::GuestStores& stores,
        uint32_t frameIndex, uint32_t point, uint32_t out, h3::native::GuestFunction transform = sub_8209FB10)
    {
        constexpr uint32_t kSwizzle = 0x8203AB30;  // lis -32252 = 0x82040000 - 21712
        ReferenceFrameNode found = FindReferenceFrameNode(ctx, frameIndex);
        if (found.kind != ReferenceFrameNode::Found)
        {
            CopyPoint(stores, point, out);
            return found.kind == ReferenceFrameNode::OutOfRange ? 1u : 0u;
        }
        int32_t components[3];
        if (!ReferenceFrameSwizzle(found.entry, kSwizzle, components))
            return std::nullopt;
        uint32_t local[3];
        {
            h3::native::GuestFrame frame(ctx, base, 16);
            h3::native::Call(ctx, base, transform, found.matrix, point, frame.Address(0));
            for (uint32_t i = 0; i < 3; i++)
                local[i] = objects::FloatRegisterBits(objects::Load32(frame.Address(uint32_t(components[i]) * 4)));
        }
        stores.Store32(out, local[0]);
        stores.Store32(out + 8, local[2]);
        stores.Store32(out + 4, local[1]);
        return 1u;
    }

    bool PartlyOverlaps(uint32_t a, uint32_t aSize, uint32_t b, uint32_t bSize)
    {
        return a != b && a < b + bSize && b < a + aSize;
    }
}

// reference_frame_point_to_local(r3 s16 reference frame, r4 point, r5
// out) -> 1 with out = the point in the frame's node space (sub_8209FB10,
// components swizzled by the frame's axis: table 0x8203AB30); a frame
// past the block copies the point and gives 1, one without an object or
// a valid node copies it and gives 0 (name unconfirmed).
H3_REPLACE_STORES(820C1300, reference_frame_point_to_local, {
    uint32_t point = ctx.r4.u32, out = ctx.r5.u32;
    if (PartlyOverlaps(point, 12, out, 12))
        return std::nullopt;
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 12);
    return ReferenceFramePointToLocal(ctx, base, stores, ctx.r3.u32, point, out);
})

// reference_frame_vector_to_world(r3 s16 reference frame, r4 vector, r5
// out) -> as reference_frame_point_to_local, the other way: the vector's
// components swizzled by the frame's axis (table 0x8203AB54: lis -32252 =
// 0x82040000 - 21676), then through the node's matrix (sub_820ED598,
// straight into out) (name unconfirmed).
H3_REPLACE_STORES(820CEBD8, reference_frame_vector_to_world, {
    constexpr uint32_t kSwizzle = 0x8203AB54;
    uint32_t vector = ctx.r4.u32, out = ctx.r5.u32;
    if (PartlyOverlaps(vector, 12, out, 12))
        return std::nullopt;
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 12);
    ReferenceFrameNode found = FindReferenceFrameNode(ctx, ctx.r3.u32);
    if (found.kind != ReferenceFrameNode::Found)
    {
        CopyPoint(stores, vector, out);
        return found.kind == ReferenceFrameNode::OutOfRange ? 1u : 0u;
    }
    int32_t components[3];
    if (!ReferenceFrameSwizzle(found.entry, kSwizzle, components))
        return std::nullopt;
    h3::native::GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < 3; i++)
        h3::GuestRef<uint32_t>(frame.Address(i * 4)) =
            objects::FloatRegisterBits(objects::Load32(vector + uint32_t(components[i]) * 4));
    h3::native::Call(ctx, base, sub_820ED598, found.matrix, frame.Address(0), frame.Address(16));
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(out + i, objects::Load32(frame.Address(16 + i)));
    return 1u;
})

// reference_frame_locate_point(r3 point, r4 object, r5 node, r6 out 16
// bytes) -> 1: for an object that passes sub_8250C9E0 and has a collision
// model (sub_8209F668), the Reference Frame on its node (sub_8250CC18):
// out = the point in that frame (sub_820C1300), s16 frame, s16 NONE;
// otherwise (or when that fails) out = the point, NONE, NONE (name
// unconfirmed).
H3_REPLACE_STORES(820B24B8, reference_frame_locate_point, {
    uint32_t point = ctx.r3.u32, object = ctx.r4.u32, node = ctx.r5.u32, out = ctx.r6.u32;
    if (PartlyOverlaps(point, 12, out, 16) || (point == out))
        return std::nullopt;
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 16);
    if (object != objects::kNone)
    {
        uint32_t frameIndex = objects::kNone;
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
    stores.Store32(out, objects::Load32(point));
    stores.Store32(out + 4, objects::Load32(point + 4));
    stores.Store16(out + 12, 0xFFFF);
    stores.Store16(out + 14, 0xFFFF);
    stores.Store32(out + 8, objects::Load32(point + 8));
    return 1u;
})

// scenario_object_find_by_id(r3 object id (8 bytes: +0 unique id, s16
// +4 origin bsp, s8 +6 type, s8 +7 source), r4 (only stored in the
// caller's parameter area), r5 out index or null) -> the guest address of
// the scenario's placement of that type (the per-type descriptor at
// 0x8273E2DC: lis -32140 = 0x82740000 - 7460; s16 +10 its block's offset
// in the scenario, s16 +14 the element size) whose object id (+56)
// matches (sub_82320120, inlined: unique id, type and source, and for
// source 0 the origin bsp), r5 = its index; 0 for none or a source other
// than 0 / 1 (name unconfirmed).
H3_REPLACE_STORES(82319108, scenario_object_find_by_id, {
    constexpr uint32_t kTypeDescriptors = 0x8273E2DC;
    uint32_t id = ctx.r3.u32, out = ctx.r5.u32;
    stores.Store32(ctx.r1.u32 + 28, ctx.r4.u32);  // stw r4,188(r1): the caller's parameter area
    uint32_t scenario = objects::Load32(0x827CFF08);
    int32_t source = objects::LoadS8(id + 7);
    if (source != 1 && source != 0)
        return 0u;
    int32_t type = objects::LoadS8(id + 6);
    uint32_t descriptor = objects::Load32(kTypeDescriptors + uint32_t(type) * 4);
    if (objects::Load16(descriptor + 10) == 0xFFFF)
        return 0u;
    uint32_t block = scenario + uint32_t(int32_t(objects::LoadS16(descriptor + 10)));
    uint32_t size = uint32_t(int32_t(objects::LoadS16(descriptor + 14)));
    int32_t count = int32_t(objects::Load32(block));
    if (count <= 0)
        return 0u;
    uint32_t element = objects::Load32(block + 4);
    uint32_t uniqueId = objects::Load32(id);
    int32_t originBsp = objects::LoadS16(id + 4);
    for (int32_t i = 0; i < count; i++, element += size)
    {
        uint32_t other = element + 56;
        if (objects::Load32(other) != uniqueId || objects::LoadS8(other + 6) != type || objects::LoadS8(other + 7) != source)
            continue;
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

PPC_EXTERN_FUNC(sub_8216FBF8);  // scenario_object_palette_get_light (native, above)
PPC_EXTERN_FUNC(sub_82081358);  // sine (f1) (recompiled, pure)
PPC_EXTERN_FUNC(sub_82081428);  // cosine (f1) (recompiled, pure)

// sky_light_get_color_and_direction(r3 cluster reference, r4 light (u16
// +0 flags, +8 / +12 angles, +16 X Y Z, +28 Y), r5 out color, r6 out
// vector) -> r3: with flag bit 1, the color from the light's xyY (the X
// Y Z reals through the constant matrices at 0x820254C4.. and
// 0x82000BF0.., then x / y with luminance +28) into RGB (0x82000AC0..
// 0x82000C30), and the direction from the angles (x 0x82000AC4 x
// 0x82024F00): { cos b sin a, sin b sin a, cos a } (sub_82081358 /
// sub_82081428); r3 = what the last call left. Without it, the bsp's
// (s8 high byte) s16 +66 through sub_8216FBF8, nothing for bsp NONE
// (name unconfirmed). Stores r3 in the caller's parameter area (sth
// r3,22).
H3_REPLACE_STORES(8216C7D8, sky_light_get_color_and_direction, {
    uint32_t reference = ctx.r3.u32, light = ctx.r4.u32, outColor = ctx.r5.u32, outVector = ctx.r6.u32;
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    using objects::Single;
    stores.Store16(ctx.r1.u32 + 22, uint16_t(reference));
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
    double x = real(light + 16), y = real(light + 20), z = real(light + 24);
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
    f13 = real(light + 28);
    f0 = zero;
    if (f12 != zero)
    {
        f0 = Single(one - f9);
        double f11b = Single(f13 / f12);
        f12 = Single(f0 - f12);
        f0 = Single(f11b * f9);
        f12 = Single(f12 * f11b);
    }
    else
        f13 = zero, f12 = zero;
    double f6 = Single(f13 * real(0x82000C1C));
    f5 = Single(f0 * real(0x82000C14));
    f6 = Single(f0 * real(0x82000C30) - f6);
    double f4b = Single(f13 * real(0x82000C24));
    f10 = Single(f13 * real(0x82000C18) - f5);
    f9 = Single(f0 * real(0x82000C28) - f4b);
    double red = Single(-(f12 * real(0x82000AC8) - f6));
    double green = Single(f12 * real(0x82000ACC) + f10);
    double blue = Single(f12 * real(0x82000AC0) + f9);
    stores.Store32(outColor, objects::SingleBits(red));
    stores.Store32(outColor + 4, objects::SingleBits(green));
    stores.Store32(outColor + 8, objects::SingleBits(blue));
    double degrees = real(0x82000AC4), scale = real(0x82024F00);
    uint32_t r3;
    double direction[3];
    {
        // At the original's r1 (entry - 128), as the calls see it there.
        h3::native::GuestFrame frame(ctx, base, 48);
        auto call = [&](PPCFunc* function, double argument) {
            ctx.f1.f64 = argument;
            h3::native::Call(ctx, base, function);
            return Single(ctx.f1.f64);
        };
        double a = Single(Single(real(light + 8) * degrees) * scale);
        double b = Single(Single(real(light + 12) * degrees) * scale);
        double sineA = call(sub_82081358, a);
        double cosineB = call(sub_82081428, b);
        direction[0] = Single(cosineB * sineA);
        sineA = call(sub_82081358, a);
        double sineB = call(sub_82081358, b);
        direction[1] = Single(sineB * sineA);
        direction[2] = call(sub_82081428, a);
        r3 = ctx.r3.u32;
    }
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outVector + i * 4, objects::SingleBits(direction[i]));
    return r3;
})

// reference_frame_vector_to_local(r3 s16 reference frame, r4 vector, r5
// out) -> reference_frame_point_to_local with the vector transform
// sub_8209FBF0 (no translation) (name unconfirmed).
H3_REPLACE_STORES(8250CE58, reference_frame_vector_to_local, {
    uint32_t vector = ctx.r4.u32, out = ctx.r5.u32;
    if (PartlyOverlaps(vector, 12, out, 12))
        return std::nullopt;
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 12);
    return ReferenceFramePointToLocal(ctx, base, stores, ctx.r3.u32, vector, out, sub_8209FBF0);
})

#endif
