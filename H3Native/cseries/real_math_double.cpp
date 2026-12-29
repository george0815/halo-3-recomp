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
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/trig.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

H3_GAME_FUNCTION(8258F2D0, pow_with_infinity);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Single;
    namespace ppc = cseries::ppc;
    using namespace h3::native::cseries::ppc;

    constexpr uint32_t kDoubleOne = 0x82000C88;  // 1 (64 bits)
    constexpr uint32_t kDoubleZero = 0x82000CA0;  // 0 (64 bits)
    constexpr uint32_t kDoubleHalf = 0x82000CE0;  // 0.5 (64 bits)
    constexpr uint32_t kDoubleInfinity = 0x82721238;  // infinity (64 bits)
    constexpr uint32_t kDoubleNan = 0x82721240;  // "not a number" (64 bits)
    constexpr uint32_t kOneDividedByLn2 = 0x82000A20;  // 1 / ln 2 (32 bits)

    // ------------------------------------------------------------------
    // Sine and cosine. The table of numbers has: +0 pi / 2, +8 1 / pi, +16 the largest number that is allowed
    // (2.2e8), +24, +28 and +32 the numbers 0, 1 and -1, +36 one half, +40 and +48 pi in two parts (to be more
    // exact), +56 to +112 the factors of the formula
    constexpr uint32_t kSineTable = 0x82720920;  // numbers for working out sine and cosine

    // The last part of both.
    //   r: the angle after k half turns were taken off, from -pi / 2 to pi / 2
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

    // The cosine: the sine of what is a quarter turn further. So one takes off half a half turn less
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

    // ------------------------------------------------------------------
    // e to the power of x. The table has: +0 and +8 the largest and the smallest x (above it is infinity, below 0), +32 1 / ln 2,
    // +40 and +48 ln 2 in two parts (to be more exact), +56 to +96 the factors of the formula.
    // e^x = 2^n times something between 1 and 2; the 2^n only has to be added to the exponent, a part of the number's bits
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
        constexpr uint32_t a = 0x820031F0;  // 2 / pi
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
            return Neg(LoadDouble(x == zero ? kDoubleInfinity : kDoubleNan));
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
            numerator = (m - halfConstant) - halfConstant;
            denominator = (m + one) * halfConstant;
        }
        else
        {
            numerator = m - halfConstant;
            exponent -= 1;
            denominator = (numerator + one) * halfConstant;
        }
        double s = numerator / denominator;
        // One polynomial divided by another gives the logarithm of m. ln(2) is split in two numbers, a large one and a very small
        // one, so that less is lost by rounding
        double z = s * s;
        double powers = double(int64_t(exponent));
        double lnSmall = powers * LoadDouble(0x82000C58);
        double p = Fnmsub(z, LoadDouble(0x82000CD8), LoadDouble(t + 40));
        double q = z - LoadDouble(0x82000C50);
        p = p * z - LoadDouble(0x82000C40);
        q = q * z + LoadDouble(t + 64);
        q = q * z - LoadDouble(0x82000C60);
        double r = p * z;
        r = r / q;
        r = r + one;
        r = r * s - lnSmall;
        // ... and each power of two adds one more ln(2)
        return powers * LoadDouble(t + 8) + r;
    }

    double LogarithmNoSpill(double x)
    {
        return Logarithm(x, [](uint64_t) {});
    }

    // ------------------------------------------------------------------
    // The angle of a direction (x, y). The table has pi / 2, pi, the factors of the formula, and what to add in each case: 0,
    // pi / 6, pi / 2 or pi / 3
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

    // ------------------------------------------------------------------
    // Arcsine and arccosine: from a sine or cosine back to the angle. The table has the numbers 0, 1, 2 and one half, what to add in
    // each case (0, pi / 2, pi), and from +48 on the factors of the formula. Above one half the formula isn't exact, so there
    // it works with sqrt((1 - |x|) / 2) instead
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

    // ------------------------------------------------------------------
    // Takes a number apart into m times 2^e, with m from 0.5 to 1. Both are part of the number's bits. Tiny numbers have to be
    // brought into that form first. The original does this on the stack; Frexp returns what it leaves there
    struct FrexpResult
    {
        double mantissa;
        int32_t exponent;
        uint64_t leftover;  // what the original leaves on the stack, 16 bytes behind r1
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

    // Gives a number the exponent n: the way back from Frexp, for its m. It doesn't check whether n is too large
    double MantissaScale(double x, uint32_t n)
    {
        // The exponent is a part of the number's bits: put in another one
        uint32_t field = (n + 1022) << 4;
        return WithHighHalf(x, field | (HighHalf(x) & 0x800F));
    }

    // ------------------------------------------------------------------
    // The rest of a division, exactly: like dividing by hand, but with bits. It has the sign of x. "Not a number" (NaN) when there
    // can't be one (divided by 0)
    double Fmod(double x, double y)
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
        while (xExponent > yExponent)
        {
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
    // Rounding down and up. Numbers of 1e18 and more have nothing behind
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

    // ------------------------------------------------------------------
    // Powers. First: is a number whole? 0 no (or it is tiny), 1 yes and odd, 2 yes and even. (double_integer_parity in
    // real_conversions.cpp is the same function)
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
    // The exponent of a number: the n in "m * 2^n", with an m from 0.5 to 1. It is stored in 11 of the number's bits, 1022 too
    // high
    int32_t FrexpExponent(double value)
    {
        return int16_t(int32_t((HighHalf(value) >> 4) & 0x7FF) - 1022);
    }
    // The first number with the sign of the second
    double CopySign(double magnitude, double sign)
    {
        // The highest bit is the sign
        return FromBits((Bits(sign) & kSignBit) | (Bits(magnitude) & ~kSignBit));
    }

    // x to the power of y. x^y = 2^(y log2(x)). The table has 2^(-k / 16) from +8 on, what these numbers lost by rounding from +152
    // on, and the factors of both formulas. Small whole powers are just multiplied out. When y is huge, the result can only
    // be 0, 1 or infinity
    double Power(PPCContext& ctx, uint8_t* base, double x, double y)
    {
        constexpr uint32_t t = 0x82003040;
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
        // One of them is infinite, or no number at all. Another function of the library knows the rules for infinite ones
        if (std::isnan(x) || std::isnan(y))
            return x + y;
        if (std::isinf(x) || std::isinf(y))
        {
            GuestFrame frame(ctx, base, 96);
            const uint32_t result = frame.Address(8);
            ctx.f1.f64 = x;
            ctx.f2.f64 = y;
            ctx.r5.u64 = result;
            Call(ctx, base, pow_with_infinity);
            return LoadDouble(result);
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
            // The logarithm is kept in two parts, "high" and "low", so that less is lost by rounding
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
                // The table has 16 numbers whose logarithms are whole sixteenths; "a" is the one nearest to m
                double a = LoadDouble(t + 8 + k * 8);
                high = double(int64_t(index)) * sixteenth;
                // What m is more than that, as (m - a) / (m + a) * 2. A second table has what the first lost by rounding
                double numerator = (m - a) - LoadDouble(t + 144 + (k + 1) / 2 * 8);
                double s = numerator / (a + m);
                s = s * LoadDouble(0x82001258);
                // A short polynomial gives its logarithm, a factor turns that into one to the base 2 (the factor is less by 1,
                // that's why s is added at the end)
                double z = s * s;
                double p = z * LoadDouble(t + 256) + LoadDouble(t + 248);
                p = p * z + LoadDouble(t + 240);
                p = p * z + LoadDouble(t + 232);
                p = p * z;
                p = p * s;
                p = p * LoadDouble(t + 216) + s * LoadDouble(t + 224);
                low = p + s;
            }
            // Multiply both parts by y, which is split as well. Each step takes off as many whole sixteenths as it can and keeps the
            // rest exactly
            double sixteen = LoadDouble(0x82000C48);
            const auto WholeSixteenths = [&](double value) { return double(Fctid(value * sixteen)) * sixteenth; };
            const double yWhole = WholeSixteenths(y);
            const double product = (y - yWhole) * high + low * y, productWhole = WholeSixteenths(product);
            const double sum = yWhole * high + productWhole, sumWhole = WholeSixteenths(sum);
            double rest = (sum - sumWhole) + (product - productWhole);
            const double restWhole = WholeSixteenths(rest);
            rest = rest - restWhole;
            const double power = (sumWhole + restWhole) * sixteen;
            // Too large or too small
            if (power > LoadDouble(t + 320))
                return overflow();
            if (power < LoadDouble(t + 328))
                return underflow();
            // Then 2 to that power. The number of sixteenths, always rounded so that the rest isn't above 0
            int32_t sixteenths = Fctiwz(power);
            if (rest > zero)
            {
                sixteenths += 1;
                rest = rest - sixteenth;
            }
            // Whole powers of two, and how many sixteenths that is too much
            const int32_t scale = sixteenths / 16 + (sixteenths < 0 ? 0 : 1), tooMuch = scale * 16 - sixteenths;
            // The polynomial for the small rest
            double q = rest * LoadDouble(t + 312) + LoadDouble(t + 304);
            for (uint32_t factor = 296; factor >= 264; factor -= 8)
                q = q * rest + LoadDouble(t + factor);
            q = q * rest + one;
            // Rest times table value; the whole powers of two go into the exponent
            result = q * LoadDouble(t + 8 + uint32_t(tooMuch) * 8);
            exponent = uint32_t(FrexpExponent(result) + scale);
        }
        // Put the exponent in, if the result fits at all
        if (int32_t(exponent) > 1024)
            return overflow();
        if (int32_t(exponent) < -1021)
            return underflow();
        return MantissaScale(result, exponent) * sign;
    }
}

