// Mathematics with numbers in double precision: sine, cosine, tangent, logarithm, powers and so on.
//
// Why not simply call those of our own computer? They would round the last digit differently here and there, and after a few
// thousand ticks the game would go another way: old films would break. So these versions repeat the original step by step,
// with its own tables, which are read from the game's memory.
//
// How such functions work, in general: first the number is brought into a small range, where that is allowed ("a sine
// repeats"). There a polynomial (a + b x + c x x + ...) comes very close to the function. At the end the first step is
// undone. "z" is mostly the square of the number, "p" and "q" are the polynomials.
//
// When a number is "not a number" (NaN), they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "cseries/trig.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using namespace h3::native::cseries::ppc;

    constexpr uint32_t kDoubleOne = 0x82000C88;  // 1 (64 bits)
    constexpr uint32_t kDoubleZero = 0x82000CA0;  // 0 (64 bits)
    constexpr uint32_t kDoubleHalf = 0x82000CE0;  // 0.5 (64 bits)
    constexpr uint32_t kDoubleInfinity = 0x82721238;  // infinity (64 bits)
    constexpr uint32_t kDoubleNan = 0x82721240;  // "not a number" (64 bits)

    std::optional<double> Result(double value)
    {
        if (std::isnan(value))
            return std::nullopt;
        return value;
    }

    // ------------------------------------------------------------------
    // Sine and cosine. The table of numbers has: +0 pi / 2, +8 1 / pi, +16 the largest number that is allowed
    // (2.2e8), +24, +28 and +32 the numbers 0, 1 and -1, +36 one half, +40 and +48 pi in two parts (to be more
    // exact), +56 to +112 the factors of the formula
    constexpr uint32_t kSineTable = 0x82720920;  // numbers for working out sine and cosine

    // The shared tail: r reduced into [-pi / 2, pi / 2], its polynomial r (1 + z (c56 + z (c64 + ... z c112))),
    // negated for an odd k.
    double SinePolynomial(double r, int64_t k)
    {
        constexpr uint32_t t = kSineTable;
        // r + a r^3 + b r^5 + ..., worked out from the inside
        double z = r * r;
        double p = LoadDouble(t + 112);
        p = p * z + LoadDouble(t + 104);
        p = p * z + LoadDouble(t + 96);
        p = p * z + LoadDouble(t + 88);
        p = p * z + LoadDouble(t + 80);
        p = p * z + LoadDouble(t + 72);
        p = p * z + LoadDouble(t + 64);
        p = p * z + LoadDouble(t + 56);
        p = p * z + LoadDouble(kDoubleOne);
        double s = p * r;
        // After each half turn the sign changes
        if ((k & 1) != 0)
            s = Neg(s);
        return s;
    }

    // The sine. After each half turn it repeats with the other sign, so first take off as many half turns as
    // possible. The rest is small enough for the formula, a sum of powers of x
    double Sine(double x)
    {
        constexpr uint32_t t = kSineTable;
        // Without its sign; that comes back at the end
        double ax = Abs(x);
        double sign = Fsel(x, LoadSingle(t + 28), LoadSingle(t + 32));
        // How many half turns are in it? Take them away. Pi is split in two numbers, so that less is lost by
        // rounding
        double n = double(Fctid(LoadDouble(t + 8) * ax));
        double r = Fnmsub(LoadDouble(t + 40), n, ax);
        int64_t k = Fctidz(n);
        r = Fnmsub(LoadDouble(t + 48), n, r);
        double result = SinePolynomial(r, k) * sign;
        // The sine of 0 is 0 (and that of -0 is -0)
        if (Bits(ax) == 0)
            return x;  // beqlr: f1 untouched
        // A very large number has no digits left that would say where in the turn it is
        return Fsel(ax - LoadDouble(t + 16), LoadDouble(kDoubleNan), result);
    }

    // cos (sub_82081428): sine of |x| + pi / 2, reduced by n - 0.5 where n
    // = fctid((|x| + pi / 2) / pi); 1.0 for +-0.
    double Cosine(double x)
    {
        constexpr uint32_t t = kSineTable;
        double ax = Abs(x);
        // The cosine is the sine a quarter turn later
        double shifted = LoadDouble(t + 0) + ax;
        // How many half turns are in it? Take them away
        double n = double(Fctid(LoadDouble(t + 8) * shifted));
        double m = n - LoadSingle(t + 36);
        int64_t k = Fctidz(n);
        double r = Fnmsub(LoadDouble(t + 40), m, ax);
        r = Fnmsub(LoadDouble(t + 48), m, r);
        double result = SinePolynomial(r, k);
        // The cosine of 0 is 1
        if (ax == LoadSingle(t + 24))
            return LoadSingle(t + 28);
        return Fsel(shifted - LoadDouble(t + 16), LoadDouble(kDoubleNan), result);
    }

    // ------------------------------------------------------------------ e to the power of x. The table has: +0 and
    // +8 the largest and the smallest x (above it is infinity, below
    // 0), +32 1 / ln 2, +40 and +48 ln 2 in two parts (to be more exact), +56 to +96 the factors of the formula. e^x
    // = 2^n times something between 1 and 2; the 2^n only has to be added to the exponent, a part of the number's
    // bits
    double Exponential(double x)
    {
        constexpr uint32_t t = 0x82720A60;
        // e^x = 2^n * e^r, with a whole n and a small r
        double n = double(Fctid(LoadDouble(t + 32) * x));
        double r = Fnmsub(LoadDouble(t + 40), n, x);
        int32_t k = Fctiwz(n);
        r = Fnmsub(LoadDouble(t + 48), n, r);
        // e^r by dividing two polynomials
        double z = r * r;
        double g = LoadDouble(t + 72);
        double h = LoadDouble(t + 96);
        g = g * z + LoadDouble(t + 64);
        h = h * z + LoadDouble(t + 88);
        g = g * z + LoadDouble(t + 56);
        h = h * z + LoadDouble(t + 80);
        double gr = g * r;
        double q = gr / (h - gr);
        double value = q + LoadSingle(t + 108);
        if (uint32_t(k) + 1 != 0)
        {
            // Times 2^n: add n to the exponent, which is a part of the number's bits
            uint32_t half = HighHalf(value);
            int32_t exponent = int16_t(int32_t((half >> 4) & 0x7FF) - 1022);
            uint32_t biased = uint32_t(exponent) + (uint32_t(k) + 1) + 1022;
            value = WithHighHalf(value, (biased << 4) | (half & 0x800F));
        }
        // Too large: infinity. Too small: 0
        value = Fsel(x - LoadDouble(t + 0), LoadDouble(t + 16), value);
        return Fsel(LoadDouble(t + 8) - x, LoadSingle(t + 104), value);
    }

    // ------------------------------------------------------------------
    // The tangent. Take off as many quarter turns as possible (a table has pi / 2 in two parts, to be more
    // exact); the rest goes into the formula, one sum of powers divided by another. After an odd number of
    // quarter turns it is the other way round, with the other sign
    double Tangent(double x)
    {
        constexpr uint32_t a = 0x820031F0;  // 1.784155
        constexpr uint32_t b = 0x82720AD0;
        if (x == LoadDouble(kDoubleZero))
            return x;
        // How many quarter turns are in it? Take them away. Pi is split in two numbers, so that less is lost by
        // rounding
        int64_t k = Fctid(x * LoadDouble(a));
        double n = double(k);
        double c = Fnmsub(LoadDouble(b), n, x);
        double r = Fnmsub(LoadDouble(b + 8), n, c);
        // Two polynomials: about the sine and about the cosine
        double z = r * r;
        double q = Fnmsub(z, LoadDouble(0x82000DE0), LoadDouble(a + 32));
        double p = z * LoadDouble(a + 80) - LoadDouble(0x82000DA8);
        q = q * z - LoadDouble(0x82000DA0);
        p = p * z + LoadDouble(a + 64);
        double c48 = LoadDouble(a + 48);
        double q2 = q * z + c48;
        p = p * z - LoadDouble(0x82000D98);
        double numerator = q2 * r;
        double denominator = p * z + c48;
        double value;
        // After a quarter turn both change places
        if ((k & 1) != 0)
            value = denominator / Neg(numerator);
        else
            value = numerator / denominator;
        return Fsel(Abs(x) - LoadDouble(a + 16), LoadDouble(kDoubleNan), value);
    }

    // ------------------------------------------------------------------
    // The natural logarithm. 1 gives 0, 0 gives minus infinity, and below 0 there is none.
    // Every number is m times 2^e, with m near 1. So the logarithm is that of m (by a formula) plus e times ln
    // 2. The original leaves x on the stack on the way; "spill" is called for each time
    template <typename Spill>
    double Logarithm(double x, Spill&& spill)
    {
        constexpr uint32_t t = 0x82003190;  // 1.801777
        double one = LoadDouble(kDoubleOne);
        spill(Bits(x));
        // The logarithm of 1 is 0
        if (x == one)
            return LoadDouble(kDoubleZero);
        uint32_t half = HighHalf(x);
        uint32_t field = half & 0x7FF0;
        // Infinity stays infinity
        if (field == 0x7FF0)
        {
            if (x > LoadDouble(0x82002198))
                return x;
            return Neg(LoadDouble(kDoubleNan));
        }
        double zero = LoadDouble(kDoubleZero);
        // There is none for numbers below 0, and that of 0 is minus infinity
        if (!(x > zero))
        {
            if (!(x == zero))
                return Neg(LoadDouble(kDoubleNan));
            return Neg(LoadDouble(kDoubleInfinity));
        }
        // x = m * 2^exponent, with m from 0.5 to 1
        int32_t exponent;
        // A tiny number has no such exponent: multiply it first
        if (x < LoadDouble(0x82000DD0))
        {
            x = x * LoadDouble(0x820031E0);
            spill(Bits(x));
            half = HighHalf(x);
            exponent = int32_t((half >> 4) & 0x7FF) - 1075;
        }
        else
            exponent = int32_t(Rotl32(field, 28) & 0xFFF) - 1022;
        double m = WithHighHalf(x, (half & 0x800F) | 0x3FE0);
        double halfConstant = LoadDouble(kDoubleHalf);
        // (m - 1) / (m + 1) is small, and good for a polynomial. If m is far below 1, double it
        double numerator, denominator;
        if (m > LoadDouble(t + 0))
        {
            // (Both are divided by 2, so nothing changes; the original does it in this order to lose less by
            // rounding)
            double f12 = m - halfConstant;
            double f11 = m + one;
            numerator = f12 - halfConstant;
            denominator = f11 * halfConstant;
        }
        else
        {
            numerator = m - halfConstant;
            exponent -= 1;
            double f12 = numerator + one;
            denominator = f12 * halfConstant;
        }
        double s = numerator / denominator;
        // Put it together: the logarithm of m, plus exponent times that of 2. The latter is split in two numbers, so
        // that less is lost by rounding ln(2) in two parts, a large one and a very small one; the constants after it
        // belong to the polynomials
        double lnHigh = LoadDouble(t + 8);
        double c3288 = LoadDouble(0x82000CD8);
        // One polynomial divided by another gives the logarithm of the part near 1...
        double z = s * s;
        double b = z - LoadDouble(0x82000C50);
        double e = double(int64_t(exponent));
        double lnLow = e * LoadDouble(0x82000C58);
        double a = Fnmsub(z, c3288, LoadDouble(t + 40));
        b = b * z + LoadDouble(t + 64);
        a = a * z - LoadDouble(0x82000C40);
        b = b * z - LoadDouble(0x82000C60);
        double r = a * z;
        r = r / b;
        r = r + one;
        r = r * s - lnLow;
        // ... and each power of two adds one more ln(2)
        return e * lnHigh + r;
    }

    double LogarithmNoSpill(double x)
    {
        return Logarithm(x, [](uint64_t) {});
    }

    // ------------------------------------------------------------------
    // The angle of a direction (x, y). The table has pi / 2, pi, the factors of the formula, and what to add in
    // each case: 0, pi / 6, pi / 2 or pi / 3. The original leaves both numbers on the stack on the way; "spill"
    // does that
    double ArcTangent2(double y, double x)
    {
        constexpr uint32_t t = 0x82720998;
        uint32_t yHigh = uint32_t(Bits(y) >> 32), xHigh = uint32_t(Bits(x) >> 32);
        double zero = LoadSingle(t + 168);
        double angle;
        // Straight up or down (or no direction at all)
        if (x == zero)
        {
            if (y == zero)
            {
                if ((xHigh & 0x80000000) == 0)
                    return y;
                if ((yHigh & 0x80000000) != 0)
                    return Neg(LoadDouble(t + 16));
                return LoadDouble(t + 16);
            }
            angle = LoadDouble(t + 8);
        }
        else
        {
            // Without signs. Divide the smaller by the larger one, so that it is at most 1
            double ax = Abs(x), ay = Abs(y);
            uint32_t sector = 0;
            double divisor = ax, f = ay;
            if (ay > ax)
            {
                divisor = ay;
                sector = 2;
                f = ax;
            }
            f = f / divisor;
            // Still above 15 degrees: turn it by 30, so that it gets smaller
            if (f > LoadDouble(t + 24))
            {
                double root3 = LoadDouble(t + 40);
                sector += 1;
                double one = LoadSingle(t + 176);
                double sum = root3 + f;
                double g = root3 * f - one;
                f = g / sum;
            }
            // The angle by dividing two polynomials
            double z = f * f;
            double q = LoadDouble(t + 112) + z;
            // p is the number above the line of the fraction, q the one below it
            double p = LoadDouble(t + 80) * z + LoadDouble(t + 72);
            q = q * z + LoadDouble(t + 104);
            p = p * z + LoadDouble(t + 64);
            q = q * z + LoadDouble(t + 96);
            p = p * z + LoadDouble(t + 56);
            q = q * z + LoadDouble(t + 88);
            double r = p * z;
            r = r * f;
            r = r / q;
            r = r + f;
            // Undo what was done before
            if (int32_t(sector) > 1)
                r = Neg(r);
            angle = LoadDouble(t + 128 + sector * 8) + r;
        }
        // Put the signs back: left or right, up or down
        double result = Fsel(x, angle, LoadDouble(t + 16) - angle);
        if ((yHigh & 0x80000000) != 0)
            result = Neg(result);
        return result;
    }

    // ------------------------------------------------------------------ Arcsine and arccosine: from a sine or cosine
    // back to the angle. The table has the numbers 0, 1, 2 and one half, what to add in each case (0, pi / 2, pi),
    // and from +48 on the factors of the formula. Above one half the formula isn't exact, so there it works with
    // sqrt((1 - |x|) / 2) instead
    constexpr uint32_t kArcTable = 0x827208A0;  // numbers for working out the arcsine and arccosine

    double ArcPolynomial(double g, double f)
    {
        constexpr uint32_t t = kArcTable;
        // Two polynomials, divided. One step for each power: "p * g + next" is the quickest way to work out a
        // polynomial
        double q = LoadDouble(t + 120) + g;
        double p = LoadDouble(t + 80) * g + LoadDouble(t + 72);
        q = q * g + LoadDouble(t + 112);
        p = p * g + LoadDouble(t + 64);
        q = q * g + LoadDouble(t + 104);
        p = p * g + LoadDouble(t + 56);
        q = q * g + LoadDouble(t + 96);
        p = p * g + LoadDouble(t + 48);
        q = q * g + LoadDouble(t + 88);
        // Put the two together: x + x * z * p / q
        double r = p * g;
        r = r * f;
        r = r / q;
        return r + f;
    }

    double ArcSineOrCosine(double x, uint32_t acos)
    {
        constexpr uint32_t t = kArcTable;
        // Work with x without its sign first; that is put right at the end
        double ax = Abs(x);
        double half = LoadSingle(t + 12);
        double g, f;
        uint32_t index;
        // Near 1 the curve is steep: use the half angle instead
        if (ax > half)
        {
            double one = LoadSingle(t + 4);
            index = 1 - acos;
            double d = one - ax;
            g = d * half;
            f = std::sqrt(g);
            f = f * LoadSingle(t + 8);
            f = Neg(f);
        }
        else
        {
            // Not close to 1: the number itself goes into the polynomial
            index = acos;
            g = ax * ax;
            f = ax;
            if (acos == 0 && x == LoadSingle(t + 0))
                return x;
        }
        double r = ArcPolynomial(g, f);
        // Undo what was done before; the cosine's is a quarter turn less that of the sine
        uint32_t offset = index << 3;
        if (acos == 0)
        {
            r = LoadDouble(t + 16 + offset) + r;
            return Fsel(x, r, Neg(r));
        }
        double low = LoadDouble(t + 16 + offset) - r;
        double high = LoadDouble(t + 32 + offset) + r;
        return Fsel(x, low, high);
    }

    // The arcsine: the same with what belongs to it
    double ArcSine(double x)
    {
        constexpr uint32_t t = kArcTable;
        double ax = Abs(x);
        double half = LoadSingle(t + 12);
        double g, f;
        uint32_t index;
        // Near 1 the curve is steep: use the half angle instead
        if (ax > half)
        {
            double one = LoadSingle(t + 4);
            index = 1;
            double d = one - ax;
            g = d * half;
            f = std::sqrt(g);
            f = f * LoadSingle(t + 8);
            f = Neg(f);
        }
        // Otherwise work with the number itself
        else
        {
            double zero = LoadSingle(t + 0);
            index = 0;
            g = ax * ax;
            f = ax;
            // That of 0 is 0
            if (x == zero)
                return x;
        }
        double offset = LoadDouble(t + 16 + (index << 3));
        double r = ArcPolynomial(g, f);
        r = r + offset;
        return Fsel(x, r, Neg(r));
    }

    // ------------------------------------------------------------------ Takes a number apart into m times 2^e, with
    // m from 0.5 to 1. Both are part of the number's bits. Tiny numbers have to be brought into that form first. The
    // original does this on the stack; Frexp returns what it leaves there
    struct FrexpResult
    {
        double mantissa;
        int32_t exponent;
        uint64_t spill;  // r1 + 16 .. 23 when the original returns
    };
    FrexpResult Frexp(double x)
    {
        uint64_t bits = Bits(x);
        if (x == LoadDouble(kDoubleZero))
            return { x, 0, bits };
        // The upper bits hold the exponent
        uint32_t half = uint32_t(bits >> 48);
        uint32_t field = half & 0x7FF0;
        uint32_t high = uint32_t(bits >> 32), low = uint32_t(bits);
        double value = x;
        int32_t exponent;
        // A tiny number has no exponent: shift it until it would have one. No exponent, but digits: that is such a
        // number
        if (field == 0 && ((high & 0xFFFFF) != 0 || low != 0))
        {
            // The smallest exponent there is; each shift makes it one less
            exponent = -1021;
            bool negative = x < LoadDouble(kDoubleZero);
            uint32_t top = half;
            if ((half & 0x10) == 0)
            {
                do
                {
                    // Shift both halves; the highest bit of the lower half moves into the upper one
                    high = high << 1;
                    if ((low & 0x80000000) != 0)
                        high |= 1;
                    top = high >> 16;
                    low = low << 1;
                    exponent -= 1;
                } while ((top & 0x10) == 0);
            }
            // Take off the digit that is always 1 and isn't stored, and put the sign back
            uint32_t newTop = top & 0xFFEF;
            if (negative)
                newTop |= 0x8000;
            high = (newTop << 16) | (high & 0xFFFF);
            bits = uint64_t(high) << 32 | low;
            value = FromBits(bits);
        }
        else
            exponent = int32_t(Rotl32(field, 28) & 0xFFF) - 1022;
        // The number itself with the exponent for "0.5 to 1"
        double mantissa = WithHighHalf(value, (HighHalf(value) & 0x800F) | 0x3FE0);
        return { mantissa, exponent, bits };
    }

    // sub_820C44E8: x with its exponent field replaced by n + 1022 (r4), so frexp's mantissa times 2^n; no range
    // check (name unconfirmed: an ldexp for frexp's mantissas).
    double MantissaScale(double x, uint32_t n)
    {
        // The exponent is a part of the number's bits: put in another one
        uint32_t field = (n + 1022) << 4;
        return WithHighHalf(x, field | (HighHalf(x) & 0x800F));
    }

    // ------------------------------------------------------------------ The rest of a division, exactly: like
    // dividing by hand, but with bits. It has the sign of x. "Not a number" (NaN) when there can't be one (divided by
    // 0)
    std::optional<double> Fmod(double x, double y)
    {
        uint64_t xb = Bits(x), yb = Bits(y);
        // Infinity has no remainder
        if (((xb >> 48) & 0x7FF0) == 0x7FF0)
            return LoadDouble(kDoubleNan);
        // By infinity: all of it remains
        if (((yb >> 48) & 0x7FF0) == 0x7FF0)
        {
            uint32_t high = uint32_t(yb >> 32), low = uint32_t(yb);
            if ((high == 0x7FF00000 || high == 0xFFF00000) && low == 0)
                return x;
            return LoadDouble(kDoubleNan);
        }
        uint64_t ay = yb & ~kSignBit, ax = xb & ~kSignBit;
        // It is smaller: all of it remains
        if (ax < ay)
            return x;
        // Take both numbers apart into exponent and digits. The answer gets the sign of x
        uint64_t sign = xb & kSignBit;
        int64_t yExponent = int64_t(Rotl64(yb, 12) & 0x7FF);
        uint64_t ySignificand = Rotl64(yb, 11) & 0x7FFFFFFFFFFFFFFFull & 0xFFFFFFFFFFFFF800ull;
        int64_t xExponent = int64_t(Rotl64(xb, 12) & 0x7FF);
        uint64_t divisor;
        // A y without an exponent is tiny: shift its digits up until the first one is a 1
        if (yExponent == 0)
        {
            if (ySignificand == 0)
                // Divide by 0: the answer is "not a number"
                return LoadDouble(kDoubleNan);
            uint64_t shift = Cntlzd(ySignificand);
            yExponent = 1 - int64_t(shift);
            divisor = Sld(ySignificand, shift);
        }
        else
            // Normal numbers have a 1 in front of their digits that isn't stored. Add it
            divisor = ySignificand | kSignBit;
        uint64_t rem = Rotl64(xb, 11) & 0x7FFFFFFFFFFFF800ull;
        // The same for x
        if (xExponent == 0)
        {
            if (rem == 0)
                // 0 divided by anything leaves 0
                return x;
            uint64_t shift = Cntlzd(rem);
            rem = Sld(rem, shift);
            xExponent = 1 - int64_t(shift);
        }
        else
            rem |= kSignBit;
        uint64_t halfDivisor = Rotl64(divisor, 63) & 0x7FFFFFFFFFFFFFFFull;
        // Like dividing by hand: subtract as often as possible, move one place, and so on. Only what is left is of
        // interest
        for (uint32_t steps = 0; xExponent > yExponent; steps++)
        {
            if (steps > 4096)
                return std::nullopt;
            // Subtract as often as it fits: this is a long division, one bit after another, and only what is left
            // counts
            uint64_t subtract = rem < divisor ? halfDivisor : divisor;
            rem = rem - subtract;
            // Move it up until its highest bit is on again, and remember by how much
            uint64_t shift = Cntlzd(rem);
            xExponent -= int64_t(shift);
            rem = Sld(rem, shift);
        }
        // Does it fit one last time?
        if (xExponent == yExponent && !(rem < divisor))
        {
            rem = rem - divisor;
            uint64_t shift = Cntlzd(rem);
            xExponent -= int64_t(shift);
            rem = Sld(rem, shift);
        }
        // Nothing is left
        if (rem == 0)
            return FromBits(sign);
        if (!(xExponent > 0))
        {
            uint64_t shift = uint64_t(1 - xExponent);
            xExponent = 0;
            rem = Srd(rem, uint8_t(shift));
        }
        // Put the number together again
        uint64_t exponentBits = Rotl64(uint64_t(xExponent), 52) & 0xFFF0000000000000ull;
        uint64_t significand = Rotl64(rem, 53) & 0xFFFFFFFFFFFFFull;
        return FromBits(significand + exponentBits + sign);
    }

    // ------------------------------------------------------------------
    // Rounding down (floor, sub_820EDED8) and up (ceil, sub_820EDF18). Numbers of 1e18 and more have nothing behind
    // the point, so they stay as they are; so does 0, which keeps its sign
    double Floor(double x)
    {
        // Cut off what is behind the point. Below 0 that rounds up: then take 1 away
        double t = double(Fctidz(x));
        double big = LoadDouble(0x82001380) - Abs(x);
        double negAbs = Neg(Abs(x));
        double down = t - LoadDouble(kDoubleOne);
        double value = Fsel(x - t, t, down);
        // Very large numbers have nothing behind the point
        value = Fsel(big, value, x);
        return Fsel(negAbs, x, value);
    }
    double Ceil(double x)
    {
        // Cut off what is behind the point. Above 0 that rounds down: then add 1
        double t = double(Fctidz(x));
        double big = LoadDouble(0x82001380) - Abs(x);
        double negAbs = Neg(Abs(x));
        double up = t + LoadDouble(kDoubleOne);
        double value = Fsel(t - x, t, up);
        // Very large numbers have nothing behind the point
        value = Fsel(big, value, x);
        return Fsel(negAbs, x, value);
    }

    // ------------------------------------------------------------------ pow's helpers. double_integer_parity
    // (sub_82099190, ported in real_conversions.cpp: its store lands in pow's frame here): 0 not an integer (or
    // denormal), 1 odd, 2 even.
    uint32_t IntegerParity(double value)
    {
        uint64_t bits = Bits(value);
        uint32_t high = uint32_t(bits >> 32), low = uint32_t(bits);
        if (((high >> 16) & 0x7FF0) == 0 && ((high & 0xFFFFF) != 0 || low != 0))
            return 0;
        // Is it still the same without what is behind the point?
        if (!(double(Fctid(value)) == value))
            return 0;
        // It is even when its half is a whole number too
        double halved = value * LoadDouble(kDoubleHalf);
        return double(Fctid(halved)) == halved ? 2u : 1u;
    }
    // The exponent of a number (sub_820C44D0): the n in "m * 2^n", with an m from 0.5 to 1. It is stored in 11 of the
    // number's bits, 1022 too high
    int32_t FrexpExponent(double value)
    {
        return int16_t(int32_t((HighHalf(value) >> 4) & 0x7FF) - 1022);
    }
    // sub_82593CD0 (copysign): |magnitude| with sign's sign bit.
    double CopySign(double magnitude, double sign)
    {
        // The highest bit is the sign
        return FromBits((Bits(sign) & kSignBit) | (Bits(magnitude) & ~kSignBit));
    }

    // x to the power of y, for ordinary numbers; infinite ones are left to the original function. x^y = 2^(y
    // log2(x)). The tables have 2^(-k / 16) and the factors of both formulas. Small whole powers are just
    // multiplied out. When y is huge, the result can only be 0, 1 or infinity
    double Power(double x, double y)
    {
        constexpr uint32_t t = 0x82003040;  // 0.0
        double zero = LoadDouble(kDoubleZero);
        // Anything to the power of 0 is 1
        if (y == zero)
            return LoadDouble(kDoubleOne);
        // 0 to a power: 0, or infinity when it is negative
        if (x == zero)
        {
            uint32_t parity = IntegerParity(y);
            if (y < zero)
            {
                double infinity = LoadDouble(kDoubleInfinity);
                if (parity != 1)
                    return infinity;
                return CopySign(infinity, x);
            }
            // Above 0 it stays 0; only an odd power keeps the sign
            if (y > zero)
                return parity == 1 ? x : zero;
        }
        double one = LoadDouble(kDoubleOne);
        double sign = one;
        // A number below 0 only has whole powers. An odd one keeps the sign
        if (x < zero)
        {
            uint32_t parity = IntegerParity(y);
            if (parity == 1)
                sign = LoadDouble(0x82000D48);  // -1.0
            else if (parity != 2)
                return LoadDouble(kDoubleNan);
            x = Neg(x);
        }
        auto overflow = [&] { return LoadDouble(kDoubleInfinity) * sign; };
        auto underflow = [&] { return sign * zero; };
        // A gigantic power: infinity, 0, or 1
        if (Abs(y) > LoadDouble(0x82720A50))
        {
            if (y < zero)
                x = one / x;
            if (x > one)
                return overflow();
            if (x < one)
                return underflow();
            return sign;
        }
        // x = m * 2^e
        FrexpResult split = Frexp(x);
        double m = split.mantissa;
        int32_t e = split.exponent;
        double result;
        uint32_t exponent;
        // Whole numbers up to the power of 128: by squaring, one bit of the power after the other
        if (!(y > LoadDouble(0x82001B80)) && IntegerParity(x) != 0 && IntegerParity(y) != 0 && y > zero)
        {
            // For each bit of the power that is on, multiply by the square we have reached
            int32_t n = Fctiwz(y);
            result = one;
            uint32_t extra = uint32_t(int64_t(n) * int64_t(e));
            for (; n != 0; n >>= 1)
            {
                if ((n & 1) != 0)
                    result = result * m;
                m = m * m;
            }
            // What if the result is too large or too small for a double? Then it is infinity or 0
            exponent = uint32_t(FrexpExponent(result)) + extra;
            if (int32_t(exponent) > 2560)
                return LoadDouble(kDoubleInfinity) * result * sign;
            if (int32_t(exponent) < -2557)
                return result * sign * zero;
        }
        else
        {
            // Otherwise x^y = 2^(y * log2(x)). For the logarithm look up the nearest of 16 steps in a table; what is
            // left is small, and good for a polynomial
            uint32_t k = 1;
            if (!(m > LoadDouble(t + 72)))
                k = 9;
            if (!(m > LoadDouble(t + 32 + k * 8)))
                k += 4;
            if (!(m > LoadDouble(t + 16 + k * 8)))
                k += 2;
            // Its place on a scale with 16 steps for each power of two, and how far that is from 1
            uint32_t e16 = uint32_t(e) << 4;
            int32_t index = int32_t(e16 - k);
            int32_t distance = index < 0 ? int32_t(k - e16) : index;
            // Multiply by y. The numbers are split in two parts, with steps of 1/16, so that less is lost by rounding
            // x^y is 2^(y * log2(x)). The logarithm is kept in two parts, "high" and "low", so that less is lost
            double sixteenth = LoadDouble(0x82000CC0);
            double high, low;
            // x is nearly 1: a simpler formula is more exact
            if (distance == 1)
            {
                low = zero;
                high = LogarithmNoSpill(x) * LoadDouble(t + 216);
            }
            else
            {
                // A table has the logarithms of 16 numbers; "a" is the one nearest to m. A short polynomial gives the
                // rest
                double c256 = LoadDouble(t + 256);
                double c216 = LoadDouble(t + 216);
                double a = LoadDouble(t + 8 + k * 8);
                uint32_t half = uint32_t(int32_t(k + 1) / 2);
                // How far m is from the number in the table, in a form that the polynomial can use
                double numerator = m - a;
                double denominator = a + m;
                double f9 = double(int64_t(index));
                numerator = numerator - LoadDouble(t + 144 + half * 8);
                // The whole part of the logarithm, in sixteenths
                high = f9 * sixteenth;
                double c224 = LoadDouble(t + 224);
                double u = numerator / denominator;
                u = u * LoadDouble(0x82001258);
                double v = u * u;
                double f8 = u * c224;
                // The polynomial for the small rest
                double p = v * c256 + LoadDouble(t + 248);
                p = p * v + LoadDouble(t + 240);
                p = p * v + LoadDouble(t + 232);
                p = p * v;
                p = p * u;
                p = p * c216 + f8;
                low = p + u;
            }
            // Multiply both parts by y, and split the result again: sixteenths into f12, and what is left into f13
            // Each step takes off as many whole sixteenths as it can and keeps the rest exactly
            double sixteen = LoadDouble(0x82000C48);
            double f10 = low * y;
            double f13 = double(Fctid(y * sixteen)) * sixteenth;
            double f11 = y - f13;
            f11 = f11 * high + f10;
            f10 = double(Fctid(f11 * sixteen)) * sixteenth;
            f13 = f13 * high + f10;
            f11 = f11 - f10;
            double f12 = double(Fctid(f13 * sixteen)) * sixteenth;
            f13 = f13 - f12;
            f13 = f13 + f11;
            f11 = double(Fctid(f13 * sixteen)) * sixteenth;
            f12 = f12 + f11;
            f13 = f13 - f11;
            double w = f12 * sixteen;
            // Too large or too small
            if (w > LoadDouble(t + 320))
                return overflow();
            if (w < LoadDouble(t + 328))
                return underflow();
            // Then 2 to that power: the steps of 1/16 from the table again, the rest by a polynomial
            // The number of sixteenths, always rounded so that the rest isn't above 0
            int32_t i = Fctiwz(w);
            if (f13 > zero)
            {
                i += 1;
                f13 = f13 - sixteenth;
            }
            // This finds out if the number of sixteenths is 0, the way the original does it: by counting leading
            // zeros
            uint32_t leading = uint32_t(i) == 0 ? 32 : uint32_t(__builtin_clz(uint32_t(i)));
            leading = leading == 0 ? 32 : uint32_t(__builtin_clz(leading));
            uint32_t scale = ((Rotl32(leading, 27) & 1) ^ 1) + uint32_t(i / 16);
            uint32_t offset = ((scale << 4) - uint32_t(i)) << 3;
            // The polynomial for the small rest
            double q = f13 * LoadDouble(t + 312) + LoadDouble(t + 304);
            q = q * f13 + LoadDouble(t + 296);
            q = q * f13 + LoadDouble(t + 288);
            q = q * f13 + LoadDouble(t + 280);
            q = q * f13 + LoadDouble(t + 272);
            q = q * f13 + LoadDouble(t + 264);
            q = q * f13 + one;
            // Rest times table value; the whole powers of two go into the exponent
            result = q * LoadDouble(t + 8 + offset);
            exponent = uint32_t(FrexpExponent(result)) + scale;
        }
        // Put the exponent in, if the result fits at all
        if (int32_t(exponent) > 1024)
            return overflow();
        if (int32_t(exponent) < -1021)
            return underflow();
        return MantissaScale(result, exponent) * sign;
    }

    bool Declines(const PPCContext& ctx, double a, double b = 0.0)
    {
        static_cast<void>(ctx);
        return std::isnan(a) || std::isnan(b) || FlushModeOn();
    }
}

