// The game's own variables: the loaded level, its tags, the files with levels, and saved games.
// One name for each variable, used by all natives. The value is the variable's address in the game's memory: Load32(kName) reads it.
//
// Comments: "+4" is the place of something in the variable (4 bytes behind its beginning), {a, b, .., +8 c} what lies there one after the
// other. "In it" means: a part of the variable above, with a name of its own because functions use its address directly.
// "(name unconfirmed)": we aren't sure what it is.

#pragma once

#include <cstdint>

namespace h3::native::vars
{
    // (byte) 1 while the memory for level files may be used for other things, too (name unconfirmed)
    inline constexpr uint32_t kMayUseFileMemory = 0x8272F77F;

    inline constexpr uint32_t kScenarioTagNumber = 0x8274B794;  // the tag of the loaded level (its "scenario"), or -1
    inline constexpr uint32_t kGameGlobalsTagNumber = 0x8274B798;  // the tag with the settings of the whole game ("globals"), or -1
    // which set of the level's parts is loaded (36 bytes each, at +88 of the level's content), or -1
    inline constexpr uint32_t kZoneSet = 0x8274B79C;
    inline constexpr uint32_t kLoadedLanguage = 0x8274B7A0;  // the language whose texts are loaded, or -1
    // (byte) set when a saved game has been written or dropped, for the main loop; +4 the work of writing, +8 it is done (name unconfirmed)
    inline constexpr uint32_t kGameWasSaved = 0x8274B7A4;
    // the store of loaded pieces of levels: {.., +8 what is known about the loaded file, 0 without one}
    inline constexpr uint32_t kResourceStore = 0x8274B898;
    // the object that loads pieces of a level while the game runs, or 0; {.., +607 (byte) the game must wait}
    inline constexpr uint32_t kDataLoader = 0x8274B8A0;

    inline constexpr uint32_t kLevelCopyMemoryUser = 0x8275DE68;  // who wants memory: the copies of levels on the hard disk
    // reads a packed level from the disc: {.., +4 file, +8 how far, +12 done, +16 the sum, +20 and +21 (bytes) is at work, .., +60 ..}
    inline constexpr uint32_t kLevelUnpacker = 0x8275DE6C;

    // where the settings of the whole game are (the content of the tag "globals"): {.., +380 how many materials, +384 the materials, 368 bytes each,
    // .., +1272 the tag with the usual shaders, .., +1304 the usual grass settings}
    inline constexpr uint32_t kGameGlobalsTag = 0x827CF604;
    // for the main thread and the drawing: where the shape of each of the level's parts (up to 16) is; 256 bytes for each, the parts' other tables
    // behind
    inline constexpr uint32_t kStructureTable = 0x827CF608;
    inline constexpr uint32_t kStructurePieces = 0x827CF64C;  // in it, 12 bytes for each part: where the shapes of its pieces are

    // where the content of the loaded level (its "scenario") is: {.., +24 its parts, 108 bytes each {.., +12 the part's tag}, .., +1820 how many
    // objectives, +1824 the objectives, ..}
    inline constexpr uint32_t kScenario = 0x827CFF08;
    inline constexpr uint32_t kTagAddresses = 0x827CFF0C;  // where the table of all tags is: 8 bytes for each: {which kind, +4 where its content is}

    // the loading of a level: {which one, +12 (byte) it is shown, +16 who reads or which stage, +20 the sizes of the three stages, +32 how much
    // is left in each, +44 how far it is, 0 to 1}
    inline constexpr uint32_t kLoadingProgress = 0x827DB5EC;
    inline constexpr uint32_t kLoadingIsShown = 0x827DB5F8;  // in it (byte): 1 while the loading of a level is shown
    inline constexpr uint32_t kLoadingStage = 0x827DB5FC;  // in it: which of the three stages runs, or -1
    inline constexpr uint32_t kLoadingSizes = 0x827DB600;  // in it: how much there is to do in the first stage
    inline constexpr uint32_t kLoadingSizeSecond = 0x827DB604;  // in it: in the second
    inline constexpr uint32_t kLoadingSizeThird = 0x827DB608;  // in it: in the third
    inline constexpr uint32_t kLoadingLeftFirst = 0x827DB60C;  // in it: how many bytes are left in the first stage
    inline constexpr uint32_t kLoadingLeftSecond = 0x827DB610;  // in it: in the second
    inline constexpr uint32_t kLoadingLeftThird = 0x827DB614;  // in it: in the third
    inline constexpr uint32_t kLoadingDone = 0x827DB618;  // in it: how far the loading is, 0 to 1

