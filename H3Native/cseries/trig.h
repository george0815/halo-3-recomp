// The game's sine and cosine. Our versions are in cseries/real_math_double.cpp.
//
// They are declared here because two files in H3Recomp/hooks/ already stand in for these functions
// (object_lighting_log.cpp and player_effects.cpp, which has a repair for 60 ticks per second). Those call ours.
// "original" is the recompiled function; it runs when H3_ORIGINAL=sin or =cos says so, or when our version can't
// give the same result.

#pragma once

#include <ppc_recomp_shared.h>

#include <cstdint>

namespace h3::native::cseries
{
    void CallSine(PPCContext& ctx, uint8_t* base, PPCFunc* original);
    void CallCosine(PPCContext& ctx, uint8_t* base, PPCFunc* original);
}
