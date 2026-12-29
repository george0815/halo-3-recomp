// What kind of weapon a weapon is, for the few rules that only count for one of them. 2 bytes at +1030 of the weapon's tag.
// (tools/re/tag_values.py <map> weap 1030 s lists all weapons of a map with their kind)
#pragma once

#include <cstdint>

namespace h3::native::weapon_kinds
{
    enum : uint32_t
    {
        kOther = 0,           // most weapons: no rules of their own
        kShotgun = 1,         // is loaded one shot after the other; shooting ends that
        kNeedler = 2,
        kPlasmaPistol = 3,    // its second trigger charges it
        kPlasmaRifle = 4,
        kRocketLauncher = 5,
        kEnergySword = 6,
        kSpartanLaser = 7,    // charges as long as the trigger is held; may get hot while it shoots
    };
}