    inline constexpr uint32_t kClusterWalkRuns = 0x827F0308;  // for each thread, 0x4008 bytes: 1 while somebody walks through a list of objects
    inline constexpr uint32_t kClusterWalkNumber = 0x827F030C;  // the number of that walk, then one for each object: the last walk that has found it

    // the last level that map_choose_to_copy chose: {the campaign, +4 the map, +8 its file}
    inline constexpr uint32_t kChosenMapRemembered = 0x828973C0;

    inline constexpr uint32_t kHasStorage = 0x828A1EAD;  // (byte) 1 if there is a place for files that are kept for a while (the hard disk)
    inline constexpr uint32_t kRunsFromDisc = 0x828A1EAF;  // (byte) 1 if the game runs from the disc, so that levels are copied to the hard disk
    inline constexpr uint32_t kActiveParts = 0x828A1ECC;  // which parts of the level are loaded, one bit for each
    inline constexpr uint32_t kActiveZones = 0x828A1ED0;  // which zones ("designer zones") are loaded, one bit for each
    inline constexpr uint32_t kActiveZonesExtra = 0x828A1ED4;  // which of them are loaded in addition, the first list
    inline constexpr uint32_t kActiveCinematics = 0x828A1ED8;  // which cinematics are loaded, one bit for each
    inline constexpr uint32_t kActiveCinematicsExtra = 0x828A1EDC;  // which of them in addition
    inline constexpr uint32_t kNextNumbersAreKnown = 0x828A1F75;  // (byte) 0: the numbers in kNextFileNumbers must be handed on
    inline constexpr uint32_t kLevelsAreNotCopied = 0x828A1F76;  // (byte) 1 when levels aren't copied to the hard disk

    inline constexpr uint32_t kNextFileNumbers = 0x828C297C;  // for each kind of stored file the number for its next name

    // about saved games: {.., +2 and +3 (bytes), +4 how many places, +8 which place, ..}, 0x1F388 bytes
    inline constexpr uint32_t kSavedGames = 0x828C4A50;

    inline constexpr uint32_t kGameMemory = 0x828E3D98;  // where the state of the game lies in memory: all that a saved game has
    inline constexpr uint32_t kGameStateSum = 0x828E3DA8;  // a sum that is made while the game's state is set up: whether two games fit together
    inline constexpr uint32_t kGameStateHeader = 0x828E3DB0;  // the head of that state: {the sum, .., the level ..}
    inline constexpr uint32_t kGameWasLoaded = 0x828E3DB4;  // (byte) 1 when the state comes from a saved game
    // the packed state of the game, for films and for consoles that join: {(byte) it is there, ..}
    inline constexpr uint32_t kPackedState = 0x828E3DB8;
    inline constexpr uint32_t kPackedStateIsSent = 0x828E3DB9;  // (byte) a second mark (name unconfirmed)
    inline constexpr uint32_t kGameMemoryPhysical = 0x828E3DBC;  // where the memory for the state was given out, to give it back
    inline constexpr uint32_t kGameMemorySize = 0x828E3DC0;  // belongs to it (name unconfirmed)
    inline constexpr uint32_t kPackedStateData = 0x828E3DC4;  // in kPackedState: where the packed state is
    inline constexpr uint32_t kPackedStateRoom = 0x828E3DC8;  // in it: how much room there is
    inline constexpr uint32_t kPackedStateSize = 0x828E3DCC;  // in it: how large the packed state is
    inline constexpr uint32_t kPackedStateStep = 0x828E3DD0;  // in it: how far it is: 1 a part has come, 3 it can be used
    // the state of the game that several threads share: a set of addresses like the one for each thread
    inline constexpr uint32_t kSharedGameState = 0x828E3DD8;

    // the level file that is loaded: {(byte) it is loaded, +4 where its definition is, .., +40 how large that is, ..}
    inline constexpr uint32_t kLevelFile = 0x82945F50;

    inline constexpr uint32_t kLevelChecksum = 0x82946210;  // in it: the number that stands for this version of the level
    inline constexpr uint32_t kLevelPartitionMemory = 0x82946278;  // in it: where the first part of the level's data is in memory
    inline constexpr uint32_t kLevelPartitionSize = 0x8294627C;  // in it: how large that part is; the others follow, 8 bytes each
    inline constexpr uint32_t kLevelUserFiles = 0x829462CC;  // in it: what belongs to the users' files

    // where the head of the list of all tags is: {how many kinds, +4 where the kinds are, +8 how many tags, +12 where they are, ..}
    inline constexpr uint32_t kTagTable = 0x82948F60;

