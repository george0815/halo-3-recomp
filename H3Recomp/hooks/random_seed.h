// Fixed random seeds for replay comparison (hooks/random_seed.cpp).

#pragma once

#include <cstdint>

namespace h3::hooks
{
    // Under H3_RANDOM_SEED: sets the local random seed back to its fixed
    // start, so how far loading screens stepped it doesn't carry into the
    // level (called when a level's game time starts). Otherwise nothing.
    void ResetLocalRandomSeed();

    // The local random seed's guest address for the calling thread: the
    // shared one (0x827E3648), or under H3_RANDOM_SEED off the main thread a
    // seed of that thread's own, as the LocalRandomSeedBase mid-asm hooks
    // give the originals. Native replacements of those functions use it.
    uint32_t LocalRandomSeedAddress();
}
