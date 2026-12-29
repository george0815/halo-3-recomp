// Copying places from one record to another, and the average of what an object's parts do.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <cstdint>

H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;

    constexpr uint32_t kLowestNumber = 0x82022024;  // the lowest number there is
    constexpr uint32_t kUsualPlace = 0x8203AAC8;  // a matrix that changes nothing: size 1, not turned, not moved
    constexpr uint32_t kHalfDefault = 0x827832DC;  // what is taken when there is none
    constexpr uint32_t kLowestCountsToo = 0x8319A464;  // (byte) see object_spread_average_update
}

// Sets a record about how something is drawn or held back to the usual.
//   In:  r3 record; r4 1 its place, too
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(822B1998, record_reset_with_default, {
    const uint32_t record = ctx.r3.u32, isAll = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // These are always reset
    Store16(record + 96, Load16(kHalfDefault));
    Store8(record + 99, Load8(record + 99) & 0xFE);
    StoreFloat(record + 112, Real(kZero));
    Store32(record + 88, kNone);
    if (!True(isAll))
        return record;
    // And these only when the caller wants everything reset
    Store32(record + 92, kNone);
    Store32(record + 28, kNone);
    Store32(record + 32, kNone);
    // A place: how large, three directions and a point (13 numbers)
    return Call(ctx, base, memory_copy, record + 36, kUsualPlace, 52u);
})

// Notes a new place for something, and how fast it moved from the old one.
//   In:  r3 record {+20 place, +60 its point, +72 velocity}; r5 new place (52 bytes); f1 how many seconds have passed
//   Out: r3 = record + 20
// (name unconfirmed)
H3_REPLACE_INT(822B4FA8, record_copy_with_rate, {
    const uint32_t record = ctx.r3.u32, place = ctx.r5.u32;
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Copy(frame.Address(0), record + 60, 12);
    Call(ctx, base, memory_copy, record + 20, place, 52u);
    if (seconds == Real(kZero))
    {
        // No time has passed: it doesn't move
        Copy(record + 72, kZeroVector, 12);
        return ctx.r3.u32;
    }
    // Way divided by time. (The original has it the other way round: old minus new)
    const double perSecond = Single(Real(kOne) / seconds);
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(frame.Address(0) + axis, Single(Single(Real(frame.Address(0) + axis) - Real(record + 60 + axis)) * perSecond));
    Copy(record + 72, frame.Address(0), 12);
    return ctx.r3.u32;
})

// Brings a number of an object nearer to the average of its parts. The highest one counts twice, and in some cases the lowest as well.
//   In:  r3 object {+92 the number, +1108 parts of 60 bytes, +13788 how many}; f1 how fast
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8235E918, object_spread_average_update, {
    const uint32_t handle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPartBytes = 60;
    const uint32_t object = Data(ctx, handle);
    const double now = Real(object + 92);
    // Begin with the extremes the wrong way round, so that the first number replaces both
    double highest = Real(kLowestNumber), lowest = Real(kLargest), sum = Real(kZero);
    int32_t counted = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(object + 13788)); i++)
    {
        // A part {+0 its number, +46 flags: 1 it counts}
        const uint32_t part = object + 1108 + i * kPartBytes;
        if ((Load8(part + 46) & 1) == 0)
            continue;
        // Add up how far each is from the number of the object
        const double number = Real(part);
        sum = Single(Single(number - now) + sum);
        counted++;
        if (!(highest > number))
            highest = number;
        if (lowest > number)
            lowest = number;
    }
    // Once more the highest, and perhaps the lowest
    if (highest != Real(kLowestNumber))
    {
        sum = Single(Single(highest - now) + sum);
        counted++;
    }
    if (Load8(kLowestCountsToo) != 0 && lowest != Real(kLargest))
    {
        sum = Single(Single(now - lowest) + sum);
        counted++;
    }
    if (counted <= 0)
        return handle;
    // The original leaves how many there were below its part of the stack; so do we
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(counted)));
    // The average, times how strong it is by definition {+796} and by the caller. (The original adds 1 to the sum before)
    const double average = Single(Single(sum + Real(kOne)) / Single(double(counted)));
    StoreFloat(object + 92, Single(Single(average * Real(TagData(Load32(object)) + 796)) * ctx.f1.f64 + now));
    return handle;
})
