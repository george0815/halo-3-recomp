// What a unit (a character, a vehicle, a creature) can do with its body. The game calls this part of a unit its "motor".
//
// There are three layers:
//   state   what the body is doing as a whole: on the ground, in the air, dead, in a seat .. A unit is always in exactly one
//   task    one thing that it does while it is in that state: jump, throw a grenade, die. Each state has a list of what is possible in it;
//           a dead character can't jump
//   action  what the player, the AI or the network asks for: "throw a grenade", "put the weapon away". It checks whether that is
//           possible now, and then hands a task to the state
//
// So a jump goes like this: the player presses the button > action jump > task biped_ground_jump > the state changes to airborne.
//
// Where the numbers are:
//   unit data +358  where the motor's part of the data is; its first word is the state
//   unit data +354  where the four slots are, 28 bytes each, for what the unit does at the moment:
//                   {+0 task, +4 action, +8 the state it began in, +12 it is being stopped, +24 which channels, +26 in use}
//   a wish          what an action hands over: {+0 there is one, +1 at once, +4 task, +8 action, then what the task needs}
//
// The functions are called by these names in our code:
//   motor_<state>_enter         the state begins              motor_<state>_leave        it is over
//   motor_<state>_move          each tick: moves the body     motor_<state>_choose_next  the state that follows, or -1 to stay
//   motor_<state>_is_airborne   whether it counts as being in the air
//   motor_task_<name>_begin     0 it can't, 1 done, 2 it goes on for a while
//   motor_task_<name>_update    each tick; 0 when it is over  motor_task_<name>_key      its animation has got to the important moment
//   motor_task_<name>_interrupted  something else takes over  motor_task_<name>_ended    its animation is over
//   action_<name>_..            the same words for the actions
//
// The names of the tasks and actions come from lists in the game itself; tools/re/name_tables.py --motor prints them with the functions of
// each. The names of the states are ours, after the names of their tasks.

#pragma once

#include <cstdint>

namespace h3::native
{
    namespace motor_states
    {
        enum : uint32_t
        {
            kGround = 0,          // walks, runs, stands
            kAirborne = 1,        // jumps or falls
            kDead = 2,            // a limp body in the physics; also one that is only stunned
            kSeated = 3,          // in the seat of a vehicle or a turret
            kFlying = 4,          // a biped with wings (drones)
            kPerch = 5,           // a drone that sits on a wall
            kBunker = 6,          // stays behind cover
            kClimb = 7,           // on a wall or a ceiling (flood)
            kLeap = 8,            // a long jump, of the flood or a brute
            kExternal = 9,        // something else decides how its body lies
            kVehicle = 10,        // every vehicle
            kCustomAnimation = 11, // plays one animation that was asked for, and nothing else
            kState12 = 12,        // has no tasks; what it is isn't known
            kCreatureGround = 13, // a creature (infection form) on the ground
            kCreatureAirborne = 14, // and in the air
            kGiant = 15,          // a Scarab
        };
    }

    // Several have the same number: they are in the lists of different states
    namespace motor_tasks
    {
        enum : uint32_t
        {
            kBipedGroundJump = 1, kBipedStun = 2, kBipedAccelerate = 3, kBipedAirborneDash = 4, kBipedGroundDash = 4,
            kBipedRelaxationPoseRebuild = 5, kBipedHandleSimulationWarp = 6, kBipedDeadForceAirborne = 7,
            kBipedForceAirborne = 7, kBipedDeadForceRelaxationState = 8, kBipedForceHeavy = 9, kBipedVehicleBoard = 10,
            kBipedVehicleEjection = 11, kBipedGroundTakeoffSubmit = 12, kBipedPerchTakeoff = 12, kBipedPerch = 13,
            kBipedFlyingLand = 14, kBipedGroundLand = 14, kBipedPerchAttach = 15, kBipedPerchDetach = 16, kBipedBunkerOpen = 17,
            kBipedBunkerClose = 18, kBipedBunkerCloseSubmit = 18, kMelee = 19, kBipedDeadResurrect = 20,
            kBipedGroundGetInfected = 21, kCreatureGroundInfect = 22, kVehicleOpen = 23, kVehicleClose = 24, kVehicleFlip = 25,
            kUnitEnter = 26, kWeaponAnimation = 27, kWeaponStow = 28, kWeaponDraw = 29, kGrenade = 30, kVehicleGrenade = 30,
            kEquipment = 31, kBipedVehicleExit = 32, kPostureExit = 32, kBipedClimbingPing = 33, kBipedPosturePing = 33,
            kGiantFakePing = 33, kPing = 33, kUnitCustomAnimationDeathPing = 33, kUnitDie = 34, kBipedAnimation = 35,
            kBipedGroundAnimation = 35, kBipedPostureAnimation = 35, kVehicleAnimation = 35, kExternalBipedPosture = 36,
            kBipedGroundTransientPosture = 37, kBipedGroundHoist = 38, kUnitCustomAnimationPlayAnimation = 39,
            kUnitCustomAnimationStopAnimation = 40, kBipedLeapAnticipation = 41, kBipedLeap = 42, kBipedLeapLanding = 43,
            kVehicleSurge = 44, kUnitPhase = 45,
        };
    }

