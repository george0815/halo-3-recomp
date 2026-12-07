// The game's sin and cos (sub_82081358 / sub_82081428), decompiled in
// cseries/real_math_double.cpp (docs/ROADMAP.md 6.2). Their PPC_FUNCs
// belong to hooks (hooks/object_lighting_log.cpp: H3_CHECK_TRIG;
// hooks/player_effects.cpp: cos also carries the 60 Hz impulse fix keyed
// on its caller), so a replacement can't take the symbol: the hooks call
// these instead of the recompiled original. Each runs like an
// H3_REPLACE_DOUBLE (H3_ORIGINAL=sin / =cos, H3_CHECK_NATIVE, the original
// on NaN or flush-to-zero), so original is the recompiled __imp__ entry.

#pragma once

#include <ppc_recomp_shared.h>

#include <cstdint>

namespace h3::native::cseries
{
    void CallSine(PPCContext& ctx, uint8_t* base, PPCFunc* original);
    void CallCosine(PPCContext& ctx, uint8_t* base, PPCFunc* original);
}