// sin / cos themselves (sub_82081358 / sub_82081428): the hooks in H3Recomp/hooks/object_lighting_log.cpp and
// hooks/player_effects.cpp own their PPC_FUNCs and call these (cseries/trig.h) in place of the recompiled original;
// registered here like any replacement.
static ::h3::native::Registration h3_registration_82081358(0x82081358, "sin");
static ::h3::native::Registration h3_registration_82081428(0x82081428, "cos");

namespace h3::native::cseries
{
    void CallSine(PPCContext& ctx, uint8_t* base, PPCFunc* original)
    {
        // The sine has an exact copy here; the numbers it can't handle still go to the original
        static ::h3::native::NativeCheck checker("sin");
        ::h3::native::ReplaceDouble(ctx, base, original, "sin", checker, [&](PPCContext& entry) -> std::optional<double> {
            if (Declines(entry, entry.f1.f64))
                return std::nullopt;
            return Result(Sine(entry.f1.f64));
        });
    }

    void CallCosine(PPCContext& ctx, uint8_t* base, PPCFunc* original)
    {
        // The cosine is done just like the sine
        static ::h3::native::NativeCheck checker("cos");
        ::h3::native::ReplaceDouble(ctx, base, original, "cos", checker, [&](PPCContext& entry) -> std::optional<double> {
            if (Declines(entry, entry.f1.f64))
                return std::nullopt;
            return Result(Cosine(entry.f1.f64));
        });
    }
}