    // Each has a priority (in the list at 0x8273CD88, next to its name: 25 for the death ping, 2 for the recoil of a weapon). What the unit
    // does at the moment gives way to an action with a higher one; with the same one it depends on two flags beside it
    namespace actions
    {
        enum : uint32_t
        {
            kDeathPing = 0, kCustomAnimation = 1, kStopCustomAnimation = 2, kGetInfected = 3, kHostileMorph = 4, kResurrect = 5,
            kHardPing = 6, kPing = 7, kMorph = 8, kMorphArrival = 9, kInfect = 10, kPosture = 11, kPostureExit = 12,
            kVehicleExit = 13, kVehicleExitAndDetach = 14, kVehicleEjection = 15, kVehicleBoard = 16, kVehicleEnter = 17,
            kOpen = 18, kClose = 19, kVehicleExitImmediate = 20, kVehicleFlip = 21, kClimbAttach = 22, kClimbDetach = 23,
            kWallLean = 24, kWallLeanOpen = 25, kToken = 26, kTakeoff = 27, kPerch = 28, kPerchJump = 29, kLand = 30, kJump = 31,
            kLeapAnticipation = 32, kLeap = 33, kLeapRecovery = 34, kEmitAi = 35, kBerserk = 36, kFlurry = 37,
            kDeployTurret = 38, kSmash = 39, kVault = 40, kHoist = 41, kAiImpulse = 42, kMeleeAi = 43, kWeaponPickup = 44,
            kWeaponTrade = 45, kPrimaryWeaponDrop = 46, kSecondaryWeaponDrop = 47, kSurge = 48, kPhase = 49, kStow = 50,
            kDraw = 51, kInfectionSpew = 52, kKamikaze = 53, kPrimaryWeaponSwitch = 54, kSecondaryWeaponSwitch = 55,
            kGrenade = 56, kEquipment = 57, kEquipmentPickup = 58, kEquipmentDrop = 59, kMeleePlayer = 60,
            kPrimaryWeaponPrimaryReload = 61, kPrimaryWeaponSecondaryReload = 62, kSecondaryWeaponPrimaryReload = 63,
            kSecondaryWeaponSecondaryReload = 64, kSoftPing = 65, kPrimaryWeaponPrimaryRecoil = 66,
            kPrimaryWeaponSecondaryRecoil = 67, kPrimaryWeaponPrimaryChamber = 68, kPrimaryWeaponSecondaryChamber = 69,
            kPrimaryWeaponPrimaryCharged = 70, kPrimaryWeaponSecondaryCharged = 71, kSecondaryWeaponPrimaryRecoil = 72,
            kSecondaryWeaponSecondaryRecoil = 73, kSecondaryWeaponPrimaryChamber = 74, kSecondaryWeaponSecondaryChamber = 75,
            kSecondaryWeaponPrimaryCharged = 76, kSecondaryWeaponSecondaryCharged = 77, kPrimaryWeaponOverheatEnter = 78,
            kPrimaryWeaponOverheatLoop = 79, kPrimaryWeaponOverheatExit = 80, kSecondaryWeaponOverheatEnter = 81,
            kSecondaryWeaponOverheatLoop = 82, kSecondaryWeaponOverheatExit = 83,
        };
    }
}
