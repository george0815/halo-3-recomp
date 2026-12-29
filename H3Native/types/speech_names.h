// What the characters of the AI say something about: the second argument of actor_say, speech_event_begin and others.
//
// The number only names the occasion. Which line fits it depends on who speaks, about whom, and how the fight goes; the tag "adlg" has a list
// for that, and each voice has several recordings of a line. For an occasion that isn't in here, no character has a line.
//
// The lines and the numbers come from that tag, and tools/re/speech_names.py prints all of them. The first words of each comment are what the
// tag's makers called the occasion (the Assembly program's description of the tag has them); our names say what the lines are about.

#pragma once

#include <cstdint>

namespace h3::native::speech
{
    // The fight
    inline constexpr uint32_t kSomebodyWasKilled = 1;    // death: "I killed one!", "Man down!", "We lost the chief!"
    inline constexpr uint32_t kSomebodyWasHurt = 2;      // damage: "That hurts!", "Hey, it's me!"
    inline constexpr uint32_t kSeesDanger = 3;           // announce: "Grenade!", "Sniper!", "Choppers!"
    inline constexpr uint32_t kSeesAnotherEnemy = 4;     // sighted new: "There's another one!"
    inline constexpr uint32_t kSeesEnemy = 6;            // sighted first: "We've got company!"
    inline constexpr uint32_t kHearsEnemy = 8;           // heard new: "Did you hear that?"
    inline constexpr uint32_t kFindsEnemy = 11;          // found unit: "Over here!"
    inline constexpr uint32_t kFindsEnemyInSearch = 12;  // found unit pursuit: "Found 'em!"
    inline constexpr uint32_t kThrowsGrenade = 13;       // throwing grenade: "Frag out!"
    inline constexpr uint32_t kAllThrowGrenades = 14;    // throwing grenade all: "Everyone! Grenades!"
    inline constexpr uint32_t kGrenadeSticks = 15;       // stuck grenade: "Stuck him!"
    inline constexpr uint32_t kEnemyIsPinned = 17;       // suppressing fire: "He's pinned down!"
    inline constexpr uint32_t kFlushesOut = 18;          // grenade uncover: "This'll flush 'em out!": a grenade behind the enemy's cover
    inline constexpr uint32_t kIsSurprised = 19;         // surprised: "Yikes!"
    inline constexpr uint32_t kTaunts = 33;              // taunt: "Is that all you got?"
    inline constexpr uint32_t kRetreats = 35;            // retreat: "I'm out of here!"; 36, 38 and 39 have the same line
    inline constexpr uint32_t kLeaderIsDead = 37;        // retreat from dead leader: "Leader dead, run away!"
    inline constexpr uint32_t kCurses = 78;              // curse: "Curse you!"
    inline constexpr uint32_t kThreatens = 79;           // threaten: "I'm gonna kill you!"
    inline constexpr uint32_t kAttacks = 81;             // strike: "Take it!"
    inline constexpr uint32_t kOpenFire = 82;            // open fire: "Open fire!"
    inline constexpr uint32_t kGrenadeSticksToMe = 87;   // panic grenade attached: "Get it off! Someone, get it off!"
    inline constexpr uint32_t kRemindsOfDanger = 89;     // remind: "Take out that damn turret!"
    inline constexpr uint32_t kFloodBomb = 95;           // flood boom: "It's gonna pop!"
    inline constexpr uint32_t kVehicleExplodes = 96;     // vehicle boom: "It's gonna blow!"
    inline constexpr uint32_t kSomebodyIsBerserk = 97;   // berserk: "He's gone berserk!"
    inline constexpr uint32_t kHidesAgain = 98;          // stealth: "He's going stealth again!"
    inline constexpr uint32_t kInfectionFormOnMe = 99;   // infection: "Get it off me!"
    inline constexpr uint32_t kFloodGetsUp = 100;        // reanimate: "He's getting up!"

    // Looking for the enemy
    inline constexpr uint32_t kLostContact = 20;        // lost contact: "Lost contact!"
    inline constexpr uint32_t kNobodyIsThere = 21;      // investigate failed: "He's not here!"
    inline constexpr uint32_t kSearchFoundNobody = 22;  // pursuit failed: "He's not over here!"
    inline constexpr uint32_t kGoesToLook = 23;         // investigate start: "I'll flush him out!", "Cover me! I'm going in!"
    inline constexpr uint32_t kSearchIsOver = 24;       // abandoned search space: "Forget it"; 25 has the same line
    inline constexpr uint32_t kStaysBack = 27;          // abandoned search restricted: "Hold here!"
    inline constexpr uint32_t kSearches = 28;           // pursuit start: "I'm going to look for him!"

