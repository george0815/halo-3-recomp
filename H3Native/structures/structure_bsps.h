// The parts of a level.
//
// A level is made of up to 16 parts, each with its own rooms, walls and light ("structure BSP"; a BSP is a way to
// cut a room into halves again and again, to find out quickly where something is). Not all are loaded at the same
// time: the game has a word with a bit for each. The level's definition (the "scenario") has the list of them.

#pragma once

#ifdef H3_HAVE_TAG_LAYOUTS

#include "memory.h"
#include "tags/tag_cache.h"

namespace h3::native::structures
{
    inline constexpr uint32_t kActiveBspMask = 0x828A1ECC;  // u32: bit i = structure BSP i is loaded
    inline constexpr uint32_t kMaxMaskedBsps = 16;

    // Whether this part of the level is loaded
    inline bool BspActive(int32_t index)
    {
        uint32_t mask = h3::GuestRef<uint32_t>(kActiveBspMask);
        return uint32_t(index) < kMaxMaskedBsps && (mask & (1u << index));
    }

    // The definition of a part of the level, from our copy; 0 when the copy can't say
    inline const tags::host::scenario_structure_bsp_tag* ScenarioBsp(int32_t index)
    {
        const tags::host::scenario_tag* scenario = tags::GlobalScenario();
        if (!scenario || index < 0 || index >= scenario->scenario.structure_bsps.count)
            return nullptr;
        uint32_t datum = scenario->scenario.structure_bsps[index].structure_bsp.datum;
        return tags::TagBySlotOf<tags::host::scenario_structure_bsp_tag>(datum & 0xFFFF);
    }
}

#endif
