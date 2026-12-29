// What a thing of a multiplayer map is used for in a match: the byte at +2 of the multiplayer part of an object's tag, and +66 of an object in a
// changed map (map variant). Which number is what comes from the notes of ElDorito (a project for a later version of this engine) and fits what
// the editor's page of settings shows for each kind (object_page_hide_lines, 824DD0B0): the channel only for 9 to 11, a shape only for zones.

#pragma once

#include <cstdint>

namespace h3::native::match_things
{
    inline constexpr uint32_t kOrdinary = 0;
    inline constexpr uint32_t kWeapon = 1;
    inline constexpr uint32_t kGrenade = 2;
    inline constexpr uint32_t kProjectile = 3;
    inline constexpr uint32_t kPowerup = 4;
    inline constexpr uint32_t kEquipment = 5;
    inline constexpr uint32_t kLightLandVehicle = 6;
    inline constexpr uint32_t kHeavyLandVehicle = 7;
    inline constexpr uint32_t kFlyingVehicle = 8;
    inline constexpr uint32_t kTeleporterBothWays = 9;
    inline constexpr uint32_t kTeleporterEntrance = 10;  // "sender"
    inline constexpr uint32_t kTeleporterExit = 11;      // "receiver"
    inline constexpr uint32_t kPlayerSpawnPoint = 12;    // here a player begins
    inline constexpr uint32_t kPlayerRespawnZone = 13;   // near here a player comes back
    inline constexpr uint32_t kOddballSpawnPoint = 14;
    inline constexpr uint32_t kFlagSpawnPoint = 15;
    inline constexpr uint32_t kTargetSpawnPoint = 16;  // of a bomb, for example
    inline constexpr uint32_t kFlagReturnArea = 17;
    inline constexpr uint32_t kHill = 18;
    inline constexpr uint32_t kInfectionSafeArea = 19;
    inline constexpr uint32_t kTerritory = 20;
    inline constexpr uint32_t kVipInfluenceArea = 21;
    inline constexpr uint32_t kVipGoal = 22;
    inline constexpr uint32_t kJuggernautGoal = 23;
}
