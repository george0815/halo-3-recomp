// In short: Plays the game's sound. The game mixes it itself and hands over a small piece at a
// time; this passes the pieces on to the PC's loudspeakers.
//
// XAudio render driver (audio_system.h): the worker thread that runs the
// game's audio callback and the SDL stream frames go to.

#include "apu/audio_system.h"
#include "apu/xma_decoder.h"
#include "config/env.h"

#include "hooks/tick_rate.h"
#include "kernel/objects.h"
#include "kernel/variables.h"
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
#include <vector>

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

        // H3_AUDIO_LOCKSTEP (testing; film replays): audio runs in step with
        // game time instead of the real-time clock, so how far sounds have
        // played at a given tick doesn't depend on how fast the host runs:
        // the game frees a finished sound's slot (TLS 4 array, sub_821FE5C0)
        // when its playback ends, and a slot freed a tick earlier or later
        // gives the next sound another handle, which ends up in game state
        // (object attachments; covenant's film differed wherever the main
        // thread's speed changed). No device output in this mode.
        //   - The main thread grants frames once per main loop iteration
        //     (AdvanceLockstep): in a level, by its count of iterations since
        //     the level started (3.125 frames a 60 Hz tick, the fraction's
        //     phase reset at level start, not carried from the menus).
        //   - The worker runs each granted frame's callback, then waits until
        //     the frame is submitted AND the game's three audio pipeline
        //     threads are all asleep again with nothing signaled for them
        //     (kPipelineWaits): a submit alone left their work after it
        //     racing the main thread's next tick.
        //   - The main thread waits until every granted frame has run, and
        //     both it and the worker wait for the game's ASYNC_IO thread to
        //     go idle (streamed sound data arrives at the same frame).
        //   - While the main loop stops granting AND its thread is blocked in
        //     a wait (loads: the game can wait on its audio thread there),
        //     frames run at the real-time rate after 100 ms without a grant,
        //     so that wait can't deadlock (a main thread that is only busy
        //     gets frames after 2 s, not 100 ms, out of a level and after
        //     30 s in one, and a waiting one in a level after 2 s: its waits there (loads at ticks 62 and 2956 of
        //     covenant) ran 1 or 2 frames depending on the host; stalls of a few hundred ms
        //     mid-level otherwise put audio ahead by a host-dependent
        //     amount, and a load at a level change spins without a kernel
        //     wait until audio runs);
        //     those runs are logged with the game tick, and the frames they
        //     ran are taken off the next grants (g_debt), so the total audio
        //     frames by a given tick catch up to the same count however long
        //     the stall took.
        bool LockstepAudio()
        {
            static const bool on = EnvFlag("H3_AUDIO_LOCKSTEP");
            return on;
        }
        std::mutex g_lockstepMutex;
        std::condition_variable g_lockstepWake;  // worker: frames granted
        std::condition_variable g_lockstepDone;  // main thread: frames run
        uint64_t g_granted = 0, g_ran = 0;       // audio frames
        uint64_t g_freeFrames = 0, g_freeRun = 0;  // run without a grant: total, current stretch
        uint64_t g_debt = 0;                        // of those, not yet taken off grants
        std::atomic<bool> g_granterInIoWait{ false };  // the main loop in WaitForAsyncIo
        bool g_workerRunning = false;
        std::chrono::steady_clock::time_point g_lastGrant = std::chrono::steady_clock::now();
        std::atomic<uint32_t> g_submitter{ 0 };  // KTHREAD of the thread that submits frames
        std::atomic<uint32_t> g_granter{ 0 };    // KTHREAD of the main loop's thread
        std::atomic<bool> g_inLevel{ false };    // the last grant had game time
        std::atomic<uint64_t> g_clockStartFrame{ ~0ull };  // g_ran at the last level start / revert (LockstepClock)
        std::atomic<uint64_t> g_clockBase{ 0 };            // the clock (frames) then

        // The game's audio pipeline: the callback (on the worker) wakes two
        // threads that sleep at these waits (guest return addresses in the
        // audio library), waits for them itself (at 0x826C7444, any of
        // 827CEC28) and submits; H3_LOG_WAITS: 472 waits at each in the
        // same stretch. Whether they are back asleep when the callback
        // returns is what the worker checks.
        constexpr uint32_t kPipelineWaits[] = { 0x826C7280, 0x826C7370 };
        std::vector<uint32_t> g_pipeline;         // their KTHREADs, once seen
        std::atomic<uint32_t> g_pipelineFirst{ 0 };  // the thread that runs first: sleeps at kPipelineWaits[1]
        std::atomic<bool> g_pipelineFound{ false };

        // H3_AUDIO_LOCKSTEP: waits (up to 2 s) until the game's ASYNC_IO
        // thread has nothing left to do, so streamed sound data a request
        // asked for has arrived by the same audio frame / tick in every run
        // (that thread otherwise serves requests on its own schedule).
        void WaitForAsyncIo()
        {
            // The game's ASYNC_IO thread serves read requests on its own
            // schedule. It can't be found by name (the game names its threads
            // from the main thread with its own numbers), so: the thread that
            // has made the most file reads, apart from the main loop's, once
            // it has made 200 (kernel::BusiestReaderThread). Never waits for
            // the calling thread. (Before 2026-12-14 this looked it up by
            // name, found nothing and never waited.)
            static uint32_t thread = 0;
            if (!thread && g_granter.load())
            {
                thread = kernel::BusiestReaderThread(g_granter.load(), 200);
                if (thread)
                    fprintf(stderr, "[audio] lockstep: ASYNC_IO taken to be thread %08X (most file reads)\n", thread);
            }
            kernel::GuestThread* self = kernel::CurrentThread();
            if (!thread || (self && self->kthread == thread))
                return;
            // Up to 10 s: a level's first ticks can stream for over 2 s
            // (Tsavo, tick 13), and the tick has to wait for it all. While
            // the main loop waits here, audio doesn't run on its own (the
            // worker's 2 s rule is for the game's own stalls): one replay
            // ran a frame early there and a sound ended a frame apart
            // (tick 6517).
            // Somebody else has to know when the main thread is waiting here
            bool granter = self && self->kthread == g_granter.load();
            if (granter)
                g_granterInIoWait.store(true);
            // Wait until the thread that loads sounds has nothing to do any more
            auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            while (!kernel::ThreadIdle(thread))
            {
                if (std::chrono::steady_clock::now() >= end)
                {
                    static int warned = 0;
                    if (warned++ < 10)
                        fprintf(stderr, "[audio] lockstep: ASYNC_IO busy for 10 s\n");
                    break;
                }
                std::this_thread::yield();
            }
            if (granter)
                g_granterInIoWait.store(false);
        }

        // Waits (up to timeout) for the callbacks of one frame to submit and
        // the audio pipeline's threads to all be asleep again with nothing
        // signaled for them. Returns whether they did.
        bool WaitForSubmit(uint32_t before, std::chrono::milliseconds timeout)
        {
            // Found once every pipeline wait has had a thread in it (some
            // waits may hold more than one thread).
            auto& pipeline = g_pipeline;
            auto& found = g_pipelineFound;
            using Clock = std::chrono::steady_clock;
            Clock::time_point submittedAt{};
            auto end = Clock::now() + timeout;
            for (;;)
            {
                // First find the threads that mix the sound. One knows them by the place where they
                // wait
                if (!found)
                {
                    std::vector<uint32_t> threads;
                    bool all = true;
                    for (uint32_t lr : kPipelineWaits)
                    {
                        auto at = kernel::ThreadsWaitingAt(lr);
                        all = all && !at.empty();
                        threads.insert(threads.end(), at.begin(), at.end());
                    }
                    if (all)
                    {
                        g_pipelineFirst = kernel::ThreadsWaitingAt(kPipelineWaits[1]).front();
                        pipeline = threads;
                        found = true;
                        fprintf(stderr, "[audio] lockstep: %zu pipeline threads:", pipeline.size());
                        for (uint32_t thread : pipeline)
                            fprintf(stderr, " %08X", thread);
                        fprintf(stderr, "\n");
                    }
                }
                // Until the pipeline has been seen (start-up), the submit is
                // enough, after up to 20 ms for the submitting thread to get
                // back to its wait (it works on after the submit) so the
                // pipeline can be found.
                if (g_submitted.load() != before && !found && submittedAt == Clock::time_point())
                    submittedAt = Clock::now();
                if (g_submitted.load() != before &&
                    (found ? std::all_of(pipeline.begin(), pipeline.end(), [](uint32_t thread) { return kernel::ThreadIdle(thread); })
                           : Clock::now() - submittedAt > std::chrono::milliseconds(20)))
                    return true;
                if (std::chrono::steady_clock::now() >= end)
                    return false;
                std::this_thread::yield();
            }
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
            // Make this thread look like one of the game's: it is going to run the game's code
            kernel::AdoptHostThread(ctx, 0x10000);
            uint64_t stack = ctx.r1.u64;
            if (!LockstepAudio())
                OpenDevice();

            using Clock = std::chrono::steady_clock;
            // So long does one piece of sound last (256 samples)
            const auto framePeriod = std::chrono::nanoseconds(1'000'000'000ull * kFrameSamples / kSampleRate);
            auto nextFrame = Clock::now();
            for (;;)
            {
                if (LockstepAudio())
                {
                    {
                        std::unique_lock lock(g_lockstepMutex);
                        g_workerRunning = true;
                        g_lockstepDone.notify_all();
                        auto idle = Clock::now() - g_lastGrant;
                        auto wait = idle > std::chrono::milliseconds(100) ? framePeriod : std::chrono::milliseconds(100) - idle;
                        uint32_t waitLr = 0, waitObject = 0, granter = g_granter.load();
                        // In a level, a main thread that is busy (not in a
                        // kernel wait) can't be waiting on audio: it gets
                        // frames only after 30 s (a safety net), a waiting one
                        // after 2 s. Tsavo: the main thread was busy for over
                        // 2 s between level ticks 0 and 1 in one replay (host
                        // first-frame work), audio ran 73 frames ahead, the
                        // level-start sounds landed on other ticks and the
                        // replay took the other branch at level tick 2856.
                        auto stalled = Clock::now() - g_lastGrant;
                        if (!g_lockstepWake.wait_for(lock, wait, [] { return g_granted > g_ran; }) &&
                            stalled > std::chrono::milliseconds(100) && !g_granterInIoWait.load() &&
                            (granter == 0 || (!g_inLevel.load() && kernel::ThreadWaitSite(granter, waitLr, waitObject)) ||
                             (stalled > std::chrono::seconds(2) &&
                              (!g_inLevel.load() || kernel::ThreadWaitSite(granter, waitLr, waitObject) ||
                               stalled > std::chrono::seconds(30)))))
                        {
                            g_granted++;
                            g_freeFrames++;
                            g_debt++;
                            if (g_freeRun++ == 0)
                                fprintf(stderr, "[audio] lockstep: frames running without the main loop from tick %u (%llu so far; main thread waiting at lr %08X on %08X)\n",
                                        hooks::CurrentGameTick(), (unsigned long long)g_freeFrames - 1, waitLr, waitObject);
                        }
                        if (g_granted <= g_ran)
                            continue;
                    }
                    // Ask everybody who plays sound for the next piece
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
                    // and submits the frame, then goes back to its wait.
                    if (any && !WaitForSubmit(before, std::chrono::milliseconds(2000)))
                        fprintf(stderr, "[audio] lockstep: frame %llu not submitted / audio thread not idle in 2 s\n",
                                (unsigned long long)g_ran);
                    if (any)
                        WaitForAsyncIo();
                    std::lock_guard lock(g_lockstepMutex);
                    g_ran++;
                    g_lockstepDone.notify_all();
                    continue;
                }
                // The normal case: keep a few pieces in stock. Without a device, go by the clock
                bool room = g_stream ? QueuedFrames() < kQueuedFrames : Clock::now() >= nextFrame;
                if (!room)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    continue;
                }
                nextFrame += framePeriod;

                // Ask everybody who plays sound for the next piece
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

    // H3_AUDIO_LOCKSTEP: grants the audio frames for one main loop
    // iteration of seconds of game time and waits until they have run. With
    // game time (tick: its tick count before this iteration's ticks) the
    // frames come from the iteration count since the tick count last went
    // down (level start, revert): frames(n + 1) - frames(n), so the
    // fraction's phase doesn't depend on how many frames came before;
    // without, the fraction is carried from call to call.
    bool AdvanceLockstep(double seconds, bool inLevel, uint32_t tick)
    {
        if (!LockstepAudio() || !(seconds > 0))
            return false;
        g_granter.store(kernel::CurrentThread()->kthread);
        g_inLevel.store(inLevel);
        static double carry = 0;  // samples
        static bool wasInLevel = false;
        static uint32_t lastTick = 0;
        static uint64_t levelIterations = 0;
        bool levelStart = false;
        uint64_t frames;
        if (inLevel)
        {
            if (!wasInLevel || tick < lastTick)
            {
                levelIterations = 0;
                levelStart = true;
                // Frames that ran during the load aren't taken off this
                // level's grants: how many ran depends on how long the load
                // took, and repaying them shifted which tick each audio frame
                // (and each sound start) fell on (Tsavo: a batch of level-start
                // sounds at tick 36 in one replay, 37 in the other).
                {
                    std::lock_guard debtLock(g_lockstepMutex);
                    g_debt = 0;
                }
                {
                    // The kernel clock (LockstepClock) restarts each level and
                    // revert from the next multiple of 65536 frames (~6 min)
                    // past where it was: how far it had got depended on how
                    // long the menus and the load took, and the game times
                    // things against its absolute value (periodic sound
                    // updates: Tsavo's level-time 1495 / 1496 sound start).
                    // Monotonic, and the same at the same tick in every run.
                    std::lock_guard clockLock(g_lockstepMutex);
                    uint64_t start = g_clockStartFrame.load();
                    uint64_t now = start == ~0ull ? 0 : g_clockBase.load() + (g_ran > start ? g_ran - start : 0);
                    g_clockBase.store((now / 65536 + 1) * 65536);
                    g_clockStartFrame.store(g_ran);
                }
                fprintf(stderr, "[audio] lockstep: phase reset at tick %u (from %u), %llu frames run, %llu without the main loop\n",
                        tick, lastTick, (unsigned long long)g_ran, (unsigned long long)g_freeFrames);
            }
            lastTick = tick;
            // How many pieces belong to this tick? Calculated from the beginning of the level, so that
            // nothing adds up
            double perIteration = seconds * kSampleRate / kFrameSamples;
            frames = uint64_t(double(levelIterations + 1) * perIteration) - uint64_t(double(levelIterations) * perIteration);
            levelIterations++;
        }
        else
        {
            // In the menu: keep what is left over for the next time
            carry += seconds * kSampleRate;
            frames = uint64_t(carry / kFrameSamples);
            carry -= double(frames) * kFrameSamples;
        }
        wasInLevel = inLevel;
        // Reads the last tick asked for are served before its audio frames run
        // (a sound starts once its data is in: Tsavo, a sound at tick 808 in
        // one replay and 809 in the other).
        WaitForAsyncIo();
        std::unique_lock lock(g_lockstepMutex);
        if (!g_workerRunning)
            return levelStart;  // no client yet: nothing to run
        // At a level start, the load's audio frames are topped up to a fixed
        // count: how many ran on their own depends on how long the load took
        // (114 / 117 in two Tsavo replays), and a sound started during the
        // load (ambience, music) then ended that many frames apart, ticks
        // into the level (Tsavo, game tick 6517).
        constexpr uint64_t kLoadFrames = 1024;  // ~5.5 s of audio
        if (levelStart)
        {
            uint64_t pad = g_freeRun < kLoadFrames ? kLoadFrames - g_freeRun : 0;
            if (pad == 0)
                fprintf(stderr, "[audio] lockstep: the load ran %llu frames, over the %llu the level start evens out to\n",
                        (unsigned long long)g_freeRun, (unsigned long long)kLoadFrames);
            frames += pad;
            // The clock starts once they have run: they vary with the load,
            // and counted in, the level's clock was that many frames apart
            // (main_timing's millisecond stamps 16 ms apart in two Tsavo
            // replays, 3 frames). From the frames granted, not run: a free
            // frame still running is already in g_freeRun (Tsavo: 6 ms apart).
            g_clockStartFrame.store(g_granted + pad);
            // A free frame can still have run since the debt was cleared
            // above; repaid from this grant it put the clock a frame back
            // for the whole level (Covenant under load, 1 run of 10).
            g_debt = 0;
        }
        if (g_freeRun)
        {
            fprintf(stderr, "[audio] lockstep: %llu frames ran without the main loop, back at tick %u\n",
                    (unsigned long long)g_freeRun, hooks::CurrentGameTick());
            g_freeRun = 0;
        }
        // Pieces that have run without being asked count now
        uint64_t repaid = std::min(frames, g_debt);
        g_debt -= repaid;
        g_granted += frames - repaid;
        g_lastGrant = std::chrono::steady_clock::now();
        // Wake the thread, and wait until it is done
        g_lockstepWake.notify_one();
        if (!g_lockstepDone.wait_for(lock, std::chrono::seconds(10), [] { return g_ran >= g_granted; }))
            fprintf(stderr, "[audio] lockstep: audio thread 10 s behind (%llu of %llu frames)\n", (unsigned long long)g_ran,
                    (unsigned long long)g_granted);
        lock.unlock();
        WaitForAsyncIo();  // requests the last tick made are served before the next one
        kernel::RefreshTimeStampBundle();  // the clock shows the new audio time (LockstepClock)
        return levelStart;
    }

    // H3_AUDIO_LOCKSTEP: an XMA context is about to decode (xma_decoder.cpp,
    // at the kick): the stream data it reads comes from the game's ASYNC_IO
    // thread, so let it finish what it's reading first (Tsavo: context 5's
    // first decode at tick 40 read 2708 bits of input in one replay and 2500
    // in the other).
    void BeforeXmaDecode()
    {
        if (LockstepAudio())
            WaitForAsyncIo();
    }

    // H3_AUDIO_LOCKSTEP: the game's two audio pipeline threads take turns.
    // The callback wakes both and they ran at the same time, sharing XMA
    // contexts: one decoding a context when it kicks it while the other
    // reads the same context's output raced (Tsavo, context 24 at level
    // tick 3685: output read offset 4 in one replay, 5 in the other). Called
    // by the kernel when a thread wakes from a wait (kernel/xboxkrnl_objects.cpp):
    // the thread at kPipelineWaits[0], woken at its idle wait, holds until
    // the one at kPipelineWaits[1] is idle again (at most 200 ms, then goes
    // on and logs it). The other order stalled: that one waits for the first.
    void OnThreadWoken(uint32_t kthread, uint32_t lr)
    {
        // Only for the second of the two threads, and only in film tests
        if (!LockstepAudio() || lr != kPipelineWaits[0] || !g_pipelineFound.load())
            return;
        uint32_t first = g_pipelineFirst.load();
        if (!first || first == kthread)
            return;
        // Let the first one finish, but don't wait for more than 0.2 seconds
        auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(200);
        while (!kernel::ThreadIdle(first))
        {
            if (std::chrono::steady_clock::now() >= end)
            {
                static int warned = 0;
                if (warned++ < 10)
                    fprintf(stderr, "[audio] lockstep: second pipeline thread went on after 200 ms (first not idle)\n");
                return;
            }
            std::this_thread::yield();
        }
    }

    // H3_LOCKSTEP with H3_AUDIO_LOCKSTEP: audio time since the first level
    // grant (frames run * 256 / 48000 s), for the kernel clock
    // (kernel/variables.cpp); false before that or in other modes.
    bool LockstepClock(uint64_t& microseconds)
    {
        if (!hooks::FilmDeterminism())
            return false;
        uint64_t start = g_clockStartFrame.load();
        if (start == ~0ull)
            return false;
        uint64_t frames;
        {
            std::lock_guard lock(g_lockstepMutex);
            frames = g_ran;
        }
        // Clock frames: g_clockBase at the last level start / revert, plus
        // the frames run since (g_clockStartFrame).
        microseconds = (g_clockBase.load() + (frames > start ? frames - start : 0)) * 1'000'000ull * kFrameSamples / kSampleRate;
        return true;
    }

    // H3_AUDIO_LOCKSTEP: waits (up to 2 s) until the audio pipeline threads
    // and ASYNC_IO are idle; the main thread calls it before the sound
    // update reads playback state (hooks/sound_slot_log.cpp, sub_82126F80),
    // so work the tick itself handed them (voice stops) is done by then.
    void WaitForAudioIdle()
    {
        if (!LockstepAudio() || !g_pipelineFound.load())
            return;
        static uint64_t waits = 0, calls = 0;
        calls++;
        bool waited = false;
        // Wait until all threads that mix the sound have nothing to do, but not longer than 2 seconds
        auto end = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (!std::all_of(g_pipeline.begin(), g_pipeline.end(), [](uint32_t thread) { return kernel::ThreadIdle(thread); }))
        {
            waited = true;
            if (std::chrono::steady_clock::now() >= end)
            {
                static int warned = 0;
                if (warned++ < 10)
                    fprintf(stderr, "[audio] lockstep: sound update went on after 2 s (pipeline not idle)\n");
                break;
            }
            std::this_thread::yield();
        }
        WaitForAsyncIo();
        if (waited && ++waits % 100 == 1)
            fprintf(stderr, "[audio] lockstep: sound update waited for the audio pipeline %llu times (of %llu)\n", (unsigned long long)waits,
                    (unsigned long long)calls);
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
        if (LockstepAudio())
        {
            uint32_t thread = kernel::CurrentThread()->kthread;
            if (g_submitter.exchange(thread) != thread)
                fprintf(stderr, "[audio] lockstep: frames submitted by thread %08X\n", thread);
        }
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
