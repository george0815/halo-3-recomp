// XAudio render driver: audio output (see the comment below).

#pragma once

#include <cstdint>

// The XAudio render driver (Xenia's AudioSystem): the game registers a
// callback, a worker thread calls it whenever the output has room for
// another frame, and the callback submits one mixed frame (256 samples of 6
// channels, 48 kHz, big-endian floats, one channel after another) through
// XAudioSubmitRenderDriverFrame. Frames go to the default SDL audio device.
namespace h3::apu
{
    constexpr uint32_t kFrameSamples = 256;
    constexpr uint32_t kFrameChannels = 6;
    constexpr uint32_t kSampleRate = 48000;

    // Returns the client index, or -1 when all slots are taken.
    int RegisterClient(uint32_t callback, uint32_t callbackArg);
    void UnregisterClient(uint32_t index);

    // H3_AUDIO_LOCKSTEP (testing): runs the audio frames for seconds of
    // game time and waits for them (main thread, once per frame; inLevel:
    // game time exists, tick: its tick count). True when the kernel clock
    // was rebased: a level's first call, or the first after a revert.
    bool AdvanceLockstep(double seconds, bool inLevel, uint32_t tick);
    // H3_AUDIO_LOCKSTEP: waits until the game's audio threads are idle.
    void WaitForAudioIdle();
    // H3_AUDIO_LOCKSTEP: a guest thread woke from a wait at lr (the kernel
    // calls it); the second audio pipeline thread holds for the first.
    void OnThreadWoken(uint32_t kthread, uint32_t lr);
    // H3_AUDIO_LOCKSTEP: called before an XMA context decodes.
    void BeforeXmaDecode();
    // H3_LOCKSTEP + H3_AUDIO_LOCKSTEP: audio time since the first level
    // grant, in microseconds; false when not in that mode (yet).
    bool LockstepClock(uint64_t& microseconds);

    // Queues the frame at guestAddress for output.
    void SubmitFrame(uint32_t index, uint32_t guestAddress);
}
