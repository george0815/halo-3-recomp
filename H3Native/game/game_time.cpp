// Game time getters (docs/ROADMAP.md 6.2, engine core: game_time_*),
// decompiled as H3_REPLACE_INT / H3_REPLACE_FLOAT (replace.h). The game
// time globals (TLS 188, "game time globals"): +0 u8 initialized, +8 real
// seconds per tick, +12 s32 elapsed ticks. Names are guesses ("name
// unconfirmed").

#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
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
