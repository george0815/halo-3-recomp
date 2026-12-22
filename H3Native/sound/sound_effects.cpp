// Lookups in the collections of sound effects ('sfx+'), which belong to dialogue: a radio voice, for example.
//
// These functions read the definitions ("tags") from the copy that this project has unpacked into C++ structures. When
// our copy can't answer (something is missing), they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kNone = 0xFFFFFFFF;
}

// Finds a sound effect in a collection by its name.
//   In:  r3 the collection, or NONE; r4 the name (a string id)
//   Out: r3 = the effect's number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82287A70, sound_effect_collection_find, {
    uint32_t collection = ctx.r3.u32;
    if (collection == kNone)
        return kNone;
    // The lower 16 bits of a definition's handle are its place in the table
    const auto* tag = h3::native::tags::TagBySlotOf<host::sound_effect_collection_tag>(collection & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& effects = tag->sound_effect_collection.sound_effects;
    if (effects.storedCount <= 0)
        return kNone;
    // Our copy doesn't have them all
    if (effects.storedCount > effects.count)
        return std::nullopt;
    for (int32_t i = 0; i < effects.count; i++)
        if (effects[i].name == ctx.r4.u32)
            return uint32_t(i);
    return kNone;
})

#endif
