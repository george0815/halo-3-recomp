// In short: The camera shakes after explosions and in some scenes. With 60 ticks per second it
// shook twice as fast; this brings back the right speed.
//
// Camera shake at 60 ticks per second (one of the 60 Hz content fixes,
// hooks::ContentFixes(); hooks/tick_rate.h).
//
// sub_8212BF98 is the player effects update: the scripted camera shake
// (player_effect_set_max_translation / _rotation / _rumble and
// player_effect_start: the globals in TLS slot kTlsPlayerEffects) applied
// to a player's view. Each call draws six random numbers from the local
// random seed (hooks/random_seed.cpp) for the shake's translation and
// rotation, and the rumble draws more (sub_8223EB20), so the view jumps to
// a new random offset every tick. At 60 ticks per second it jumps twice as
// often: in The Halo's cutscenes, where the collapsing ring shakes the
// camera the whole time, Chief and Johnson visibly shook.
//
// MCC's Halo 3 (player_effects.cpp in H3EK's halo3_tag_test.exe) keeps
// each player's random offsets and draws new ones only on ticks that are a
// multiple of ticks per 30 Hz tick, and not again within a tick. Here the
// original runs as is on those ticks, with the seed it started from saved;
// on the others it runs again from that saved seed, so it draws the same
// values (scaled by the shake's current intensity), and the seed is put
// back afterwards so the rest of the game's cosmetic randomness goes on as
// if the call had drawn nothing.
//
// H3_LOCKSTEP with H3_AUDIO_LOCKSTEP (film determinism): the shake draws
// from a seed made from the tick and player instead (and the local seed is
// put back after), so it doesn't depend on how many cosmetic draws other
// main-thread code made first; that count follows sounds and effects that
// differ between replays, and the shaken camera is the sound listener
// (covenant: the camera move sub_82202A50 differed with equal inputs).

#include "config/env.h"
#include "cseries/trig.h"
#include "hooks/tick_rate.h"
#include "memory.h"

#include <ppc_recomp_shared.h>

#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>

namespace
{
    // The local (cosmetic) random seed (hooks/random_seed.cpp).
    constexpr uint32_t kLocalRandomSeed = 0x827E3648;

    // Game time globals (TLS slot kTlsGameTime): the current tick (u32).
    constexpr uint32_t kTlsGameTime = 188;
    constexpr uint32_t kGameTimeTick = 12;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // One player's shake draws: the tick last seen, and the seed the last
    // fresh draw started from.
    struct ShakeDraw
    {
        uint32_t tick = kNone;
        uint32_t seed = 0;
        bool drawn = false;
    };
}

// player_effects_update(r3 player index, ...): the scripted shake and rumble
// for one player's view.
PPC_EXTERN_FUNC(h3_game_sub_8212BF98);  // the native behind this hook
PPC_FUNC(sub_8212BF98)
{
    const bool filmDeterminism = h3::hooks::FilmDeterminism();
    if (filmDeterminism && ctx.r3.u32 != kNone)
    {
        // In film tests: make the random numbers depend only on the tick and the player, not on what
        // else has taken some before. The large numbers just mix the bits well
        uint32_t gameTime = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(ctx.r13.u32)) + kTlsGameTime);
        uint32_t tick = gameTime ? uint32_t(h3::GuestRef<uint32_t>(gameTime + kGameTimeTick)) : 0u;
        auto& seed = h3::GuestRef<uint32_t>(kLocalRandomSeed);
        uint32_t current = seed;
        uint32_t mixed = tick * 0x9E3779B9u ^ (ctx.r3.u32 + 1) * 0x85EBCA6Bu;
        mixed ^= mixed >> 15;
        seed = mixed * 0x2C1B3C6Du;
        static const bool log = h3::EnvFlag("H3_LOG_CAMERA");
        uint32_t matrix = ctx.r4.u32, player = ctx.r3.u32, used = seed;
        // For the log: the view as 13 words
        auto dump = [&] {
            std::string out;
            char buffer[16];
            for (uint32_t i = 0; i < 52; i += 4)
            {
                snprintf(buffer, sizeof buffer, " %08X", uint32_t(h3::GuestRef<uint32_t>(matrix + i)));
                out += buffer;
            }
            return out;
        };
        std::string before = log ? dump() : std::string();
        if (log)
        {
            // TLS 248: the second shake source's state (+0 tag handle, +8 its time).
            uint32_t tls248 = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(ctx.r13.u32)) + 248);
            char buffer[64];
            snprintf(buffer, sizeof buffer, " tls248 %08X %08X %08X %08X", uint32_t(h3::GuestRef<uint32_t>(tls248)),
                     uint32_t(h3::GuestRef<uint32_t>(tls248 + 4)), uint32_t(h3::GuestRef<uint32_t>(tls248 + 8)),
                     uint32_t(h3::GuestRef<uint32_t>(tls248 + 12)));
            before += buffer;
            // TLS 204 + player * 164 + 52: the player's impulse / effect block.
            uint32_t block = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(ctx.r13.u32)) + 204) + player * 164 + 52;
            snprintf(buffer, sizeof buffer, " block@%08X", block);
            before += buffer;
            for (uint32_t i = 0; i < 164; i += 4)
            {
                snprintf(buffer, sizeof buffer, " %08X", uint32_t(h3::GuestRef<uint32_t>(block + i)));
                before += buffer;
            }
        }
        h3_game_sub_8212BF98(ctx, base);
        if (log)
            fprintf(stderr, "[camshake] tick %u player %u seed %08X->%08X%s ->%s\n", tick, player, used, uint32_t(seed), before.c_str(),
                    dump().c_str());
        // Put the random numbers back to where they were
        seed = current;
        return;
    }
    // Not needed at the console's speed
    if (!h3::hooks::ContentFixes() || ctx.r3.u32 == kNone)
    {
        h3_game_sub_8212BF98(ctx, base);
        return;
    }
    // Only the main thread runs it (the player's view): no locking needed.
    static std::unordered_map<uint32_t, ShakeDraw> draws;
    ShakeDraw& draw = draws[ctx.r3.u32];
    uint32_t gameTime = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(ctx.r13.u32)) + kTlsGameTime);
    uint32_t tick = h3::GuestRef<uint32_t>(gameTime + kGameTimeTick);
    // Is this a tick in which the console would have had one, too?
    bool fresh = false;
    if (tick != draw.tick)
    {
        draw.tick = tick;
        fresh = tick % uint32_t(h3::hooks::TicksPerOriginalTick()) == 0;
    }
    auto& seed = h3::GuestRef<uint32_t>(kLocalRandomSeed);
    // Then shake anew, and remember with which random number
    if (fresh || !draw.drawn)
    {
        draw.seed = seed;
        draw.drawn = true;
        h3_game_sub_8212BF98(ctx, base);
        return;
    }
    // A tick in between: take the same random number again, so the view stays where it was
    uint32_t current = seed;
    seed = draw.seed;
    h3_game_sub_8212BF98(ctx, base);
    seed = current;
}

