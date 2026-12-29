// In short: Grass and small plants move in the wind. The wind went on from wherever the main menu had
// left it, so the plants stood a little differently each time a film was played. In film tests the
// wind now starts over with each level.
//
// Decorator wind (film determinism).
//
// The decorators' draw function (sub_8216F100, render thread, once per
// picture) first moves the wind on with sub_8257ED30 (r3 = the wind tag of the
// area the camera is in, r4 = the wind's state) and then hands the result to
// the vertex shaders (sub_8216F8C0: constants c243 and c244). The state is 48
// bytes at 0x8281DC34, outside the game state, used by these three only:
//
//   +0   int    seconds, whole
//   +4   int    the rest of the seconds, in 1/65536
//   +8   int    how far the wind has moved in x, wraps at 2^20
//   +12  int    the same in y
//   +16  float  what the shaders get, all worked out again by each call:
//               8 numbers, the last one (+44) is the time in seconds
//
// Each call adds the length of a picture. Nothing ever sets the state back,
// not even a level load, so a film began with the time spent in the menu
// (Oddball: 107.657 s in one run, 111.656 s in another), and 7 of 15 pictures
// differed in up to 0.18 % of their pixels.
//
// Film determinism (H3_LOCKSTEP + H3_AUDIO_LOCKSTEP): the first picture of a
// level, or the first after going back to an earlier tick, starts with the
// tick's own time and with a wind that hasn't moved. A tick that is drawn more
// than once moves the wind only once. In normal play nothing changes.

#include "hooks/tick_rate.h"
#include "memory.h"

#include <ppc_recomp_shared.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace
{
    // The part of the state that is carried from one picture to the next
    constexpr uint32_t kSeconds = 0, kSecondsRest = 4;
    constexpr uint32_t kCarriedBytes = 16;

    constexpr uint32_t kGameTimeSlot = 188;  // TLS: game time globals (+12 = tick)

    // The tick this thread is drawing. (The render thread has its own copy of the game's state)
    uint32_t DrawnTick(const PPCContext& ctx)
    {
        uint32_t tls = h3::GuestRef<uint32_t>(ctx.r13.u32);
        uint32_t gameTime = h3::GuestRef<uint32_t>(tls + kGameTimeSlot);
        return gameTime ? uint32_t(h3::GuestRef<uint32_t>(gameTime + 12)) : 0u;
    }
}

// Moves the decorators' wind on by one picture (r3 = wind tag, r4 = state).
PPC_EXTERN_FUNC(h3_game_sub_8257ED30);  // the native behind this hook
PPC_FUNC(sub_8257ED30)
{
    if (h3::hooks::FilmDeterminism())
    {
        // Only the render thread comes here, so these need no lock
        static uint32_t lastLevel = 0, lastTick = 0;
        static uint8_t before[kCarriedBytes];  // the state as it was before lastTick's picture
        const uint32_t state = ctx.r4.u32;
        const uint32_t level = h3::hooks::LevelLoads();
        const uint32_t tick = DrawnTick(ctx);
        // Another level, or back to a checkpoint: start over
        if (level != lastLevel || tick < lastTick)
        {
            const uint32_t rate = uint32_t(h3::hooks::GameTickRate());
            fprintf(stderr, "[decorator wind] load %u tick %u: starts over (was at %u s)\n", level, tick,
                    uint32_t(h3::GuestRef<uint32_t>(state + kSeconds)));
            // The wind hasn't moved yet, but the time is the level's
            std::memset(h3::GuestPtr<uint8_t>(state), 0, kCarriedBytes);
            h3::GuestRef<uint32_t>(state + kSeconds) = tick / rate;
            h3::GuestRef<uint32_t>(state + kSecondsRest) = tick % rate * 65536 / rate;
        }
        // The same tick once more: take the last step back first, so that it isn't made twice
        else if (tick == lastTick)
            std::memcpy(h3::GuestPtr<uint8_t>(state), before, kCarriedBytes);
        std::memcpy(before, h3::GuestPtr<uint8_t>(state), kCarriedBytes);
        lastLevel = level;
        lastTick = tick;
    }
    h3_game_sub_8257ED30(ctx, base);
}
