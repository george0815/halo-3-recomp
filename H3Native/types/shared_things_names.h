// The kinds of things and events that the consoles of a match tell each other, with the game's own names.
//
// Each console holds a list of shared things (the players, the characters, the vehicles, the rules of the game ..). The host tells the others
// what has changed about each of them. What happens in a moment, such as a shot, is not a thing but an event: it is told once and then
// forgotten. Each kind has an object of functions: +4 the function that gives its name, +8 how many bytes its values take, and those that
// compare, write and read the values. simulation_type_collection_fill (823D3608) makes the list of all of them.

#pragma once

#include <cstdint>

namespace h3::native::shared_things
{
    enum Kind : uint32_t
    {
        // The rules of the game, one for each kind of game
        kSlayerGlobals = 0,
        kCtfGlobals = 1,
        kAssaultGlobals = 2,
        kOddballGlobals = 3,
        kKingGlobals = 4,
        kTerritoriesGlobals = 5,
        kJuggernautGlobals = 6,
        kSandboxGlobals = 7,  // Forge
        kInfectionGlobals = 8,
        kVipGlobals = 9,
        kGamePlayer = 10,             // a player: their team, whether they live ..
        kStatistics = 11,             // the points ("statborg")
        kBreakableSurfaceGroup = 12,  // the panes of glass on the map
        kMapVariant = 13,             // the changed map
        kUnit = 14,                   // a character
        kItem = 15,
        kGeneric = 16,  // things without anything special, such as crates
        kGenericGarbage = 17,
        kVehicle = 18,
        kProjectile = 19,
        kWeapon = 20,
        kDevice = 21,  // doors, lifts and switches
        kCount = 22,
    };
}

namespace h3::native::shared_events
{
    enum Kind : uint32_t
    {
        kDamageAftermath = 0,
        kDamageSectionResponse = 1,
        kBreakableSurfaceDamage = 2,
        kProjectileAttached = 3,
        kProjectileEffect = 4,
        kProjectileImpactEffect = 5,
        kProjectileObjectImpactEffect = 6,
        kGameEngine = 7,
        kUnitBoardVehicle = 8,
        kUnitPickup = 9,
        kWeaponEffect = 10,
        kWeaponEmptyClick = 11,
        kUnitExitVehicle = 12,
        kWeaponFire = 13,
        kWeaponReload = 14,
        kUnitThrowInitiate = 15,
        kUnitMeleeInitiate = 16,
        kWeaponPickup = 17,
        kWeaponPutAway = 18,
        kWeaponDrop = 19,
        kVehicleFlip = 20,
        kVehicleTrick = 21,
        kDeviceTouch = 22,
        kUnitThrowRelease = 23,
        kUnitMeleeDamage = 24,
        kUnitMeleeClang = 25,
        kUnitEnterVehicle = 26,
        kGameEngineRequestBootPlayer = 27,
        kPlayerRespawnRequest = 28,
        kUnitEquipmentUse = 29,
        kUnitEquipmentPickup = 30,
        kProjectileSupercombineRequest = 31,
        kObjectRefresh = 32,
        kPlayerEditorRequest = 33,
        kCount = 34,
    };
}
