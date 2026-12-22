// Zone sets: which parts of a level (BSPs) are loaded together. A campaign level is too large to be in memory at once.
//
// This function reads the definitions (“tags”) from the copy that this project has unpacked into C++ structures, not from
// the game's own memory. When our copy can't answer, it lets the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "objects/object_access.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kNone = 0xFFFFFFFF;
    // Globals: the loaded scenario's datum (g_scenario_datum) and the active zone set's index next to it.
    constexpr uint32_t kScenarioDatum = 0x8274B794;  // number of the level's file in the tag table
    constexpr uint32_t kZoneSetIndex = 0x8274B79C;  // which set of the level's parts is loaded
}

// Gives the name of the zone set that is loaded now.
//   In:  nothing
//   Out: r3 = the name (a string id), or 0 when no level is loaded
// (name unconfirmed)
H3_REPLACE_INT(82198F78, scenario_get_current_zone_set_name, {
    uint32_t scenario = h3::native::objects::Load32(kScenarioDatum);
    if (scenario == kNone)
        return 0u;
    const host::scenario_tag* tag = h3::native::tags::TagBySlotOf<host::scenario_tag>(scenario & 0xFFFF);
    if (!tag)
        return std::nullopt;
    // Which one is it, and does the level have so many?
    int32_t index = int32_t(h3::native::objects::Load32(kZoneSetIndex));
    const auto& zoneSets = tag->scenario.zone_sets;
    if (index < 0 || index >= zoneSets.storedCount)
        return 0u;
    // Our copy doesn't have them all
    if (index >= zoneSets.count)
        return std::nullopt;
    return zoneSets[index].name;
})

#endif
