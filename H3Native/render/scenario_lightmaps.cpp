// Light that was worked out when the level was made ("lightmaps"): a picture that says how bright each place is.
//
// These functions read the definitions ("tags") from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game_function.h"
#include "guest_call.h"
#include "replace.h"
#include "tags/tag_cache.h"

H3_GAME_FUNCTION(82141348, scenario_lightmap_get_bsp_data);

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kLightmapBspBytes = 0x1B4;
}

// Gives the lightmap for a part of the level (BSP).
//   In:  r3 lightmaps of the level, or NONE; r4 part of the level
//   Out: r3 = address, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(82141348, scenario_lightmap_get_bsp_data, {
    uint32_t lightmap = ctx.r3.u32;
    if (lightmap == kNone)
        return 0u;
    // The level's lightmaps, from our copy
    const auto* tag = h3::native::tags::TagBySlotOf<host::scenario_lightmap_tag>(lightmap & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& bsps = tag->scenario_lightmap.lightmap_bsp_s;
    if (bsps.storedCount <= 0)
        return 0u;
    // Our copy doesn't have all of them: let the original function handle it
    if (bsps.storedCount > bsps.count)
        return std::nullopt;
    // Each says to which part of the level it belongs: look for the right one, and give its address in the game's
    // memory
    int32_t bsp = int32_t(ctx.r4.u32);
    for (int32_t i = 0; i < bsps.count; i++)
        if (int32_t(bsps[i].bsp_reference_index) == bsp)
            return bsps.address + uint32_t(i) * kLightmapBspBytes;
    return 0u;
})

// Whether a part of the level has a lightmap that fits. If the level was changed afterwards, the light would be
// wrong.
//   In:  r3 level; r4 part of the level
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8215F880, scenario_structure_bsp_lightmap_valid, {
    uint32_t bspIndex = ctx.r4.u32;
    const auto* scenario = h3::native::tags::TagBySlotOf<host::scenario_tag>(ctx.r3.u32 & 0xFFFF);
    if (!scenario)
        return std::nullopt;
    uint32_t lightmap = scenario->scenario.lightmaps.datum;
    if (lightmap == kNone)
        return 0u;
    // Is there one?
    uint32_t entry = h3::native::Call(ctx, base, scenario_lightmap_get_bsp_data, lightmap, bspIndex);
    if (entry == 0)
        return 0u;
    // Find our own copy of the light's definition
    const auto* lightmapTag = h3::native::tags::TagBySlotOf<host::scenario_lightmap_tag>(lightmap & 0xFFFF);
    if (!lightmapTag)
        return std::nullopt;
    // The original gives an address. From that, work out which entry of our copy it is
    const auto& entries = lightmapTag->scenario_lightmap.lightmap_bsp_s;
    uint32_t offset = entry - entries.address;
    if (offset % kLightmapBspBytes != 0 || int32_t(offset / kLightmapBspBytes) >= entries.count)
        return std::nullopt;
    const auto& data = entries[int32_t(offset / kLightmapBspBytes)];
    // And find the part of the level that the light is for
    const auto& bsps = scenario->scenario.structure_bsps;
    int32_t index = int32_t(bspIndex);
    if (index < 0 || index >= bsps.count)
        return std::nullopt;
    const auto* bsp =
        h3::native::tags::TagBySlotOf<host::scenario_structure_bsp_tag>(bsps[index].structure_bsp.datum & 0xFFFF);
    if (!bsp)
        return std::nullopt;
    // Was it made for just this level? The same number (checksum) says so, and as many pieces
    if (data.structure_bsp_import_checksum != bsp->scenario_structure_bsp.import_info_checksum)
        return 0u;
    if (data.imported_geometry.meshes.storedCount != bsp->scenario_structure_bsp.meshes_2.storedCount)
        return 0u;
    // And it needs both of its pictures
    if (data.lightprobe_texture_reference.datum == kNone)
        return 0u;
    return data.dominant_light_intensity_texture_reference.datum != kNone ? 1u : 0u;
})

#endif
