// The game's own names for parts of models ("markers"), animations, and the values that objects give to effects and sounds.
//
// The game compares numbers in place of texts ("string ids"): each name has a number, which is its place in a list that every map file
// contains. The names here are the original ones. Only those that the native code needs are listed.
//
// Two that are easy to mix up when an animation is looked for by its name (way of standing, class of weapon, weapon, action):
//   kCurrent   what the character has or does just now
//   kAny       the entry that fits everything

#pragma once

#include <cstdint>

namespace h3::native::names
{
    inline constexpr uint32_t kIdle = 12;
    inline constexpr uint32_t kMoveFront = 21;
    inline constexpr uint32_t kMoveRight = 24;
    inline constexpr uint32_t kAirborne = 31;
    inline constexpr uint32_t kLandHard = 33;
    inline constexpr uint32_t kReady = 38;
    inline constexpr uint32_t kBerserk = 51;
    inline constexpr uint32_t kEvadeLeft = 54;
    inline constexpr uint32_t kEvadeBack = 57;
    inline constexpr uint32_t kLeapAirborne = 77;
    inline constexpr uint32_t kAirborneDead = 79;
    inline constexpr uint32_t kEnter = 84;
    inline constexpr uint32_t kExit = 85;
    inline constexpr uint32_t kLLiftAim = 90;
    inline constexpr uint32_t kRLiftAim = 91;
    inline constexpr uint32_t kOpening = 96;
    inline constexpr uint32_t kClosing = 97;
    inline constexpr uint32_t kOverlays = 101;
    inline constexpr uint32_t kAmmunition = 109;
    inline constexpr uint32_t kSteering = 124;
    inline constexpr uint32_t kGroundSpeed = 129;
    inline constexpr uint32_t kPosition = 132;
    inline constexpr uint32_t kPower = 133;
    inline constexpr uint32_t kCombat = 138;
    inline constexpr uint32_t kArmored = 139;
    inline constexpr uint32_t kBubbleshield = 143;
    inline constexpr uint32_t kHead = 157;
    inline constexpr uint32_t kMidpoint = 174;
    inline constexpr uint32_t kHoverThrusters = 175;
    inline constexpr uint32_t kBody = 177;
    inline constexpr uint32_t kChild = 181;
    inline constexpr uint32_t kUserAnimation = 182;
    inline constexpr uint32_t kAiImpulse = 183;
    inline constexpr uint32_t kBoard = 184;
    inline constexpr uint32_t kEjection = 185;
    inline constexpr uint32_t kStunned = 186;
    inline constexpr uint32_t kMasterchief = 197;
    inline constexpr uint32_t kDervish = 198;
    inline constexpr uint32_t kAny = 200;
    inline constexpr uint32_t kPrimaryTrigger = 202;
    inline constexpr uint32_t kFpBodyCam = 204;
    inline constexpr uint32_t kPitchAndTurn = 205;
    inline constexpr uint32_t kCurrent = 226;
    inline constexpr uint32_t kDry = 243;
    inline constexpr uint32_t kCornerCoverLeft = 260;
    inline constexpr uint32_t kCornerCoverRight = 261;
    inline constexpr uint32_t kCornerOpenLeft = 272;
    inline constexpr uint32_t kCornerOpenRight = 273;
    inline constexpr uint32_t kPressAToJoin = 280;
    inline constexpr uint32_t kHintVaultStep = 451;
    inline constexpr uint32_t kHintVaultCrouch = 452;
    inline constexpr uint32_t kHintMountStep = 453;
    inline constexpr uint32_t kHintMountCrouch = 454;
    inline constexpr uint32_t kHintMountStand = 455;
    inline constexpr uint32_t kHintHoistCrouch = 456;
    inline constexpr uint32_t kHintHoistStand = 457;
    inline constexpr uint32_t kFlight = 476;
    inline constexpr uint32_t kCombatStatus = 482;
    inline constexpr uint32_t kDual = 486;
    inline constexpr uint32_t kConstantOverlay = 491;
    inline constexpr uint32_t kChangeInPower = 504;
    inline constexpr uint32_t kChangeInPosition = 505;
    inline constexpr uint32_t kLocked = 506;
    inline constexpr uint32_t kDelay = 507;
    inline constexpr uint32_t kAge = 529;
    inline constexpr uint32_t kDeath = 530;
    inline constexpr uint32_t kJump = 540;
    inline constexpr uint32_t kBoost = 541;
    inline constexpr uint32_t kWingtipContrail = 554;
    inline constexpr uint32_t kThrust = 555;
    inline constexpr uint32_t kHover = 556;
    inline constexpr uint32_t kEngineRpm = 558;
    inline constexpr uint32_t kMeanAntigrav = 560;
    inline constexpr uint32_t kFlyingSpeed = 570;
    inline constexpr uint32_t kEnginePower = 571;
    inline constexpr uint32_t kLoop = 581;
    inline constexpr uint32_t kMeleeBack = 599;
    inline constexpr uint32_t kGroundSpeedRear = 614;
    inline constexpr uint32_t kEmitting = 659;
    inline constexpr uint32_t kTitle = 669;
    inline constexpr uint32_t kPlayerName = 686;
    inline constexpr uint32_t kLeapLand = 712;
    inline constexpr uint32_t kHintCornerLeft = 723;
    inline constexpr uint32_t kHintCornerRight = 724;
    inline constexpr uint32_t kHintBunker = 725;
    inline constexpr uint32_t kBunkerCover = 726;
    inline constexpr uint32_t kBunkerOpen = 727;
    inline constexpr uint32_t kAntiGravityStrength = 764;
    inline constexpr uint32_t kAntiGravityEnginePosition = 765;
    inline constexpr uint32_t kBuckle = 845;
    inline constexpr uint32_t kSurge = 873;
    inline constexpr uint32_t kPhase = 874;
    inline constexpr uint32_t kAim = 972;
    inline constexpr uint32_t kAirborneArc = 988;
    inline constexpr uint32_t kShooting = 1185;
    inline constexpr uint32_t kGearPosition = 1187;
    inline constexpr uint32_t kExitAndDetach = 1190;

    // The names for the menus are counted on their own, in "set 1" (bit 16). Entry n of that set is number n + 1207 in the map file's list.
    inline constexpr uint32_t kSet1 = 0x10000;
    inline constexpr uint32_t kHeaderTheater = kSet1 | 690;
    inline constexpr uint32_t kStartTheater = kSet1 | 699;
    inline constexpr uint32_t kOptionsLeaderTheater = kSet1 | 707;
    inline constexpr uint32_t kOptionsMemberTheater = kSet1 | 712;
    inline constexpr uint32_t kLookingForPlayer = kSet1 | 962;
    inline constexpr uint32_t kPlayerFound = kSet1 | 965;
    inline constexpr uint32_t kServiceTag = kSet1 | 973;
}
