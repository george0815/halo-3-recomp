// Game time: how long the game has been running, whether it is paused, and timers (docs/ROADMAP.md 6.2).
//
// The game moves forward in ticks, steps of a fixed length. The "game time globals" (game state slot 188) keep: +0
// whether a game is running, +2 the reasons it is paused, +8 how many seconds a tick lasts, +12 how many ticks have
// passed. H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadFloat;
    using objects::LoadS16;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kInitialized = 0;
    constexpr uint32_t kSecondsPerTick = 8;
    constexpr uint32_t kElapsedTicks = 12;
    constexpr uint32_t kEngineStartTick = 57612;
}

// Gives how long the current game has been running, in seconds.
//   In:  nothing
//   Out: f1 = ticks so far times the length of a tick; 0 when no game is running
// (name unconfirmed)
H3_REPLACE_FLOAT(8217A670, game_time_get_seconds, {
    ppc::FlushModeOff flushModeOff(ctx);
    // Find the game's time. The current thread has a list of the addresses of the game's big tables
    const uint32_t globals = TlsSlot(ctx, tls::kGameTimeGlobals);
    // No table yet, or no game running: the answer is 0.0 (kZero is where the game keeps that number)
    if (globals == 0 || Load8(globals + kInitialized) == 0)
        return LoadFloat(kZero);
    // How many ticks have passed, and how many seconds each one lasts
    const int32_t ticks = int32_t(Load32(globals + kElapsedTicks));
    const double perTick = Real(globals + kSecondsPerTick);
    // Turn the whole number into a float first. A float can't hold every large number exactly, so this can round,
    // and the original rounds here too
    const double elapsed = double(float(double(ticks)));
    // Ticks times seconds per tick = seconds
    return float(elapsed * perTick);
})

// Gives how many ticks the current multiplayer round has been running.
//   In:  nothing
//   Out: r3 = the ticks since the round's start tick, never below 0
// (name unconfirmed)
H3_REPLACE_INT(8220BD50, game_engine_get_ticks_since_start, {
    // Two tables: the multiplayer engine's knows when the round started, the game time's knows what time it is now
    const uint32_t engine = TlsSlot(ctx, tls::kGameEngineGlobals);
    const uint32_t globals = TlsSlot(ctx, tls::kGameTimeGlobals);
    // Now minus the start = how long the round has been running
    const int32_t ticks = int32_t(Load32(globals + kElapsedTicks) - Load32(engine + kEngineStartTick));
    // A start that is still in the future would give a negative number: answer 0 instead
    return ticks >= 0 ? uint32_t(ticks) : 0u;
})

namespace
{
    // Game time globals +2: u16 pause flags (bit 1 always pauses; bits 2-8 pause only when the campaign test below
    // holds).
    constexpr uint32_t kPauseFlags = 2;
    constexpr uint32_t kConditionalPauseBits = 0x1FC;

    // What kind of network game it is, while a level is loaded
    int16_t PlaybackKind(const PPCContext& ctx)
    {
        // Find the game globals (the table that describes the current game)
        uint32_t globals = TlsSlot(ctx, tls::kGameGlobals);
        // Neither loading (+0) nor loaded (+1): there is no game, so no option either
        if (globals == 0 || (Load8(globals + 0) == 0 && Load8(globals + 1) == 0))
            return 0;
        return LoadS16(globals + 320);
    }
}

// Tells whether game time is standing still.
// There are several reasons to pause, one bit each. Reason 1 always counts. Reasons 2 to 8 only count in a
// campaign game, and not in the third kind of film playback.
//   In:  nothing
//   Out: r3 = 1 when paused; 0 also before a game has started
// (name unconfirmed)
H3_REPLACE_INT(82080668, game_time_paused, {
    namespace game_globals = h3::native::game::game_globals;
    // Without a running game nothing can be paused
    const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals);
    if (Load8(time + kInitialized) == 0)
        return 0;
    // The first word of the game's options is the kind of game: 1 is campaign
    const bool campaign = int32_t(Load32(TlsSlot(ctx, tls::kGameGlobals) + game_globals::kOptions)) == 1;
    // The third kind of film playback switches the campaign-only reasons off
    const int16_t option = PlaybackKind(ctx);
    const bool blocked = option == 3;  // 820807A0 holds (option != 0) and 821B8C30 fails
    // So reasons 2 to 8 only count when both of these are right
    const bool conditional = campaign && !blocked;
    // All the pause reasons, one bit each. Bit 1 pauses in every kind of game
    const uint16_t flags = Load16(time + kPauseFlags);
    bool paused = (flags >> 1) & 1;
    // kConditionalPauseBits has bits 2 to 8 on: is any of those reasons active, and do they count now?
    if ((flags & kConditionalPauseBits) != 0 && conditional)
        paused = true;
    return paused ? 1u : 0u;
})

// Moves a timer on by one tick, up to its target or down to 0. Within 0.0001 seconds of its end it is done, as adding up many small steps never gets
// there exactly.
//   In:  r3 timer {+0 seconds now, +4 target, +10 flags: 1 = counts up, 2 = done}
//   Out: r3 = 1 while it runs (also on the tick that it is done), 0 when it has no target or is done
// (name unconfirmed)
H3_REPLACE_INT(820D63F8, game_time_timer_update, {
    const uint32_t timer = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kCountsUp = 1, kIsDone = 2;
    const double target = Real(timer + 4), zero = Real(kZero), aLittle = Real(kAlmostNothing);
    const uint32_t bits = Load16(timer + 10);
    if (target == zero || (bits & kIsDone) != 0)
        return 0;
    const double perTick = Real(TlsSlot(ctx, tls::kGameTimeGlobals) + kSecondsPerTick), now = Real(timer);
    const bool isUp = (bits & kCountsUp) != 0;
    const double next = isUp ? Single(perTick + now) : Single(now - perTick);
    StoreFloat(timer, next);
    // Not there yet
    if (isUp ? next < Single(target - aLittle) : next > aLittle)
        return 1;
    // There: it stands at the end exactly
    StoreFloat(timer, isUp ? target : zero);
    Store16(timer + 10, bits | kIsDone);
    return 1;
})