    // After the fight
    inline constexpr uint32_t kFriendIsDead = 29;     // postcombat inspect body: "I'll miss you, buddy.", "He's gone."
    inline constexpr uint32_t kWasEasy = 50;          // postcombat win: "We kicked their asses!"
    inline constexpr uint32_t kWasHard = 51;          // postcombat lose: "They almost kicked our asses!"
    inline constexpr uint32_t kWeWon = 52;            // postcombat neutral: "We win!"
    inline constexpr uint32_t kShootsDeadEnemy = 53;  // shoot corpse: "How's it feel to be dead!?"
    inline constexpr uint32_t kFightIsOver = 54;      // postcombat start: "Is that it?"
    inline constexpr uint32_t kAsksAboutBody = 55;    // inspect body start: "Did he make it?", "Check that body."
    inline constexpr uint32_t kAsksHowYouAre = 56;    // postcombat status: "How you doin'?"

    // Vehicles
    inline constexpr uint32_t kVehicleJumps = 46;         // vehicle woohoo: "Vehicle woohoo!"
    inline constexpr uint32_t kDriverIsCrazy = 48;        // vehicle crazy: "Where'd you learn to drive, Tijuana?"
    inline constexpr uint32_t kGetsInAsDriver = 57;       // vehicle entry start driver: "I'll drive!"
    inline constexpr uint32_t kSomebodyGotIn = 58;        // vehicle enter: "Welcome aboard."
    inline constexpr uint32_t kGetsInAsGunner = 59;       // vehicle entry start gun: "I got the gun!"
    inline constexpr uint32_t kGetsInAsPassenger = 60;    // vehicle entry start passenger: "Shotgun!"
    inline constexpr uint32_t kPlayerGotOut = 61;         // vehicle exit: "I'll just wait here then."
    inline constexpr uint32_t kGivesUpDriversSeat = 62;   // evict driver: "How come you get to drive?"
    inline constexpr uint32_t kGivesUpGunnersSeat = 63;   // evict gunner: "Aw, I was having fun!"
    inline constexpr uint32_t kOffersRide = 107;          // invite vehicle: "Want a ride?"
    inline constexpr uint32_t kNeedsGunner = 109;         // invite vehicle gunner: "I could use a gunner!"

    // New orders: 65 "Move up!", 66 "Move out and kick ass!", 67 fall back, 68 "Retreat!", 69 "Move on!", 70 "Regroup, marines!", 71 into
    // the vehicles, 72 out of them, 73 follow the player, 74 leave them, 75 "We're here to help!", 76 "Let's flank them!"
    inline constexpr uint32_t kFirstOrder = 65;  // new order advance
    inline constexpr uint32_t kLastOrder = 76;  // new order flank
    inline constexpr uint32_t kReady = 77;  // emerge: "Ready?": before they come out of their cover together

    // The player
    inline constexpr uint32_t kGreetsPlayer = 84;         // greet: "Look, a mark 6!", "Nice ride!"
    inline constexpr uint32_t kPlayerLooks = 85;          // player look: "Can I help you?", "Orders?"
    inline constexpr uint32_t kPlayerKeepsLooking = 86;   // player look longtime: "I think we both have better things to do."
    inline constexpr uint32_t kGotBetterWeapon = 90;      // weapon trade better: "Nice!"
    inline constexpr uint32_t kGotWorseWeapon = 91;       // weapon trade worse: "You gotta be kidding me!"
    inline constexpr uint32_t kGotOtherWeapon = 92;       // weapon trade equal: "It's all yours."
    inline constexpr uint32_t kPlayerIsTraitor = 93;      // betray: "Get him! He's a traitor!"
    inline constexpr uint32_t kForgivesPlayer = 94;       // forgive: "I'll trust you for now."
    inline constexpr uint32_t kScoldsPlayer = 101;        // scold: "Nice going, masterdork!"
    inline constexpr uint32_t kPraisesPlayer = 102;       // praise: "Well done, chief!"
    inline constexpr uint32_t kScornsPlayer = 103;        // scorn: "Great, chief."
    inline constexpr uint32_t kThanksPlayer = 105;        // thank: "Thanks, chief."
    inline constexpr uint32_t kAgreesWithPlayer = 106;    // ok: "Okay, chief."
    inline constexpr uint32_t kPlayerIsInTheWay = 110;    // player blocking: "Get out of the way!"
    inline constexpr uint32_t kPlayerKillsMany = 111;     // player multi kill: "He's kicking their asses!"
}

// What a rule for a line asks for. The tag "adlg" has a list of rules for each occasion, 52 bytes each: {the occasion, +2 the line, .., +8 who
// says it, +10 to whom, +12 how both get along, +14 bits, +16 and +18 what kind of character and what sort of thing the cause is, .., +24 what
// sort of thing the speaker is, .., +28 what the speaker does, +30 how much danger, +32 its style, +34 and +35 (bytes) where the subject and
// the cause are, +36 how much it is in a fight, one bit each, +40 where the cause is, seen from the subject, +42 the kind of damage, +44 and +46
// like +16 and +18, for the subject}.
//
// The subject is whom the event is about (the one who died, for example), the cause is who did it. The names are the tag's own words.
namespace h3::native::speech_rules
{
    // Who says it, and to whom
    enum Who : int32_t
    {
        kSubject = 0, kCause = 1, kFriend = 2, kTarget = 3, kEnemy = 4, kVehicle = 5, kJoint = 6, kTask = 7, kLeader = 8, kJointLeader = 9,
        kClump = 10, kPeer = 11, kNobody = 12
    };