// H3_LOCKSTEP with H3_AUDIO_LOCKSTEP (film determinism): sub_8223EE80
// (camera impulse start, see below) draws the impulse's direction from the
// local random seed too; like the shake above it draws from a seed made
// from the tick, the effect state (r4) and how many impulses started this
// tick, and the local seed is put back after (covenant: the impulse
// direction at TLS 204 + 52 + 12 differed between replays at tick 621).
PPC_EXTERN_FUNC(h3_game_sub_8223EE80);  // the native behind this hook
PPC_FUNC(sub_8223EE80)
{
    const bool filmDeterminism = h3::hooks::FilmDeterminism();
    if (!filmDeterminism)
    {
        h3_game_sub_8223EE80(ctx, base);
        return;
    }
    // In film tests: which tick, and the how-manieth shake in it?
    uint32_t gameTime = h3::GuestRef<uint32_t>(uint32_t(h3::GuestRef<uint32_t>(ctx.r13.u32)) + kTlsGameTime);
    uint32_t tick = gameTime ? uint32_t(h3::GuestRef<uint32_t>(gameTime + kGameTimeTick)) : 0u;
    static uint32_t lastTick = kNone, startsThisTick = 0;
    if (tick != lastTick)
    {
        lastTick = tick;
        startsThisTick = 0;
    }
    // The random number depends only on these and on the kind of shake
    auto& seed = h3::GuestRef<uint32_t>(kLocalRandomSeed);
    uint32_t current = seed;
    uint32_t mixed = tick * 0x9E3779B9u ^ ctx.r4.u32 * 0x85EBCA6Bu ^ (++startsThisTick) * 0xC2B2AE35u;
    mixed ^= mixed >> 16;
    seed = mixed * 0x7FEB352Du;
    h3_game_sub_8223EE80(ctx, base);
    seed = current;
}

// Camera impulse length at 60 ticks per second (another of MCC's fixes).
//
// sub_8223EE80 (MCC FUN_1405b8f60, player_effects.cpp) starts a damage
// response's camera impulse on a player's view (r4 = the player's effect
// state, r5 = the impulse definition, duration in seconds first): it copies
// the definition into the state and converts the duration to ticks (state +
// kImpulseTicksFloat, and s16 at kImpulseTicks). MCC then keeps impulses of
// exactly one 30 Hz tick (trunc(duration * 30) == 1) at one game tick: it
// divides both by game ticks per 30 Hz tick, so the kick isn't spread over
// two ticks at 60. Applied at the first call after the stores (cosine of the
// impulse angle, return address kAfterImpulseTicks), r31 = state, r27 =
// definition.
namespace
{
    constexpr uint32_t kAfterImpulseTicks = 0x8223F030;
    constexpr uint32_t kImpulseTicksFloat = 76;
    constexpr uint32_t kImpulseTicks = 132;
}

namespace h3::hooks
{
    bool CheckTrigEnabled();
    void CheckTrig(bool cosine, double x, double got);
}

PPC_FUNC_IMPL(__imp__sub_82081428);
// The game's cos, hooked for its call right after the impulse stores
// (see above), and for H3_CHECK_TRIG.
PPC_FUNC(sub_82081428)
{
    double trigInput = ctx.f1.f64;
    if (uint32_t(ctx.lr) == kAfterImpulseTicks && h3::hooks::ContentFixes())
    {
        float duration = h3::GuestRef<float>(ctx.r27.u32);
        if (int16_t(int32_t(duration * 30.0f)) == 1)
        {
            int perTick = h3::hooks::TicksPerOriginalTick();
            auto& ticksFloat = h3::GuestRef<float>(ctx.r31.u32 + kImpulseTicksFloat);
            auto& ticks = h3::GuestRef<int16_t>(ctx.r31.u32 + kImpulseTicks);
            ticksFloat = float(ticksFloat) / float(perTick);
            ticks = int16_t(int32_t(int16_t(ticks)) / perTick);
        }
    }
    // The decompiled cos (cseries/trig.h; the recompiled original under
    // H3_ORIGINAL=cos, on NaN or with flush-to-zero).
    h3::native::cseries::CallCosine(ctx, base, __imp__sub_82081428);
    if (h3::hooks::CheckTrigEnabled())
        h3::hooks::CheckTrig(true, trigInput, ctx.f1.f64);
}
