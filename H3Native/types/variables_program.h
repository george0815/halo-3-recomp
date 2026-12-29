// The game's own variables: the program itself: threads, locks, memory, files, the main loop, scripts and the console.
// One name for each variable, used by all natives. The value is the variable's address in the game's memory: Load32(kName) reads it.
//
// Comments: "+4" is the place of something in the variable (4 bytes behind its beginning), {a, b, .., +8 c} what lies there one after the
// other. "In it" means: a part of the variable above, with a name of its own because functions use its address directly.
// "(name unconfirmed)": we aren't sure what it is.

#pragma once

#include <cstdint>

namespace h3::native::vars
{
    inline constexpr uint32_t kLibraryLanguage = 0x82721220;  // which language the C library works in; +200 is its table of kinds of letters

    inline constexpr uint32_t kFractionFunctions = 0x82721620;  // the C library's functions that print and read fractions, at +24, +32 and +36

    // (byte) 1 when the player has agreed to the conditions of the test version (the page alpha_legal sets it)
    inline constexpr uint32_t kTestNoticeWasRead = 0x8272C4E3;

    // the game's own variables for scripts: for each, where its description is {.., +4 its address}
    inline constexpr uint32_t kGameScriptGlobals = 0x82742678;

    inline constexpr uint32_t kScriptValueTexts = 0x82744F90;  // for each kind of value in scripts, the function that makes a text of it, or 0

    inline constexpr uint32_t kConsoleLanguage = 0x8274B540;  // the language of the console, or -1 if it wasn't asked for yet

    inline constexpr uint32_t kCacheMemory = 0x8274B7EC;  // the store (an object with functions) that most tables get their memory from
    inline constexpr uint32_t kGameStateMemory = 0x8274B800;  // the store of the game's state, which can be saved as a whole
    inline constexpr uint32_t kMainMemory = 0x8274B80C;  // the store that long-lived memory comes from

    inline constexpr uint32_t kStackedCount = 0x8275BFF4;  // how many entries are on the physics' own stack

    inline constexpr uint32_t kSavedGameMemoryUser = 0x8275DD60;  // who wants memory: writing a saved game (an object that big_memory_get can ask)
    inline constexpr uint32_t kSavedGamePoolUser = 0x8275DD64;  // the same for the state of a saved game
    inline constexpr uint32_t kFileQueue = 0x8275DEB0;  // reads and writes files on a thread of its own

    inline constexpr uint32_t kShortScale = 0x827C8888;  // 1/8192, made from its parts at the first use
    inline constexpr uint32_t kTimeScaleGuard = 0x827C888C;  // bit 0: the next number is there already
    inline constexpr uint32_t kTimeScale = 0x827C8890;  // 256 for a second, made at the first use
    inline constexpr uint32_t kFractionScale = 0x827C8894;  // 8192 for 1, made at the first use
    inline constexpr uint32_t kFractionScaleGuard = 0x827C8898;  // bit 0: that number is there already
    inline constexpr uint32_t kShortScaleGuard = 0x827C88A4;  // bit 0: kShortScale is there already

    inline constexpr uint32_t kFileTasks = 0x827CFF14;  // the work with files, 312 bytes for each: {.., +308 the next one}
    inline constexpr uint32_t kFileTaskNext = 0x827D0048;  // in the first of them: the next one

    inline constexpr uint32_t kFileTasksFree = 0x827D1D8C;  // the first entry that is free
    inline constexpr uint32_t kFileTasksFirst = 0x827D1D90;  // the first task that waits, in the order of importance

    inline constexpr uint32_t kStatusLines = 0x827D4F18;  // the lines of text for the makers of the game

    inline constexpr uint32_t kMemoryUsers = 0x827DAF18;  // who wants to know when the borders in memory change: a chain, or 0
    inline constexpr uint32_t kMemoryLevel = 0x827DAF1C;  // how deep the borders in memory are nested: which entry of the list counts now
    inline constexpr uint32_t kMemoryBegins = 0x827DAF2C;  // the list, 20 bytes for each level: {.., where the free memory begins, +4 where it ends}
    inline constexpr uint32_t kMemoryEnds = 0x827DAF30;  // in it: where the free memory ends

