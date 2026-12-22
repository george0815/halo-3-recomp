// Things that are fixed to an object by its definition: lights, sounds, effects.
//
// This function reads the definitions ("tags") from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, it lets the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "objects/object_access.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kObjectGroup = 0x6F626A65;  // 'obje'
    constexpr uint32_t kNone = 0xFFFFFFFF;
}

// Gives the name of the place on an object where such a thing is.
//   In:  r3 object; r4 which thing
//   Out: r3 = name (a number that stands for it), or NONE
// (name unconfirmed)
H3_REPLACE_INT(8210FF20, object_get_attachment_marker, {
    uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return std::nullopt;
    // What kind of object it is, and the part of its definition that all objects have
    uint32_t definition = h3::native::objects::ObjectDefinition(ctx, object);
    const auto* part = h3::native::tags::TagPartBySlot<host::object_struct_definition>(definition & 0xFFFF, kObjectGroup);
    if (!part)
        return std::nullopt;
    // Which of the things that are attached to it
    int32_t index = int16_t(ctx.r4.u32);
    const auto& attachments = part->attachments;
    if (index < 0 || index >= attachments.storedCount)
        return kNone;
    // Our copy doesn't have this one: let the original function handle it
    if (index >= attachments.count)
        return std::nullopt;
    return attachments[index].marker;
})

#endif
