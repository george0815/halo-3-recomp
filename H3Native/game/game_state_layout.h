// Where things are in the game's memory: names for numbers that many files need.
//
// Only what the code of the Xbox 360 game itself has shown is in here; some of it was compared with the PC version.
//
// Every thread has a list of addresses, one for each part of the game's state (r13 leads to it). The place in that
// list is called a slot. Most lead to an array (types/data_array.h), the others to a structure that there is only
// once ("globals"). types/game_state_slots.h has all of them.

#pragma once

#include <cstdint>

namespace h3::native::game
{
    // Every thread has a list of addresses, one for each part of the game's state. These numbers say where in
    // that list each part is.
    // First the arrays; the comments have the name that the game gives them, and how large an element is
    namespace tls
    {
        constexpr uint32_t kActors = 92;          // "actor", 2700
        constexpr uint32_t kPlayers = 96;         // "players", 880
        constexpr uint32_t kPropReferences = 104; // "prop_ref", 60
        constexpr uint32_t kSquads = 132;         // "squad", 176
        constexpr uint32_t kEffects = 136;        // "effect", 156
        constexpr uint32_t kProps = 144;          // "prop", 196
        constexpr uint32_t kCommandScripts = 148; // "command scripts", 392
        constexpr uint32_t kObjects = 168;        // "object", 16 (headers)
        constexpr uint32_t kLights = 232;         // "lights", 228
        constexpr uint32_t kCloth = 320;          // "cloth", 5892
        constexpr uint32_t kSquadGroups = 324;    // "squad group", 36
        constexpr uint32_t kHsGlobals = 456;      // "hs globals", 8
        constexpr uint32_t kAntennas = 508;       // "antenna", 100

        // And the other parts, with name and size
        constexpr uint32_t kGameEngineGlobals = 100;     // "game engine globals"
        constexpr uint32_t kAiGlobals = 112;             // "ai globals"
        constexpr uint32_t kPlayerControlGlobals = 120;  // "player control globals"
        constexpr uint32_t kPlayersGlobals = 124;        // "players globals", 284
        constexpr uint32_t kGameGlobals = 128;           // "game globals"
        constexpr uint32_t kObjectGlobals = 176;         // "object globals"
        constexpr uint32_t kGameTimeGlobals = 188;       // "game time globals", 44
        constexpr uint32_t kPlayerMappingGlobals = 216;  // "player mapping globals", 232
        constexpr uint32_t kPhysicsConstants = 228;      // "physics constants"
        constexpr uint32_t kObjectBroadphase = 192;      // "object_broadphase"
        constexpr uint32_t kGameStateTiming = 208;       // "timing samples" (game state), 20
        constexpr uint32_t kChudUserData = 220;          // "persistent user data", 4 x 10368
        constexpr uint32_t kCortanaEffect = 248;         // "cortana effect", 16
        constexpr uint32_t kRasterizerGameStates = 284;  // "rasterizer game states", 520
        constexpr uint32_t kImpactGlobals = 316;         // "impact globals", 140
        constexpr uint32_t kChudGlobalData = 348;        // "persistent global data", 432
        constexpr uint32_t kLocalGameEngineGlobals = 376;// "local game engine globals", 196
        constexpr uint32_t kImplicitGeometry = 468;      // "implicit geometry data", 0x2104
        constexpr uint32_t kRenderTiming = 472;          // "timing samples" (render), 20
        constexpr uint32_t kActorFiringPositions = 576;  // actor firing-position owners, 0x2040
        constexpr uint32_t kDirectorScripting = 604;     // "director scripting", 1
        constexpr uint32_t kBinkGameState = 608;         // "bink game state", 8
        constexpr uint32_t kParticleEmitterStorage = 664;// GPU particle emitters storage, 0x8C000
        constexpr uint32_t kContrailStorage = 668;       // GPU contrails storage, 0x28000
        constexpr uint32_t kSoundDeterministic = 720;    // "deterministic game sound globals", 0x1300
        constexpr uint32_t kLightData = 736;             // "nondet_light_data", 0x2580

        // Some more
        constexpr uint32_t kObjectPool = 8;              // "objects" memory pool, 0x180054
        constexpr uint32_t kCollideableClusterFirst = 20;    // cluster partition first references, 0x4000
        constexpr uint32_t kNoncollideableClusterFirst = 32; // (each before its two data arrays)
        constexpr uint32_t kLightClusterFirst = 44;
        constexpr uint32_t kHeapBases = 48;              // TLS[48 + 4 * heap]: game state heap 0..3 base (2 null on the main thread)
        constexpr uint32_t kThreadIndex = 116;           // registered thread index, main thread = 1