// Turns two angles into a direction.
//   In:  r3 where to put it; r4 angles {around, up or down}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820995C8, vector3d_from_angles, {
    uint32_t out = ctx.r3.u32, angles = ctx.r4.u32;
    if (FlushModeOn())
        return std::nullopt;
    h3::native::cseries::StoreOverlay memory(stores);
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 12);
    auto angle = [&](uint32_t offset) { return double(memory.LoadFloat(angles + offset)); };
    auto single = [](double value) { return double(float(value)); };
    // Both angles have to be valid numbers
    double pitch = angle(4);
    if (std::isnan(pitch))
        return std::nullopt;
    // The more it points up or down, the less of it is left for the sides
    double cosPitch = single(Cosine(pitch));
    double yaw = angle(0);
    if (std::isnan(yaw) || std::isnan(cosPitch))
        return std::nullopt;
    double x = single(single(Cosine(yaw)) * cosPitch);
    if (std::isnan(x))
        return std::nullopt;
    // The original reads the angles again after each result, which may overwrite them; so do we
    memory.Store32(out + 0, objects::SingleBits(x));
    yaw = angle(0);
    if (std::isnan(yaw))
        return std::nullopt;
    // y = sin(yaw) * cos(pitch)
    double y = single(single(Sine(yaw)) * cosPitch);
    if (std::isnan(y))
        return std::nullopt;
    memory.Store32(out + 4, objects::SingleBits(y));
    pitch = angle(4);
    if (std::isnan(pitch))
        return std::nullopt;
    // z = sin(pitch)
    double z = single(Sine(pitch));
    if (std::isnan(z))
        return std::nullopt;
    memory.Store32(out + 8, objects::SingleBits(z));
    return out;
})

