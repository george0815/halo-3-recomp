// The lists behind the menus ("datasources", 'dsrc'), such as the choices of a setting.
//
// The function reads the definition ("tag") from the copy that this project has unpacked into C++ structures.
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

// Gives how many entries a list has. The menu code calls it through the C++ object's table of functions.
//   In:  r3 datasource {+268 its definition}
//   Out: r3 = how many, 0 without a definition
// (name unconfirmed)
H3_REPLACE_INT(824A1198, gui_tag_datasource_get_element_count, {
    constexpr uint32_t kDatasourceDatum = 268;
    uint32_t datum = h3::GuestRef<uint32_t>(ctx.r3.u32 + kDatasourceDatum);
    if (datum == kNone)
        return 0u;
    // No such definition: let the original function handle it
    if (!h3::native::tags::TagSlotAddress(datum & 0xFFFF))
        return std::nullopt;  // the original returns 0 for an empty slot; past the table it reads garbage
    const auto* tag = h3::native::tags::TagBySlotOf<host::gui_datasource_definition_tag>(datum & 0xFFFF);
    if (!tag)
        return std::nullopt;
    return uint32_t(tag->gui_datasource_definition.elements.storedCount);
})

#endif
