// From a rotation matrix (three directions) to a quaternion (four numbers).
//
// A quaternion says the same as a rotation matrix, but in less space, and it is easy to go evenly from one to another. So
// animations use it. The formula is the usual one from the textbooks.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealQuarter = 0x82033BC0;  // 0.25

    double Constant(uint32_t address) { return double(objects::LoadFloat(address)); }
}

namespace
{
    // The work itself. The original leaves two registers on the stack; so do we. No value when a number isn't one
    // (NaN): then the original function handles it
    std::optional<uint32_t> MatrixToQuaternion(StoreOverlay& memory, uint32_t m, uint32_t q, uint32_t sp, uint64_t r30, uint64_t r31)
    {
        // What the original function leaves on the stack
        cseries::StoreRegister(memory, sp - 16, r30);
        cseries::StoreRegister(memory, sp - 8, r31);
        bool nan = false;
        auto check = [&](double value) {
            if (std::isnan(value))
                nan = true;
            return value;
        };
        // m[row][column] at m + 12 row + 4 column (row-major, as the offsets
        // 3 i + j in the listing).
        // The nine numbers of the matrix, row by row
        auto element = [&](uint32_t index) { return check(double(memory.LoadFloat(m + 4 * index))); };
        double half = Constant(kRealHalf), zero = Constant(kRealZero), one = Constant(kRealOne), quarter = Constant(kRealQuarter);
        double m00 = element(0), m11 = element(4), m22 = element(8);
        // The sum of the three on the diagonal
        double trace = check(Single(Single(m00 + m11) + m22));
        if (nan)
            return std::nullopt;
        // Large enough: get w from it, and the rest from how much the matrix isn't the same on both sides of the
        // diagonal
        if (trace > zero)
        {
            // The turn comes from the diagonal first, and then the axis from the differences of the numbers across
            // from each other
            double s = check(Single(std::sqrt(Single(trace + one))));
            double w = check(Single(s * half));
            double a = check(Single(element(5) - element(7)));
            double b = check(Single(element(6) - element(2)));
            double c = check(Single(element(1) - element(3)));
            double scale = check(Single(quarter / w));
            double x = check(Single(a * scale)), y = check(Single(b * scale)), z = check(Single(c * scale));
            if (nan)
                return std::nullopt;
            // The first three are the axis, the fourth is the size of the turn
            memory.Store32(q + 12, SingleBits(w));
            memory.Store32(q + 0, SingleBits(x));
            memory.Store32(q + 4, SingleBits(y));
            memory.Store32(q + 8, SingleBits(z));
        }
        else
        {
            // Else begin with the largest of the three: dividing by a tiny number would make it inexact Which of the
            // three numbers on the diagonal is the largest? i is that one, j and k are the other two
            uint32_t i = m11 > m00 ? 1 : 0;
            if (m22 > element(4 * i))
                i = 2;
            uint32_t j = (i + 1) % 3, k = (i + 2) % 3;
            // The parts of the formula: differences on the diagonal, and sums of pairs across it
            double d = check(Single(Single(element(4 * i) - element(4 * j)) - element(4 * k)));
            double ij = check(Single(element(3 * i + j) + element(3 * j + i)));
            double ik = check(Single(element(3 * i + k) + element(3 * k + i)));
            double s = check(Single(std::sqrt(Single(d + one))));
            double qi = check(Single(s * half));
            double jk = check(Single(element(3 * j + k) - element(3 * k + j)));
            double scale = check(Single(quarter / qi));
            double w = check(Single(jk * scale)), qj = check(Single(ij * scale)), qk = check(Single(ik * scale));
            // A number wasn't valid: let the original function handle it
            if (nan)
                return std::nullopt;
            memory.Store32(q + 4 * i, SingleBits(qi));
            memory.Store32(q + 12, SingleBits(w));
            memory.Store32(q + 4 * j, SingleBits(qj));
            memory.Store32(q + 4 * k, SingleBits(qk));
        }
        // All four with the other sign mean the same turn. Take the one where w isn't below 0
        if (double(memory.LoadFloat(q + 12)) < zero)
        {
            uint32_t w = memory.Load32(q + 12), x = memory.Load32(q + 0), y = memory.Load32(q + 4), z = memory.Load32(q + 8);
            memory.Store32(q + 12, objects::FloatRegisterBits(w) ^ 0x80000000u);
            memory.Store32(q + 0, objects::FloatRegisterBits(x) ^ 0x80000000u);
            memory.Store32(q + 4, objects::FloatRegisterBits(y) ^ 0x80000000u);
            memory.Store32(q + 8, objects::FloatRegisterBits(z) ^ 0x80000000u);
        }
        return q;
    }
}

// Makes a quaternion from a rotation matrix.
//   In:  r3 matrix (nine numbers); r4 where to put it (x, y, z, w)
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(820DB610, matrix3x3_to_quaternion, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return MatrixToQuaternion(memory, ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, ctx.r30.u64, ctx.r31.u64);
})

// Splits a matrix into how something is turned, where it is, and how large it is.
//   In:  r3 matrix {+0 how large, +4 turn, +40 where}; r4 where to put it {+0 quaternion, +16 where, +28 how large}
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(820DB5A8, matrix4x3_to_orientation, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t matrix = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    // The turning as a quaternion, then the position, then the size
    if (!MatrixToQuaternion(memory, matrix + 4, out, frame, ctx.r4.u64, ctx.r3.u64))
        return std::nullopt;
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 16 + o, memory.Load32(matrix + 40 + o));
    memory.Store32(out + 28, objects::FloatRegisterBits(memory.Load32(matrix + 0)));
    return out;
})