// e (2.718...) to the power of a number.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(820B5108, exp, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(Exponential(ctx.f1.f64));
})

// The tangent of an angle.
//   In:  f1 angle
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(8211A438, tan, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(Tangent(ctx.f1.f64));
})

// The natural logarithm.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_STORES_DOUBLE(820F9610, log, {
    static_cast<void>(run);
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    // The original leaves the number on the stack; so do we
    uint32_t spill = ctx.r1.u32 + 16;
    return Result(Logarithm(ctx.f1.f64, [&](uint64_t bits) { stores.Store64(spill, bits); }));
})

// The logarithm to the base 10.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(820F95E0, log10, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(LogarithmNoSpill(ctx.f1.f64) * LoadDouble(0x820031A8));
})

// The remainder of a division.
//   In:  f1 number; f2 by what to divide
//   Out: f1
// (name of the C function)
H3_REPLACE_STORES_DOUBLE(82143A28, fmod, {
    static_cast<void>(run);
    if (Declines(ctx, ctx.f1.f64, ctx.f2.f64))
        return std::nullopt;
    // The original leaves both on the stack; so do we
    stores.Store64(ctx.r1.u32 + 16, ctx.f1.u64);
    stores.Store64(ctx.r1.u32 + 24, ctx.f2.u64);
    std::optional<double> value = Fmod(ctx.f1.f64, ctx.f2.f64);
    if (!value)
        return std::nullopt;
    return Result(*value);
})

