// Getting ready to draw a model.
//
// This function reads the definitions ("tags") from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, it lets the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "memory.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kNone = 0xFFFFFFFF;
}

// Counts how many node matrices are needed to draw a model. The graphics chip can only take so many at once; so large
// models have a list for each piece, with only the nodes that this piece uses.
//   In:  r3 model; r5 for each region which piece is drawn (one byte each), 255 for none
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(8215AD58, render_model_count_permutation_nodes, {
    constexpr uint16_t kHasNodeMaps = 1u << 2;
    if (ctx.r3.u32 == kNone)
        return std::nullopt;
    const auto* tag = h3::native::tags::TagBySlotOf<host::render_model_tag>(ctx.r3.u32 & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& model = tag->render_model;
    // Without such lists: all nodes
    uint32_t count = (model.flags & kHasNodeMaps) ? 1u : uint32_t(model.nodes.storedCount);
    const auto& nodeMaps = model.render_geometry.per_mesh_node_map;
    if (nodeMaps.storedCount <= 0)
        return count;
    int32_t regions = model.regions.storedCount;
    for (int32_t i = 0; i < regions; i++)
    {
        // With them: add up those of all pieces that are drawn
        uint8_t mesh = h3::GuestRef<uint8_t>(ctx.r5.u32 + uint32_t(i));
        if (mesh == 255)
            continue;
        if (mesh >= nodeMaps.count)
            return std::nullopt;  // the original doesn't range-check it
        count += uint32_t(nodeMaps[mesh].node_map.storedCount);
    }
    return count;
})

#endif
