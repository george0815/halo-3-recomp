// The state of an animation that plays: setting it back, copying it, and comparing two.
//
// An object has two at the same time (a "pair"): the one that plays, and behind it (+52) the one that it comes from and
// that fades out.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(820DB4C8, animation_state_record_clear);
H3_GAME_FUNCTION(820DCDF0, animation_state_export);
H3_GAME_FUNCTION(820DD038, animation_state_compare_16);
H3_GAME_FUNCTION(820DD0D0, animation_state_compare);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
}

// Sets the state of an animation up for the first time: nothing plays.
//   In:  r3 state (52 bytes)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DB468, animation_state_record_initialize, {
    const uint32_t state = ctx.r3.u32;
    // The original sets most of it itself first, to the same values
    return Call(ctx, base, animation_state_record_clear, state);
})

// Clears the state of an animation, and notes that it is stopped.
//   In:  r3 state
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820DBAD8, animation_state_record_clear_stopped, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, animation_state_record_clear, state);
    // The original sets the other values once more, too
    Store8(state + 17, 0);
    return state;
})

// Clears the states of both animations of an object, and notes that they are stopped.
//   In:  r3 pair
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823497F8, animation_state_pair_clear_stopped, {
    const uint32_t pair = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // First the one that fades out, then the one that plays
    Call(ctx, base, animation_state_record_clear, pair + 52);
    Store8(pair + 52 + 17, 0);
    Call(ctx, base, animation_state_record_clear, pair);
    Store8(pair + 17, 0);
    return pair;
})

// Copies both states into a shorter form, for noting what an object did in this tick.
//   In:  r3 pair; r4 where to put it {+0 how they are mixed, +16 the one that fades out, +60 the one that plays}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(820DCD80, animation_state_pair_export, {
    const uint32_t pair = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, animation_state_export, pair, out + 60);
    const uint32_t moves = Call(ctx, base, animation_state_export, pair + 52, out + 16);
    Copy(out, pair + 132, 16);
    return moves;
})

// Compares two such copies.
//   In:  r3 and r4 the two; r5 where to put what is different (three words, a bit for each thing)
//   Out: r3 = 1 when all is the same, else 0
// (name unconfirmed)
H3_REPLACE_INT(820DD308, animation_state_pair_equal, {
    const uint32_t one = ctx.r3.u32, other = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t bits = frame.Address(0);
    // First how they are mixed, then the one that plays, then the one that fades out
    Call(ctx, base, animation_state_compare_16, bits, one, other);
    Store32(out, Load32(bits));
    Call(ctx, base, animation_state_compare, bits, one + 60, other + 60);
    Store32(out + 8, Load32(bits));
    Call(ctx, base, animation_state_compare, bits, one + 16, other + 16);
    Store32(out + 4, Load32(bits));
    return Load32(out) == 0 && Load32(out + 8) == 0 && Load32(out + 4) == 0;
})
