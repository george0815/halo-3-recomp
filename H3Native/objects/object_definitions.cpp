// Lookups in the definitions of objects and models.
//
// These functions read the definitions ("tags") from the copy that this project has unpacked into C++ structures, so
// their fields have names. Every kind of object's definition begins with the same part, 'obje'. When our copy can't
// answer (something is missing), they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "objects/object_access.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kObjectGroup = 0x6F626A65;  // 'obje'
}

// Gives what can be damaged about an object, from its model's definition.
//   In:  r3 object, or NONE
//   Out: r3 = the first element's address, or 0 without any
// (name unconfirmed)
H3_REPLACE_INT(820DE6A0, object_get_damage_info, {
    uint32_t object = ctx.r3.u32;
    if (object == h3::native::objects::kNone)
        return 0u;
    // Every object knows its definition; the lower 16 bits are its place in the table
    uint32_t definition = h3::native::objects::ObjectDefinition(ctx, object);
    const auto* part = h3::native::tags::TagPartBySlot<host::object_struct_definition>(definition & 0xFFFF, kObjectGroup);
    if (!part)
        return std::nullopt;
    uint32_t model = part->model.datum;
    // It has no model
    if (model == host::kNone)
        return 0u;
    const host::model_tag* tag = h3::native::tags::TagBySlotOf<host::model_tag>(model & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& damage = tag->model.new_damage_info;
    return damage.storedCount > 0 ? damage.address : 0u;  // signed, like the original
})

// Finds a bone of a model by its name.
//   In:  r3 model, or NONE; r4 the name (a string id)
//   Out: r3 = the bone's number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82263870, model_find_node, {
    uint32_t model = ctx.r3.u32;
    if (model == h3::native::objects::kNone)
        return 0xFFFFFFFFu;
    // Our own copy of the model's tag. If there is none, the original looks for it in the game's memory
    const host::model_tag* tag = h3::native::tags::TagBySlotOf<host::model_tag>(model & 0xFFFF);
    if (!tag)
        return std::nullopt;
    // All its bones, with their names
    const auto& nodes = tag->model.runtime_nodes;
    if (nodes.storedCount <= 0)
        return 0xFFFFFFFFu;
    // Our copy doesn't have them all
    if (nodes.storedCount > nodes.count)
        return std::nullopt;
    // Compare the names, which are numbers, one after the other
    for (int32_t i = 0; i < nodes.count; i++)
        if (nodes[i].name == ctx.r4.u32)
            return uint32_t(i);
    return 0xFFFFFFFFu;
})

// Finds a marker (a named place on a model, such as the end of a gun's barrel) by its name.
//   In:  r3 render model, or NONE; r4 the name (a string id)
//   Out: r3 = the marker group's number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8209CFF8, render_model_find_marker_group, {
    uint32_t model = ctx.r3.u32;
    uint32_t name = ctx.r4.u32;
    // No model or no name: nothing to find
    if (model == h3::native::objects::kNone || name == 0xFFFFFFFFu || name == 0)
        return 0xFFFFFFFFu;
    // The model's groups of markers. A marker is a place on a model with a name, such as the muzzle of a weapon
    const host::render_model_tag* tag = h3::native::tags::TagBySlotOf<host::render_model_tag>(model & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& groups = tag->render_model.marker_groups;
    if (groups.storedCount <= 0)
        return 0xFFFFFFFFu;
    // Our copy doesn't have them all
    if (groups.storedCount > groups.count)
        return std::nullopt;
    for (int32_t i = 0; i < groups.storedCount; i++)
        if (groups[i].name == name)
            return uint32_t(i);
    return 0xFFFFFFFFu;
})

#endif
