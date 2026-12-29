// The game's own variables: sounds, and the loudspeaker who comments a match.
// One name for each variable, used by all natives. The value is the variable's address in the game's memory: Load32(kName) reads it.
//
// Comments: "+4" is the place of something in the variable (4 bytes behind its beginning), {a, b, .., +8 c} what lies there one after the
// other. "In it" means: a part of the variable above, with a name of its own because functions use its address directly.
// "(name unconfirmed)": we aren't sure what it is.

#pragma once

#include <cstdint>

namespace h3::native::vars
{
    inline constexpr uint32_t kEngineLock = 0x8272BD84;  // the lock of the console's sound library

    inline constexpr uint32_t kTransitionTables = 0x827490B8;  // tables of ways to go from 0 to 1, 1024 bytes for each

    inline constexpr uint32_t kMainVolume = 0x8274B6B8;  // sound_global_room_gain: how loud everything is

    inline constexpr uint32_t kSoundsSent = 0x827613C0;  // a list between two threads: messages for the thread that plays sounds
    inline constexpr uint32_t kSoundMessagesFree = 0x827613C8;  // the list of message blocks that can be used again

    // the lock of the sound system: {the console's lock, +4 how often it is held, +8 by which thread, +12 (byte) the level to go back to}
    inline constexpr uint32_t kAudioLock = 0x827CEBD8;
    inline constexpr uint32_t kAudioHardware = 0x827CEC48;  // the object that stands for the sound chip: {.., +68 the list of what waits}

    inline constexpr uint32_t kSoundChannels = 0x827D1F08;  // where the table of the sound channels is, 36 bytes each
    inline constexpr uint32_t kPlayedSounds = 0x827D1F0C;  // where the table of the sounds that play is, 192 bytes each
    // where the state of the sound is: {the listeners, 80 bytes each, .., +155 (byte) everything stands still, .., +656 how many channels there are}
    inline constexpr uint32_t kSoundSystem = 0x827D1F10;

    inline constexpr uint32_t kSoundFadeWaits = 0x827E3631;  // (byte) 1 if the sound still has to fade out at the end of a round
    // where the table of the pieces of sounds in memory is, 40 bytes each: {.., +8 where the data is}
    inline constexpr uint32_t kSoundPieces = 0x827E3634;
    inline constexpr uint32_t kSoundMemory = 0x827E3638;  // where the memory for these pieces begins
    // the store that shares out this memory: {.., +60 how large a block is, as a power of 2}
    inline constexpr uint32_t kSoundPageCache = 0x827E363C;
    // where the content of the tag with all sounds is: {.., +4 the kinds of sound, 3 bytes each, .., +152 the parts, 20 bytes each, .., +176 12 bytes
    // for each sound file: {.., +4 where its data is}}
    inline constexpr uint32_t kSoundTags = 0x827E3640;
    inline constexpr uint32_t kSoundTagsAreWide = 0x827E3644;  // (byte) which of its two counts of variants is the right one
    inline constexpr uint32_t kSoundImpulses = 0x827E364C;  // where the table of the sounds that are played once is, 28 bytes each
    inline constexpr uint32_t kLoopingSoundTable = 0x827E3650;  // where the table of the sounds that go on and on is, 292 bytes each
    // where the table of the sounds that wait is, 20 bytes each: {.., +4 bit 0: it is over, +8 its data}
    inline constexpr uint32_t kPendingSounds = 0x827E3654;
    inline constexpr uint32_t kSoundWays = 0x827E3658;  // the ways that sounds take through the sound chip
    inline constexpr uint32_t kSoundEffectVoices = 0x827E3770;  // the voices of the sound chip that make the echo and the other effects
    inline constexpr uint32_t kLoopingSoundSalt = 0x827E3834;  // (2 bytes) the next number that tells old looping sounds from new ones
    inline constexpr uint32_t kLoopingSoundOrder = 0x827E3836;  // (2 bytes) counts the looping sounds from 0 to 1020
    // for each kind of sounds its loudness, 88 bytes: {(2 bytes) bits, .., +8 where it plays, +12 its speed, ..}; +17344 whether there are few
    // speakers
    inline constexpr uint32_t kSoundKinds = 0x827E3838;

    // what the announcer says: the line that is spoken, then those that wait, 16 bytes each {which one, +4 its sound, +8 when it was noted, +12 it
    // was said (byte), +14 how long until then}; +176 how many
    inline constexpr uint32_t kLoudspeakerQueue = 0x827F1958;
    inline constexpr uint32_t kLoudspeakerNotedAt = 0x827F1960;  // in it: when the line was noted
    inline constexpr uint32_t kLoudspeakerWasSaid = 0x827F1964;  // in it (byte): whether it is spoken
    inline constexpr uint32_t kLoudspeakerDelay = 0x827F1966;  // in it (2 bytes): how long it waits

    // (byte) 1 while the memory for sounds is locked; other parts of the program follow
    inline constexpr uint32_t kSoundMemoryIsLocked = 0x828A1EE0;

    inline constexpr uint32_t kSoundCache = 0x828C29B8;  // the state of the memory for sounds, or 0

    inline constexpr uint32_t kSoundFilterLevel = 0x828C4280;  // how strongly the filter for sounds worked last
    inline constexpr uint32_t kSoundMemoryHasBegun = 0x828C43BA;  // (byte) 1 when the functions of the library for sound effects were found
    inline constexpr uint32_t kSoundEffectsBegin = 0x828C43DC;  // in the library for sound effects: the function that begins
    inline constexpr uint32_t kSoundEffectsDecode = 0x828C4424;  // in it: the one that unpacks six channels

    inline constexpr uint32_t kSoundsAreStopped = 0x828C49A4;  // 1 while the sounds stand still because the game is saved or loaded

    inline constexpr uint32_t kSoundVoices = 0x829DFD58;  // the voices of the sound system: {how many, ..}; +6312 where the devices are
    // in it: 32 bytes for each sound that is unpacked while it plays: {(16 bits) bits 9 to 11: how many channels, +2 (16 bits) bits, .., +12 the
    // sound}
    inline constexpr uint32_t kSoundPlaces = 0x829DFD80;
    inline constexpr uint32_t kSoundVoiceNumbers = 0x829DFD8C;  // in it: the voice of the sound chip for each, or -1

    inline constexpr uint32_t kDecodedSoundCount = 0x829E1600;  // in it: how many sounds are unpacked while they play
    inline constexpr uint32_t kSoundEngine = 0x829E1608;  // {where its functions are, +4 the listeners, 52 bytes each, .., +212 which of them count}

    // the steps through which sounds go (echo and so on), 8 bytes each; more about them follows
    inline constexpr uint32_t kSoundEffectSteps = 0x829E4B08;
    inline constexpr uint32_t kSoundMixChannels = 0x829E4B80;  // in it (byte): how many channels the mix has
    inline constexpr uint32_t kSoundMainVoice = 0x829E4B9C;  // in it: the mix of all sounds, or 0
    inline constexpr uint32_t kSoundMeters = 0x829E4C04;  // in it: how loud the mix is (what measures it)
}