        // All others, by number: the game's own name for the part (and, for a list, the bytes of one entry), and what it is
        constexpr uint32_t kLoopingSounds = 4;  // "object looping sounds", 28: sounds that go on until they are stopped
        // "cluster collideable object reference", 32: which solid objects are in a part (cluster) of the level
        constexpr uint32_t kClusterCollideables = 12;
        constexpr uint32_t kCollideableClusters = 16;  // "collideable object cluster reference", 12: in which parts of the level a solid object is
        // "cluster noncollideable object reference", 32: which objects that aren't solid are in a part of the level
        constexpr uint32_t kClusterNoncollideables = 24;
        // "noncollideable object cluster reference", 12: in which parts of the level such an object is
        constexpr uint32_t kNoncollideableClusters = 28;
        constexpr uint32_t kClusterLights = 36;  // "cluster light reference", 12: which lights reach a part of the level
        constexpr uint32_t kLightClusters = 40;  // "light cluster reference", 12: which parts of the level a light reaches
        constexpr uint32_t kSharedState = 52;  // where this thread sees the block of held memory with tables that several threads use, or 0
        constexpr uint32_t kDrawState = 56;  // where this thread sees the block of held memory for drawing, or 0
        constexpr uint32_t kGameState = 60;  // where this thread sees the block with the state of the game itself, or 0 if it may not use that now
        constexpr uint32_t kDecalState = 64;  // where this thread sees the block with the marks on walls and the like, or 0
        constexpr uint32_t kCheckNumber1 = 76;  // what was noted about a failed check: the first of four numbers
        constexpr uint32_t kCheckNumber2 = 80;  // the second
        constexpr uint32_t kCheckNumber3 = 84;  // the third
        constexpr uint32_t kCheckNumber4 = 88;  // the fourth
        constexpr uint32_t kScriptThreads = 108;  // "det hs thread", 1316: the threads that run the level's scripts
        constexpr uint32_t kScriptedCamera = 140;  // "scripted camera globals": the camera that a script moves
        constexpr uint32_t kPreferences = 152;  // this thread's copy of the settings that the console stores in a file, 0x2D000 bytes
        constexpr uint32_t kCinematicNow = 156;  // "cinematic new globals": the film scene that runs: its tag and its part
        constexpr uint32_t kClumps = 160;  // "clump", 264: groups of enemies that the AI treats as one
        constexpr uint32_t kTextureCamera = 164;  // "render texture globals": a camera whose picture is shown on a surface in the level
        constexpr uint32_t kBreakableSurfaces = 172;  // "breakable surface globals": surfaces that can break: {may they, has something changed, ..}
        constexpr uint32_t kJointStates = 180;  // "joint state", 204: what several actors do together
        constexpr uint32_t kCinematics = 184;  // "cinematic globals": the state of the film scenes; +5 is 1 while one runs
        constexpr uint32_t kCampaignScore = 196;  // "campaign meta-game globals": the points of a mission
        constexpr uint32_t kEffectEvents = 200;  // "effect event", 20: the steps of effects
        constexpr uint32_t kPlayerEffects = 204;  // "player effects": how the picture of each player is shaken and colored
        constexpr uint32_t kPlayerTraining = 212;  // "player training globals": the hints for beginners, 532 bytes for each user
        constexpr uint32_t kScriptedExposure = 224;  // "scripted exposure globals": how bright a script makes the picture
        constexpr uint32_t kEffectLocations = 236;  // "effect location", 64: the places of effects
        constexpr uint32_t kRecyclingGroups = 240;  // "recycling_group", 20: groups of objects that can be cleared away
        constexpr uint32_t kFontCache = 244;  // the letters that are in memory
        constexpr uint32_t kSpokenLines = 252;  // "vocalization records", 92: what is being said, and what was said
        constexpr uint32_t kGameSound = 256;  // "game sound globals": the state of the sounds
        constexpr uint32_t kImpacts = 260;  // "impacts", 180: groups of contacts between bodies
        constexpr uint32_t kEarlyMovers = 264;  // "object early movers": objects that move before all others
        constexpr uint32_t kDirectors = 268;  // "director globals": which camera each user sees through, 352 bytes for each
        constexpr uint32_t kObjectRenderStates = 272;  // "cached object render states": what is known about the light of an object that is drawn
        constexpr uint32_t kAllegiances = 276;  // "game allegiance globals": which sides are friends
        constexpr uint32_t kGameSave = 280;  // "game save globals": the saving of the game at a checkpoint
        constexpr uint32_t kRecyclingVolumes = 288;  // "recycling_volumes": places where old objects are cleared away
        constexpr uint32_t kSwarms = 292;  // "swarm", 52: many small creatures that one actor stands for
        constexpr uint32_t kDeviceGroups = 296;  // "device groups", 12: the groups of switches, doors and machines
        constexpr uint32_t kObjectScripting = 300;  // "object scripting": what scripts do with objects
        constexpr uint32_t kEffectCounts = 304;  // "effect counts": counters for effects
        constexpr uint32_t kFlocks = 308;  // "flocks", 76: groups of birds and other animals
        constexpr uint32_t kMainTiming = 312;  // "main_timing": the times of the main loop
        constexpr uint32_t kPlayerControlDeterministic = 328;  // "player control globals deterministic": more about the input of players
        constexpr uint32_t kBrokenSurfaces = 332;  // "breakable surface set broken event", 1124: breaks that are drawn now
        constexpr uint32_t kScriptRuntime = 336;  // "hs runtime globals": {may scripts run, .., +3 whether constants are worked out now, ..}
        constexpr uint32_t kParticleSystems = 340;  // "particle_system": clouds of particles that belong together
        constexpr uint32_t kDamageGlobals = 344;  // "damage globals": facts about damage
        constexpr uint32_t kWidgets = 352;  // "widget", 12: small things that hang on objects, like antennas
        constexpr uint32_t kDepthOfField = 356;  // "DOF globals": how sharp near and far things are
        constexpr uint32_t kTrackings = 360;  // "tracking", 256: what an actor remembers of somebody whom it follows with its eyes
        constexpr uint32_t kInterpolators = 364;  // "scenario interpolator globals": 16 numbers that change slowly, 32 bytes each
        constexpr uint32_t kObjectives = 368;  // "objectives", 10: what the squads of the level are to do
        constexpr uint32_t kStructureSeams = 372;  // "s_structure_seam_globals": how the parts of the level hang together
        constexpr uint32_t kLeafSystems = 380;  // "leaf system", 2380: the places where leaves fall
        constexpr uint32_t kNetworkEntities = 384;  // "sim. gamestate entities", 16: the things of the level that the network knows
        constexpr uint32_t kAiPlayerStates = 388;  // "ai player state globals": what the computer players know about the players, 44 bytes each
        constexpr uint32_t kContrailSystems = 392;  // "contrail_system": trails behind flying things
        constexpr uint32_t kParticleLocations = 396;  // the places where particle systems are, 96 bytes each
        constexpr uint32_t kLightVolumeSystems = 400;  // "light_volume_system": beams of light that can be seen in the air
        constexpr uint32_t kBeamSystems = 404;  // "beam_system": the beams of weapons
        constexpr uint32_t kDynamicFiringPoints = 408;  // "dynamic firing points", 1412: places to shoot from, made during the game
        constexpr uint32_t kRumble = 412;  // "rumble": how the controllers shake, 136 bytes for each user
        constexpr uint32_t kPhysicsProxies = 416;  // "havok proxies", 68: the bodies that stand for characters in the physics
        constexpr uint32_t kParticleGpu = 420;  // the particles that the graphics chip moves
        constexpr uint32_t kDecalCounts = 424;  // "decal counts": counters for marks on walls
        constexpr uint32_t kParticleEmitters = 428;  // what gives off particles
        constexpr uint32_t kObjectSchedule = 432;  // "object schedule globals": which objects do their work at which time
        constexpr uint32_t kDecalSystems = 436;  // "decal_system": kinds of marks on walls
        constexpr uint32_t kEffectSamples = 440;  // "effect geometry sample", 40: points on the surface of an object for effects
        constexpr uint32_t kSwarmSpawners = 444;  // "swarm_spawner": what makes swarms, 120 bytes each
        constexpr uint32_t kScriptedSounds = 448;  // "game sound scripted impulses": the 32 sounds that scripts have started, 16 bytes each
        constexpr uint32_t kLightGlobals = 452;  // "lights globals": facts about all lights
        constexpr uint32_t kObjectLists = 460;  // "object list header", 12: the lists of objects that scripts use
        constexpr uint32_t kParticleGpuRows = 464;  // the rows of particles that the graphics chip moves
        constexpr uint32_t kScreenEffects = 476;  // "screen_effect", 44: effects on the whole picture
        constexpr uint32_t kRipples = 480;  // "interaction ripples": waves in water that something has made
        constexpr uint32_t kLightVolumeGpu = 484;  // "c_light_volume_gpu": beams of light that the graphics chip moves
        constexpr uint32_t kBeamGpu = 488;  // "c_beam_gpu": beams of weapons that the graphics chip moves
        constexpr uint32_t kImpactLists = 492;  // "impact arrays", 136: the groups of contacts of one body
        constexpr uint32_t kContrails = 496;  // trails: one piece of a system
        constexpr uint32_t kLightVolumes = 500;  // beams of light: one piece of a system
        constexpr uint32_t kBeams = 504;  // beams of weapons: one piece of a system
        constexpr uint32_t kMuffins = 512;  // "muffin", 6288: soft parts of objects, such as growing flesh
        constexpr uint32_t kContrailGpu = 516;  // "c_contrail_gpu": trails that the graphics chip moves
        constexpr uint32_t kParticles = 520;  // the particles that the processor moves
        constexpr uint32_t kReferenceFrames = 524;  // "ai_reference_frame": the 150 moving objects that places of the AI can belong to
        constexpr uint32_t kContrailsSecond = 528;  // trails: the smaller pieces
        constexpr uint32_t kLightVolumesSecond = 532;  // beams of light: the smaller pieces
        constexpr uint32_t kBeamsSecond = 536;  // beams of weapons: the smaller pieces
        constexpr uint32_t kHueSaturation = 540;  // "hue saturation control": how a script changes the colors of the picture
        constexpr uint32_t kContrailGpuRows = 544;  // the rows of trails that the graphics chip moves
        constexpr uint32_t kSoundClasses = 552;  // "sound classes": how loud each class of sounds is, 54 of 68 bytes each
        constexpr uint32_t kKillVolumes = 556;  // "kill trigger volume state": which places of the level kill
        constexpr uint32_t kNamedObjects = 560;  // "object name list": for each object that the level names: which object it is now, or kNone
        constexpr uint32_t kLightVolumeGpuRows = 564;  // the rows of beams of light that the graphics chip moves
        constexpr uint32_t kBeamGpuRows = 568;  // the rows of beams of weapons that the graphics chip moves
        constexpr uint32_t kCampaignObjectives = 572;  // "campaign objectives": what the players are told to do
        constexpr uint32_t kRecordedAnimations = 580;  // "recorded animations", 160: recorded movements that are played
        constexpr uint32_t kActivationRegions = 584;  // "object activation regions", 40: areas in which objects are awake
        constexpr uint32_t kDecals = 588;  // the marks on walls
        constexpr uint32_t kEffectLightprobes = 592;  // "effect lightprobes": the light around effects
        constexpr uint32_t kContrailProfiles = 596;  // trails: their points
        constexpr uint32_t kSpeechTimers = 600;  // "vocalization timers": when something was said last
        constexpr uint32_t kEffectMessages = 612;  // "effect messaging queue": what other threads want from effects, 92 bytes each
        constexpr uint32_t kSoundPlayerEffects = 616;  // "game sound player effects globals": how the sound of each player is changed
        constexpr uint32_t kObjectListEntries = 620;  // "list object reference", 12: the entries of the lists of objects
        constexpr uint32_t kPhysicsGameState = 624;  // "havok gamestate": numbers of the physics that belong to the state of the game
        constexpr uint32_t kDecalMessages = 628;  // "decal messaging queue": what other threads want from marks on walls
        constexpr uint32_t kObjectMessages = 632;  // "object messaging queue": what other threads want from objects
        constexpr uint32_t kObserverGameState = 636;  // "observer gamestate globals": what the cameras share
        constexpr uint32_t kSpawnerGlobals = 640;  // "spawner_globals": counts for what makes swarms
        constexpr uint32_t kSoftSurfaces = 644;  // "soft surface globals": the soft borders of the level
        constexpr uint32_t kSharedScriptGlobals = 648;  // "hs dist. globals", 44: the scripts' variables that all consoles share
        constexpr uint32_t kTrackedScriptThreads = 652;  // "tracking hs thread", 12: a few numbers about each script thread
        constexpr uint32_t kObjectPlacement = 656;  // "object placement globals": facts about putting objects at their places
        constexpr uint32_t kRenderGameGlobals = 660;  // "render game globals": facts about drawing the game
        constexpr uint32_t kActivePortals = 696;  // "visibility active portals": which openings between rooms are open
        constexpr uint32_t kRandomState = 700;  // "random math": the game's own random numbers, the same each time a film is played
        constexpr uint32_t kCinematicLights = 704;  // "cinematic light globals": the lights that a film scene has put on objects
        constexpr uint32_t kOtherScriptThreads = 708;  // "non-det hs thread", 1316: four more threads for scripts that don't change the game
        constexpr uint32_t kObjectRenderData = 712;  // "OBJ: Render Data": what is kept for drawing objects
        constexpr uint32_t kObservers = 716;  // "observer globals": the cameras of the users: where they are and how they move
        constexpr uint32_t kFirstPersonBones = 724;  // "fp orientations": where the bones of the weapons in the players' hands are
        constexpr uint32_t kFirstPersonWeapons = 728;  // "fp weapons": the weapons that the users see in their own hands, 9264 bytes each
        constexpr uint32_t kTaskRecords = 732;  // "task records": what goes on in the tasks of the squads, 56 bytes each
        constexpr uint32_t kRenderObject = 740;  // "render object": what is noted while objects are drawn
    }

