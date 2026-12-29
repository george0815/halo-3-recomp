// What the characters of the AI can do: the game's own names and numbers for its "behaviors".
//
// A character does several things at once, one inside of the other: root > combat > fight, for example. There are three kinds:
//   group     has a list of others and chooses one of them
//   behavior  does the work itself: it is the last one in such a row
//   impulse   is only a question ("does it want to throw a grenade now?"). If the answer is yes, a behavior begins
//
// The functions of a behavior are called behavior_<name>_<part> in our code:
//   wants   how important it is to the character now, 0 = not at all
//   begin   it has just been chosen
//   check   each tick: does it go on, is it over, or does another one follow?
//   decide  what to do next: where to go, for example
//   act     each tick: where to look, whether to shoot
//   end     it is over
// An impulse has only one, called impulse_<name>.
//
// The names come from a list in the game itself; tools/re/name_tables.py prints it, with the functions of each.

#pragma once

#include <cstdint>

namespace h3::native::behaviors
{
    // The answers of behavior_<name>_check. Any other number is the behavior that follows
    inline constexpr uint32_t kGoOn = 0xFFFFFFFE;    // it goes on
    inline constexpr uint32_t kIsOver = 0xFFFFFFFF;  // it is over

    // General
    inline constexpr uint32_t kRoot = 1;
    inline constexpr uint32_t kNull = 2;
    inline constexpr uint32_t kNullDiscrete = 3;
    inline constexpr uint32_t kObey = 4;
    inline constexpr uint32_t kGuard = 5;
    inline constexpr uint32_t kFollowBehavior = 6;
    inline constexpr uint32_t kReady = 7;
    inline constexpr uint32_t kSmashObstacle = 8;
    inline constexpr uint32_t kDestroyObstacle = 9;
    inline constexpr uint32_t kPerch = 10;
    inline constexpr uint32_t kCoverFriend = 11;
    inline constexpr uint32_t kBlindPanic = 12;
    inline constexpr uint32_t kCombat = 13;

    // Broken
    inline constexpr uint32_t kBrokenBehavior = 15;
    inline constexpr uint32_t kHuddleImpulse = 16;
    inline constexpr uint32_t kHuddleBehavior = 17;
    inline constexpr uint32_t kKamikazeBehavior = 18;
    inline constexpr uint32_t kBrokenKamikazeImpulse = 19;
    inline constexpr uint32_t kBrokenBerserkImpulse = 20;
    inline constexpr uint32_t kBrokenFleeImpulse = 21;
    inline constexpr uint32_t kBrokenScatterImpulse = 22;

    // Engage
    inline constexpr uint32_t kEquipment = 24;
    inline constexpr uint32_t kEngage = 25;
    inline constexpr uint32_t kFight = 26;
    inline constexpr uint32_t kMeleeCharge = 27;
    inline constexpr uint32_t kMeleeLeapingCharge = 28;
    inline constexpr uint32_t kSurprise = 29;
    inline constexpr uint32_t kGrenadeImpulse = 30;
    inline constexpr uint32_t kAntiVehicleGrenade = 31;
    inline constexpr uint32_t kStalk = 32;
    inline constexpr uint32_t kFlank = 33;
    inline constexpr uint32_t kBerserkWanderImpulse = 34;
    inline constexpr uint32_t kStalkerCamoControl = 35;
    inline constexpr uint32_t kLeaderAbandonedBerserk = 36;
    inline constexpr uint32_t kUnassailableGrenadeImpulse = 37;
    inline constexpr uint32_t kPerimeter = 38;
    inline constexpr uint32_t kPerimeterTimeoutMorph = 39;
    inline constexpr uint32_t kPerimeterInfectionSpew = 40;

    // Berserk
    inline constexpr uint32_t kShieldDepletedBerserk = 42;
    inline constexpr uint32_t kLastManBerserk = 43;
    inline constexpr uint32_t kStuckWithGrenadeBerserk = 44;

    // Presearch
    inline constexpr uint32_t kPresearch = 46;
    inline constexpr uint32_t kPresearchUncover = 47;
    inline constexpr uint32_t kDestroyCover = 48;
    inline constexpr uint32_t kSuppressingFire = 49;
    inline constexpr uint32_t kGrenadeUncover = 50;
    inline constexpr uint32_t kLeapOnCover = 51;

