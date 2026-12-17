// Callers of the vector rotation leaves (docs/ROADMAP.md 6.4 simulation;
// cseries-shaped math called from object / AI code): a vector turned
// toward another by a limited angle, decompiled as H3_REPLACE_STORES
// (replace.h). The leaves are verified natives inlined as their natives
// compute them: vector3d_normalize 8209B308 (real_math.cpp, frameless:
// fsqrts of y^2, then + x^2, then + z^2; below 1e-4 nothing stored and
// 0.0), vector3d_perpendicular 820F7D68 (frameless) and
// vector3d_rotate_about_axis 8209B278 (its red-zone stfd f31 recorded).
// Float steps follow the listings one single-precision rounding at a time
// (fmadds / fmsubs: the double expression, then rounded). Batch 30's rule
// on every stored value: any NaN input or intermediate declines (the
// original runs); a NaN that only picks a branch is followed as the
// recompiled branch does. Declines in flush mode (ppc::FlushModeOn).
// Reads that follow a store go through a StoreOverlay; frames are
// recorded. Names are guesses ("name unconfirmed").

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

    // lis -32254 (0x82020000) + 9500 = 0x8202251C (0.0), - 800 =
    // 0x820221FC (1.0), + 9200 = 0x8202490C (1e-4).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealEpsilon = 0x8202490C;

    double Constant(uint32_t address) { return double(objects::LoadFloat(address)); }

    // Single-precision steps with the decline-any-NaN rule.
    struct Math
    {
        StoreOverlay& memory;
        bool nan = false;

        double Check(double value)
        {
            if (std::isnan(value))
                nan = true;
            return value;
        }
        double L(uint32_t address) { return Check(double(memory.LoadFloat(address))); }
        double S(double value) { return Check(Single(value)); }
        void Store(uint32_t address, double value) { memory.Store32(address, SingleBits(value)); }

        // vector3d_normalize (8209B308) as its native computes it: the
        // length, the unit vector stored unless the length is below 1e-4
        // (then 0.0, nothing stored); nullopt on a NaN.
        std::optional<double> Normalize(uint32_t v)
        {
            double y = L(v + 4), x = L(v + 0), z = L(v + 8);
            double squared = S(y * y);
            squared = S(x * x + squared);
            squared = S(z * z + squared);
            double length = S(std::sqrt(squared));
            if (nan)
                return std::nullopt;
            if (std::fabs(length) < Constant(kRealEpsilon))
                return Constant(kRealZero);
            double inverse = S(Constant(kRealOne) / length);
            double out[3] = { S(x * inverse), S(y * inverse), S(z * inverse) };
            if (nan)
                return std::nullopt;
            for (uint32_t i = 0; i < 3; i++)
                Store(v + 4 * i, out[i]);
            return length;
        }

        // vector3d_perpendicular (820F7D68) as its native stores it: zero in
        // the component of v's smallest magnitude, (0, z, -y), (-z, 0, x) or
        // (y, -x, 0) (lfs / fneg / stfs bits).
        void Perpendicular(uint32_t v, uint32_t out)
        {
            uint32_t yBits = memory.Load32(v + 4), zBits = memory.Load32(v + 8);
            double ax = std::fabs(double(memory.LoadFloat(v + 0)));
            double ay = std::fabs(double(memory.LoadFloat(v + 4)));
            double az = std::fabs(double(memory.LoadFloat(v + 8)));
            uint32_t zero = SingleBits(Constant(kRealZero));
            if (!(ax > ay) && !(ax > az))
            {
                memory.Store32(out + 0, zero);
                memory.Store32(out + 4, objects::FloatRegisterBits(memory.Load32(v + 8)));
                memory.Store32(out + 8, objects::FloatRegisterBits(memory.Load32(v + 4)) ^ 0x80000000u);
            }
            else if (!(ay > az))
            {
                memory.Store32(out + 0, objects::FloatRegisterBits(zBits) ^ 0x80000000u);
                memory.Store32(out + 4, zero);
                memory.Store32(out + 8, objects::FloatRegisterBits(memory.Load32(v + 0)));
            }
            else
            {
                memory.Store32(out + 0, objects::FloatRegisterBits(yBits));
                memory.Store32(out + 4, objects::FloatRegisterBits(memory.Load32(v + 0)) ^ 0x80000000u);
                memory.Store32(out + 8, zero);
            }
        }

        // vector3d_rotate_about_axis (8209B278) as its native computes it:
        // v cos + axis (axis . v)(1 - cos) - (v x axis) sin, in place;
        // false on a NaN (nothing more stored).
        bool RotateAboutAxis(uint32_t v, uint32_t a, double sine, double cosine)
        {
            double ay = L(a + 4), ax = L(a + 0);
            double vx = L(v + 0), vz = L(v + 8);
            double f4 = S(vx * cosine);
            double az = L(a + 8);
            double f31 = S(ay * vz);
            double f6 = S(vx * az);
            double f7 = S(Constant(kRealOne) - cosine);
            double vy = L(v + 4);
            double f8 = S(ay * vy);
            double f5 = S(ax * vy);
            double f3 = S(ax * vx + f8);
            double f10 = S(vx * ay - f5);
            f8 = S(ax * vz - f6);
            f6 = S(vz * cosine);
            double f12 = S(az * vz + f3);
            double f11 = S(vy * az - f31);
            f12 = S(f12 * f7);
            double r = S(ax * f12 + f4);
            r = S(-(f11 * sine - r));
            if (nan || std::isnan(sine) || std::isnan(cosine))
                return false;
            Store(v + 0, r);
            r = S(f12 * L(a + 4));
            r = S(vy * cosine + r);
            r = S(-(f8 * sine - r));
            if (nan)
                return false;
            Store(v + 4, r);
            r = S(L(a + 8) * f12 + f6);
            r = S(-(f10 * sine - r));
            if (nan)
                return false;
            Store(v + 8, r);
            return true;
        }
    };
}

