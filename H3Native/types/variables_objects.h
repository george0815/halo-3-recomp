// The game's own variables: objects, their bodies, and the physics library.
// One name for each variable, used by all natives. The value is the variable's address in the game's memory: Load32(kName) reads it.
//
// Comments: "+4" is the place of something in the variable (4 bytes behind its beginning), {a, b, .., +8 c} what lies there one after the
// other. "In it" means: a part of the variable above, with a name of its own because functions use its address directly.
// "(name unconfirmed)": we aren't sure what it is.

#pragma once

#include <cstdint>

namespace h3::native::vars
{
    // for each state that a unit's body can be in, where its description is {begin, end, .., +12 a question, .., +28 and +32 functions}; see
    // motor_names.h
    inline constexpr uint32_t kMotorStates = 0x8273CAC8;
    inline constexpr uint32_t kTypesThatAreTold = 0x8273CC34;  // one bit for each type of object that wants to hear what happens to others

    inline constexpr uint32_t kTypesThatNoteLeaving = 0x8273D028;  // one bit for each type of object that wants to know when a player leaves

    // for each type of object, where its description is {.., +172 the parts it is made of, up to a 0, .., +240 types}
    inline constexpr uint32_t kObjectTypes = 0x8273E2DC;
    // the kinds of small things that hang on objects (lights, effects, sounds, antennas ..), 64 bytes each: {+0 letters of the tag, .., +24 make one,
    // +28 end one, +36 update, +60 ..}
    inline constexpr uint32_t kAttachmentKinds = 0x8273E318;
    inline constexpr uint32_t kAttachmentEnds = 0x8273E334;  // in the same table, for each kind: the function that ends one

    inline constexpr uint32_t kMovedFunctions = 0x82744C40;  // for each kind of memory pool, which function to tell that a piece was moved

    // the physics: {.., +68 how many models are in use, +72 when it was made ready, +76 a count, +80 to +85 (bytes) switches, .., +0x106E8 a world
    // that is kept, ..}
    inline constexpr uint32_t kPhysicsWorld = 0x8274B910;
    inline constexpr uint32_t kPhysicsMemoryUsed = 0x8274B954;  // how much of the memory for shapes the physics uses
    inline constexpr uint32_t kPhysicsLockCount = 0x8274B95C;  // more than 0 while the physics is being changed and must not be disturbed
    inline constexpr uint32_t kPhysicsIsOn = 0x8274B960;  // (byte) 1 while a level has its physics
    inline constexpr uint32_t kPhysicsIsBusy = 0x8274B963;  // (byte) 1 while bodies are taken out or put in
    inline constexpr uint32_t kWorldHasEnds = 0x8274B965;  // (byte) 1 if bodies are taken out of the world where it ends

    inline constexpr uint32_t kPhysicsThreadMemory = 0x8274BC98;  // what the physics library keeps for the main thread, 816 bytes

    inline constexpr uint32_t kPhysicsThreadMonitor = 0x8274BFC8;  // the second block for the main thread: how long the parts of the physics take

    // what is where in each of the three kinds of animation state, 300 bytes each; see mixing_boards.h
    inline constexpr uint32_t kMixingBoards = 0x8279D458;

    // what the weights of the animations on a body go towards at the beginning, 2 bytes each; +2 stands for "nothing"
    inline constexpr uint32_t kBoardGoals = 0x8279D7DC;

    // the number under which each thread keeps who gives it memory in the physics library
    inline constexpr uint32_t kPhysicsMemorySlot = 0x827CE55C;

    inline constexpr uint32_t kBroadphasePointer = 0x827F1A0C;  // the physics library's list of what could touch what

    // who was found already, for searches inside searches: {.., +4 the number of the search, +8 for each object the last number, .., +8200 its entry}
    inline constexpr uint32_t kObjectSearches = 0x827F4310;

    inline constexpr uint32_t kFirstPlacement = 0x827FC320;  // for each type of object, the number of its first place in the level, or -1
    inline constexpr uint32_t kObjectTypeParts = 0x827FC360;  // the first of all parts that types of objects are made of: a chain

