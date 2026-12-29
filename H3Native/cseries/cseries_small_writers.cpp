// Three small helpers: places in a list of pieces, the bits of a set one by one, and float to whole number.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::TruncateToInt32;
    namespace ppc = cseries::ppc;
}

// Turns a place in something large into a place in a smaller copy that only has some of its pieces.
//   In:  r3 owner {+4 lists of 16 bytes}; r4 which list {+4 how many pieces, +8 the pieces {where one begins, how long it is}}; r5 the place;
//          r7 where to put the new place
//   Out: r3 = 1, or 0 when it isn't in any piece
// (name unconfirmed)
H3_REPLACE_INT(8221BC58, range_list_map_offset, {
    const uint32_t owner = ctx.r3.u32, which = ctx.r4.u32, place = ctx.r5.u32, out = ctx.r7.u32;
    const uint32_t list = Load32(owner + 4) + which * 16;
    const int32_t pieces = int32_t(Load32(list + 4));
    uint32_t piece = Load32(list + 8);
    // The copy has the pieces one after the other, so count how much comes before each
    uint32_t before = 0;
    for (int32_t i = 0; i < pieces; i++)
    {
        const uint32_t start = Load32(piece), length = Load32(piece + 4);
        // They are in order: if this one starts later, the place is in a gap
        if (place < start)
            return 0u;
        if (place - start < length)
        {
            Store32(out, before + (place - start));
            return 1u;
        }
        before += length;
        piece += 8;
    }
    return 0u;
})

// Takes the lowest bit that is on out of a set of 32 bits.
//   In:  r3 iterator {+0 in which word it is, +4 the set: a single word, so number 0}
//   Out: r3 = the bit's number (it is off now), or NONE when there is none any more
// (name unconfirmed)
H3_REPLACE_INT(820D5E80, bit_iterator_next, {
    const uint32_t iterator = ctx.r3.u32;
    while (int32_t(Load32(iterator)) < 1)
    {
        const uint32_t number = Load32(iterator), word = iterator + 4 + number * 4, bits = Load32(word);
        if (bits != 0)
        {
            // Counting the zeros below it gives its number
            const uint32_t lowest = uint32_t(std::countr_zero(bits));
            Store32(word, bits & ~(1u << lowest));
            return lowest;
        }
        Store32(iterator, number + 1);
    }
    return kNone;
})

// Turns a float, given as its raw bits, into a whole number by dropping what comes after the point.
//   In:  r3 the bits
//   Out: r3 = the number; the largest or smallest there is when it doesn't fit
// (name unconfirmed)
H3_REPLACE_INT(8224DF50, real_bits_truncate_to_int, {
    const uint32_t bits = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The original uses its caller's part of the stack to look at the bits as a float, and leaves the number below its own; so do we
    const uint32_t caller = ctx.r1.u32;
    Store32(caller + 20, bits);
    Store32(caller - 16, uint32_t(TruncateToInt32(Real(caller + 20))));
    return Load32(caller - 16);
})