    // About the loaded level's file (always at this address)
    namespace cache_file
    {
        // the loaded level's file: whether it is loaded, +4 where its definitions are, +40 how large that is
        constexpr uint32_t kGlobals = 0x82945F50;
        constexpr uint32_t kHeader = 0x10;       // 0x3000-byte cache file header ('head')
        constexpr uint32_t kTagsHeader = 0x3010; // guest address of the tags header
    }

    // Parts of the game's globals
    namespace game_globals
    {
        constexpr uint32_t kOptions = 16;               // game options; +0 s32 game mode
        constexpr uint32_t kCampaignDifficulty = 332;   // s16
        constexpr int32_t kGameModeCampaign = 1;
        constexpr int32_t kGameModeMultiplayer = 2;
    }

    // Parts of the table that says which player plays at which console and controller
    namespace player_mapping
    {
        constexpr uint32_t kActiveOutputUserCount = 180;  // s16
        constexpr uint32_t kOutputUserPlayers = 184;      // player datum per output user
    }

    // The beginning of any of the game's arrays
    namespace data_array
    {
        constexpr uint32_t kName = 0x00;             // char[32]
        constexpr uint32_t kMaximumCount = 0x20;     // s32
        constexpr uint32_t kElementBytes = 0x24;     // s32
        constexpr uint32_t kSignature = 0x2C;        // 'd@t@'
        constexpr uint32_t kFirstUnallocated = 0x38; // s32
        constexpr uint32_t kActualCount = 0x3C;      // s32
        constexpr uint32_t kElements = 0x44;         // guest address
        constexpr uint32_t kSignatureValue = 0x64407440;
    }

