// Random numbers that are the same every time (docs/ROADMAP.md 6.2).
//
// The game's "random" numbers come from a formula: each one is worked out from the one before (the seed), as seed *
// 1664525 + 1013904223. Saved films only store what the players pressed, so a replay has to draw the same numbers in
// the same order: one draw too many and the film goes wrong from there on. H3Native/README.md explains how to read
// these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::RawTagAddress;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kUnitVectors = 0x820361A8;  // 1026 directions, evenly spread, of 12 bytes each

    uint32_t NextSeed(uint32_t seed) { return seed * 0x19660Du + 0x3C6EF35Fu; }

    // Which seed an effect uses: its own (at +132), or the whole game's. Things that only look nice use their
    // own, so they can't disturb the game's. The game's is used when "flag" is set and the effect says so
    uint32_t SeedAddress(const PPCContext& ctx, uint32_t flag, uint32_t owner)
    {
        // The caller asked for the game's own seed: only allowed when the effect's tag says so (bit 9)
        if ((flag & 0xFF) != 0)
        {
            uint32_t tag = RawTagAddress(Load32(owner + 8));
            if ((Load32(tag) >> 9) & 1)
                return TlsSlot(ctx, tls::kRandomState);
        }
        // Otherwise use the effect's private seed
        return owner + 132;
    }
}

// Gives a random direction, taken from a table of 1026 directions spread evenly over a sphere.
//   In:  r4 and r5 choose the random numbers to use (see SeedAddress above)
//   Out: r6 the direction; the seed moves on, which matters for film replays; r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(82234FB0, random_unit_vector, {
    const uint32_t out = ctx.r6.u32;
    // Work out the next random number from the last one
    const uint32_t seedAddress = SeedAddress(ctx, ctx.r4.u32, ctx.r5.u32);
    const uint32_t seed = NextSeed(Load32(seedAddress));
    // The top 16 bits are the most random ones. Times 1026, then dropping 16 bits, turns 0..65535 into 0..1025:
    // a place in the table
    const uint32_t index = uint32_t(int32_t(int16_t(uint16_t(((seed >> 16) * 1026u) >> 16))));
    // Each direction in the table is 12 bytes: three floats, x y z
    const uint32_t from = kUnitVectors + index * 12;
    // Save the seed, so the next call gives a different number
    Store32(seedAddress, seed);
    // The table is read after the seed store (it's constant data: no overlap with the seed). Copy x, y and z to the
    // caller
    Copy(out, from, 12);
    return ctx.r3.u32;
})

// Gives a random number between two limits.
//   In:  r4 and r5 choose the random numbers to use (see SeedAddress above); f1 lowest; f2 highest
//   Out: f1 the number; the seed moves on, which matters for film replays
// (name unconfirmed)
H3_REPLACE_FLOAT(82234E78, random_real_in_range, {
    ppc::FlushModeOff flushModeOff(ctx);
    // Work out the next random number from the last one
    const uint32_t seedAddress = SeedAddress(ctx, ctx.r4.u32, ctx.r5.u32);
    const uint32_t seed = NextSeed(Load32(seedAddress));
    // How wide the range is
    const double low = ctx.f1.f64;
    const double range = Single(ctx.f2.f64 - low);
    // The top 16 bits (0..65535) times 1/65535 gives a number from 0 to 1. Single() rounds to a float, as the
    // console does after every step
    const double fraction = Single(double(float(double(seed >> 16))) * Real(kRandomToUnit));
    // 0 gives the lowest number, 1 the highest, and everything else falls in between
    const double result = Single(fraction * range + low);
    // Save the seed, so the next call gives a different number
    Store32(seedAddress, seed);
    return float(result);
})