// The sine and the cosine themselves. Two files in H3Recomp/hooks/ already stand in for these functions (see cseries/trig.h) and
// call ours from there, so H3_REPLACE_DOUBLE can't be used. These two lines put them in the list of replaced functions.
static ::Registration h3_registration_82081358(0x82081358, "sin");
static ::Registration h3_registration_82081428(0x82081428, "cos");

namespace h3::native::cseries
{
    void CallSine(PPCContext& ctx, uint8_t* base, PPCFunc* original)
    {
        static ::NativeCheck checker("sin");
        ::ReplaceDouble(ctx, base, original, "sin", checker, [&](PPCContext& entry) -> std::optional<double> {
            FlushModeOff flushModeOff(entry);
            return Sine(entry.f1.f64);
        });
    }

    void CallCosine(PPCContext& ctx, uint8_t* base, PPCFunc* original)
    {
        static ::NativeCheck checker("cos");
        ::ReplaceDouble(ctx, base, original, "cos", checker, [&](PPCContext& entry) -> std::optional<double> {
            FlushModeOff flushModeOff(entry);
            return Cosine(entry.f1.f64);
        });
    }
}

// Turns two angles into a direction.
//   In:  r3 where to put it; r4 angles {around, up or down}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820995C8, vector3d_from_angles, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t out = ctx.r3.u32, around = ctx.r4.u32, up = around + 4;
    // The more it points up or down, the less of it is left for x and y. The angles are read again after each result, as in the
    // original: the caller may want the direction in the same place
    const double level = Single(Cosine(Real(up)));
    StoreFloat(out, Single(Single(Cosine(Real(around))) * level));
    StoreFloat(out + 4, Single(Single(Sine(Real(around))) * level));
    StoreFloat(out + 8, Single(Sine(Real(up))));
    return out;
})