    // Parts of an object's data
    namespace object
    {
        constexpr uint32_t kDefinition = 0;    // tag datum
        constexpr uint32_t kNextSibling = 8;   // object datum, NONE at the end
        constexpr uint32_t kFirstChild = 12;   // object datum, NONE if none
        constexpr uint32_t kParent = 16;       // object datum, NONE if none
        constexpr uint32_t kType = 154;        // s8: object type (below)

        // The types of objects
        enum Type : int8_t
        {
            kBiped = 0,
            kVehicle = 1,
            kWeapon = 2,
            kEquipment = 3,
            kTerminal = 4,
            kProjectile = 5,
            kScenery = 6,
            kMachine = 7,
            kControl = 8,
            kSoundScenery = 9,
            kCrate = 10,
            kCreature = 11,
            kGiant = 12,
            kEffectScenery = 13,
        };
    }

    // Parts of a unit's data (bipeds, vehicles, giants)
    namespace unit
    {
        constexpr uint32_t kParentSeat = 582;     // s16: seat index in the parent's unit seats, NONE if not seated
        constexpr uint32_t kCurrentWeapon = 602;  // s8: index into the weapons (objects::kUnitWeapons), NONE for none
    }

    // Parts of a weapon's data
    namespace weapon
    {
        // For each trigger 12 bytes: +0 what it does
        constexpr uint32_t kTriggerStates = 540;
        constexpr uint32_t kTriggerStateBytes = 12;
    }

    // Parts of an actor
    namespace actor
    {
        constexpr uint32_t kCharacter = 92;            // 'char' tag datum
        constexpr uint32_t kLastGuardianSurge = 760;   // s32 game time, -1 if never
    }

    // Parts of the game's time
    namespace game_time
    {
        constexpr uint32_t kTicksPerSecond = 4;  // u16
        constexpr uint32_t kSecondsPerTick = 8;  // real
        constexpr uint32_t kElapsedTicks = 12;   // s32: the game time
        constexpr uint32_t kSpeed = 16;          // real
    }
}
