// Where something is in its animation, and the events of an animation (a step is heard, a shell falls out).
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(820E8850, animation_table_find);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Single;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;

    constexpr uint32_t kScaleInitial = 0x8200099C;  // 8192.0

    // Bounds for loops the originals don't bound (garbage counts).
}

// Sets where something is in its animation, as a part of the whole.
//   In:  r3 cursor {+0 now, +2 before, +4 and +6 rest, +9 a flag}; f1 where, 0 to 1
//   Out: f1 as it is used: kept between 0 and 1
// (name unconfirmed)
H3_REPLACE_DOUBLE(822FD460, animation_cursor_set_fraction, {
    const uint32_t cursor = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    Store16(cursor + 2, Load16(cursor));
    Store16(cursor + 4, 0);
    Store16(cursor + 6, 0);
    Store8(cursor + 9, 0);
    const double zero = Real(kZero), one = Real(kOne), part = ctx.f1.f64 > zero ? ctx.f1.f64 < one ? ctx.f1.f64 : one : zero;
    // It is stored as 0 to 8192. The first call makes that factor
    const uint32_t isMade = Load32(kFractionScaleGuard);
    if ((isMade & 1) == 0)
    {
        Store32(kFractionScaleGuard, isMade | 1);
        StoreFloat(kFractionScale, Real(kScaleInitial));
    }
    const uint32_t whole = ToWhole(Single(Real(kFractionScale) * part));
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(int32_t(whole))));  // The original leaves this on the stack too
    Store16(cursor, whole);
    return part;
})

// Goes on to the next of the sounds (or the like) that a kind of event has. First those of this kind, then those that
// are for all (200).
//   In:  r3 owner {+92 table: for each kind a list}; r4 cursor {+0 and +4 what was found, +8 which one, +10 0 this
//        kind, 1 all, +12 kind}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(8210F2F8, animation_event_cursor_next, {
    const uint32_t owner = ctx.r3.u32, cursor = ctx.r4.u32;
    constexpr uint32_t kListBytes = 40, kEntryBytes = 8, kAny = 200;
    constexpr int32_t kPasses = 2;  // first the list for this kind (0), then the one for all kinds (1)
    GuestFrame frame(ctx, base, 48);
    int32_t index = Short(cursor + 8) + 1;
    while (Short(cursor + 10) < kPasses)
    {
        const int32_t pass = Short(cursor + 10);
        const uint32_t list = pass < 0 ? 0 : Call(ctx, base, animation_table_find, owner + 92, pass == 0 ? Load32(cursor + 12) : kAny, kListBytes);
        // There is no such list: on to the second one, from its beginning
        if (list == 0)
        {
            Store16(cursor + 10, pass + 1);
            index = 0;
            continue;
        }
        if (index < int32_t(Load32(list + 16)))
        {
            const uint32_t entry = Load32(list + 20) + uint32_t(index) * kEntryBytes;
            Store32(cursor, Load32(entry));
            Store32(cursor + 4, Load32(entry + 4));
            Store16(cursor + 8, uint32_t(index));
            return 1;
        }
        // That was the last one: on to the second list. (The original doesn't begin at 0 there, but goes on with the same number)
        Store16(cursor + 10, pass + 1);
    }
    return 0;
})