    inline constexpr uint32_t kLastFileError = 0x827DB1D4;  // the console's number for why the last work with a file failed
    inline constexpr uint32_t kReportHistory = 0x827DB1EA;  // a text about the reports that were sent, 1,023 letters (name unconfirmed)

    inline constexpr uint32_t kMainLoopIsBusy = 0x827DB61D;  // (byte) set to 0 when the main loop starts and when a game ends (name unconfirmed)

    // the seed of random numbers for what is only seen or heard, and doesn't change the game
    inline constexpr uint32_t kSeedForEffects = 0x827E3648;

    inline constexpr uint32_t kStatusShowFunction = 0x827E8788;  // tells somebody that a line of text begins: a function, or 0
    inline constexpr uint32_t kStatusReportFunction = 0x827E878C;  // the same for a line in between
    inline constexpr uint32_t kStatusHideFunction = 0x827E8790;  // the same when it ends
    inline constexpr uint32_t kStatusFunctionValue = 0x827E8794;  // what these three functions get
    inline constexpr uint32_t kStatusOtherValue = 0x827E87A4;  // the same for the functions of the second listener
    inline constexpr uint32_t kStatusIsQuiet = 0x827E87A8;  // (byte) not 0 when nobody is to be told
    inline constexpr uint32_t kStatusIsShown = 0x827E87A9;  // (byte) 1 while a line about the loading is shown
    inline constexpr uint32_t kStatusText = 0x827E87AA;  // that line, 256 letters
    inline constexpr uint32_t kStatusValueFirst = 0x827E88AC;  // two numbers that belong to the line; set to 0 when it begins (name unconfirmed)
    inline constexpr uint32_t kStatusValueSecond = 0x827E88B0;  // the second (name unconfirmed)

    // where the table of the pieces that the level's scripts consist of is, 24 bytes each: {.., +8 the next one, +16 the first value}
    inline constexpr uint32_t kScriptNodes = 0x827EA8E0;

    // (byte) for the makers of the game: show the scripts' variables (name unconfirmed)
    inline constexpr uint32_t kScriptsShowAllVariables = 0x827EAD0A;
    inline constexpr uint32_t kScriptsShowAllVariablesToo = 0x827EAD0B;  // (byte) the same, the second half (name unconfirmed)

    // (byte) nobody sets it: the main loop looks here whether the game stands still (name unconfirmed)
    inline constexpr uint32_t kNeverFreezes = 0x828A1EAC;
    // (byte) 1 while there is memory that is kept for one purpose (to pack or unpack a picture)
    inline constexpr uint32_t kSetApartIsOn = 0x828A1EB8;
    inline constexpr uint32_t kSetApartKind = 0x828A1EBC;  // which kind of request gets it
    inline constexpr uint32_t kSetApartMemory = 0x828A1EC0;  // where it is
    inline constexpr uint32_t kSetApartSize = 0x828A1EC4;  // how large it is
    inline constexpr uint32_t kSetApartUsed = 0x828A1EC8;  // how much of it is used
    inline constexpr uint32_t kChecksRounding = 0x828A1EF0;  // (byte) 1 to check how the processor rounds (for the makers of the game)
    inline constexpr uint32_t kThreadHandles = 0x828A1F08;  // the console's handle for each kind of thread
    inline constexpr uint32_t kThreadNumbers = 0x828A1F2C;  // and its number

    inline constexpr uint32_t kCrashReportsAreFull = 0x828C29C6;  // (byte) not 0: a report has all of the memory, and is shown

    inline constexpr uint32_t kSharedHeap = 0x828C4274;  // the memory that many parts of the game share for the console's tasks
    inline constexpr uint32_t kAsyncTaskHelper = 0x828C4448;  // the work with the console's own tasks, or 0

