// The game's own variables: recorded films of the game, clips from them, and the short films between levels.
// One name for each variable, used by all natives. The value is the variable's address in the game's memory: Load32(kName) reads it.
//
// Comments: "+4" is the place of something in the variable (4 bytes behind its beginning), {a, b, .., +8 c} what lies there one after the
// other. "In it" means: a part of the variable above, with a name of its own because functions use its address directly.
// "(name unconfirmed)": we aren't sure what it is.

#pragma once

#include <cstdint>

namespace h3::native::vars
{
    inline constexpr uint32_t kMovieMemoryUser = 0x827614CC;  // who wants memory: the player of movies

    inline constexpr uint32_t kFilmStreamMemoryUser = 0x827833D0;  // who wants memory: the buffers for films
    inline constexpr uint32_t kClipFile = 0x827833D8;  // the piece of a film that is cut out: the file with the state of the game at its beginning
    inline constexpr uint32_t kClipFileState = 0x82783444;  // 1 while something is written to that file
    inline constexpr uint32_t kClipFilm = 0x82783460;  // the film that the piece is written to

    inline constexpr uint32_t kClipStream = 0x82793470;  // its buffers in memory
    inline constexpr uint32_t kClipHead = 0x82793610;  // what is known about the piece, 512 bytes
    inline constexpr uint32_t kClipBegin = 0x82793810;  // the step (tick) where the piece begins, or -1
    inline constexpr uint32_t kClipEnd = 0x82793814;  // the step where it ends, or -1
    inline constexpr uint32_t kClipName = 0x82793818;  // (wide letters) the name that the player gave it
    inline constexpr uint32_t kClipTask = 0x82793938;  // the work of storing or sending it
    inline constexpr uint32_t kClipController = 0x8279393C;  // whose controller cuts the piece, or -1
    inline constexpr uint32_t kClipState = 0x82793954;  // what is being done with the piece: 3 it is recorded, 4 it is there, 6 it is played ..
    inline constexpr uint32_t kContentMemory = 0x82793964;  // the store for the lists of the players' files

    inline constexpr uint32_t kMoviePieces = 0x827E86E0;  // which pieces of memory the movie has

    // the ten pieces of the film that is written, 24 bytes each: {its state, +4 where it begins in the file, +8 how it went, ..}
    inline constexpr uint32_t kFilmPieces = 0x827F4220;
    inline constexpr uint32_t kFilmPiecePlaces = 0x827F4224;  // in it: where the piece begins in the file
    inline constexpr uint32_t kFilmPieceResults = 0x827F4228;  // in it: how the writing went

    inline constexpr uint32_t kFilmPackMemory = 0x828A1EF4;  // the memory for packing films, or 0

    inline constexpr uint32_t kMoviePieceCount = 0x828C29BC;  // how many pieces of memory the movie has

    inline constexpr uint32_t kFilmTick = 0x8294E3AC;  // the film that is recorded or played: at which tick it is
    // in the same: {(byte) its state, .., its name, .., +66056 the tick to jump to, +66060 stop there}
    inline constexpr uint32_t kFilm = 0x8294E3B0;
    inline constexpr uint32_t kFilmFile = 0x8294E3F0;  // in it: the file of the film: {how it is opened, ..}; not 0 while it is recorded

    inline constexpr uint32_t kFilmOptions = 0x8294E694;  // in it: the rules of the game in the film

    inline constexpr uint32_t kFilmLastTick = 0x8295DEA8;  // in it: how many ticks the film has

