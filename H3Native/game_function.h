// Lets a file call the game's functions by name instead of by address:
//
//   H3_GAME_FUNCTION(8209B308, vector3d_normalize);       // at the top of the file, once for each function that it calls
//   Call(ctx, base, vector3d_normalize, direction);       // calls the function at 0x8209B308 with r3 = direction
//
// It makes no difference whether that function is one of ours or still the recompiled original: the build puts in whichever there is.
// The names are those of the natives (the second word of H3_REPLACE_INT etc.), or come from tools/re/naming/library_names.txt for the
// functions of the libraries. tools/re/naming/call_names.py writes these lines, and brings them up to date when a name has changed.

#pragma once

#include <ppc_recomp_shared.h>

#define H3_GAME_FUNCTION(address, name) \
    PPC_EXTERN_FUNC(sub_##address);     \
    [[maybe_unused]] static constexpr auto& name = sub_##address
