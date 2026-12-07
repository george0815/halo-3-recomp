// XAudio render driver (audio_system.h): the worker thread that runs the
// game's audio callback and the SDL stream frames go to.

#include "apu/audio_system.h"
#include "config/env.h"

#include "kernel/thread.h"
#include "memory.h"

#include <ppc_recomp_shared.h>
#include <SDL3/SDL.h>

#include <atomic>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>

namespace h3::apu
{
    namespace
    {
        constexpr int kMaxClients = 8;
        // Frames kept queued at the device: about 43 ms of latency. Fewer
        // underrun when a frame of the game takes long.
        constexpr uint32_t kQueuedFrames = 8;
        constexpr uint32_t kFrameBytes = kFrameSamples * kFrameChannels * sizeof(float);

        // A registered audio client: the game's audio thread registers one with
        // a callback the driver calls to ask for the next frame.
        struct Client
        {
            bool active = false;
            uint32_t callback = 0;
            uint32_t callbackArg = 0;
        };

        std::mutex g_mutex;
        Client g_clients[kMaxClients];
        SDL_AudioStream* g_stream = nullptr;
        std::atomic<uint32_t> g_submitted{ 0 };
        std::once_flag g_started;

        // H3_AUDIO_LOCKSTEP (testing; film replays): the worker runs a frame
        // only when the main thread has granted it (AdvanceLockstep, from the
        // game's game time per frame) instead of on the real-time clock, and
        // the main thread waits until the game's audio thread has submitted
        // every granted frame. How far sounds have played at a given game
        // tick then doesn't depend on how fast the host runs the ticks:
        // the game frees a finished sound's slot (TLS 4 array, sub_821FE5C0)
        // when its playback ends, and a slot freed a few ticks earlier or
        // later gives the next sound another handle, which ends up in game
        // state (object attachments; covenant's film differed from tick
        // 17867 on whenever decompiled replacements changed the main
        // thread's speed). No device output in this mode.
        bool LockstepAudio()
        {
            static const bool on = EnvFlag("H3_AUDIO_LOCKSTEP");
            return on;
        }
        std::mutex g_lockstepMutex;
        std::condition_variable g_lockstepWake;  // worker: frames granted
        std::condition_variable g_lockstepDone;  // main thread: frames run
        uint64_t g_granted = 0, g_ran = 0;       // audio frames
        uint64_t g_freeFrames = 0;               // run without a grant
        bool g_workerRunning = false;
        std::chrono::steady_clock::time_point g_lastGrant = std::chrono::steady_clock::now();
        // Waits (up to timeout) for the callbacks of one frame to submit.
        // Returns whether they did.
        bool WaitForSubmit(uint32_t before, std::chrono::milliseconds timeout)
        {
            auto end = std::chrono::steady_clock::now() + timeout;
            while (g_submitted.load() == before)
            {
                if (std::chrono::steady_clock::now() >= end)
                    return false;
                std::this_thread::yield();
            }
            return true;
        }

        // Opens the default audio device as a 5.1 float stream (on failure,
        // audio is dropped but the callbacks still run at the right rate).
        void OpenDevice()
        {
            if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
            {
                fprintf(stderr, "[audio] SDL audio init failed: %s\n", SDL_GetError());
                return;
            }
            // SDL's 5.1 layout matches XAudio's (FL FR C LFE BL BR) and
            // downmixes to whatever the device has.
            SDL_AudioSpec spec{ SDL_AUDIO_F32, int(kFrameChannels), int(kSampleRate) };
            g_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
            if (!g_stream)
            {
                fprintf(stderr, "[audio] can't open the audio device: %s\n", SDL_GetError());
                return;
            }
            SDL_ResumeAudioStreamDevice(g_stream);
        }

        // Frames waiting in the device stream.
        uint32_t QueuedFrames()
        {
            if (!g_stream)
                return 0;
            int queued = SDL_GetAudioStreamQueued(g_stream);
            return queued > 0 ? uint32_t(queued) / kFrameBytes : 0;
        }

