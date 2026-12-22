// Our own copies of the loaded level's definitions ("tags").
//
// A definition says what something is like: how fast a grenade flies, how much a Grunt can take. The game has them
// in its memory, with the bytes in the console's order. Here all of them are turned into C++ structures, so that
// our code can simply write weapon->magazines[0]. The game's own code still uses its copy; ours is made from that,
// so both say the same.
//
// All copies are made when a level is loaded (that takes about 25 ms) and dropped when it is over.
//
// Some values in the definitions are changed by the game while it runs. Our copies don't notice! So only take
// values from here that always stay the same. H3_CHECK_TAGS=1 says which bytes have changed some time after
// loading.

#pragma once

namespace h3::native::tags
{
    // To be called when a level's definitions are loaded, and when they go away. (cache/cache_file_tags.cpp does
    // that; and debug/call_record.cpp after it has loaded a copy of the memory.) Without the generated structures
    // they do nothing
    void OnTagsLoaded();
    void OnTagsUnloaded();
}

#ifdef H3_HAVE_TAG_LAYOUTS

#include "tags/generated/tag_host.h"

#include <cstdint>

namespace h3::native::tags
{
    // Our copy of the definition in this place of the tag table; 0 when there is none, or when we don't know this
    // kind. The handle's salt and the kind aren't checked
    const void* TagBySlot(uint32_t slot);

    // Our copy of a definition, if the handle is still good and it is of the kind T; or else 0
    template <typename T>
    const T* TagGet(uint32_t datum);

    // Our copy of the definition in this place of the tag table, if it is of the kind T; or else 0. The handle's salt
    // isn't checked, for code whose original doesn't do it either
    template <typename T>
    const T* TagBySlotOf(uint32_t slot);

    // The kind of the definition in this place (four letters, like 'bipd'), or 0
    uint32_t SlotGroupTag(uint32_t slot);

    // A part of a definition. Some kinds are built on others: a biped is a unit, and a unit is an object. So a
    // biped's definition has a part for units, and that is what one gets here. 0 when it isn't built on that
    template <typename Part>
    const Part* TagPartBySlot(uint32_t slot, uint32_t partGroup)
    {
        uint32_t group = SlotGroupTag(slot);
        return group ? static_cast<const Part*>(host::TagPart(TagBySlot(slot), group, partGroup)) : nullptr;
    }

    // Only for this file: the kind, if the handle is still good and it is of this kind or built on it; or else
    // 0
    uint32_t CheckedGroup(uint32_t datum, uint32_t group);

    // The code of both from above
    template <typename T>
    const T* TagBySlotOf(uint32_t slot)
    {
        return SlotGroupTag(slot) == T::kGroup ? static_cast<const T*>(TagBySlot(slot)) : nullptr;
    }

    template <typename T>
    const T* TagGet(uint32_t datum)
    {
        if (CheckedGroup(datum, T::kGroup) != T::kGroup)
            return nullptr;
        return static_cast<const T*>(TagBySlot(datum & 0xFFFF));
    }

    // Our copy of the level's definition (the "scenario") and of the game's globals, or 0
    const host::scenario_tag* GlobalScenario();
    const host::globals_tag* GlobalGameGlobals();
    // Where the game's globals are in the game's memory (to change something there), or 0
    uint32_t GlobalGameGlobalsAddress();

    // The loaded tag table: how many places it has, where the data of one is, and a number that changes with each
    // level. For changing definitions where they are
    uint32_t TagSlotCount();
    uint32_t TagSlotAddress(uint32_t slot);
    uint32_t LoadedTagsIdentity();

    // Called once in each picture: for H3_CHECK_TAGS
    void RuntimeChangeReport();
}

#endif
