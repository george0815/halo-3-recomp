// Lists that the game's tags use for fights: kinds of damage, what a death is reported as, and how much a character of the AI is in a fight.
// The names are the tags' own words for these numbers; the comments say what we have seen the game do with them.
#pragma once

#include <cstdint>

namespace h3::native::damage_kinds
{
    // What sort of damage it is: 2 bytes at +18 of the tag of a damage ("jpt!")
    enum : int32_t
    {
        kNone = 0,
        kFalling = 1,
        kBullet = 2,
        kGrenade = 3,
        kExplosive = 4,
        kSniper = 5,
        kMelee = 6,
        kFlame = 7,
        kMountedWeapon = 8,
        kVehicle = 9,  // run over
        kPlasma = 10,
        kNeedle = 11,
        kShotgun = 12,
    };
}  // namespace h3::native::damage_kinds

namespace h3::native::combat_status
{
    // How much a character of the AI is in a fight: 2 bytes at +770 of its record. The more it knows about an enemy, the higher. Scripts
    // ask for it with ai_combat_status
    enum : int32_t
    {
        kAsleep = 0,
        kIdle = 1,
        kAlert = 2,
        kActive = 3,       // it fights or looks for somebody
        kUninspected = 4,  // something was there, and nobody has looked yet
        kDefinite = 5,
        kCertain = 6,      // it knows where an enemy is
        kVisible = 7,      // it sees one
        kClearShot = 8,    // nothing is in the way between them ("clear los")
        kDangerous = 9,    // and that one can hurt it
    };
}  // namespace h3::native::combat_status
