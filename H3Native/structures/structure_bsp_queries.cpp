// Questions about the level's geometry.
//
// A level consists of one or more "structure BSPs", large pieces of which only some are loaded at a time. (BSP: "binary
// space partitioning", a way to sort space so that one finds quickly what is where.) Each is cut into "clusters", areas such
// as a room; "portals" are the openings between them. Instanced geometry is something that is built into the level many
// times, such as a pillar.
//
// Which ones are loaded is a number with one bit for each.
//
// Most of these functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures,
// not from the game's own memory. When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game_function.h"
#include "memory.h"
#include "guest_call.h"
#include "objects/object_access.h"
#include "replace.h"
#include "structures/structure_bsps.h"
#include "tags/tag_cache.h"

#include <cstring>

H3_GAME_FUNCTION(82122D10, structure_bsp_get_resources);

namespace
{
    namespace host = h3::native::tags::host;
    using h3::GuestRef;

    using h3::native::structures::BspActive;
    using h3::native::structures::ScenarioBsp;
}

// Gives the map that actors use to find their ways through a BSP.
//   In:  r3 which BSP
//   Out: r3 = address, or 0
// (name unconfirmed)
H3_REPLACE_INT(8209E680, structure_bsp_get_pathfinding_data, {
    int32_t index = int16_t(ctx.r3.u32);
    // This part of the level isn't loaded
    if (!BspActive(index))
        return 0u;
    // Its definition, from our copy
    const host::scenario_structure_bsp_tag* bsp = ScenarioBsp(index);
    if (!bsp)
        return std::nullopt;
    // A list with one entry, or none
    const auto& pathfinding = bsp->scenario_structure_bsp.pathfinding_data;
    return pathfinding.storedCount > 0 ? pathfinding.address : 0u;
})

// Whether a place in the actors' map of the level exists.
//   In:  r3 {which BSP, which sector} (2 bytes each)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B36B8, pathfinding_sector_reference_valid, {
    uint32_t reference = ctx.r3.u32;
    int32_t index = int16_t(uint16_t(GuestRef<uint16_t>(reference)));
    // -1 is "none"
    if (index < 0)  // includes NONE (-1)
        return 0u;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    // A part that isn't loaded has no map of ways
    if (index >= scenario->scenario.structure_bsps.storedCount || !BspActive(index))
        return 0u;
    const host::scenario_structure_bsp_tag* bsp = ScenarioBsp(index);
    if (!bsp)
        return std::nullopt;
    // The map of ways is the first (and only) one in its list
    const auto& pathfinding = bsp->scenario_structure_bsp.pathfinding_data;
    if (pathfinding.storedCount <= 0 || !pathfinding.address)
        return 0u;
    if (pathfinding.count <= 0)
        return std::nullopt;
    // A "sector" is a flat piece of ground on which an actor can walk
    int32_t sectors = pathfinding[0].sectors.storedCount;
    int32_t sector = uint16_t(GuestRef<uint16_t>(reference + 2));
    return sector < sectors ? 1u : 0u;
})

#endif

#ifdef H3_HAVE_TAG_LAYOUTS

// Gives to which cluster a leaf of a BSP belongs (the leaves are the smallest pieces of space).
//   In:  r3 which BSP; r4 leaf, or -1
//   Out: r3 = BSP * 256 + cluster, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8209E788, structure_bsp_leaf_get_cluster_reference, {
    int32_t leaf = int32_t(ctx.r4.u32);
    // Outside of the level
    if (leaf == -1)
        return 0xFFFFFFFFu;
    // The definition of this part of the level, from our copy
    const host::scenario_structure_bsp_tag* bsp = ScenarioBsp(int32_t(ctx.r3.u32));
    if (!bsp)
        return std::nullopt;
    const auto& leaves = bsp->scenario_structure_bsp.leaves;
    // Our copy doesn't have this one: let the original function handle it
    if (leaf < 0 || leaf >= leaves.count)
        return std::nullopt;
    // Put both numbers into one
    uint8_t cluster = uint8_t(leaves[leaf].cluster);
    return ((ctx.r3.u32 & 0xFF) << 8) | cluster;
})