        // Calls each client's callback whenever the device has room for a
        // frame (or, without a device, at the real-time frame rate).
        void Worker()
        {
            PPCContext ctx{};
            kernel::AdoptHostThread(ctx, 0x10000);
            uint64_t stack = ctx.r1.u64;
            if (!LockstepAudio())
                OpenDevice();

            using Clock = std::chrono::steady_clock;
            const auto framePeriod = std::chrono::nanoseconds(1'000'000'000ull * kFrameSamples / kSampleRate);
            auto nextFrame = Clock::now();
            for (;;)
            {
                if (LockstepAudio())
                {
                    {
                        // While the main loop doesn't grant frames (loading:
                        // the game can wait on its audio thread there), run
                        // them at the real-time rate after 100 ms without a
                        // grant, so that wait can't deadlock.
                        std::unique_lock lock(g_lockstepMutex);
                        g_workerRunning = true;
                        g_lockstepDone.notify_all();
                        auto idle = Clock::now() - g_lastGrant;
                        auto wait = idle > std::chrono::milliseconds(100) ? framePeriod : std::chrono::milliseconds(100) - idle;
                        if (!g_lockstepWake.wait_for(lock, wait, [] { return g_granted > g_ran; }) &&
                            Clock::now() - g_lastGrant > std::chrono::milliseconds(100))
                        {
                            g_granted++;
                            if (++g_freeFrames % 1000 == 1)
                                fprintf(stderr, "[audio] lockstep: %llu frames run without the main loop\n",
                                        (unsigned long long)g_freeFrames);
                        }
                        if (g_granted <= g_ran)
                            continue;
                    }
                    uint32_t before = g_submitted.load();
                    bool any = false;
                    for (int i = 0; i < kMaxClients; i++)
                    {
                        Client client;
                        {
                            std::lock_guard lock(g_mutex);
                            client = g_clients[i];
                        }
                        if (!client.active)
                            continue;
                        any = true;
                        ctx.r1.u64 = stack;
                        ctx.r3.u64 = client.callbackArg;
                        (PPC_LOOKUP_FUNC(g_base, client.callback))(ctx, g_base);
                    }
                    // The callback wakes the game's audio thread, which mixes
                    // and submits the frame.
                    if (any && !WaitForSubmit(before, std::chrono::milliseconds(2000)))
                        fprintf(stderr, "[audio] lockstep: frame %llu not submitted in 2 s\n", (unsigned long long)g_ran);
                    std::lock_guard lock(g_lockstepMutex);
                    g_ran++;
                    g_lockstepDone.notify_all();
                    continue;
                }
                bool room = g_stream ? QueuedFrames() < kQueuedFrames : Clock::now() >= nextFrame;
                if (!room)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    continue;
                }
                nextFrame += framePeriod;

                uint32_t before = g_submitted.load();
                bool any = false;
                for (int i = 0; i < kMaxClients; i++)
                {
                    Client client;
                    {
                        std::lock_guard lock(g_mutex);
                        client = g_clients[i];
                    }
                    if (!client.active)
                        continue;
                    any = true;
                    ctx.r1.u64 = stack;
                    ctx.r3.u64 = client.callbackArg;
                    (PPC_LOOKUP_FUNC(g_base, client.callback))(ctx, g_base);
                }
                // A callback that didn't submit (nothing to play yet, or it
                // submits later): don't spin on it.
                if (!any || g_submitted.load() == before)
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
    }

    // XAudioRegisterRenderDriverClient: takes a free client slot and starts
    // asking it for frames.
    int RegisterClient(uint32_t callback, uint32_t callbackArg)
    {
        int index = -1;
        {
            std::lock_guard lock(g_mutex);
            for (int i = 0; i < kMaxClients && index < 0; i++)
                if (!g_clients[i].active)
                {
                    g_clients[i] = { true, callback, callbackArg };
                    index = i;
                }
        }
        if (index >= 0)
            std::call_once(g_started, [] { std::thread(Worker).detach(); });
        return index;
    }

    // H3_AUDIO_LOCKSTEP: grants the audio frames for seconds of game time
    // (fractions carried to the next call) and waits until they have run.
    void AdvanceLockstep(double seconds)
    {
        if (!LockstepAudio() || !(seconds > 0))
            return;
        static double carry = 0;  // samples
        carry += seconds * kSampleRate;
        uint64_t frames = uint64_t(carry / kFrameSamples);
        carry -= double(frames) * kFrameSamples;
        std::unique_lock lock(g_lockstepMutex);
        if (!g_workerRunning)
            return;  // no client yet: nothing to run
        g_granted += frames;
        g_lastGrant = std::chrono::steady_clock::now();
        g_lockstepWake.notify_one();
        if (!g_lockstepDone.wait_for(lock, std::chrono::seconds(10), [] { return g_ran >= g_granted; }))
            fprintf(stderr, "[audio] lockstep: audio thread 10 s behind (%llu of %llu frames)\n", (unsigned long long)g_ran,
                    (unsigned long long)g_granted);
    }

    // The client stops being called.
    void UnregisterClient(uint32_t index)
    {
        std::lock_guard lock(g_mutex);
        if (index < kMaxClients)
            g_clients[index].active = false;
    }

    // XAudioSubmitRenderDriverFrame: one frame of 5.1 audio (256 big-endian
    // floats per channel, channel after channel), interleaved for SDL and
    // queued to the audio device.
    void SubmitFrame(uint32_t index, uint32_t guestAddress)
    {
        (void)index;
        g_submitted++;
        if (guestAddress == 0)
            return;
        // Guest: each channel's 256 big-endian floats in turn. Host:
        // interleaved native floats.
        const uint32_t* source = GuestPtr<uint32_t>(guestAddress);
        float frame[kFrameSamples * kFrameChannels];
        for (uint32_t channel = 0; channel < kFrameChannels; channel++)
            for (uint32_t sample = 0; sample < kFrameSamples; sample++)
                frame[sample * kFrameChannels + channel] =
                    std::bit_cast<float>(__builtin_bswap32(source[channel * kFrameSamples + sample]));
        if (g_stream)
            SDL_PutAudioStreamData(g_stream, frame, sizeof(frame));

        // H3_AUDIO_DUMP=<file>: also write the output as raw 6-channel
        // 48 kHz float (ffmpeg -f f32le -ac 6 -ar 48000 -i <file> out.wav).
        static FILE* dump = [] {
            const char* path = EnvString("H3_AUDIO_DUMP");
            return path ? fopen(path, "wb") : nullptr;
        }();
        if (dump)
            fwrite(frame, sizeof(frame), 1, dump);

        // H3_LOG_AUDIO=1: frames submitted and their peak level, once a second.
        static const bool log = EnvFlag("H3_LOG_AUDIO");
        if (log)
        {
            static float peak = 0;
            for (float value : frame)
                peak = std::max(peak, std::abs(value));
            static uint32_t frames = 0;
            if (++frames % (kSampleRate / kFrameSamples) == 0)
            {
                fprintf(stderr, "[audio] %u frames, peak %.3f\n", frames, peak);
                peak = 0;
            }
        }
    }
}
