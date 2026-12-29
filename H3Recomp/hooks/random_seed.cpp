// In short: The game's random numbers begin with a number from the clock, so each run is different.
// For tests this can begin with a fixed one, so that two runs can be compared.
//
// H3_RANDOM_SEED=<n>: makes the game's clock-based random seeds the same
// run after run, so two replays of a film can be compared word by word
// (docs/ROADMAP.md 6.1; XNetRandom honors the same switch, kernel/xnet.cpp).
//
// sub_821F6C58 makes a seed from the clock:
//
//   seed = tick count (KeTimeStampBundle +16, ms since boot)
//        ^ time(nullptr) (sub_82095DB8: system time in seconds)
//        ^ rand() (sub_82590950, the CRT's per-thread generator)
//
// sub_823A1298 (random bytes) falls back to it, through an LCG, while the
// network isn't up, which is how the game state gets its random placement:
// sub_8219A978 offsets it by (random << 7) & 0xFF80 bytes into its 16 MB
// region (every pointer into the state then differs between runs). Five
// other places call it directly.
//
// sub_821F6BA0 (once, at startup) sets the two seeds of the random module:
// the deterministic one (thread-local, always 30888; gameplay uses it, and
// films rely on it) and the "local" one at kLocalRandomSeed, made from the
// clock like the above (inlined). Cosmetic randomness reads the local one:
// effects copy it into their own seed (effect datum +0x84; sub_82234E78
// steps either) at creation.
//
// The local seed is shared by two threads: the main thread (effects, object
// creation) and a second one (particles and effects: sub_821440C8,
// sub_82145358, sub_82230150) that steps it a timing-dependent number of
// times. Which values the main thread draws then varies from run to run,
// and with them effect seeds and a few object fields set at load. That's
// harmless cosmetic randomness, but it breaks word-by-word comparison.
//
// The main thread also steps it per rendered frame, so the seed a level
// starts with depends on how many frames its loading screen took.
//
// With the switch, each make_clock_seed call returns the n-th value of a
// fixed sequence instead, the local seed starts from a fixed value and goes
// back to it when a level's game time starts (ResetLocalRandomSeed), and
// off the main thread every use gets a seed of that thread's own
// (LocalRandomSeedBase: mid-asm hooks in H3RecompLib/config/halo3.toml on
// all 45 places the code addresses the local seed; the first three were
// found by hand, the rest by scanning the listings in 2026-12 after a write
// watch on the seed caught the second thread in four more functions,
// sub_8222F218, sub_822308C8, sub_82149720 and sub_8244AE08, which made
// Tsavo's seed a draw ahead in one run at tick 37 and diverge from tick 130).
// With H3_LOCKSTEP (hooks/tick_rate.cpp) for one tick per frame, two
// replays of a film then match word for word.

#include "hooks/random_seed.h"
#include "hooks/tick_rate.h"
#include "config/env.h"
#include "kernel/thread.h"
#include "memory.h"

#include <ppc_recomp_shared.h>

#include <atomic>
#include <mutex>
#include <vector>
#include <cstdint>
#include <cstdio>

namespace
{
    constexpr uint32_t kLocalRandomSeed = 0x827E3648;
    // The hooked code reaches the seed as 13896(rX) after lis rX,0x827E.
    constexpr uint32_t kLocalRandomSeedLow = 13896;

    // The thread that reset the seeds at startup (the main thread).
    std::atomic<uint32_t> g_mainThread{ 0 };

    // The per-thread seeds (LocalRandomSeedBase), reset with the shared one.
    std::mutex g_threadSeedsMutex;
    std::vector<uint32_t> g_threadSeeds;  // guest addresses

    // splitmix64's finalizer: spreads consecutive inputs over all bits.
    uint64_t Mix(uint64_t value)
    {
        value += 0x9E3779B97F4A7C15ull;
        value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
        value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
        return value ^ (value >> 31);
    }

    // Whether H3_RANDOM_SEED is set, and its value.
    bool Fixed()
    {
        static const bool fixed = h3::EnvString("H3_RANDOM_SEED") != nullptr;
        return fixed;
    }

    // H3_RANDOM_SEED's value (used only when Fixed()).
    uint64_t Seed()
    {
        static const uint64_t seed = h3::EnvNumber("H3_RANDOM_SEED");
        return seed;
    }

    // A thread's own seed's start (LocalRandomSeedBase; ResetLocalRandomSeed).
    uint64_t ThreadSeedStart()
    {
        return Mix(Seed() + 1);
    }
}

// uint32_t make_clock_seed()
PPC_EXTERN_FUNC(h3_game_sub_821F6C58);  // the native behind this hook
PPC_FUNC(sub_821F6C58)
{
    if (!Fixed())
    {
        h3_game_sub_821F6C58(ctx, base);
        return;
    }
    static std::atomic<uint64_t> calls{ 0 };
    uint64_t index = calls++;
    ctx.r3.u64 = uint32_t(Mix(Seed() ^ (index << 32)));
    // H3_LOG_CLOCK_SEEDS=1 (debugging): each call, its caller, thread and the
    // game tick (which call gets which value depends on the order threads
    // call in).
    static const bool log = h3::EnvFlag("H3_LOG_CLOCK_SEEDS");
    if (log)
        fprintf(stderr, "[seed] #%llu tick %u lr %08X thread %08X main %d -> %08X\n", (unsigned long long)index,
                h3::hooks::CurrentGameTick(), uint32_t(ctx.lr), h3::kernel::CurrentThread()->kthread,
                h3::kernel::CurrentThread()->kthread == g_mainThread ? 1 : 0, ctx.r3.u32);
}

