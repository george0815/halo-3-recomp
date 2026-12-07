// Game time getters (docs/ROADMAP.md 6.2, engine core: game_time_*),
// decompiled as H3_REPLACE_INT / H3_REPLACE_FLOAT (replace.h). The game
// time globals (TLS 188, "game time globals"): +0 u8 initialized, +8 real
// seconds per tick, +12 s32 elapsed ticks. Names are guesses ("name
// unconfirmed").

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
    // lis -32254 = 0x82020000 + 9500 (0.0).
    constexpr uint32_t kRealZero = 0x8202251C;
    // Game engine globals (TLS 100) +57612 (lis 0 / ori 57612): a start
    // tick (s32).
    constexpr uint32_t kEngineStartTick = 57612;
}

// game_time_get_seconds() -> elapsed ticks (as a float) times the seconds
// per tick; 0 before the game time globals exist or are initialized.
H3_REPLACE_FLOAT(8217A670, game_time_get_seconds, {
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    if (globals == 0 || objects::Load8(globals + kInitialized) == 0)
        return objects::LoadFloat(kRealZero);
    int32_t ticks = int32_t(objects::Load32(globals + kElapsedTicks));
    double perTick = double(objects::LoadFloat(globals + kSecondsPerTick));
    double elapsed = double(float(double(ticks)));
    return float(elapsed * perTick);
})

// game_engine_get_ticks_since_start() -> elapsed ticks minus the game
// engine globals' +57612 tick, 0 when that's negative.
H3_REPLACE_INT(8220BD50, game_engine_get_ticks_since_start, {
    uint32_t engine = objects::TlsSlot(ctx, tls::kGameEngineGlobals);
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    int32_t ticks = int32_t(objects::Load32(globals + kElapsedTicks) - objects::Load32(engine + kEngineStartTick));
    return ticks >= 0 ? uint32_t(ticks) : 0u;
})

// ---------------------------------------------------------------------------
// Batch 17: the game time pause test and a game time countdown / countup
// timer.

namespace
{
    using h3::native::GuestStores;
    using h3::native::Run;

    // Game time globals +2: u16 pause flags (bit 1 always pauses; bits 2-8
    // pause only when the campaign test below holds).
    constexpr uint32_t kPauseFlags = 2;
    constexpr uint32_t kConditionalPauseBits = 0x1FC;
    // lis -32254 + 18700: 1e-4, the timers' end margin.
    constexpr uint32_t kTimerEpsilon = 0x8202490C;

    // Game globals (TLS 128): +0 u8 initializing, +1 u8 map loaded, +320
    // s16 (game options +304; engine_core.cpp's game_globals_option_304_*).
    int16_t ActiveOption304(const PPCContext& ctx)
    {
        uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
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

// game_time_paused() -> 0 before the game time globals are initialized;
// else whether pause flag bit 1 is set, or any of bits 2-8 is and the game
// is a campaign (game mode 1) where game_globals_option_304_active() fails
// or game_globals_option_304_active_not_3() holds (name unconfirmed).
H3_REPLACE_INT(82080668, game_time_paused, {
    namespace game_globals = h3::native::game::game_globals;
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    if (objects::Load8(time + kInitialized) == 0)
        return 0;
    bool campaign = int32_t(objects::Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + game_globals::kOptions)) == 1;
    int16_t option = ActiveOption304(ctx);
    bool blocked = option == 3;  // 820807A0 holds (option != 0) and 821B8C30 fails
    bool conditional = campaign && !blocked;
    uint16_t flags = objects::Load16(time + kPauseFlags);
    bool paused = (flags >> 1) & 1;
    if ((flags & kConditionalPauseBits) != 0 && conditional)
        paused = true;
    return paused ? 1u : 0u;
})

// game_time_timer_update(r3 timer) -> 0 when the timer's target (+4 real)
// is 0.0 or it has finished (+10 u16 bit 1); else 1 after one tick: with
// bit 0 (counting up) +0 += seconds per tick, reaching the target minus
// 1e-4 sets +0 = target and bit 1; without, +0 -= seconds per tick, and
// at or below 1e-4 sets +0 = 0.0 and bit 1 (name unconfirmed).
H3_REPLACE_STORES(820D63F8, game_time_timer_update, {
    uint32_t timer = ctx.r3.u32;
    uint32_t targetBits = objects::Load32(timer + 4);
    float target;
    std::memcpy(&target, &targetBits, sizeof(target));
    if (double(target) == double(objects::LoadFloat(kRealZero)))
        return 0;
    uint16_t flags = objects::Load16(timer + 10);
    if ((flags >> 1) & 1)
        return 0;
    double epsilon = double(objects::LoadFloat(kTimerEpsilon));
    double perTick = double(objects::LoadFloat(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + kSecondsPerTick));
    double current = double(objects::LoadFloat(timer + 0));
    if (run == Run::Check && timer >= 0x10000)
        stores.Watch(timer, 12);
    if (flags & 1)
    {
        double end = double(float(double(target) - epsilon));
        float next = float(perTick + current);
        if (next != next)
            return std::nullopt;  // NaN payloads: the original runs
        stores.Store32(timer + 0, RealBits(next));
        if (double(next) < end)
            return 1;
        stores.Store32(timer + 0, objects::FloatRegisterBits(targetBits));
        stores.Store16(timer + 10, uint16_t(flags | 2));
        return 1;
    }
    float next = float(current - perTick);
    if (next != next)
        return std::nullopt;
    stores.Store32(timer + 0, RealBits(next));
    if (double(next) > epsilon)
        return 1;
    stores.Store32(timer + 0, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    stores.Store16(timer + 10, uint16_t(flags | 2));
    return 1;
})
