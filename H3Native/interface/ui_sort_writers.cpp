// Things for the menus: an element that fades in or out, two lists in order, and values between two others.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
}

// Moves an element of the menu or display on by one tick, and works out whether it can be seen.
//   In:  r3 element {+0 flags, +12 how solid, +16 another value, +20 and +24 from where to where that one goes, +28 and +32 the same for how
//          solid, +36 and +40 when that begins and ends, +44 for how many ticks the first flag is on, +48 for how many ticks it is seen in any case}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8244D7D8, widget_blend_step, {
    const uint32_t element = ctx.r3.u32;
    constexpr uint32_t kIsMarked = 1, kIsSeen = 2, kIsChanging = 4, kIsAlwaysSeen = 8;
    ppc::FlushModeOff flushModeOff(ctx);
    if ((Load32(element) & kIsChanging) != 0)
    {
        const uint32_t begin = Load32(element + 36), end = Load32(element + 40), now = Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12);
        if (int32_t(now) < int32_t(end) && int32_t(end - begin) > 0)
        {
            // How much of the time has passed? 0 to 1. The original leaves both numbers on the stack; so do we
            Store64(ctx.r1.u32 - 16, uint64_t(int64_t(int32_t(end - begin))));
            Store64(ctx.r1.u32 - 8, uint64_t(int64_t(int32_t(now - begin))));
            const double time = Single(ToReal(now - begin) / ToReal(end - begin));
            // Softly: 3 * time^2 - 2 * time^3 also goes from 0 to 1, but begins and ends slowly
            const double part = Single(ppc::Fnmsub(time, 2.0, 3.0) * time * time), rest = 1.0 - part;
            // That part of the way from one value to the other
            const double other = rest * Real(element + 20) + Single(Real(element + 24) * part),
                         solid = rest * Real(element + 28) + Single(Real(element + 32) * part);
            StoreFloat(element + 16, Single(other));
            StoreFloat(element + 12, Single(solid));
        }
        else
        {
            // The time is over: the last values, and it doesn't change any more
            StoreFloat(element + 16, Real(element + 24));
            StoreFloat(element + 12, Real(element + 32));
            Store32(element, Load32(element) & ~kIsChanging);
            Store32(element + 48, 3);
        }
    }
    // Can it be seen? When it isn't completely clear, or a flag or counter says so
    const bool isSeen = Real(element + 12) > Real(kZero) || (Load32(element) & kIsAlwaysSeen) != 0 || int32_t(Load32(element + 48)) > 0;
    Store32(element, isSeen ? Load32(element) | kIsSeen : Load32(element) & ~kIsSeen);
    // Count both counters down
    if (int32_t(Load32(element + 48)) > 0)
        Store32(element + 48, Load32(element + 48) - 1);
    const bool isMarked = int32_t(Load32(element + 44)) > 0;
    if (isMarked)
        Store32(element + 44, Load32(element + 44) - 1);
    Store32(element, isMarked ? Load32(element) | kIsMarked : Load32(element) & ~kIsMarked);
    return element;
})

// Puts something into a list of the 16 best.
//   In:  r3 what; f1 how good; r5 list of how good each is, the best first; r6 list of what; r7 where how many there are is
//   Out: r3 = its place, or NONE when the list is full of better ones
// (name unconfirmed)
H3_REPLACE_INT(8245D440, best_sixteen_insert, {
    const uint32_t thing = ctx.r3.u32, goods = ctx.r5.u32, things = ctx.r6.u32, countAt = ctx.r7.u32;
    constexpr int32_t kPlaces = 16;
    ppc::FlushModeOff flushModeOff(ctx);
    const double good = ctx.f1.f64;
    const uint32_t count = Load32(countAt);
    uint32_t place = count;
    if (int32_t(count) < kPlaces)
        Store32(countAt, count + 1);
    else
    {
        // Full: it has to be better than the last one, which drops out
        if (!(Real(goods + count * 4 - 4) < good))
            return kNone;
        place = count - 1;
    }
    if (place == kNone)
        return kNone;
    // Move all that are worse down by one, and put it there
    for (; int32_t(place) > 0 && Real(goods + place * 4 - 4) < good; place--)
    {
        StoreFloat(goods + place * 4, Real(goods + place * 4 - 4));
        Store32(things + place * 4, Load32(things + place * 4 - 4));
    }
    StoreFloat(goods + place * 4, good);
    Store32(things + place * 4, thing);
    return place;
})

// Whether one thing has to be drawn after another. Used for sorting things one can see through: they are drawn from back to front.
//   In:  r3 and r4 numbers of the two; r5 list (164 bytes each) {+0 it has a plane, +4 distance, +8 point, +20 plane, +36 layer}
//   Out: r3 = 1 when the first is drawn after the second, else 0
// (name unconfirmed)
H3_REPLACE_INT(82463400, draw_order_compare, {
    const uint32_t firstIndex = ctx.r3.u32, secondIndex = ctx.r4.u32, list = ctx.r5.u32;
    constexpr uint32_t kThingBytes = 164, kWithPlanes = 2;
    const uint32_t first = list + (firstIndex & 0xFFFF) * kThingBytes, second = list + (secondIndex & 0xFFFF) * kThingBytes;
    // First by layer
    if (Load32(first + 36) != Load32(second + 36))
        return int32_t(Load32(first + 36)) > int32_t(Load32(second + 36));
    ppc::FlushModeOff flushModeOff(ctx);
    // Then by distance, unless just one of them has a plane (a pane of glass, for example)
    const bool isFirstPlane = Load8(first) != 0;
    if (Load16(kSortingTest) != kWithPlanes || Load8(first) + Load8(second) != 1)
        return Real(first + 4) > Real(second + 4);
    // Then it matters on which side of the plane the other one is. The original makes a copy of both on the stack; so do we
    const uint32_t point = ctx.r1.u32 - 32, plane = ctx.r1.u32 - 16;
    Copy(point, (isFirstPlane ? second : first) + 8, 12);
    Copy(plane, (isFirstPlane ? first : second) + 20, 16);
    // How far is the point in front of the plane? Below 0 it is behind
    double inFront = Single(Real(plane) * Real(point));
    inFront = Single(Real(point + 4) * Real(plane + 4) + inFront);
    inFront = Single(Real(point + 8) * Real(plane + 8) + inFront);
    return (Single(inFront - Real(plane + 12)) < Real(kZero)) == isFirstPlane;
})

// Gives the values between two lists of numbers.
//   In:  r3 from; r4 to; r6 where to put them; r7 how many; f1 which part of the way, 0 to 1
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(824A3A30, array_lerp, {
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32, out = ctx.r6.u32, count = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double part = ctx.f1.f64;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); i++)
    {
        const double begin = Real(from + i * 4);
        StoreFloat(out + i * 4, Single(Single(Real(to + i * 4) - begin) * part + begin));
    }
    return from;
})
