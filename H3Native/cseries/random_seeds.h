// Where the game's random numbers for things that are only seen or heard are kept.
//
// The game has two random numbers that it steps on and on: one that must be the same on all consoles of a match, and this
// one, which may differ. When saved films are compared, two runs must also agree on the second one. So the threads beside the
// main one and the network code, which work at times that nobody can foresee, then get a number of their own
// (H3Recomp/hooks/random_seed.cpp). A native that uses this number must therefore ask for its address here and never write
// 0x827E3648 itself.

#pragma once

#include "hooks/random_seed.h"
#include <ppc_recomp_shared.h>

void NetworkRandomSeedBase(PPCRegister& reg);  // H3Recomp/hooks/random_seed.cpp

namespace h3::native::cseries::random_seeds
{
    // For everything but the network code
    inline uint32_t LocalRandomSeed() { return h3::hooks::LocalRandomSeedAddress(); }

    // For the network code (sessions, online services)
    inline uint32_t NetworkRandomSeed()
    {
        PPCRegister half;  // the upper half of the address, as the original has it in a register
        half.u64 = 0x827E0000;
        NetworkRandomSeedBase(half);
        return half.u32 + 13896;
    }
}
