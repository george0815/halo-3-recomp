// What the definition of a piece of equipment (bubble shield, power drain, ...) says about it.
//
// These functions read the definition ("tag") from the copy that this project has unpacked into C++ structures, so its
// fields have names. When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "objects/object_access.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kEquipmentGroup = 0x65716970;  // 'eqip'
}

// Gives what kind of equipment a definition is for: 0 super shield, 1 powerup, ... 8 regenerator ("tree of life").
//   In:  r3 the definition; r4 0 for the first kind it has, 1 for the second...
//   Out: r3 = the kind, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820E5898, equipment_definition_get_type, {
    const host::equipment* equipment = h3::native::tags::TagPartBySlot<host::equipment>(ctx.r3.u32 & 0xFFFF, kEquipmentGroup);
    if (!equipment)
        return std::nullopt;
    // Each kind has its own list in the definition; the ones it isn't are empty
    const int32_t counts[] = {
        equipment->super_shield.storedCount,
        equipment->multiplayer_powerup.storedCount,
        equipment->spawner.storedCount,
        equipment->proximity_mine.storedCount,
        equipment->motion_tracker_noise.storedCount,
        equipment->showme.storedCount,
        equipment->invisibility_mode.storedCount,
        equipment->invincibility_mode.storedCount,
        equipment->tree_of_life.storedCount,
    };
    int32_t wanted = int32_t(ctx.r4.u32);  // compared as the full register, like the original
    int32_t found = 0;
    for (uint32_t type = 0; type < std::size(counts); type++)
    {
        // Not this kind
        if (counts[type] == 0)
            continue;
        if (found == wanted)
            return type;
        found++;
    }
    return 0xFFFFFFFFu;
})

// Gives how often a piece of equipment can still be used.
//   In:  r3 equipment
//   Out: r3 = how often, or NONE when there is no limit
// (name unconfirmed)
H3_REPLACE_INT(820E5580, equipment_get_remaining_charges, {
    namespace objects = h3::native::objects;
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t definition = objects::Load32(data);
    // Our own copy of its tag says how often it can be used in all. Without it the original decides
    const host::equipment* equipment = h3::native::tags::TagPartBySlot<host::equipment>(definition & 0xFFFF, kEquipmentGroup);
    if (!equipment)
        return std::nullopt;
    int32_t charges = equipment->charges;
    // -1 stands for "no limit"
    if (charges == -1)
        return 0xFFFFFFFFu;
    // What was used already is counted in the object itself
    constexpr uint32_t kEquipmentChargesUsed = 380;
    return uint32_t(charges - int32_t(uint8_t(h3::GuestRef<uint8_t>(data + kEquipmentChargesUsed))));
})

#endif
