// Fading the whole picture to one color, or back from it. Scripts do that at the beginning and end of a scene.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kRealThirtieth = 0x8202AED4;  // 1 / 30
    // Begins to fade the picture. "isBack" is the direction: both fades do the same otherwise
    void StartFade(const PPCContext& ctx, bool isBack)
    {
        // Only while a game runs
        const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals);
        if (time == 0 || Load8(time) == 0)
            return;
        // Scripts count time in 1/30 of a second. The original puts whole numbers on the stack to turn them into real ones
        const uint32_t frames = Signed16(ctx.r6.u32);
        const uint32_t onStack = ctx.r1.u32 - 16;
        Store64(onStack, uint64_t(int64_t(int32_t(frames))));
        const double seconds = Single(ToReal(frames) * Real(kRealThirtieth));
        // The color. Each part of it is between 0 and 1
        const double color[3] = {ctx.f1.f64, ctx.f2.f64, ctx.f3.f64};
        for (uint32_t i = 0; i < 3; i++)
            StoreFloat(kNoFade + 4 * i, ClampToUnit(color[i]));
        // Seconds times ticks per second, plus a half to round to the nearest
        const uint32_t ticksPerSecond = SignedShort(time + 4);
        const uint32_t fade = TlsSlot(ctx, tls::kPlayerEffects);
        Store64(onStack, uint64_t(int64_t(int32_t(ticksPerSecond))));
        const uint32_t ticks = ToWhole(Single(ToReal(ticksPerSecond) * seconds + Real(kHalf)));
        Store32(onStack, ticks);
        // Note how long it takes, in which direction it goes, and that it begins now
        Store16(fade + 4, ticks);
        Store8(fade + 6, isBack ? 1 : 0);
        Store32(fade, Load32(time + 12));
    }
}

// Begins to fade the picture, in one direction.
//   In:  r6 how long, in 1/30 of a second; f1, f2 and f3 the red, green and blue of the color
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8223E7E0, screen_fade_start, {
    ppc::FlushModeOff flushModeOff(ctx);
    StartFade(ctx, false);
    return ctx.r3.u32;
})

// Begins to fade the picture, in the other direction.
//   In:  r6 how long, in 1/30 of a second; f1, f2 and f3 the red, green and blue of the color
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8223E908, blend_start_mode_1, {
    ppc::FlushModeOff flushModeOff(ctx);
    StartFade(ctx, true);
    return ctx.r3.u32;
})