    enum Bits : uint32_t
    {
        kSubjectVisible = 1 << 0,
        kCauseVisible = 1 << 1,
        kFriendsPresent = 1 << 2,
        kSubjectIsTarget = 1 << 3,  // of the speaker
        kCauseIsTarget = 1 << 4,
        kCauseIsPlayerOrSpeakerIsAlly = 1 << 5,  // an ally of the players
        kCauseIsPrimaryPlayerAlly = 1 << 6,
        kCauseIsInfantry = 1 << 7,  // on foot
        kSubjectIsInfantry = 1 << 8,
        kSpeakerIsInfantry = 1 << 9,
    };

    // What sort of thing somebody is
    enum Thing : uint32_t
    {
        kAnything = 0, kPlayer = 1, kActor = 2, kBiped = 3, kBody = 4, kAnyVehicle = 5, kProjectile = 6, kActorOrPlayer = 7, kTurret = 8,
        kUnitInVehicle = 9, kUnitInTurret = 10, kUnitCarryingTurret = 11, kDriver = 12, kGunner = 13, kPassenger = 14, kPostcombat = 15,
        kPostcombatWon = 16, kPostcombatLost = 17, kPlayerMasterChief = 18, kPlayerDervish = 19, kHeretic = 20, kMajorlyScary = 21,
        kLastManInVehicle = 22, kMale = 23, kFemale = 24, kGrenade = 25, kStealth = 26, kFlood = 27, kPureForm = 28, kPlayerEmptyVehicle = 29
    };

    // What the speaker does. A clump is a group of characters who fight together
    enum Doing : int32_t
    {
        kAny = 0, kCombat = 1, kEngage = 2, kSearch = 3, kCover = 4, kRetreat = 5, kFollow = 6, kShoot = 7, kClumpIdle = 8, kClumpCombat = 9,
        kFoughtBrutes = 10, kFoughtFlood = 11
    };

    // Where one is, seen from the other
    enum Place : uint32_t
    {
        kAnywhere = 0, kVeryNear = 1, kNear = 2, kMediumRange = 3, kFar = 4, kVeryFar = 5, kInFrontOf = 6, kBehind = 7, kAbove = 8, kBelow = 9,
        kFew = 10, kInRange = 11
    };
}

// Cries: what comes out of somebody without thinking. The second argument of unit_speak, unit_cry_if_silent and actor_cry. The names are the
// game's own ones (written out), from the same tag.
namespace h3::native::cries
{
    inline constexpr uint32_t kDeath = 0;
    inline constexpr uint32_t kDeathByFall = 1;
    inline constexpr uint32_t kDeathMajor = 2;  // by much more damage than needed
    inline constexpr uint32_t kDeathSlow = 3;
    inline constexpr uint32_t kDeathHeadshot = 4;
    inline constexpr uint32_t kDeathSilent = 5;
    inline constexpr uint32_t kDeathDrama = 6;
    inline constexpr uint32_t kDeathReanimated = 7;  // of one whom the Flood had made stand up
    inline constexpr uint32_t kThrown = 8;
    inline constexpr uint32_t kPain = 9;
    inline constexpr uint32_t kPainMedium = 10;
    inline constexpr uint32_t kPainMajor = 11;
    inline constexpr uint32_t kPainShield = 12;
    inline constexpr uint32_t kPainFall = 13;
    inline constexpr uint32_t kFlee = 14;
    inline constexpr uint32_t kCower = 15;
    inline constexpr uint32_t kFall = 16;
    inline constexpr uint32_t kLift = 17;
    inline constexpr uint32_t kDive = 18;
    inline constexpr uint32_t kDodge = 19;
    inline constexpr uint32_t kBump = 20;
    inline constexpr uint32_t kStun = 21;
    inline constexpr uint32_t kSigh = 22;
    inline constexpr uint32_t kContempt = 23;
    inline constexpr uint32_t kAnger = 24;
    inline constexpr uint32_t kFear = 25;
    inline constexpr uint32_t kRelief = 26;
    inline constexpr uint32_t kCharge = 27;
    inline constexpr uint32_t kMelee = 28;
    inline constexpr uint32_t kMeleeLeap = 29;
    inline constexpr uint32_t kBerserk = 30;
    inline constexpr uint32_t kKamikaze = 31;
    inline constexpr uint32_t kReanimate = 32;
    inline constexpr uint32_t kInjured = 33;
    inline constexpr uint32_t kCaptured = 34;
    inline constexpr uint32_t kPeeing = 35;
    inline constexpr uint32_t kDoze = 36;
}
