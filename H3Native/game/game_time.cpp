// Game time: how long the game has been running, whether it is paused, and timers (docs/ROADMAP.md 6.2).
//
// The game moves forward in ticks, steps of a fixed length. The "game time globals" (game state slot 188) keep: +0
// whether a game is running, +2 the reasons it is paused, +8 how many seconds a tick lasts, +12 how many ticks have
// passed. H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kInitialized = 0;
    constexpr uint32_t kSecondsPerTick = 8;
    constexpr uint32_t kElapsedTicks = 12;
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kEngineStartTick = 57612;
}

// Gives how long the current game has been running, in seconds.
//   In:  nothing
//   Out: f1 = ticks so far times the length of a tick; 0 when no game is running
// (name unconfirmed)
H3_REPLACE_FLOAT(8217A670, game_time_get_seconds, {
    // Find the game's time. The current thread has a list of the addresses of the game's big tables
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    // No table yet, or no game running: the answer is 0.0 (kRealZero is where the game keeps that number)
    if (globals == 0 || objects::Load8(globals + kInitialized) == 0)
        return objects::LoadFloat(kRealZero);
    // How many ticks have passed, and how many seconds each one lasts
    int32_t ticks = int32_t(objects::Load32(globals + kElapsedTicks));
    double perTick = double(objects::LoadFloat(globals + kSecondsPerTick));
    // Turn the whole number into a float first. A float can't hold every large number exactly, so this can round,
    // and the original rounds here too
    double elapsed = double(float(double(ticks)));
    // Ticks times seconds per tick = seconds
    return float(elapsed * perTick);
})

// Gives how many ticks the current multiplayer round has been running.
//   In:  nothing
//   Out: r3 = the ticks since the round's start tick, never below 0
// (name unconfirmed)
H3_REPLACE_INT(8220BD50, game_engine_get_ticks_since_start, {
    // Two tables: the multiplayer engine's knows when the round started, the game time's knows what time it is now
    uint32_t engine = objects::TlsSlot(ctx, tls::kGameEngineGlobals);
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    // Now minus the start = how long the round has been running
    int32_t ticks = int32_t(objects::Load32(globals + kElapsedTicks) - objects::Load32(engine + kEngineStartTick));
    // A start that is still in the future would give a negative number: answer 0 instead
    return ticks >= 0 ? uint32_t(ticks) : 0u;
})

namespace
{
    using h3::native::GuestStores;
    using h3::native::Run;

    // Game time globals +2: u16 pause flags (bit 1 always pauses; bits 2-8 pause only when the campaign test below
    // holds).
    constexpr uint32_t kPauseFlags = 2;
    constexpr uint32_t kConditionalPauseBits = 0x1FC;
    constexpr uint32_t kTimerEpsilon = 0x8202490C;  // 0.0001

    // What kind of network game it is, while a level is loaded
    int16_t ActiveOption304(const PPCContext& ctx)
    {
        // Find the game globals (the table that describes the current game)
        uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
        // Neither loading (+0) nor loaded (+1): there is no game, so no option either
        if (globals == 0 || (objects::Load8(globals + 0) == 0 && objects::Load8(globals + 1) == 0))
            return 0;
        return objects::LoadS16(globals + 320);
    }

    uint32_t RealBits(float value)
    {
        uint32_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }
}

// Tells whether game time is standing still.
// There are several reasons to pause, one bit each. Reason 1 always counts. Reasons 2 to 8 only count in a
// campaign game, and not when game option 304 is 3 (what that option is isn't known).
//   In:  nothing
//   Out: r3 = 1 when paused; 0 also before a game has started
// (name unconfirmed)
H3_REPLACE_INT(82080668, game_time_paused, {
    namespace game_globals = h3::native::game::game_globals;
    // Without a running game nothing can be paused
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    if (objects::Load8(time + kInitialized) == 0)
        return 0;
    // The first word of the game's options is the kind of game: 1 is campaign
    bool campaign = int32_t(objects::Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + game_globals::kOptions)) == 1;
    // Option 304 being exactly 3 switches the campaign-only reasons off
    int16_t option = ActiveOption304(ctx);
    bool blocked = option == 3;  // 820807A0 holds (option != 0) and 821B8C30 fails
    // So reasons 2 to 8 only count when both of these are right
    bool conditional = campaign && !blocked;
    // All the pause reasons, one bit each. Bit 1 pauses in every kind of game
    uint16_t flags = objects::Load16(time + kPauseFlags);
    bool paused = (flags >> 1) & 1;
    // kConditionalPauseBits has bits 2 to 8 on: is any of those reasons active, and do they count now?
    if ((flags & kConditionalPauseBits) != 0 && conditional)
        paused = true;
    return paused ? 1u : 0u;
})

// Moves a timer on by one tick, up to its target or down to 0.
//   In:  r3 timer {+0 seconds now, +4 target, +10 flags: 1 = counts up, 2 = finished}
//   Out: r3 = 1 while it runs (also on the tick it finishes), 0 when it has no target or is finished
// A timer within 0.0001 seconds of its end is finished. NaN is left to the original.
// (name unconfirmed)
H3_REPLACE_STORES(820D63F8, game_time_timer_update, {
    uint32_t timer = ctx.r3.u32;
    // Read the target as raw bits, then look at the same bits as a float. The raw bits are stored again below
    uint32_t targetBits = objects::Load32(timer + 4);
    float target;
    std::memcpy(&target, &targetBits, sizeof(target));
    // A target of 0.0 means the timer isn't in use
    if (double(target) == double(objects::LoadFloat(kRealZero)))
        return 0;
    // Bit 1 is on when the timer finished earlier: nothing left to do
    uint16_t flags = objects::Load16(timer + 10);
    if ((flags >> 1) & 1)
        return 0;
    // The numbers for this step: how close to the end counts as finished, the length of a tick, the timer's time
    double epsilon = double(objects::LoadFloat(kTimerEpsilon));
    double perTick = double(objects::LoadFloat(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + kSecondsPerTick));
    double current = double(objects::LoadFloat(timer + 0));
    // Only for the replay check: compare the timer's 12 bytes with what the original leaves there
    if (run == Run::Check && timer >= 0x10000)
        stores.Watch(timer, 12);
    // Bit 0 on: this timer counts up
    if (flags & 1)
    {
        // Stop a tiny bit early, because adding up many small steps never lands exactly on the target
        double end = double(float(double(target) - epsilon));
        // Add one tick
        float next = float(perTick + current);
        // Only NaN ("not a number") is different from itself
        if (next != next)
            return std::nullopt;  // "Not a number" (NaN) could come out differently: let the original function handle it
        // Save the new time. Not at the end yet: still running
        stores.Store32(timer + 0, RealBits(next));
        if (double(next) < end)
            return 1;
        // At the end: set the time to exactly the target, and turn the "finished" flag (bit 1, worth 2) on
        stores.Store32(timer + 0, objects::FloatRegisterBits(targetBits));
        stores.Store16(timer + 10, uint16_t(flags | 2));
        return 1;
    }
    // Bit 0 off: this timer counts down, so take one tick away
    float next = float(current - perTick);
    if (next != next)
        return std::nullopt;
    // Save the new time. More than a tiny bit left: still running
    stores.Store32(timer + 0, RealBits(next));
    if (double(next) > epsilon)
        return 1;
    // At the end: set the time to exactly 0.0, and turn the "finished" flag (bit 1, worth 2) on
    stores.Store32(timer + 0, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    stores.Store16(timer + 10, uint16_t(flags | 2));
    return 1;
})