// Takes a number apart: x = m * 2^e, with m from 0.5 to 1.
//   In:  f1 number; r4 where to put e
//   Out: f1 = m
// (name of the C function)
H3_REPLACE_STORES_DOUBLE(820C43E8, frexp, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    uint32_t out = ctx.r4.u32;
    uint32_t spill = ctx.r1.u32 + 16;
    // Both would be written to the same place: let the original function handle it
    if (out + 4 > spill && out < spill + 8)
        return std::nullopt;  // the exponent would land in the work area
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    FrexpResult result = Frexp(ctx.f1.f64);
    stores.Store64(spill, result.spill);
    stores.Store32(out, uint32_t(result.exponent));
    return Result(result.mantissa);
})

// Gives a number another exponent: the way back from frexp.
//   In:  f1 m; r4 e
//   Out: f1 = m * 2^e
// (name unconfirmed)
H3_REPLACE_STORES_DOUBLE(820C44E8, frexp_mantissa_scale, {
    static_cast<void>(run);
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    stores.Store64(ctx.r1.u32 + 16, ctx.f1.u64);
    return Result(MantissaScale(ctx.f1.f64, ctx.r4.u32));
})

// The angle of a direction, all the way around.
//   In:  f1 y; f2 x
//   Out: f1
// (name of the C function)
H3_REPLACE_STORES_DOUBLE(82081228, atan2, {
    static_cast<void>(run);
    if (Declines(ctx, ctx.f1.f64, ctx.f2.f64))
        return std::nullopt;
    // The original leaves both on the stack; so do we
    stores.Store64(ctx.r1.u32 + 16, ctx.f1.u64);
    stores.Store64(ctx.r1.u32 + 24, ctx.f2.u64);
    return Result(ArcTangent2(ctx.f1.f64, ctx.f2.f64));
})