// e (2.718...) to the power of a number.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(820B5108, exp, {
    ppc::FlushModeOff flushModeOff(ctx);
    return Exponential(ctx.f1.f64);
})

// The tangent of an angle.
//   In:  f1 angle
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(8211A438, tan, {
    ppc::FlushModeOff flushModeOff(ctx);
    return Tangent(ctx.f1.f64);
})

// The natural logarithm.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(820F9610, log, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The original leaves the number on the stack; so do we
    const uint32_t spill = ctx.r1.u32 + 16;
    return Logarithm(ctx.f1.f64, [&](uint64_t bits) { Store64(spill, bits); });
})

// The logarithm to the base 10.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(820F95E0, log10, {
    ppc::FlushModeOff flushModeOff(ctx);
    return LogarithmNoSpill(ctx.f1.f64) * LoadDouble(0x820031A8);
})

// The remainder of a division.
//   In:  f1 number; f2 by what to divide
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(82143A28, fmod, {
    // The original leaves both on the stack; so do we
    Store64(ctx.r1.u32 + 16, ctx.f1.u64);
    Store64(ctx.r1.u32 + 24, ctx.f2.u64);
    return Fmod(ctx.f1.f64, ctx.f2.f64);
})

// Takes a number apart: x = m * 2^e, with m from 0.5 to 1.
//   In:  f1 number; r4 where to put e
//   Out: f1 = m
// (name of the C function)
H3_REPLACE_DOUBLE(820C43E8, frexp, {
    ppc::FlushModeOff flushModeOff(ctx);
    const FrexpResult result = Frexp(ctx.f1.f64);
    Store64(ctx.r1.u32 + 16, result.leftover);
    Store32(ctx.r4.u32, uint32_t(result.exponent));
    return result.mantissa;
})