    inline constexpr uint32_t kFilmFileTick = 0x8295E3FC;  // in it: which tick was read or written last
    inline constexpr uint32_t kFilmStream = 0x8295E400;  // in it: where its file is read
    inline constexpr uint32_t kFilmIsOpen = 0x8295E5A0;  // in it (byte): the film is open
    inline constexpr uint32_t kFilmFirstPlace = 0x8295E5A4;  // in it: where in the file the first tick begins, or -1
    inline constexpr uint32_t kFilmSpeed = 0x8295E5AC;  // in it: how fast it plays
    inline constexpr uint32_t kFilmSpeedIsSet = 0x8295E5B0;  // in it (byte): 1 when somebody has set the speed
    inline constexpr uint32_t kFilmHasEnded = 0x8295E5B2;  // in it (byte): 1 when it was ended
    inline constexpr uint32_t kFilmEndTime = 0x8295E5B4;  // in it: when, in milliseconds
    inline constexpr uint32_t kFilmForwardTick = 0x8295E5B8;  // in it: to which tick it runs fast, or -1
    inline constexpr uint32_t kFilmForwardIsJump = 0x8295E5BC;  // in it (byte): 1 if this belongs to a jump
    inline constexpr uint32_t kFilmJump = 0x8295E5C0;  // in it: which kind of jump is wished, 0 none
    inline constexpr uint32_t kFilmJumpTick = 0x8295E5C4;  // in it: to where, or -1
    inline constexpr uint32_t kFilmShownTick = 0x8295E5C8;  // in it: which tick is told to the player meanwhile, or -1
    inline constexpr uint32_t kFilmTurnCameras = 0x8295E5CC;  // in it: how often the cameras must be set after a jump
    inline constexpr uint32_t kFilmCameraBits = 0x8295E5D0;  // in it: bit 0: the film has a camera of its own; +4 is kFilmCamera
    inline constexpr uint32_t kFilmCamera = 0x8295E5D4;  // in it: that camera
    inline constexpr uint32_t kFilmHasProblem = 0x8295E5F8;  // in it (byte): 1 when the player should be told that something didn't work
    inline constexpr uint32_t kFilmProblem = 0x8295E5FC;  // in it: what
    inline constexpr uint32_t kFilmMayWrite = 0x8295E600;  // in it (byte): goes to the function that opens the file (name unconfirmed)
    inline constexpr uint32_t kFilmSoundWaits = 0x8295E603;  // in it (byte): 1 when a map ends, 0 when one begins (name unconfirmed)
    inline constexpr uint32_t kFilmsAreReady = 0x8295E604;  // in it (byte): 1 from the start of the program to its end

    inline constexpr uint32_t kMovieRuns = 0x829E7980;  // (byte) 1 while a short film of the game runs; +324 there is a second one
    inline constexpr uint32_t kMoviesAreReady = 0x829E7981;  // (byte) 1 when the part for short films has begun
    inline constexpr uint32_t kMovieMustStop = 0x829E7984;  // (byte) set when a level is loaded or the main loop stood still (name unconfirmed)
    inline constexpr uint32_t kMovieCantBeSkipped = 0x829E7986;  // (byte) 1 while a film runs that can't be left out
    // how the film is played: bits; also used for the numbers of the picture that it is drawn with
    inline constexpr uint32_t kMovieOptions = 0x829E79A0;
    inline constexpr uint32_t kNextMovieIsKnown = 0x829E7AA8;  // 1 when a film has been named that comes next
    inline constexpr uint32_t kMoviePlayer = 0x829E7AB8;  // what plays the films
    // set to 1.0 when a film begins (how loud or how large it is); the water also uses it as a factor (name unconfirmed)
    inline constexpr uint32_t kMovieLoudness = 0x829E7AC0;
    inline constexpr uint32_t kMovieIsShown = 0x829E7AC8;  // 1 when the first picture was shown
    inline constexpr uint32_t kMovieIsWanted = 0x829E7ADC;  // 1 while a film is loaded or must begin at once
    inline constexpr uint32_t kMovie = 0x829E7AE4;  // the film that is open, or 0
    inline constexpr uint32_t kMoviePictureIsFree = 0x829E7AE8;  // in it (bytes): which of its pictures can be unpacked into

    inline constexpr uint32_t kMovieMemory = 0x829E7E54;  // the memory for films, or 0

    // the memory for loading and saving films: {(byte) it is there, .., +12 how much less, +16 how many users wait, ..}
    inline constexpr uint32_t kFilmBuffers = 0x82F02D04;
    inline constexpr uint32_t kFilmBuffersLess = 0x82F02D10;  // in it: what was taken away from it
    inline constexpr uint32_t kFilmBuffersHolds = 0x82F02D14;  // in it: how many hold it
    // the stored states of the film: {how many bytes, +4 the 16 states, 24 bytes each, +388 when the first was stored, .., +392 when the last jump
    // was, +396 (byte) a state was loaded}
    inline constexpr uint32_t kFilmStates = 0x82F02E40;
    inline constexpr uint32_t kFilmStateList = 0x82F02E44;  // in it: the 16 states: {.., +4 the tick, ..}
    inline constexpr uint32_t kFilmStateTicks = 0x82F02E48;  // in it: the tick of each
    inline constexpr uint32_t kFilmStatesLast = 0x82F02FC4;  // in it: when the last state was stored
    inline constexpr uint32_t kFilmJumpTime = 0x82F02FC8;  // in it: when the last jump was
    inline constexpr uint32_t kFilmStateWasLoaded = 0x82F02FCC;  // in it (byte): 1 when a state has been loaded
}