    inline constexpr uint32_t kSharedBuffersAreReady = 0x828C4949;  // (byte) whether the shared buffers were set up

    // what the main loop was asked for, one byte for each wish: {play the first film, .., +71 and +72 save, .., +77 change to the zone set at
    // +92, +78 load the one at +96, .., +82 load the level in a new state, which is described at +100 to +112}
    inline constexpr uint32_t kMainRequests = 0x82948F78;
    // in it (byte): 1 when the first film is over
    inline constexpr uint32_t kIntroFilmIsOver = 0x82948F79;
    inline constexpr uint32_t kMainWishCore = 0x82948FBE;  // in it (byte): 0 when the state for tests is to be stored or loaded
    inline constexpr uint32_t kMainWishRestart = 0x82948FBF;  // in it (byte): begin the level again
    inline constexpr uint32_t kMainWishRestartKind = 0x82948FC0;  // in it (byte): in which way
    inline constexpr uint32_t kMainWishRevert = 0x82948FC1;  // in it (byte): go back to the last saved place
    inline constexpr uint32_t kMainWishSkip = 0x82948FC2;  // in it (byte): leave out the cinematic
    inline constexpr uint32_t kMainWishLeave = 0x82948FC3;  // in it (byte): end the game and go home
    inline constexpr uint32_t kMainWishStop = 0x82948FC6;  // in it (byte): 1 while the picture stands still because a level is about to change
    inline constexpr uint32_t kMainWishZones = 0x82948FCA;  // in it (byte): pieces of the level should be loaded or removed
    inline constexpr uint32_t kMainPackedStateIsNew = 0x82948FCC;  // in it (byte): a packed state has come from another console
    inline constexpr uint32_t kMainZonesToRemove = 0x82948FDC;  // in it: which zones to take away
    inline constexpr uint32_t kMainZonesToAdd = 0x82948FE0;  // in it: which zones to add
    inline constexpr uint32_t kMainCinematicsToRemove = 0x82948FE4;  // in it: which cinematics to take away
    inline constexpr uint32_t kMainCinematicsToAdd = 0x82948FE8;  // in it: which cinematics to add
    inline constexpr uint32_t kCrashNote = 0x82949030;  // what is noted about a crash: {not 0 = there is one, ..}

    // the piece of memory that the program takes from the console at its start: {.., +8 where the free part begins, +12 how much}
    inline constexpr uint32_t kSystemStore = 0x82949A98;
    inline constexpr uint32_t kThreadsMustEnd = 0x82949AA8;  // for each kind of thread: 1 if it has to end
    inline constexpr uint32_t kThreadsHaveCrashed = 0x82949ACC;  // for each kind of thread: 1 if it has crashed
    // in it, for the thread that reads files: 1 when files (films, streams) must not be used any more
    inline constexpr uint32_t kFilesAreOff = 0x82949AD8;
    inline constexpr uint32_t kThreadsRun = 0x82949AF0;  // 1 when the threads of the game were started
    // the locks and signals of the game, 48 bytes each: {(byte) .., +4 who holds it, +8 how often, +12 the console's lock}; from +2212 on a number
    // for each thread, 48 bytes apart, and +8 its signal
    inline constexpr uint32_t kLocks = 0x82949AF4;
    inline constexpr uint32_t kLockOwners = 0x82949AF8;  // in it: which thread holds a lock
    inline constexpr uint32_t kLockDepths = 0x82949AFC;  // in it: how often it is held
    inline constexpr uint32_t kLockObjects = 0x82949B00;  // in it: the console's lock