    // Leader
    inline constexpr uint32_t kSearchSync = 53;
    inline constexpr uint32_t kEngageSync = 54;

    // Search
    inline constexpr uint32_t kSearch = 56;
    inline constexpr uint32_t kUncover = 57;
    inline constexpr uint32_t kInvestigate = 58;
    inline constexpr uint32_t kPursuitSync = 59;
    inline constexpr uint32_t kPursuit = 60;
    inline constexpr uint32_t kRefreshTarget = 61;
    inline constexpr uint32_t kSenseTarget = 62;
    inline constexpr uint32_t kPostsearch = 63;
    inline constexpr uint32_t kCovermeInvestigate = 64;

    // Self-defense
    inline constexpr uint32_t kSelfPreservation = 66;
    inline constexpr uint32_t kCover = 67;
    inline constexpr uint32_t kCoverPeek = 68;
    inline constexpr uint32_t kAvoid = 69;
    inline constexpr uint32_t kEvasionImpulse = 70;
    inline constexpr uint32_t kDiveImpulse = 71;
    inline constexpr uint32_t kDangerCoverImpulse = 72;
    inline constexpr uint32_t kDangerCrouchImpulse = 73;
    inline constexpr uint32_t kProximityMelee = 74;
    inline constexpr uint32_t kProximitySelfPreservation = 75;
    inline constexpr uint32_t kUnreachableEnemyCover = 76;
    inline constexpr uint32_t kUnassailableEnemyCover = 77;
    inline constexpr uint32_t kScaryTargetCover = 78;
    inline constexpr uint32_t kGroupEmerge = 79;
    inline constexpr uint32_t kShieldDepletedCover = 80;

    // Retreat
    inline constexpr uint32_t kRetreat = 82;
    inline constexpr uint32_t kRetreatGrenade = 83;
    inline constexpr uint32_t kFlee = 84;
    inline constexpr uint32_t kCower = 85;
    inline constexpr uint32_t kLowShieldRetreat = 86;
    inline constexpr uint32_t kScaryTargetRetreat = 87;
    inline constexpr uint32_t kLeaderDeadRetreat = 88;
    inline constexpr uint32_t kPeerDeadRetreat = 89;
    inline constexpr uint32_t kDangerRetreat = 90;
    inline constexpr uint32_t kProximityRetreat = 91;
    inline constexpr uint32_t kChargeWhenCornered = 92;
    inline constexpr uint32_t kSurpriseRetreat = 93;
    inline constexpr uint32_t kOverheatedWeaponRetreat = 94;

    // Ambush
    inline constexpr uint32_t kAmbush = 96;
    inline constexpr uint32_t kCoordinatedAmbush = 97;
    inline constexpr uint32_t kProximityAmbush = 98;
    inline constexpr uint32_t kVulnerableEnemyAmbush = 99;
    inline constexpr uint32_t kNowhereToRunAmbush = 100;

    // Vehicle
    inline constexpr uint32_t kEnterVehicle = 102;
    inline constexpr uint32_t kEnterFriendlyVehicle = 103;
    inline constexpr uint32_t kVehicleEnterImpulse = 104;
    inline constexpr uint32_t kVehicleEntryEngageImpulse = 105;
    inline constexpr uint32_t kVehicleBoard = 106;
    inline constexpr uint32_t kVehicleFight = 107;
    inline constexpr uint32_t kVehicleFightBoost = 108;
    inline constexpr uint32_t kVehicleCharge = 109;
    inline constexpr uint32_t kVehicleRamBehavior = 110;
    inline constexpr uint32_t kVehicleCover = 111;
    inline constexpr uint32_t kDamageVehicleCover = 112;
    inline constexpr uint32_t kExposedRearCoverImpulse = 113;
    inline constexpr uint32_t kPlayerEndageredCoverImpulse = 114;
    inline constexpr uint32_t kVehicleAvoid = 115;
    inline constexpr uint32_t kVehiclePickup = 116;
    inline constexpr uint32_t kVehiclePlayerPickup = 117;
    inline constexpr uint32_t kVehicleExitImpulse = 118;
    inline constexpr uint32_t kDangerVehicleExitImpulse = 119;
    inline constexpr uint32_t kVehicleFlipImpulse = 120;
    inline constexpr uint32_t kVehicleFlip = 121;
    inline constexpr uint32_t kVehicleTurtle = 122;
    inline constexpr uint32_t kVehicleEngagePatrolImpulse = 123;
    inline constexpr uint32_t kVehicleEngageWanderImpulse = 124;