// vector3d_turn_toward(r3 a, r4 b, f1 sine, f2 cosine, r7 out) -> 1 when
// turned: a . b (b.x a.x, + a.y b.y, + b.z a.z: fmadds) not below the
// cosine (`blt`: NaN copies) -> out = a's words, 0. Else frame +80 = b x a
// order as listed (+84 = b.z a.x - a.z b.x, +88 = a.y b.x - b.y a.x, +80 =
// b.y a.z - b.z a.y), vector3d_normalize (8209B308) of it; 0.0 (`bne`) ->
// vector3d_perpendicular(b, frame +80) (820F7D68) and normalize again;
// out = b's words, vector3d_rotate_about_axis(out, frame +80, f1, f2)
// (8209B278, its stfd f31 = f2 at frame - 8); 1. LR, r30 / r31, f30 / f31
// (stfd) and the 144-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(8210AA60, vector3d_turn_toward, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r7.u32, sp = ctx.r1.u32, frame = sp - 144;
    double sine = ctx.f1.f64, cosine = ctx.f2.f64;
    StoreOverlay memory(stores);
    Math m{ memory };
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    cseries::StoreRegister(memory, sp - 40, ctx.f30.u64);
    cseries::StoreRegister(memory, sp - 32, ctx.f31.u64);
    memory.Store32(frame, sp);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    double a0 = real(a + 0), b0 = real(b + 0);
    double dot = Single(b0 * a0);
    dot = Single(real(a + 4) * real(b + 4) + dot);
    dot = Single(real(b + 8) * real(a + 8) + dot);
    if (!(dot < cosine))
    {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(out + o, memory.Load32(a + o));
        return 0u;
    }
    double ax = m.L(a + 0), bx = m.L(b + 0), az = m.L(a + 8), by = m.L(b + 4), ay = m.L(a + 4), bz = m.L(b + 8);
    double f8 = m.S(az * bx);
    double f6 = m.S(by * ax);
    double f7 = m.S(bz * ay);
    double y = m.S(bz * ax - f8);
    double z = m.S(ay * bx - f6);
    double x = m.S(by * az - f7);
    if (m.nan)
        return std::nullopt;
    m.Store(frame + 84, y);
    m.Store(frame + 88, z);
    m.Store(frame + 80, x);
    std::optional<double> length = m.Normalize(frame + 80);
    if (!length)
        return std::nullopt;
    if (*length == Constant(kRealZero))
    {
        m.Perpendicular(b, frame + 80);
        if (!m.Normalize(frame + 80))
            return std::nullopt;
    }
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + o, memory.Load32(b + o));
    cseries::StoreRegister(memory, frame - 8, ctx.f2.u64);
    if (!m.RotateAboutAxis(out, frame + 80, sine, cosine))
        return std::nullopt;
    return 1u;
})
