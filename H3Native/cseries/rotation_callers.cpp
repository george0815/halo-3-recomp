// Turning a vector toward another, but only so far.
//
// These versions keep what they want to change in "stores", and it is written at the end. The original calls three small
// functions that are ported already; here their code is written out, with the same rounding after each step.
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

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001

    double Constant(uint32_t address) { return double(objects::LoadFloat(address)); }

    // Works with numbers of 32 bits, like the original, and notes whether any of them was "not a number" (NaN)
    struct Math
    {
        StoreOverlay& memory;
        bool nan = false;

        // Notes it, and gives the number back
        double Check(double value)
        {
            if (std::isnan(value))
                nan = true;
            return value;
        }
        // Reads a number (L), rounds one to 32 bits (S), and writes one
        double L(uint32_t address) { return Check(double(memory.LoadFloat(address))); }
        double S(double value) { return Check(Single(value)); }
        void Store(uint32_t address, double value) { memory.Store32(address, SingleBits(value)); }

        // Makes a direction 1 long, and returns how long it was. If it is nearly 0, it stays as it is, and the
        // result is 0. (The code of vector3d_normalize)
        std::optional<double> Normalize(uint32_t v)
        {
            double y = L(v + 4), x = L(v + 0), z = L(v + 8);
            // By Pythagoras
            double squared = S(y * y);
            squared = S(x * x + squared);
            squared = S(z * z + squared);
            double length = S(std::sqrt(squared));
            if (nan)
                return std::nullopt;
            // As good as 0 long: it has no direction
            if (std::fabs(length) < Constant(kRealEpsilon))
                return Constant(kRealZero);
            // Divide by the length: now it is 1 long
            double inverse = S(Constant(kRealOne) / length);
            double out[3] = { S(x * inverse), S(y * inverse), S(z * inverse) };
            if (nan)
                return std::nullopt;
            for (uint32_t i = 0; i < 3; i++)
                Store(v + 4 * i, out[i]);
            return length;
        }

        // A direction at right angles to another one: 0 in its smallest part, the two others swapped, one with
        // the other sign. (The code of vector3d_perpendicular)
        void Perpendicular(uint32_t v, uint32_t out)
        {
            uint32_t yBits = memory.Load32(v + 4), zBits = memory.Load32(v + 8);
            double ax = std::fabs(double(memory.LoadFloat(v + 0)));
            double ay = std::fabs(double(memory.LoadFloat(v + 4)));
            double az = std::fabs(double(memory.LoadFloat(v + 8)));
            uint32_t zero = SingleBits(Constant(kRealZero));
            // Leave out the smallest of the three numbers, swap the other two, and change the sign of one
            if (!(ax > ay) && !(ax > az))
            {
                // x is the smallest
                memory.Store32(out + 0, zero);
                memory.Store32(out + 4, objects::FloatRegisterBits(memory.Load32(v + 8)));
                memory.Store32(out + 8, objects::FloatRegisterBits(memory.Load32(v + 4)) ^ 0x80000000u);
            }
            else if (!(ay > az))
            {
                // y is the smallest
                memory.Store32(out + 0, objects::FloatRegisterBits(zBits) ^ 0x80000000u);
                memory.Store32(out + 4, zero);
                memory.Store32(out + 8, objects::FloatRegisterBits(memory.Load32(v + 0)));
            }
            else
            {
                // z is the smallest
                memory.Store32(out + 0, objects::FloatRegisterBits(yBits));
                memory.Store32(out + 4, objects::FloatRegisterBits(memory.Load32(v + 0)) ^ 0x80000000u);
                memory.Store32(out + 8, zero);
            }
        }

        // Turns a direction about an axis: the usual formula. (The code of vector3d_rotate_about_axis.) False
        // when a number isn't one (NaN)
        bool RotateAboutAxis(uint32_t v, uint32_t a, double sine, double cosine)
        {
            // As in the textbook (Rodrigues): v * cos + (axis x v) * sin + axis * (axis . v) * (1 - cos) The order of
            // the steps is the original's: it matters for the rounding. "S" rounds to a float, "L" and "Store" read
            // and write one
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
            // f12 becomes axis . v (the part of v that lies along the axis), and f10, f8 and f11 are axis x v
            double f3 = S(ax * vx + f8);
            double f10 = S(vx * ay - f5);
            f8 = S(ax * vz - f6);
            f6 = S(vz * cosine);
            double f12 = S(az * vz + f3);
            double f11 = S(vy * az - f31);
            // Times (1 - cos)
            f12 = S(f12 * f7);
            // Now x...
            double r = S(ax * f12 + f4);
            r = S(-(f11 * sine - r));
            if (nan || std::isnan(sine) || std::isnan(cosine))
                return false;
            Store(v + 0, r);
            // ...y...
            r = S(f12 * L(a + 4));
            r = S(vy * cosine + r);
            r = S(-(f8 * sine - r));
            if (nan)
                return false;
            Store(v + 4, r);
            // ...and z
            r = S(L(a + 8) * f12 + f6);
            r = S(-(f10 * sine - r));
            if (nan)
                return false;
            Store(v + 8, r);
            return true;
        }
    };
}

// Turns one direction toward another, but at most by an angle.
//   In:  r3 where it should look; r4 where it looks now; r7 where to put the new one; f1 sine and f2 cosine of the
//        greatest angle
//   Out: r3 = 1, or 0 when it is there (nearer than the angle)
// (name unconfirmed)
H3_REPLACE_STORES(8210AA60, vector3d_turn_toward, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r7.u32, sp = ctx.r1.u32, frame = sp - 144;
    double sine = ctx.f1.f64, cosine = ctx.f2.f64;
    StoreOverlay memory(stores);
    Math m{ memory };
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    cseries::StoreRegister(memory, sp - 40, ctx.f30.u64);
    cseries::StoreRegister(memory, sp - 32, ctx.f31.u64);
    memory.Store32(frame, sp);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    double a0 = real(a + 0), b0 = real(b + 0);
    // The cosine of the angle between the two: the larger, the nearer
    double dot = Single(b0 * a0);
    dot = Single(real(a + 4) * real(b + 4) + dot);
    dot = Single(real(b + 8) * real(a + 8) + dot);
    // Near enough: just look there
    if (!(dot < cosine))
    {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(out + o, memory.Load32(a + o));
        return 0u;
    }
    // The cross product gives the axis: at right angles to both
    double ax = m.L(a + 0), bx = m.L(b + 0), az = m.L(a + 8), by = m.L(b + 4), ay = m.L(a + 4), bz = m.L(b + 8);
    double f8 = m.S(az * bx);
    double f6 = m.S(by * ax);
    double f7 = m.S(bz * ay);
    double y = m.S(bz * ax - f8);
    double z = m.S(ay * bx - f6);
    double x = m.S(by * az - f7);
    if (m.nan)
        return std::nullopt;
    // Leave the axis on the stack, and make its length 1
    m.Store(frame + 84, y);
    m.Store(frame + 88, z);
    m.Store(frame + 80, x);
    std::optional<double> length = m.Normalize(frame + 80);
    if (!length)
        return std::nullopt;
    // It looks exactly the other way: then any axis at right angles will do
    if (*length == Constant(kRealZero))
    {
        m.Perpendicular(b, frame + 80);
        if (!m.Normalize(frame + 80))
            return std::nullopt;
    }
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + o, memory.Load32(b + o));
    cseries::StoreRegister(memory, frame - 8, ctx.f2.u64);
    // Turn it by the angle
    if (!m.RotateAboutAxis(out, frame + 80, sine, cosine))
        return std::nullopt;
    return 1u;
})