// The angle that has a certain sine or cosine.
//   In:  f1 the sine or cosine; r4 0 sine, 1 cosine
//   Out: f1
// (name unconfirmed)
H3_REPLACE_DOUBLE(8258F188, asin_acos, {
    if (Declines(ctx, ctx.f1.f64) || ctx.r4.u32 > 1)
        return std::nullopt;
    return Result(ArcSineOrCosine(ctx.f1.f64, ctx.r4.u32));
})

// The angle that has a certain cosine.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(8209B148, acos, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(ArcSineOrCosine(ctx.f1.f64, 1));
})

// The angle that has a certain sine.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(82144000, asin, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(ArcSine(ctx.f1.f64));
})

// Rounds down to a whole number.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(820EDED8, floor, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(Floor(ctx.f1.f64));
})

// Rounds up to a whole number.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(820EDF18, ceil, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(Ceil(ctx.f1.f64));
})

// Turns a whole number (64 bits, without a sign) into a double.
//   In:  r3
//   Out: f1
// (name unconfirmed)
H3_REPLACE_DOUBLE(826F3680, uint64_to_double, {
    uint64_t value = ctx.r3.u64;
    // Move its first 1 to the very left; how far says how large it is
    uint64_t shift = Cntlzd(value);
    value = Sld(value, shift & 0x7F);
    if (value != 0)
    {
        // Put together exponent and digits
        uint64_t exponent = 1086 - shift;
        value = Rotl64(value, 53) & 0xFFFFFFFFFFFFFull;
        value = (Rotl64(exponent, 52) & 0x7FF0000000000000ull) | (value & 0x800FFFFFFFFFFFFFull);
    }
    return FromBits(value);
})

