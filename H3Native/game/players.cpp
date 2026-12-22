// What a player carries.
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
    namespace objects = h3::native::objects;
    constexpr uint32_t kWeaponGroup = 0x77656170;  // 'weap'
}

// Finds a thing that counts as a weapon in multiplayer games (flag, ball, bomb), if the player carries it.
//   In:  r3 player; r4 kind
//   Out: r3 = the weapon, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82250188, player_find_weapon_of_type, {
    // Are they alive?
    uint32_t unit = objects::Load32(objects::PlayerAddress(ctx, ctx.r3.u32) + objects::kPlayerUnit);
    if (unit == objects::kNone)
        return objects::kNone;
    // Look through all they carry
    uint32_t weapons = objects::ObjectData(ctx, unit) + objects::kUnitWeapons;
    int32_t type = int32_t(ctx.r4.u32);  // compared as the full register, like the original
    for (uint32_t slot = 0; slot < objects::kUnitWeaponSlots; slot++)
    {
        // A player has four places for weapons, and some can be empty
        uint32_t weapon = objects::Load32(weapons + slot * 4);
        if (weapon == objects::kNone)
            continue;
        uint32_t definition = objects::ObjectDefinition(ctx, weapon);
        // The weapon's definition says what it is in multiplayer (the flag, the bomb, ...)
        const auto* part = h3::native::tags::TagPartBySlot<host::weapon>(definition & 0xFFFF, kWeaponGroup);
        if (!part)
            return std::nullopt;
        if (int32_t(part->multiplayer_weapon_type) == type)
            return weapon;
    }
    return objects::kNone;
})

#endif
