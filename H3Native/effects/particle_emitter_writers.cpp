// Effects over the whole picture (a shake, a blur after an explosion) that get older.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(8223D658, screen_effect_follow);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;
}

// Lets all effects over the picture get older, moves those that belong to an object, and deletes those that are over.
//   In:  f1 how much time has passed, in seconds
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_INT(82116680, screen_effects_update, {
    constexpr uint32_t kEffectBytes = 44, kPartBytes = 132;
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    const double seconds = ctx.f1.f64, zero = Real(kZero);
    uint32_t handle = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kScreenEffects), kNone);
    while (handle != kNone)
    {
        // {.., +4 its definition, +8 how old it is}
        const uint32_t effect = TlsElement(ctx, tls::kScreenEffects, handle, kEffectBytes), definition = TagData(Load32(effect + 4));
        const double age = Single(Real(effect + 8) + seconds);
        StoreFloat(effect + 8, age);
        // Does any part of it go on? One without a duration always does
        bool goesOn = false;
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition)) && !goesOn; ++i)
        {
            const double duration = Real(Load32(definition + 4) + i * kPartBytes + 32);
            goesOn = !(duration > zero) || !(age > duration);
        }
        // The object that it belongs to may be gone
        if (!goesOn || !True(Call(ctx, base, screen_effect_follow, effect)))
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kScreenEffects), handle);
        // The next one's handle: its number, and above that what is noted at its place
        const uint32_t effects = TlsSlot(ctx, tls::kScreenEffects), next = Call(ctx, base, data_next_index, effects, (handle + 1) & 0xFFFF);
        handle = next != kNone ? uint32_t(Load16(Load32(effects + 68) + Load32(effects + 36) * next)) << 16 | next : kNone;
    }
    return kNone;
})
