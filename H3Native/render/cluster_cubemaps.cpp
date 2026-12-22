// Reflections. A cubemap is six pictures of a room, in all directions; shiny things show it.
//
// This function reads the definitions ("tags") from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, it lets the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
}

// Gives which cubemap belongs to a room.
//   In:  r3 room: part of the level (upper byte) and room (lower byte)
//   Out: r3 = number of the cubemap, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82175F40, cluster_get_cubemap_bitmap_index, {
    int32_t bspIndex = int8_t(ctx.r3.u32 >> 8);
    uint32_t clusterIndex = ctx.r3.u32 & 0xFF;
    if (bspIndex == -1)
        return 0xFFFFFFFFu;
    const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
    if (!scenario || bspIndex < 0 || bspIndex >= scenario->scenario.structure_bsps.count)
        return std::nullopt;
    // From the level to its part, and to the room in it
    uint32_t datum = scenario->scenario.structure_bsps[bspIndex].structure_bsp.datum;
    const auto* bsp = h3::native::tags::TagBySlotOf<host::scenario_structure_bsp_tag>(datum & 0xFFFF);
    if (!bsp)
        return std::nullopt;
    const auto& clusters = bsp->scenario_structure_bsp.clusters;
    if (int32_t(clusterIndex) >= clusters.count)
        return std::nullopt;
    // If there are several, the first one
    const auto& cubemaps = clusters[clusterIndex].cluster_cubemaps;
    if (cubemaps.storedCount <= 0)
        return 0xFFFFFFFFu;
    if (cubemaps.count <= 0)
        return std::nullopt;
    return uint32_t(int32_t(cubemaps[0].cubemap_bitmap_index));
})

#endif
