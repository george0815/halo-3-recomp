// From a rotation matrix (three directions) to a quaternion (four numbers).
//
// A quaternion says the same as a rotation matrix, but in less space, and it is easy to go evenly from one to another. So
// animations use it. The formula is the usual one from the textbooks.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Single;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kQuarter = 0x82033BC0;  // 0.25
}

// Makes a quaternion (x, y, z, w) from a rotation matrix.
//   In:  r3 matrix (nine numbers); r4 where to put it
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(820DB610, matrix3x3_to_quaternion, {
    const uint32_t matrix = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const auto Entry = [&](uint32_t row, uint32_t column) { return Real(matrix + (row * 3 + column) * 4); };
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf), quarter = Real(kQuarter);
    // The sum of the three on the diagonal says how large w is
    const double trace = Single(Single(Entry(0, 0) + Entry(1, 1)) + Entry(2, 2));
    if (trace > zero)
    {
        // Large enough: get w from it, and the axis from how much the numbers across from each other differ
        const double x = Single(Entry(1, 2) - Entry(2, 1)), y = Single(Entry(2, 0) - Entry(0, 2)), z = Single(Entry(0, 1) - Entry(1, 0));
        const double w = Single(Single(std::sqrt(Single(trace + one))) * half), scale = Single(quarter / w);
        StoreFloat(out + 12, w);
        StoreFloat(out, Single(x * scale));
        StoreFloat(out + 4, Single(y * scale));
        StoreFloat(out + 8, Single(z * scale));
    }
    else
    {
        // Dividing by a tiny number would make it inexact, so begin with the axis whose number on the diagonal is the largest. The other two
        // axes come after it in the circle x, y, z
        uint32_t axis = Entry(1, 1) > Entry(0, 0) ? 1 : 0;
        if (Entry(2, 2) > Entry(axis, axis))
            axis = 2;
        const uint32_t next = (axis + 1) % 3, last = (axis + 2) % 3;
        const double rest = Single(Single(Entry(axis, axis) - Entry(next, next)) - Entry(last, last));
        const double withNext = Single(Entry(axis, next) + Entry(next, axis)), withLast = Single(Entry(axis, last) + Entry(last, axis));
        const double turn = Single(Entry(next, last) - Entry(last, next));
        const double largest = Single(Single(std::sqrt(Single(rest + one))) * half), scale = Single(quarter / largest);
        StoreFloat(out + axis * 4, largest);
        StoreFloat(out + 12, Single(turn * scale));
        StoreFloat(out + next * 4, Single(withNext * scale));
        StoreFloat(out + last * 4, Single(withLast * scale));
    }
    // All four with the other sign mean the same turn. Take the one where w isn't below 0
    if (Real(out + 12) < zero)
    {
        for (const uint32_t number : {12u, 0u, 4u, 8u})
            StoreFloat(out + number, -Real(out + number));
    }
    return out;
})

// Splits a matrix into how something is turned, where it is, and how large it is.
//   In:  r3 matrix {+0 how large, +4 turn, +40 where}; r4 where to put it {+0 quaternion, +16 where, +28 how large}
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(820DB5A8, matrix4x3_to_orientation, {
    const uint32_t matrix = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, matrix3x3_to_quaternion, matrix + 4, out);
    Copy(out + 16, matrix + 40, 12);
    StoreFloat(out + 28, Real(matrix));
    return ctx.r3.u32;
})