// void random_seeds_reset()
PPC_EXTERN_FUNC(h3_game_sub_821F6BA0);  // the native behind this hook
PPC_FUNC(sub_821F6BA0)
{
    h3_game_sub_821F6BA0(ctx, base);
    if (Fixed())
    {
        h3::hooks::ResetLocalRandomSeed();
        g_mainThread = h3::kernel::CurrentThread()->kthread;
    }
}

// Puts the local random seed back to H3_RANDOM_SEED (films replay alike).
void h3::hooks::ResetLocalRandomSeed()
{
    if (!Fixed())
        return;
    h3::GuestRef<uint32_t>(kLocalRandomSeed) = uint32_t(Mix(~Seed()));
    // The other threads' own seeds too: they stepped with every draw those
    // threads made in the menus and loading screens, as many as the host's
    // timing gave them (Crow's Nest: an effect the level load creates off
    // the main thread, sub_82234688, took its +0x84 from one; 0x7FDD,
    // 0xFC98, 0x8799 or 0x9C2D at level tick 100 in different replays).
    std::lock_guard lock(g_threadSeedsMutex);
    for (uint32_t address : g_threadSeeds)
        h3::GuestRef<uint32_t>(address) = uint32_t(ThreadSeedStart());
}


// Mid-asm hook after "lis rX,0x827E" in the second thread's uses of the
// local seed: off the main thread, points rX at a seed of that thread's own
// (allocated on first use) so that 13896(rX) reads and writes it.
uint32_t h3::hooks::LocalRandomSeedAddress()
{
    if (!Fixed() || h3::kernel::CurrentThread()->kthread == g_mainThread)
        return kLocalRandomSeed;
    thread_local uint32_t seed = [] {
        uint32_t address = h3::SystemAlloc(4);
        h3::GuestRef<uint32_t>(address) = uint32_t(ThreadSeedStart());
        std::lock_guard lock(g_threadSeedsMutex);
        g_threadSeeds.push_back(address);
        return address;
    }();
    // H3_LOG_THREAD_SEEDS=1 (debugging): each use off the main thread, with
    // the thread, game tick and the seed before it ([threadseed]).
    static const bool log = h3::EnvFlag("H3_LOG_THREAD_SEEDS");
    if (log)
        fprintf(stderr, "[threadseed] thread %08X tick %u seed %08X\n", h3::kernel::CurrentThread()->kthread,
                h3::hooks::CurrentGameTick(), uint32_t(h3::GuestRef<uint32_t>(seed)));
    return seed;
}

void LocalRandomSeedBase(PPCRegister& reg)
{
    uint32_t seed = h3::hooks::LocalRandomSeedAddress();
    if (seed != kLocalRandomSeed)
        reg.u64 = seed - kLocalRandomSeedLow;
}

// Mid-asm hook after "lis rX,0x827E" in the networking code's uses of the
// local seed (sub_8208F7E8 and the 0x8239D000-0x82445000 range: sessions,
// online): they draw on the main thread, but when depends on real-time
// network timers (Tsavo's traced seed writes: sub_823A3070 and
// sub_8208F7E8 drew at tick 2104 in one run and 2107 in the other), and
// every later cosmetic draw shifted with them. With H3_RANDOM_SEED they
// always use a seed of their own, so the shared one only steps for
// gameplay-side cosmetics.
void NetworkRandomSeedBase(PPCRegister& reg)
{
    if (!Fixed())
        return;
    static const uint32_t seed = [] {
        uint32_t address = h3::SystemAlloc(4);
        h3::GuestRef<uint32_t>(address) = uint32_t(Mix(Seed() + 2));
        return address;
    }();
    reg.u64 = seed - kLocalRandomSeedLow;
}

// The game's time(nullptr) (sub_82095DB8: seconds since 1970, also stored
// at r3 when set). Film determinism: a fixed date (the one the lockstep
// clock counts from, kernel/variables.cpp). The multiplayer lobby stamps the
// game type's date with it, inside the game state: Oddball's two replays
// differed in that one word (A586CE5C) all game.
PPC_EXTERN_FUNC(h3_game_sub_82095DB8);  // the native behind this hook
PPC_FUNC(sub_82095DB8)
{
    constexpr uint64_t kFilmDate = 1190700000;  // 2007-09-25
    if (!h3::hooks::FilmDeterminism())
    {
        h3_game_sub_82095DB8(ctx, base);
        return;
    }
    if (ctx.r3.u32 != 0)
        h3::GuestRef<uint64_t>(ctx.r3.u32) = kFilmDate;
    ctx.r3.u64 = kFilmDate;
}
