// Rotation matrix to quaternion (docs/ROADMAP.md 6.2, cseries math; called
// from animation / object code), decompiled as H3_REPLACE_STORES
// (replace.h). A leaf: its only stack stores are the red-zone std's of r30
// / r31, recorded. Float steps follow the listing one single-precision
// rounding at a time (fsqrts = sqrt in double, then rounded). Batch 30's
// rule: any NaN input or intermediate declines (the original runs), so the
// host's operand order can't change a NaN's bits; declines in flush mode
// (ppc::FlushModeOn). Reads that follow a store go through a StoreOverlay
// (the output may alias the matrix). Names are guesses ("name
// unconfirmed").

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

    // lis -32254 + 11712 = 0x82022DC0 (0.5), - 2212 = 0x8202251C (0.0),
    // - 3012 = 0x820221FC (1.0); lis -32253 + 15296 = 0x82033BC0 (0.25).
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealQuarter = 0x82033BC0;

    double Constant(uint32_t address) { return double(objects::LoadFloat(address)); }
}

namespace
{
    // matrix3x3_to_quaternion's body (820DB610, a leaf): its red-zone std's
    // of r30 / r31 (as the caller holds them at the bl) below sp, then the
    // quaternion through memory; r3 = q. nullopt: a NaN (the caller declines).
    std::optional<uint32_t> MatrixToQuaternion(StoreOverlay& memory, uint32_t m, uint32_t q, uint32_t sp, uint64_t r30, uint64_t r31)
    {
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
        auto element = [&](uint32_t index) { return check(double(memory.LoadFloat(m + 4 * index))); };
        double half = Constant(kRealHalf), zero = Constant(kRealZero), one = Constant(kRealOne), quarter = Constant(kRealQuarter);
        double m00 = element(0), m11 = element(4), m22 = element(8);
        double trace = check(Single(Single(m00 + m11) + m22));
        if (nan)
            return std::nullopt;
        if (trace > zero)
        {
            double s = check(Single(std::sqrt(Single(trace + one))));
            double w = check(Single(s * half));
            double a = check(Single(element(5) - element(7)));
            double b = check(Single(element(6) - element(2)));
            double c = check(Single(element(1) - element(3)));
            double scale = check(Single(quarter / w));
            double x = check(Single(a * scale)), y = check(Single(b * scale)), z = check(Single(c * scale));
            if (nan)
                return std::nullopt;
            memory.Store32(q + 12, SingleBits(w));
            memory.Store32(q + 0, SingleBits(x));
            memory.Store32(q + 4, SingleBits(y));
            memory.Store32(q + 8, SingleBits(z));
        }
        else
        {
            uint32_t i = m11 > m00 ? 1 : 0;
            if (m22 > element(4 * i))
                i = 2;
            uint32_t j = (i + 1) % 3, k = (i + 2) % 3;
            double d = check(Single(Single(element(4 * i) - element(4 * j)) - element(4 * k)));
            double ij = check(Single(element(3 * i + j) + element(3 * j + i)));
            double ik = check(Single(element(3 * i + k) + element(3 * k + i)));
            double s = check(Single(std::sqrt(Single(d + one))));
            double qi = check(Single(s * half));
            double jk = check(Single(element(3 * j + k) - element(3 * k + j)));
            double scale = check(Single(quarter / qi));
            double w = check(Single(jk * scale)), qj = check(Single(ij * scale)), qk = check(Single(ik * scale));
            if (nan)
                return std::nullopt;
            memory.Store32(q + 4 * i, SingleBits(qi));
            memory.Store32(q + 12, SingleBits(w));
            memory.Store32(q + 4 * j, SingleBits(qj));
            memory.Store32(q + 4 * k, SingleBits(qk));
        }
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

// matrix3x3_to_quaternion(r3 matrix (nine reals, rows of three), r4 out
// (x, y, z, w)) -> r4: trace = (m00 + m11) + m22 above 0.0 (`ble`: NaN
// takes the other path) -> w = sqrt(trace + 1) x 0.5 stored first, then
// x / y / z = (m12 - m21, m20 - m02, m01 - m10) x 0.25 / w. Else i = the
// largest diagonal (m11 > m00 -> 1, then m22 > m_ii -> 2; `ble`), j / k =
// (i + 1) % 3, (i + 2) % 3 (mulhw 0x55555556); q[i] = sqrt(((m_ii - m_jj)
// - m_kk) + 1) x 0.5, then w = (m_jk - m_kj), q[j] = (m_ij + m_ji), q[k] =
// (m_ik + m_ki), each x 0.25 / q[i], stored in that order. Then w (re-read)
// below 0.0 (`bge` skips) -> all four negated (fneg), stored w, x, y, z.
// std r30 / r31 at -16 / -8 recorded (name unconfirmed).
H3_REPLACE_STORES(820DB610, matrix3x3_to_quaternion, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return MatrixToQuaternion(memory, ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, ctx.r30.u64, ctx.r31.u64);
})

// matrix4x3_to_orientation(r3 matrix4x3 (+0 scale, +4 the 3x3 rotation, +40
// the position), r4 out (+0 quaternion, +16 position, +28 scale)) -> out
// (the callee's r3): matrix3x3_to_quaternion(r3 + 4, r4) (MatrixToQuaternion, its
// std's of r30 = r4 / r31 = r3 below this 112-byte frame), then out +16
// .. +24 = the position words (read through the overlay: out may alias),
// out +28 = scale (lfs / stfs). LR and r30 / r31 at -8 / -24 / -16 and the
// back chain recorded (name unconfirmed).
H3_REPLACE_STORES(820DB5A8, matrix4x3_to_orientation, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t matrix = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    if (!MatrixToQuaternion(memory, matrix + 4, out, frame, ctx.r4.u64, ctx.r3.u64))
        return std::nullopt;
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 16 + o, memory.Load32(matrix + 40 + o));
    memory.Store32(out + 28, objects::FloatRegisterBits(memory.Load32(matrix + 0)));
    return out;
})