// Whether an object belongs to an area that is in both of two sets of areas. Some objects are only shown when their
// area can be seen (PVS: "potentially visible set").
//   In:  r3 and r4 the two sets, one bit for each cluster (32 bytes for each BSP); r5 {object, its number in the
//        level}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823185E8, structure_clusters_have_pvs_bound_object, {
    constexpr uint32_t kWordsPerBsp = 8;
    uint32_t mask = GuestRef<uint32_t>(h3::native::structures::kActiveBspMask);
    int32_t objectIndex = int16_t(uint16_t(GuestRef<uint16_t>(ctx.r5.u32)));
    uint16_t scenarioObjectIndex = GuestRef<uint16_t>(ctx.r5.u32 + 2);
    // Go through all BSPs that are loaded
    for (uint32_t index = 0; index < 32; index++)
    {
        if (!(mask & (1u << index)))
            continue;
        const host::scenario_structure_bsp_tag* bsp = ScenarioBsp(int32_t(index));
        if (!bsp)
            return std::nullopt;
        const auto& clusters = bsp->scenario_structure_bsp.clusters;
        if (clusters.storedCount > clusters.count)
            return std::nullopt;
        for (int32_t cluster = 0; cluster < clusters.storedCount; cluster++)
        {
            // >> 5 picks the word (32 bits in each), & 31 the bit
            uint32_t bit = uint32_t(cluster) & 0xFF;
            uint32_t word = (index * kWordsPerBsp + (bit >> 5)) * 4;
            uint32_t flag = 1u << (bit & 31);
            if (!(uint32_t(GuestRef<uint32_t>(ctx.r4.u32 + word)) & flag) ||
                !(uint32_t(GuestRef<uint32_t>(ctx.r3.u32 + word)) & flag))
                continue;
            const auto& references = clusters[cluster].pvs_bound_object_references;
            if (references.storedCount > references.count)
                return std::nullopt;
            // Is the object in this cluster's list?
            for (int32_t i = 0; i < references.storedCount; i++)
                if (references[i].object_index == objectIndex &&
                    uint16_t(references[i].scenario_object_index) == scenarioObjectIndex)
                    return 1u;
        }
    }
    return 0u;
})

// Looks up a tag resource (r3 guest address of its resource handle) in the game state's resource table -> guest
// address of its entry (+4 the loaded data). Reads only.
H3_GAME_FUNCTION(82088C60, tag_resource_data_get);

// Gives the part of a BSP that is loaded separately.
//   In:  r3 which BSP
//   Out: r3 = address
// (name unconfirmed)
H3_REPLACE_INT(82122D10, structure_bsp_get_resources, {
    constexpr uint32_t kRawResources = 0x374;      // guest address
    constexpr uint32_t kResourceHandle = 0x37C;
    constexpr uint32_t kUseResourceItems = 0x384;
    using h3::native::objects::Load32;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    // Which part of the level does the caller mean? It has to be one that exists
    int32_t index = int32_t(ctx.r3.u32);
    const auto& bsps = scenario->scenario.structure_bsps;
    if (index < 0 || index >= bsps.count)
        return std::nullopt;
    uint32_t datum = bsps[index].structure_bsp.datum;
    // Make sure that the definition really is a part of a level before its memory is read
    if (h3::native::tags::SlotGroupTag(datum & 0xFFFF) != host::scenario_structure_bsp_tag::kGroup)
        return std::nullopt;
    uint32_t bsp = h3::native::tags::TagSlotAddress(datum & 0xFFFF);
    if (!bsp)
        return std::nullopt;
    // It is in the store for things that can be loaded again; or it always stays in memory
    if (Load32(bsp + kUseResourceItems) != 0)
        return Load32(h3::native::Call(ctx, base, tag_resource_data_get, bsp + kResourceHandle) + 4);
    return Load32(Load32(bsp + kRawResources) + 4);
})

H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);