// Gives the pitch of a voice of XAudio (Microsoft's library that mixes the sounds): how many octaves higher or lower it plays than
// it was recorded.
//   In:  r3 the voice {+112 how loud, +116 how fast it plays: 1 = as recorded, 2 = twice as fast}; r4 where to put it
//   Out: r3 = 0 (it always works)
// (name after what it does; the method after it in the voice's table sets the same pitch)
H3_REPLACE_STORES(8213AF70, xaudio_voice_get_pitch, {
    // A few unusual numbers, such as 0 or less, are left to the original
    double x = double(objects::LoadFloat(ctx.r3.u32 + 116));
    if (Declines(ctx, x))
        return std::nullopt;
    double l = LogarithmNoSpill(x);
    if (std::isnan(l))
        return std::nullopt;
    // An octave is twice as fast, so it is the logarithm to the base 2: log2(x) = log(x) / log(2)
    double scaled = double(float(double(float(l)) * double(objects::LoadFloat(0x82000A20))));
    if (run == h3::native::Run::Check && ctx.r4.u32 >= 0x10000)
        stores.Watch(ctx.r4.u32, 4);
    stores.StoreFloat(ctx.r4.u32, float(scaled));
    return 0u;
})

// Turns a direction into two angles.
//   In:  r3 where to put them {around, up or down}; r4 direction
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820C1A90, vector3d_to_angles, {
    uint32_t out = ctx.r3.u32, in = ctx.r4.u32;
    if (FlushModeOn())
        return std::nullopt;
    h3::native::cseries::StoreOverlay memory(stores);
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 8);
    double x = double(memory.LoadFloat(in + 0)), y = double(memory.LoadFloat(in + 4));
    if (std::isnan(x) || std::isnan(y))
        return std::nullopt;
    // The angle on the ground, from x and y
    double yaw = ArcTangent2(y, x);
    if (std::isnan(yaw))
        return std::nullopt;
    memory.Store32(out + 0, objects::SingleBits(yaw));
    // The original reads the direction again after the first result, which may overwrite it; so do we
    double a = double(memory.LoadFloat(in + 0));
    double xx = double(float(a * a));
    double b = double(memory.LoadFloat(in + 4));
    double z = double(memory.LoadFloat(in + 8));
    double sum = double(float(b * b + xx));
    // By Pythagoras: how long it is as seen from above
    double length = double(float(std::sqrt(sum)));
    if (std::isnan(z) || std::isnan(length))
        return std::nullopt;
    double pitch = ArcTangent2(z, length);
    if (std::isnan(pitch))
        return std::nullopt;
    memory.Store32(out + 4, objects::SingleBits(pitch));
    return out;
})

// A number to the power of another.
//   In:  f1 number; f2 power
//   Out: f1
// (name of the C function)
H3_REPLACE_STORES_DOUBLE(82098C90, pow, {
    static_cast<void>(run);
    double x = ctx.f1.f64, y = ctx.f2.f64;
    if (Declines(ctx, x, y) || std::isinf(x) || std::isinf(y))
        return std::nullopt;
    // The original leaves both on the stack; so do we
    stores.Store64(ctx.r1.u32 + 24, ctx.f2.u64);
    stores.Store64(ctx.r1.u32 + 16, ctx.f1.u64);
    return Result(Power(x, y));
})