    // where the world of the physics library is, or 0: {.., +108 where the table of what can touch what is, ..}
    inline constexpr uint32_t kHavokWorld = 0x828A1F04;

    inline constexpr uint32_t kPhysicsBodiesAreReady = 0x828C29CF;  // (byte) 1 when all bodies of the level were made

    inline constexpr uint32_t kPhysicsIsWorking = 0x828C425A;  // (byte) 1 while the physics library works or shapes are added
    // where the table of the bodies of the physics is, one for each object, 144 bytes each: {.., +8 the object, ..}
    inline constexpr uint32_t kPhysicsBodies = 0x828C425C;
    inline constexpr uint32_t kPhysicsListener = 0x828C4260;  // who is told about contacts, or 0
    inline constexpr uint32_t kPhysicsListenerSecond = 0x828C4264;  // another one, or 0
    inline constexpr uint32_t kPhysicsDepth = 0x828C4268;  // (2 bytes) how many changes of the filters run inside each other
    // (byte) not 0 when objects from Forge are treated in another way; nobody sets it (debug_aim_assist_vectors is a wrong guess) (name unconfirmed)
    inline constexpr uint32_t kForgeKeepsObjects = 0x828C4438;

    inline constexpr uint32_t kHitNotes = 0x82A33F60;  // a list for several threads: hits that wait
    inline constexpr uint32_t kHitNotesFree = 0x82A33F68;  // the entries that aren't used

    inline constexpr uint32_t kUsualMaterial = 0x82A430D4;  // (2 bytes) the material that is taken when nobody says
    // the memory of the physics library: {(byte) it is there, ..}; the rest lies behind it, about 11 MB
    inline constexpr uint32_t kPhysicsMemory = 0x82A430E0;

    inline constexpr uint32_t kPhysicsMemoryKind = 0x82DEEA74;  // in it: 1 if everything comes from kPhysicsSpareMemory, 2 while a level runs
    inline constexpr uint32_t kPhysicsStoreFirst = 0x82DEEA78;  // in it: the large store of memory, or 0
    inline constexpr uint32_t kPhysicsStoreSecond = 0x82DEEA7C;  // in it: the second one
    inline constexpr uint32_t kPhysicsStoreThird = 0x82DEEA80;  // in it: the third one

    inline constexpr uint32_t kPhysicsMemoryManager = 0x82EB6AA0;  // the object that gives out memory for the physics library: {its functions, ..}

    inline constexpr uint32_t kPhysicsBlocks = 0x82EE94E0;  // blocks of memory that are given out again and again, by their size

    inline constexpr uint32_t kPhysicsMustWait = 0x82F02CF0;  // (byte) 1 while changes of the physics wait

    // what a search along a line can hit: {which things, how}: the level's ground (set when the program starts, as all that follow here)
    inline constexpr uint32_t kLineTestLevel = 0x82F03AFC;
    inline constexpr uint32_t kLineTestLevelOnly = 0x82F03B04;  // the level without anything else
    inline constexpr uint32_t kLineTestSolid = 0x82F03B0C;  // the level and things that stand still
    inline constexpr uint32_t kLineTestSolidHow = 0x82F03B10;  // the second half of it
    inline constexpr uint32_t kLineTestObjects = 0x82F03B1C;  // the things
    inline constexpr uint32_t kLineTestShot = 0x82F03B24;  // what stops a shot
    inline constexpr uint32_t kLineTestCamera = 0x82F03B6C;  // what stops a camera
    inline constexpr uint32_t kLineTestSight = 0x82F03B94;  // what stops a look downwards or for a leap
    inline constexpr uint32_t kLineTestFlight = 0x82F03BB4;  // what stops flying characters and birds
    inline constexpr uint32_t kLineTestWay = 0x82F03BBC;  // what is in the way of an AI character
    inline constexpr uint32_t kLineTestWaySimple = 0x82F03BC4;  // the same, but only the level

    inline constexpr uint32_t kCreatureSlope = 0x82F09CFC;  // how flat the ground must be, the cosine of an angle
}