    // Postcombat
    inline constexpr uint32_t kPostcombat = 126;
    inline constexpr uint32_t kPostPostcombat = 127;
    inline constexpr uint32_t kCheckFriend = 128;
    inline constexpr uint32_t kShootCorpse = 129;
    inline constexpr uint32_t kPostcombatApproach = 130;

    // Alert
    inline constexpr uint32_t kAlert = 132;

    // Idle
    inline constexpr uint32_t kIdle = 134;
    inline constexpr uint32_t kWanderBehavior = 135;
    inline constexpr uint32_t kFlightWander = 136;
    inline constexpr uint32_t kPatrol = 137;
    inline constexpr uint32_t kFallSleep = 138;

    // Buggers
    inline constexpr uint32_t kBuggerGroundUncover = 140;

    // Swarms
    inline constexpr uint32_t kSwarmRoot = 142;
    inline constexpr uint32_t kSwarmAttack = 143;
    inline constexpr uint32_t kSupportAttack = 144;
    inline constexpr uint32_t kInfect = 145;
    inline constexpr uint32_t kScatter = 146;

    // Combatforms
    inline constexpr uint32_t kCombatFormBerserkControl = 148;
    inline constexpr uint32_t kEjectParasite = 149;

    // Sentinels
    inline constexpr uint32_t kEnforcerWeaponControl = 151;
    inline constexpr uint32_t kGrapple = 152;

    // Guardians
    inline constexpr uint32_t kGuardianSurge = 154;
    inline constexpr uint32_t kGuardianProximitySurge = 155;
    inline constexpr uint32_t kGuardianDangerSurge = 156;
    inline constexpr uint32_t kGuardianIsolationSurge = 157;

    // Pureforms
    inline constexpr uint32_t kGroupMorphImpulse = 159;
    inline constexpr uint32_t kArrivalMorphImpulse = 160;
    inline constexpr uint32_t kPureformDefaultImpulse = 161;
    inline constexpr uint32_t kSearchMorph = 162;
    inline constexpr uint32_t kStealthActiveCamoControl = 163;
    inline constexpr uint32_t kStealthDamageMorph = 164;
    inline constexpr uint32_t kStealthStalk = 165;
    inline constexpr uint32_t kStealthStalkThwarted = 166;
    inline constexpr uint32_t kStealthStalkGroup = 167;
    inline constexpr uint32_t kStealthChargeRecover = 168;
    inline constexpr uint32_t kRangedProximityMorph = 169;
    inline constexpr uint32_t kTankDistanceDamageMorph = 170;
    inline constexpr uint32_t kTankThrottleControl = 171;
    inline constexpr uint32_t kStealthMorph = 172;
    inline constexpr uint32_t kTankMorph = 173;
    inline constexpr uint32_t kRangedMorph = 174;
    inline constexpr uint32_t kRangedTurtle = 175;
    inline constexpr uint32_t kRangedUncover = 176;

    // Scarab
    inline constexpr uint32_t kScarabRoot = 178;
    inline constexpr uint32_t kScarabCureIsolation = 179;
    inline constexpr uint32_t kScarabCombat = 180;
    inline constexpr uint32_t kScarabFight = 181;
    inline constexpr uint32_t kScarabTargetLock = 182;
    inline constexpr uint32_t kScarabSearch = 183;
    inline constexpr uint32_t kScarabSearchPause = 184;

    // Atoms
    inline constexpr uint32_t kGoTo = 186;

    // Activities
    inline constexpr uint32_t kActivity = 188;
    inline constexpr uint32_t kPosture = 189;
    inline constexpr uint32_t kActivityDefault = 190;

    // Special
    inline constexpr uint32_t kFormation = 192;
    inline constexpr uint32_t kGruntScaredByElite = 193;
    inline constexpr uint32_t kStunned = 194;
    inline constexpr uint32_t kCureIsolation = 195;
    inline constexpr uint32_t kDeployTurret = 196;
}