    inline constexpr uint32_t kStateMemoryIsThere = 0x8294A4AC;  // (byte) 1 when the memory for storing the game's state was taken
    inline constexpr uint32_t kStateMemory = 0x8294A4B0;  // where it is
    inline constexpr uint32_t kStateMemorySize = 0x8294A4B4;  // how large it is
    inline constexpr uint32_t kSavedGameMemory = 0x8294A4B8;  // in it: where a saved game is put together
    inline constexpr uint32_t kSavedGameSize = 0x8294A4C0;  // how large a saved game is, 0x7E0000
    inline constexpr uint32_t kSavedGameKind = 0x8294A4C4;  // where games are saved: 1 or 2
    inline constexpr uint32_t kSavedGameCopy = 0x8294A4C8;  // the memory with a saved game, or 0
    inline constexpr uint32_t kSavedFilesAreGood = 0x8294A4D6;  // (byte) 1 when the two files for saved games are open
    inline constexpr uint32_t kSavedFiles = 0x8294A4D8;  // the handles of these two files
    inline constexpr uint32_t kSavedGameTemporary = 0x8294A4E4;  // memory for writing, or 0
    inline constexpr uint32_t kSavedSumIsDone = 0x8294A4EC;  // 1 when the sum over the saved game is worked out

    // which kind of level is loaded: 0 none, 1 the menu, 2 to 6 others; +4 is kLevelState, +270 (byte) stopped
    inline constexpr uint32_t kLevelStage = 0x8295E608;
    inline constexpr uint32_t kLevelState = 0x8295E60C;  // what the loading of the level does now, 0 to 6 (2: the rules must be checked)
    inline constexpr uint32_t kLevelName = 0x8295E610;  // the name of the level that is loaded, 260 characters
    inline constexpr uint32_t kLevelIsLoading = 0x8295E713;  // (byte) 0 when a level is taken away or loaded (name unconfirmed)
    inline constexpr uint32_t kLevelIsKept = 0x8295E714;  // (byte) 1 if the same level begins again
    inline constexpr uint32_t kStaysInMatch = 0x8295E716;  // (byte) 1 if the game goes from one match to the next without the menu

    inline constexpr uint32_t kMatchFileState = 0x8296DF48;  // {(byte) ask again, +1 (byte) it is stored, .., +12 its name}
    // where the table of the campaigns is; +4 to +12 other tables, .., +344 a text, .., +1794 (byte) they were read
    inline constexpr uint32_t kCampaigns = 0x8296E058;
    inline constexpr uint32_t kCampaignLevels = 0x8296E05C;  // where the table of their levels is
    inline constexpr uint32_t kLevelPictures = 0x8296E060;  // where the table of the levels' pictures is
    inline constexpr uint32_t kMatchLevels = 0x8296E064;  // where the table of the levels for multiplayer games is

    inline constexpr uint32_t kLevelsTask = 0x8296E3C8;  // the task that reads the descriptions of the levels, or -1

    inline constexpr uint32_t kLevelsTaskIsDone = 0x8296E754;  // 1 when that task is done
    inline constexpr uint32_t kLevelsAreReady = 0x8296E75A;  // (byte) 1 when the tables of levels may be used

    // the level files on the hard disk, 12,304 bytes each: {the file's handle, .., +8 the head, .., +36 its path, .., +372 its date ..}
    inline constexpr uint32_t kLevelCopies = 0x829AE8C0;
    inline constexpr uint32_t kLevelCopyHeads = 0x829AE8C8;  // in it: the head of each file
    inline constexpr uint32_t kLevelCopyPaths = 0x829AE8E4;  // in it: its path
    inline constexpr uint32_t kLevelCopyIsWhole = 0x829AEA0A;  // in it (byte): not 0 if the head can be used (name unconfirmed)

    inline constexpr uint32_t kLevelCopySums = 0x829AED64;  // in it: the sums over its parts

    inline constexpr uint32_t kLevelCopyInUse = 0x829DB9B0;  // which of them is the level that is loaded, or -1
    inline constexpr uint32_t kLevelCopyWanted = 0x829DB9B4;  // which one is read ahead for the next level, or -1

    // what is copied to the hard disk now: {.., the name of the level, how far, ..}, 0x3358 bytes
    inline constexpr uint32_t kLevelCopying = 0x829DC200;

    inline constexpr uint32_t kLevelCopyTask = 0x829DF218;  // the task that copies, or -1

    inline constexpr uint32_t kMapsFolder = 0x8319A3E0;  // where the text with the folder of the levels is; set when it is needed for the first time
}