    inline constexpr uint32_t kCatalogueLockOwner = 0x82949DEC;  // in kLocks, the lock for what the users have stored: who holds it
    inline constexpr uint32_t kCatalogueLockDepth = 0x82949DF0;  // how often
    inline constexpr uint32_t kCatalogueLock = 0x82949DF4;  // that lock itself
    inline constexpr uint32_t kLevelsLockDepth = 0x82949E14;  // the lock for the lists of levels: how often it is held
    inline constexpr uint32_t kLevelsLock = 0x82949E18;  // that lock itself
    inline constexpr uint32_t kTasksLockOwner = 0x82949E58;  // the lock of the console's tasks: who holds it
    inline constexpr uint32_t kTasksLockDepth = 0x82949E5C;  // how often
    inline constexpr uint32_t kTasksLock = 0x82949E60;  // that lock itself

    // the locks that wait with the console's help, 12 bytes each: {who holds it, how often, its handle}
    inline constexpr uint32_t kWorkLocks = 0x8294A324;
    inline constexpr uint32_t kWorkLockDepth = 0x8294A330;  // in it, the lock of the work for other threads: how often it is held
    inline constexpr uint32_t kWorkLockHandle = 0x8294A334;  // its handle
    inline constexpr uint32_t kEventObjects = 0x8294A34C;  // the console's handles for signals
    inline constexpr uint32_t kPictureEvent = 0x8294A37C;  // in it: the signal that a picture was shown
    inline constexpr uint32_t kCounterObjects = 0x8294A3A0;  // the console's handles for counting signals
    // {1 while the state of the game is changed as a whole, +4 what graphics_chip_take gave}
    inline constexpr uint32_t kStateIsChanging = 0x8294A4FC;
    // states of the game that threads hold, 3,208 bytes each: {who wants to know .., +84 how many hold it, +88 where its data is, +112 its lock}
    inline constexpr uint32_t kHeldStates = 0x8294A504;
    inline constexpr uint32_t kHeldStateCounts = 0x8294A558;  // in it: how many hold it
    inline constexpr uint32_t kHeldStateData = 0x8294A55C;  // in it: where its data is
    inline constexpr uint32_t kHeldStateLocks = 0x8294A574;  // in it: its lock

    inline constexpr uint32_t kHeldStateWatchers = 0x8294B17C;  // in it: who is told about changes
    inline constexpr uint32_t kSharedStatePart = 0x8294B18C;  // in the held states, the one of the main memory: its parts
    inline constexpr uint32_t kSharedStatePlaces = 0x8294B208;  // in it: where each part begins, 24 bytes for each

    inline constexpr uint32_t kDrawStatePart = 0x8294BE14;  // the one of what is drawn: its parts
    inline constexpr uint32_t kDrawStatePlaces = 0x8294BE90;  // in it: where each part begins, 24 bytes for each

    inline constexpr uint32_t kMappingStatePart = 0x8294CA9C;  // the one that isn't stored in films: its parts
    inline constexpr uint32_t kMappingStateCount = 0x8294CB08;  // in it: how many places there are
    inline constexpr uint32_t kMappingStatePlaces = 0x8294CB18;  // in it: where each part begins, 24 bytes for each

    // the store of large pieces of memory that is always there: {.., +8 where they come from, +12 for each its owner and its address, .., +60 one bit
    // for each that is in use}; data_make and the short films take from it, too
    inline constexpr uint32_t kMainStore = 0x8296E760;
    inline constexpr uint32_t kLevelStore = 0x8296E764;  // the one that is there while a level runs, or 0
    // who gets memory from there when a level begins and ends, 8 bytes each: {the object with its functions, ..}
    inline constexpr uint32_t kStoreUsers = 0x8296E76C;
    inline constexpr uint32_t kPictureStoreUser = 0x8296E77C;  // in it: the list of pictures
    inline constexpr uint32_t kStateStoreUser = 0x8296E784;  // in it: the state of the game
    inline constexpr uint32_t kSavedStoreUser = 0x8296E78C;  // in it: the saved games
    inline constexpr uint32_t kPackedStoreUser = 0x8296E794;  // in it: the packed state of the game

    inline constexpr uint32_t kLibraryFiles = 0x831DB400;  // the C library: where its table of open files is
}
