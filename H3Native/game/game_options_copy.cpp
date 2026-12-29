// Copying the options of a multiplayer game when they can't be trusted: from a file, or from another console.
//
// The functions in game_options_writers.cpp do the same for "traits" (what a rule changes about a player).
// H3Native/README.md explains how to read these functions; names are guesses.

#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(82266A50, player_traits_copy);

namespace
{
    using namespace h3::native::helpers;
    using h3::native::Call;
}

// Copies game options, replacing every value that is out of range with a safe one.
// Used on options that came from a file or another console.
//   In:  r3 to; r4 from {+0 four flag bits, +1 up to 50, +2 up to 100, +3 to +5 up to 240, +6 up to 15,
//        +7 up to 60, +8 player traits}
//   Out: the copy; out of range becomes 0, or 5 for +3, +4, +5 and +7. The traits go through sub_82266A50
// (name unconfirmed)
H3_REPLACE_INT(82264120, game_options_copy_validated, {
    uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    // Copy the four flags one by one, and leave the byte's other bits alone
    for (uint32_t bit : { 1u, 2u, 4u, 8u })
    {
        uint32_t value = Load8(to);
        Store8(to, (Load8(from) & bit) != 0 ? (value | bit) : (value & ~bit));
    }
    struct Limit
    {
        uint32_t most, otherwise;
    };
    // For each of the seven numbers: the most it may be, and what to use when it is more
    constexpr Limit kLimits[] = { { 50, 0 }, { 100, 0 }, { 240, 5 }, { 240, 5 }, { 240, 5 }, { 15, 0 }, { 60, 5 } };
    for (uint32_t i = 0; i < 7; ++i)
    {
        uint32_t value = Load8(from + 1 + i);
        Store8(to + 1 + i, value > kLimits[i].most ? kLimits[i].otherwise : value);
    }
    return Call(ctx, base, player_traits_copy, to + 8, from + 8, 1u);
})