// Whether something that was hit still exists: an object, or a piece of the level.
//   In:  r3 which BSP; r4 which kind of instanced geometry, or r5 which instance of it (the other one is -1); r6
//        object, or
//        NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82345D50, structure_or_object_reference_valid, {
    constexpr uint32_t kResourcesInstanceCount = 60;  // s32 (instanced geometry definitions, probably)
    uint32_t object = ctx.r6.u32;
    // An object of any type
    if (object != 0xFFFFFFFF)
        return h3::native::Call(ctx, base, object_try_and_get_and_verify_type, object, 0xFFFFFFFFu) != 0 ? 1u : 0u;
    // No object: then it is a part of the level itself
    int32_t index = int16_t(uint16_t(ctx.r3.u32));
    int32_t resourceInstance = int32_t(ctx.r4.u32);
    int32_t instance = int32_t(ctx.r5.u32);
    if (index < 0)
        return 0u;
    // That part has to exist, and to be loaded
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario)
        return std::nullopt;
    if (index >= scenario->scenario.structure_bsps.storedCount || !BspActive(index))
        return 0u;
    // Are there so many?
    if (instance != -1)
    {
        // A number that can't be right: no
        if (instance < 0)
            return 0u;
        const host::scenario_structure_bsp_tag* bsp = ScenarioBsp(index);
        if (!bsp)
            return std::nullopt;
        return instance < bsp->scenario_structure_bsp.instanced_geometry_instances.storedCount ? 1u : 0u;
    }
    // The other number counts in the list that is loaded only when it is needed
    if (resourceInstance < 0)
        return 0u;
    if (!ScenarioBsp(index))
        return std::nullopt;
    uint32_t resources = h3::native::Call(ctx, base, structure_bsp_get_resources, uint32_t(index));
    return resourceInstance < int32_t(h3::native::objects::Load32(resources + kResourcesInstanceCount)) ? 1u : 0u;
})

// How far a point is from an opening between two rooms (a "portal")
H3_GAME_FUNCTION(82127C50, disc_distance);

// Gives how far away the nearest opening of an area is.
//   In:  r3 point; r4 BSP * 256 + cluster
//   Out: f1, a very large number when it has none
// (name unconfirmed)
H3_REPLACE_FLOAT(82165520, cluster_get_nearest_portal_distance, {
    constexpr uint32_t kRealFar = 0x82021694;  // the largest number there is
    constexpr uint32_t kClusterPortalBytes = 40;
    uint32_t point = ctx.r3.u32;
    // Take the reference apart: which part of the level, and which room in it
    int32_t index = int8_t(uint8_t(ctx.r4.u32 >> 8));
    int32_t cluster = int32_t(ctx.r4.u32 & 0xFF);
    // Find our copies of their definitions. If something is missing, let the original function handle it
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario || index < 0 || index >= scenario->scenario.structure_bsps.count)
        return std::nullopt;
    uint32_t datum = scenario->scenario.structure_bsps[index].structure_bsp.datum;
    const auto* bsp = h3::native::tags::TagBySlotOf<host::scenario_structure_bsp_tag>(datum & 0xFFFF);
    uint32_t address = h3::native::tags::TagSlotAddress(datum & 0xFFFF);
    if (!bsp || !address)
        return std::nullopt;
    const auto& clusters = bsp->scenario_structure_bsp.clusters;
    if (cluster >= clusters.count)
        return std::nullopt;
    // The room's openings. If our copy doesn't have all of them, it can't be used
    const auto& portals = clusters[cluster].portals;
    if (portals.storedCount > 0 && portals.count != portals.storedCount)
        return std::nullopt;
    uint32_t clusterPortals = bsp->scenario_structure_bsp.cluster_portals.address;
    // Begin with the largest number there is; every opening can only make it smaller
    uint32_t farBits = h3::native::objects::Load32(kRealFar);
    float far;
    std::memcpy(&far, &farBits, sizeof(far));
    // A very large number, so that the first one is nearer
    double nearest = far;
    for (int32_t i = 0; i < portals.storedCount; i++)
    {
        uint32_t portal = clusterPortals + uint32_t(int32_t(portals[i].portal_index)) * kClusterPortalBytes;
        // An opening is treated as a disc
        h3::native::Call(ctx, base, disc_distance, address, portal, point);
        if (!(nearest < ctx.f1.f64))
            nearest = ctx.f1.f64;
    }
    return float(nearest);
})

#endif