// Gives a number another exponent: the way back from frexp.
//   In:  f1 m; r4 e
//   Out: f1 = m * 2^e
// (name unconfirmed)
H3_REPLACE_DOUBLE(820C44E8, frexp_mantissa_scale, {
    // The original leaves the number on the stack; so do we
    Store64(ctx.r1.u32 + 16, ctx.f1.u64);
    return MantissaScale(ctx.f1.f64, ctx.r4.u32);
})

// The angle of a direction, all the way around.
//   In:  f1 y; f2 x
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(82081228, atan2, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The original leaves both on the stack; so do we
    Store64(ctx.r1.u32 + 16, ctx.f1.u64);
    Store64(ctx.r1.u32 + 24, ctx.f2.u64);
    return ArcTangent2(ctx.f1.f64, ctx.f2.f64);
})

// The angle that has a certain sine or cosine.
//   In:  f1 the sine or cosine; r4 0 sine, 1 cosine
//   Out: f1
// (name unconfirmed)
H3_REPLACE_DOUBLE(8258F188, asin_acos, {
    ppc::FlushModeOff flushModeOff(ctx);
    return ArcSineOrCosine(ctx.f1.f64, ctx.r4.u32);
})

// The angle that has a certain cosine.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(8209B148, acos, {
    return ArcSineOrCosine(ctx.f1.f64, 1);
})

// The angle that has a certain sine.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(82144000, asin, {
    ppc::FlushModeOff flushModeOff(ctx);
    return ArcSine(ctx.f1.f64);
})

// Rounds down to a whole number.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(820EDED8, floor, {
    ppc::FlushModeOff flushModeOff(ctx);
    return Floor(ctx.f1.f64);
})

// Rounds up to a whole number.
//   In:  f1
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(820EDF18, ceil, {
    ppc::FlushModeOff flushModeOff(ctx);
    return Ceil(ctx.f1.f64);
})

// Turns a whole number (64 bits, without a sign) into a double.
//   In:  r3
//   Out: f1
// (name unconfirmed)
H3_REPLACE_DOUBLE(826F3680, uint64_to_double, {
    uint64_t value = ctx.r3.u64;
    // Move its first 1 to the very left; how far says how large it is
    const uint64_t shift = Cntlzd(value);
    value = Sld(value, shift & 0x7F);
    if (value != 0)
    {
        // Put together exponent and digits
        const uint64_t exponent = 1086 - shift;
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
H3_REPLACE_INT(8213AF70, xaudio_voice_get_pitch, {
    ppc::FlushModeOff flushModeOff(ctx);
    // An octave is twice as fast, so it is the logarithm to the base 2: log2(x) = log(x) / log(2)
    const double logarithm = Single(LogarithmNoSpill(Real(ctx.r3.u32 + 116)));
    StoreFloat(ctx.r4.u32, Single(logarithm * Real(kOneDividedByLn2)));
    return 0;
})

// Turns a direction into two angles.
//   In:  r3 where to put them {around, up or down}; r4 direction
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820C1A90, vector3d_to_angles, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t out = ctx.r3.u32, direction = ctx.r4.u32;
    // The angle on the ground, from x and y
    StoreFloat(out, Single(ArcTangent2(Real(direction + 4), Real(direction))));
    // The original reads the direction again after the first result, which may overwrite it; so do we
    const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
    // By Pythagoras: how long it is as seen from above
    const double length = Single(std::sqrt(Single(y * y + Single(x * x))));
    StoreFloat(out + 4, Single(ArcTangent2(z, length)));
    return out;
})

// A number to the power of another.
//   In:  f1 number; f2 power
//   Out: f1
// (name of the C function)
H3_REPLACE_DOUBLE(82098C90, pow, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The original leaves both on the stack; so do we
    const double number = ctx.f1.f64, power = ctx.f2.f64;
    Store64(ctx.r1.u32 + 24, ctx.f2.u64);
    Store64(ctx.r1.u32 + 16, ctx.f1.u64);
    return Power(ctx, base, number, power);
})
