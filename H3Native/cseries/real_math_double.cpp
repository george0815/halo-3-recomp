// The CRT's double math (docs/ROADMAP.md 6.2, cseries: math): sine,
// cosine, tangent, exp, log / log10, fmod, frexp, atan2, asin / acos,
// floor / ceil and their helpers, all returning a full double in f1
// (H3_REPLACE_DOUBLE, or H3_REPLACE_STORES_DOUBLE where the original
// spills f1 / f2 into its caller's parameter area at r1 + 16 / + 24: those
// stores are recorded). Each port repeats the recompiled code's polynomial
// and table evaluation step by step (cseries/ppc_float.h): host libm would
// round differently. Constant tables are read from guest memory where the
// original reads them (lis / addi recomputed by hand in the comments).
//
// Every port declines (the original runs) when an input is NaN (x86 NaN
// propagation depends on the operand order the compiler picks), when the
// result is NaN, and when the host is in flush-to-zero mode
// (FlushModeOn). Names are the CRT functions whose results these are
// (sin, cos, ... : the constants are theirs: pi / 2, 1 / pi, ln 2 split in
// two, log10 e); helper names are guesses ("name unconfirmed").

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

    // lis -32256 + 3208 / + 3232 / + 3296: 1.0 / 0.0 / 0.5 (doubles).
    constexpr uint32_t kDoubleOne = 0x82000C88;
    constexpr uint32_t kDoubleZero = 0x82000CA0;
    constexpr uint32_t kDoubleHalf = 0x82000CE0;
    // lis -32142 + 4664 / + 4672: +infinity / the CRT's NaN.
    constexpr uint32_t kDoubleInfinity = 0x82721238;
    constexpr uint32_t kDoubleNan = 0x82721240;

    std::optional<double> Result(double value)
    {
        if (std::isnan(value))
            return std::nullopt;
        return value;
    }

    // ------------------------------------------------------------------
    // Sine and cosine (one table: lis -32142 + 2336 = 0x82720920: +0 pi / 2,
    // +8 1 / pi, +16 2.2e8 (beyond it: NaN), +24 / +28 / +32 0.0 / 1.0 /
    // -1.0 (singles), +36 0.5 (single), +40 / +48 pi split in two, +56 ..
    // +112 the odd polynomial's coefficients).
    constexpr uint32_t kSineTable = 0x82720920;

    // The shared tail: r reduced into [-pi / 2, pi / 2], its polynomial
    // r (1 + z (c56 + z (c64 + ... z c112))), negated for an odd k.
    double SinePolynomial(double r, int64_t k)
    {
        constexpr uint32_t t = kSineTable;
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
        if ((k & 1) != 0)
            s = Neg(s);
        return s;
    }

    // sin (sub_82081358): x reduced by the nearest multiple n of pi (fctid
    // of |x| / pi), sign from x (fsel), x itself for +-0, NaN at |x| >= 2.2e8.
    double Sine(double x)
    {
        constexpr uint32_t t = kSineTable;
        double ax = Abs(x);
        double sign = Fsel(x, LoadSingle(t + 28), LoadSingle(t + 32));
        double n = double(Fctid(LoadDouble(t + 8) * ax));
        double r = Fnmsub(LoadDouble(t + 40), n, ax);
        int64_t k = Fctidz(n);
        r = Fnmsub(LoadDouble(t + 48), n, r);
        double result = SinePolynomial(r, k) * sign;
        if (Bits(ax) == 0)
            return x;  // beqlr: f1 untouched
        return Fsel(ax - LoadDouble(t + 16), LoadDouble(kDoubleNan), result);
    }

    // cos (sub_82081428): sine of |x| + pi / 2, reduced by n - 0.5 where n
    // = fctid((|x| + pi / 2) / pi); 1.0 for +-0.
    double Cosine(double x)
    {
        constexpr uint32_t t = kSineTable;
        double ax = Abs(x);
        double shifted = LoadDouble(t + 0) + ax;
        double n = double(Fctid(LoadDouble(t + 8) * shifted));
        double m = n - LoadSingle(t + 36);
        int64_t k = Fctidz(n);
        double r = Fnmsub(LoadDouble(t + 40), m, ax);
        r = Fnmsub(LoadDouble(t + 48), m, r);
        double result = SinePolynomial(r, k);
        if (ax == LoadSingle(t + 24))
            return LoadSingle(t + 28);
        return Fsel(shifted - LoadDouble(t + 16), LoadDouble(kDoubleNan), result);
    }

    // ------------------------------------------------------------------
    // exp (sub_820B5108): lis -32142 + 2656 = 0x82720A60: +0 709.78 (above:
    // +16 infinity), +8 -708.40 (below: +104 0.0 single), +32 1 / ln 2, +40
    // / +48 ln 2 split in two, +56 .. +96 the rational approximation's
    // coefficients, +108 0.5 (single). The result 2^(n + 1) (0.5 + g / (h
    // - g)) is scaled by adding n + 1 to the exponent field (no range
    // check, as in the original).
    double Exponential(double x)
    {
        constexpr uint32_t t = 0x82720A60;
        double n = double(Fctid(LoadDouble(t + 32) * x));
        double r = Fnmsub(LoadDouble(t + 40), n, x);
        int32_t k = Fctiwz(n);
        r = Fnmsub(LoadDouble(t + 48), n, r);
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
            // lhz / rlwinm 28,21,31 / addi -1022 / extsh; add k + 1 + 1022;
            // rlwinm 4,0,27 | (half & 0x800F); sth.
            uint32_t half = HighHalf(value);
            int32_t exponent = int16_t(int32_t((half >> 4) & 0x7FF) - 1022);
            uint32_t biased = uint32_t(exponent) + (uint32_t(k) + 1) + 1022;
            value = WithHighHalf(value, (biased << 4) | (half & 0x800F));
        }
        value = Fsel(x - LoadDouble(t + 0), LoadDouble(t + 16), value);
        return Fsel(LoadDouble(t + 8) - x, LoadSingle(t + 104), value);
    }

    // ------------------------------------------------------------------
    // tan (sub_8211A438): x itself for +-0; x reduced by n pi / 2 (lis
    // -32142 + 2768 = 0x82720AD0: pi / 2 split in two; lis -32256 + 12784 =
    // 0x820031F0: +0 2 / pi, +16 2.98e8 (beyond it: NaN), +32 .. +80 and
    // 0x82000D98 / DA0 / DA8 / DE0 the rational approximation), then p / q
    // or -q / p for odd n.
    double Tangent(double x)
    {
        constexpr uint32_t a = 0x820031F0;
        constexpr uint32_t b = 0x82720AD0;
        if (x == LoadDouble(kDoubleZero))
            return x;
        int64_t k = Fctid(x * LoadDouble(a));
        double n = double(k);
        double c = Fnmsub(LoadDouble(b), n, x);
        double r = Fnmsub(LoadDouble(b + 8), n, c);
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
        if ((k & 1) != 0)
            value = denominator / Neg(numerator);
        else
            value = numerator / denominator;
        return Fsel(Abs(x) - LoadDouble(a + 16), LoadDouble(kDoubleNan), value);
    }

    // ------------------------------------------------------------------
    // log (sub_820F9610): 0.0 for 1.0; x itself for +infinity, -NaN for
    // -infinity / NaN / negative x, -infinity for 0. Else x = m 2^e with m
    // in [0.5, 1) (denormals first scaled by 2^53: 0x820031E0, below
    // 0x82000DD0 = DBL_MIN), m > sqrt(1/2) or 2m; s = (m - 1) / (m + 1) / 2
    // as the CRT writes it, a rational in s^2 (lis -32256 + 12688 =
    // 0x82003190: +0 sqrt(1/2), +8 / 0x82000C58 ln 2 split, +40 / +64 and
    // 0x82000C40 / C50 / C60 / CD8 coefficients), plus e ln 2. The
    // original stores x (and the scaled x) at its caller's r1 + 16:
    // spill(bits) is called for each.
    template <typename Spill>
    double Logarithm(double x, Spill&& spill)
    {
        constexpr uint32_t t = 0x82003190;
        double one = LoadDouble(kDoubleOne);
        spill(Bits(x));
        if (x == one)
            return LoadDouble(kDoubleZero);
        uint32_t half = HighHalf(x);
        uint32_t field = half & 0x7FF0;
        if (field == 0x7FF0)
        {
            if (x > LoadDouble(0x82002198))
                return x;
            return Neg(LoadDouble(kDoubleNan));
        }
        double zero = LoadDouble(kDoubleZero);
        if (!(x > zero))
        {
            if (!(x == zero))
                return Neg(LoadDouble(kDoubleNan));
            return Neg(LoadDouble(kDoubleInfinity));
        }
        int32_t exponent;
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
        double numerator, denominator;
        if (m > LoadDouble(t + 0))
        {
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
        double lnHigh = LoadDouble(t + 8);
        double c3288 = LoadDouble(0x82000CD8);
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
        return e * lnHigh + r;
    }

    double LogarithmNoSpill(double x)
    {
        return Logarithm(x, [](uint64_t) {});
    }

    // ------------------------------------------------------------------
    // atan2 (sub_82081228) of (y = f1, x = f2): lis -32142 + 2456 =
    // 0x82720998: +8 pi / 2, +16 pi, +24 2 - sqrt 3, +40 sqrt 3, +56 ..
    // +112 coefficients, +128 0 / pi / 6 / pi / 2 / pi / 3, +168 0.0 /
    // +176 1.0 (singles). spill(y bits, x bits): the original's stores at
    // its caller's r1 + 16 / + 24.
    double ArcTangent2(double y, double x)
    {
        constexpr uint32_t t = 0x82720998;
        uint32_t yHigh = uint32_t(Bits(y) >> 32), xHigh = uint32_t(Bits(x) >> 32);
        double zero = LoadSingle(t + 168);
        double angle;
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
            if (f > LoadDouble(t + 24))
            {
                double root3 = LoadDouble(t + 40);
                sector += 1;
                double one = LoadSingle(t + 176);
                double sum = root3 + f;
                double g = root3 * f - one;
                f = g / sum;
            }
            double z = f * f;
            double q = LoadDouble(t + 112) + z;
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
            if (int32_t(sector) > 1)
                r = Neg(r);
            angle = LoadDouble(t + 128 + sector * 8) + r;
        }
        double result = Fsel(x, angle, LoadDouble(t + 16) - angle);
        if ((yHigh & 0x80000000) != 0)
            result = Neg(result);
        return result;
    }

    // ------------------------------------------------------------------
    // asin / acos (sub_8258F188, r4 0: asin, 1: acos): lis -32142 + 2208 =
    // 0x827208A0: +0 / +4 / +8 / +12 0.0 / 1.0 / 2.0 / 0.5 (singles), +16
    // / +32 per-case offsets (0, pi / 2, pi, pi / 2), +48 .. +120 the
    // rational approximation. |x| > 0.5 goes through -2 sqrt((1 - |x|) /
    // 2). asin(+-0) is x itself.
    constexpr uint32_t kArcTable = 0x827208A0;

    double ArcPolynomial(double g, double f)
    {
        constexpr uint32_t t = kArcTable;
        double q = LoadDouble(t + 120) + g;
        double p = LoadDouble(t + 80) * g + LoadDouble(t + 72);
        q = q * g + LoadDouble(t + 112);
        p = p * g + LoadDouble(t + 64);
        q = q * g + LoadDouble(t + 104);
        p = p * g + LoadDouble(t + 56);
        q = q * g + LoadDouble(t + 96);
        p = p * g + LoadDouble(t + 48);
        q = q * g + LoadDouble(t + 88);
        double r = p * g;
        r = r * f;
        r = r / q;
        return r + f;
    }

    double ArcSineOrCosine(double x, uint32_t acos)
    {
        constexpr uint32_t t = kArcTable;
        double ax = Abs(x);
        double half = LoadSingle(t + 12);
        double g, f;
        uint32_t index;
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
            index = acos;
            g = ax * ax;
            f = ax;
            if (acos == 0 && x == LoadSingle(t + 0))
                return x;
        }
        double r = ArcPolynomial(g, f);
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

    // asin (sub_82144000): the kernel's r4 = 0 case, inlined (the offset
    // is loaded before the polynomial: same value).
    double ArcSine(double x)
    {
        constexpr uint32_t t = kArcTable;
        double ax = Abs(x);
        double half = LoadSingle(t + 12);
        double g, f;
        uint32_t index;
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
        else
        {
            double zero = LoadSingle(t + 0);
            index = 0;
            g = ax * ax;
            f = ax;
            if (x == zero)
                return x;
        }
        double offset = LoadDouble(t + 16 + (index << 3));
        double r = ArcPolynomial(g, f);
        r = r + offset;
        return Fsel(x, r, Neg(r));
    }

    // ------------------------------------------------------------------
    // frexp (sub_820C43E8): m in [0.5, 1) with x = m 2^e, e stored at r4;
    // 0 and x itself for +-0; denormals normalized bit by bit (e from
    // -1021 down); infinity / NaN not special-cased (e = 1025). The
    // original works in its caller's r1 + 16 .. 23 (x, then the shifted
    // words): Frexp returns their final image.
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
        uint32_t half = uint32_t(bits >> 48);
        uint32_t field = half & 0x7FF0;
        uint32_t high = uint32_t(bits >> 32), low = uint32_t(bits);
        double value = x;
        int32_t exponent;
        if (field == 0 && ((high & 0xFFFFF) != 0 || low != 0))
        {
            exponent = -1021;
            bool negative = x < LoadDouble(kDoubleZero);
            uint32_t top = half;
            if ((half & 0x10) == 0)
            {
                do
                {
                    high = high << 1;
                    if ((low & 0x80000000) != 0)
                        high |= 1;
                    top = high >> 16;
                    low = low << 1;
                    exponent -= 1;
                } while ((top & 0x10) == 0);
            }
            uint32_t newTop = top & 0xFFEF;
            if (negative)
                newTop |= 0x8000;
            high = (newTop << 16) | (high & 0xFFFF);
            bits = uint64_t(high) << 32 | low;
            value = FromBits(bits);
        }
        else
            exponent = int32_t(Rotl32(field, 28) & 0xFFF) - 1022;
        double mantissa = WithHighHalf(value, (HighHalf(value) & 0x800F) | 0x3FE0);
        return { mantissa, exponent, bits };
    }

    // sub_820C44E8: x with its exponent field replaced by n + 1022 (r4),
    // so frexp's mantissa times 2^n; no range check (name unconfirmed: an
    // ldexp for frexp's mantissas).
    double MantissaScale(double x, uint32_t n)
    {
        uint32_t field = (n + 1022) << 4;
        return WithHighHalf(x, field | (HighHalf(x) & 0x800F));
    }

    // ------------------------------------------------------------------
    // fmod (sub_82143A28): exact integer remainder of the significands
    // (shift-subtract), sign of x; NaN for infinite / NaN x or y == 0 / NaN,
    // x itself for |x| < |y|, x == 0 or infinite y.
    std::optional<double> Fmod(double x, double y)
    {
        uint64_t xb = Bits(x), yb = Bits(y);
        if (((xb >> 48) & 0x7FF0) == 0x7FF0)
            return LoadDouble(kDoubleNan);
        if (((yb >> 48) & 0x7FF0) == 0x7FF0)
        {
            uint32_t high = uint32_t(yb >> 32), low = uint32_t(yb);
            if ((high == 0x7FF00000 || high == 0xFFF00000) && low == 0)
                return x;
            return LoadDouble(kDoubleNan);
        }
        uint64_t ay = yb & ~kSignBit, ax = xb & ~kSignBit;
        if (ax < ay)
            return x;
        uint64_t sign = xb & kSignBit;
        int64_t yExponent = int64_t(Rotl64(yb, 12) & 0x7FF);
        uint64_t ySignificand = Rotl64(yb, 11) & 0x7FFFFFFFFFFFFFFFull & 0xFFFFFFFFFFFFF800ull;
        int64_t xExponent = int64_t(Rotl64(xb, 12) & 0x7FF);
        uint64_t divisor;
        if (yExponent == 0)
        {
            if (ySignificand == 0)
                return LoadDouble(kDoubleNan);
            uint64_t shift = Cntlzd(ySignificand);
            yExponent = 1 - int64_t(shift);
            divisor = Sld(ySignificand, shift);
        }
        else
            divisor = ySignificand | kSignBit;
        uint64_t rem = Rotl64(xb, 11) & 0x7FFFFFFFFFFFF800ull;
        if (xExponent == 0)
        {
            if (rem == 0)
                return x;
            uint64_t shift = Cntlzd(rem);
            rem = Sld(rem, shift);
            xExponent = 1 - int64_t(shift);
        }
        else
            rem |= kSignBit;
        uint64_t halfDivisor = Rotl64(divisor, 63) & 0x7FFFFFFFFFFFFFFFull;
        for (uint32_t steps = 0; xExponent > yExponent; steps++)
        {
            if (steps > 4096)
                return std::nullopt;
            uint64_t subtract = rem < divisor ? halfDivisor : divisor;
            rem = rem - subtract;
            uint64_t shift = Cntlzd(rem);
            xExponent -= int64_t(shift);
            rem = Sld(rem, shift);
        }
        if (xExponent == yExponent && !(rem < divisor))
        {
            rem = rem - divisor;
            uint64_t shift = Cntlzd(rem);
            xExponent -= int64_t(shift);
            rem = Sld(rem, shift);
        }
        if (rem == 0)
            return FromBits(sign);
        if (!(xExponent > 0))
        {
            uint64_t shift = uint64_t(1 - xExponent);
            xExponent = 0;
            rem = Srd(rem, uint8_t(shift));
        }
        uint64_t exponentBits = Rotl64(uint64_t(xExponent), 52) & 0xFFF0000000000000ull;
        uint64_t significand = Rotl64(rem, 53) & 0xFFFFFFFFFFFFFull;
        return FromBits(significand + exponentBits + sign);
    }

    // ------------------------------------------------------------------
    // floor / ceil (sub_820EDED8 / sub_820EDF18): fctidz then a +-1 fix,
    // x itself at |x| >= 1e18 (0x82001380) and for +-0 (fsel on -|x|).
    double Floor(double x)
    {
        double t = double(Fctidz(x));
        double big = LoadDouble(0x82001380) - Abs(x);
        double negAbs = Neg(Abs(x));
        double down = t - LoadDouble(kDoubleOne);
        double value = Fsel(x - t, t, down);
        value = Fsel(big, value, x);
        return Fsel(negAbs, x, value);
    }
    double Ceil(double x)
    {
        double t = double(Fctidz(x));
        double big = LoadDouble(0x82001380) - Abs(x);
        double negAbs = Neg(Abs(x));
        double up = t + LoadDouble(kDoubleOne);
        double value = Fsel(t - x, t, up);
        value = Fsel(big, value, x);
        return Fsel(negAbs, x, value);
    }

    // ------------------------------------------------------------------
    // pow's helpers. double_integer_parity (sub_82099190, ported in
    // real_conversions.cpp: its store lands in pow's frame here): 0 not
    // an integer (or denormal), 1 odd, 2 even.
    uint32_t IntegerParity(double value)
    {
        uint64_t bits = Bits(value);
        uint32_t high = uint32_t(bits >> 32), low = uint32_t(bits);
        if (((high >> 16) & 0x7FF0) == 0 && ((high & 0xFFFFF) != 0 || low != 0))
            return 0;
        if (!(double(Fctid(value)) == value))
            return 0;
        double halved = value * LoadDouble(kDoubleHalf);
        return double(Fctid(halved)) == halved ? 2u : 1u;
    }
    // sub_820C44D0: the unbiased exponent + 1 (frexp's), extsh'd.
    int32_t FrexpExponent(double value)
    {
        return int16_t(int32_t((HighHalf(value) >> 4) & 0x7FF) - 1022);
    }
    // sub_82593CD0 (copysign): |magnitude| with sign's sign bit.
    double CopySign(double magnitude, double sign)
    {
        return FromBits((Bits(sign) & kSignBit) | (Bits(magnitude) & ~kSignBit));
    }

    // pow (sub_82098C90) of finite, non-NaN x and y (infinite ones go
    // through sub_8258F2D0, which sets errno: the caller declines them).
    // lis -32256 + 12352 = 0x82003040: +8 .. +136 2^(-k/16), +144 .. their
    // low parts, +216 .. +256 log2 / exp2 coefficients, +296 .. +312 exp2's,
    // +320 / +328 the overflow / underflow limits; 0x82000CC0 1/16,
    // 0x82000C48 16, 0x82001258 2, 0x82001B80 128 (integer powers up to it
    // by squaring), 0x82720A50 1e20 (|y| beyond it: 0, 1 or infinity).
    double Power(double x, double y)
    {
        constexpr uint32_t t = 0x82003040;
        double zero = LoadDouble(kDoubleZero);
        if (y == zero)
            return LoadDouble(kDoubleOne);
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
            if (y > zero)
                return parity == 1 ? x : zero;
        }
        double one = LoadDouble(kDoubleOne);
        double sign = one;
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
        FrexpResult split = Frexp(x);
        double m = split.mantissa;
        int32_t e = split.exponent;
        double result;
        uint32_t exponent;
        if (!(y > LoadDouble(0x82001B80)) && IntegerParity(x) != 0 && IntegerParity(y) != 0 && y > zero)
        {
            int32_t n = Fctiwz(y);
            result = one;
            uint32_t extra = uint32_t(int64_t(n) * int64_t(e));
            for (; n != 0; n >>= 1)
            {
                if ((n & 1) != 0)
                    result = result * m;
                m = m * m;
            }
            exponent = uint32_t(FrexpExponent(result)) + extra;
            if (int32_t(exponent) > 2560)
                return LoadDouble(kDoubleInfinity) * result * sign;
            if (int32_t(exponent) < -2557)
                return result * sign * zero;
        }
        else
        {
            uint32_t k = 1;
            if (!(m > LoadDouble(t + 72)))
                k = 9;
            if (!(m > LoadDouble(t + 32 + k * 8)))
                k += 4;
            if (!(m > LoadDouble(t + 16 + k * 8)))
                k += 2;
            uint32_t e16 = uint32_t(e) << 4;
            int32_t index = int32_t(e16 - k);
            int32_t distance = index < 0 ? int32_t(k - e16) : index;
            double sixteenth = LoadDouble(0x82000CC0);
            double high, low;
            if (distance == 1)
            {
                low = zero;
                high = LogarithmNoSpill(x) * LoadDouble(t + 216);
            }
            else
            {
                double c256 = LoadDouble(t + 256);
                double c216 = LoadDouble(t + 216);
                double a = LoadDouble(t + 8 + k * 8);
                uint32_t half = uint32_t(int32_t(k + 1) / 2);
                double numerator = m - a;
                double denominator = a + m;
                double f9 = double(int64_t(index));
                numerator = numerator - LoadDouble(t + 144 + half * 8);
                high = f9 * sixteenth;
                double c224 = LoadDouble(t + 224);
                double u = numerator / denominator;
                u = u * LoadDouble(0x82001258);
                double v = u * u;
                double f8 = u * c224;
                double p = v * c256 + LoadDouble(t + 248);
                p = p * v + LoadDouble(t + 240);
                p = p * v + LoadDouble(t + 232);
                p = p * v;
                p = p * u;
                p = p * c216 + f8;
                low = p + u;
            }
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
            if (w > LoadDouble(t + 320))
                return overflow();
            if (w < LoadDouble(t + 328))
                return underflow();
            int32_t i = Fctiwz(w);
            if (f13 > zero)
            {
                i += 1;
                f13 = f13 - sixteenth;
            }
            uint32_t leading = uint32_t(i) == 0 ? 32 : uint32_t(__builtin_clz(uint32_t(i)));
            leading = leading == 0 ? 32 : uint32_t(__builtin_clz(leading));
            uint32_t scale = ((Rotl32(leading, 27) & 1) ^ 1) + uint32_t(i / 16);
            uint32_t offset = ((scale << 4) - uint32_t(i)) << 3;
            double q = f13 * LoadDouble(t + 312) + LoadDouble(t + 304);
            q = q * f13 + LoadDouble(t + 296);
            q = q * f13 + LoadDouble(t + 288);
            q = q * f13 + LoadDouble(t + 280);
            q = q * f13 + LoadDouble(t + 272);
            q = q * f13 + LoadDouble(t + 264);
            q = q * f13 + one;
            result = q * LoadDouble(t + 8 + offset);
            exponent = uint32_t(FrexpExponent(result)) + scale;
        }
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

// sin / cos themselves (sub_82081358 / sub_82081428): the hooks in
// H3Recomp/hooks/object_lighting_log.cpp and hooks/player_effects.cpp own
// their PPC_FUNCs and call these (cseries/trig.h) in place of the
// recompiled original; registered here like any replacement.
static ::h3::native::Registration h3_registration_82081358(0x82081358, "sin");
static ::h3::native::Registration h3_registration_82081428(0x82081428, "cos");

namespace h3::native::cseries
{
    void CallSine(PPCContext& ctx, uint8_t* base, PPCFunc* original)
    {
        static ::h3::native::NativeCheck checker("sin");
        ::h3::native::ReplaceDouble(ctx, base, original, "sin", checker, [&](PPCContext& entry) -> std::optional<double> {
            if (Declines(entry, entry.f1.f64))
                return std::nullopt;
            return Result(Sine(entry.f1.f64));
        });
    }

    void CallCosine(PPCContext& ctx, uint8_t* base, PPCFunc* original)
    {
        static ::h3::native::NativeCheck checker("cos");
        ::h3::native::ReplaceDouble(ctx, base, original, "cos", checker, [&](PPCContext& entry) -> std::optional<double> {
            if (Declines(entry, entry.f1.f64))
                return std::nullopt;
            return Result(Cosine(entry.f1.f64));
        });
    }
}

// vector3d_from_angles(r3 real3 out, r4 real angles[2]) -> r3 out
// (sub_820995C8): out = (cos yaw cos pitch, sin yaw cos pitch, sin pitch)
// in singles (each sin / cos rounded by frsp, products by fmuls), the
// angles reread after each store (StoreOverlay: out may alias them)
// (name unconfirmed).
H3_REPLACE_STORES(820995C8, vector3d_from_angles, {
    uint32_t out = ctx.r3.u32, angles = ctx.r4.u32;
    if (FlushModeOn())
        return std::nullopt;
    h3::native::cseries::StoreOverlay memory(stores);
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 12);
    auto angle = [&](uint32_t offset) { return double(memory.LoadFloat(angles + offset)); };
    auto single = [](double value) { return double(float(value)); };
    double pitch = angle(4);
    if (std::isnan(pitch))
        return std::nullopt;
    double cosPitch = single(Cosine(pitch));
    double yaw = angle(0);
    if (std::isnan(yaw) || std::isnan(cosPitch))
        return std::nullopt;
    double x = single(single(Cosine(yaw)) * cosPitch);
    if (std::isnan(x))
        return std::nullopt;
    memory.Store32(out + 0, objects::SingleBits(x));
    yaw = angle(0);
    if (std::isnan(yaw))
        return std::nullopt;
    double y = single(single(Sine(yaw)) * cosPitch);
    if (std::isnan(y))
        return std::nullopt;
    memory.Store32(out + 4, objects::SingleBits(y));
    pitch = angle(4);
    if (std::isnan(pitch))
        return std::nullopt;
    double z = single(Sine(pitch));
    if (std::isnan(z))
        return std::nullopt;
    memory.Store32(out + 8, objects::SingleBits(z));
    return out;
})

// exp(f1) (sub_820B5108). Its stores are all below r1 (its own scratch).
H3_REPLACE_DOUBLE(820B5108, exp, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(Exponential(ctx.f1.f64));
})

// tan(f1) (sub_8211A438).
H3_REPLACE_DOUBLE(8211A438, tan, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(Tangent(ctx.f1.f64));
})

// log(f1) (sub_820F9610); records the stfd f1,16(r1) spills.
H3_REPLACE_STORES_DOUBLE(820F9610, log, {
    static_cast<void>(run);
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    uint32_t spill = ctx.r1.u32 + 16;
    return Result(Logarithm(ctx.f1.f64, [&](uint64_t bits) { stores.Store64(spill, bits); }));
})

// log10(f1) (sub_820F95E0): log(x) * log10 e (lis -32256 + 12712 =
// 0x820031A8). log's spill lands in this function's own frame (not
// recorded).
H3_REPLACE_DOUBLE(820F95E0, log10, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(LogarithmNoSpill(ctx.f1.f64) * LoadDouble(0x820031A8));
})

// fmod(f1, f2) (sub_82143A28); records the f1 / f2 spills at r1 + 16 / 24.
H3_REPLACE_STORES_DOUBLE(82143A28, fmod, {
    static_cast<void>(run);
    if (Declines(ctx, ctx.f1.f64, ctx.f2.f64))
        return std::nullopt;
    stores.Store64(ctx.r1.u32 + 16, ctx.f1.u64);
    stores.Store64(ctx.r1.u32 + 24, ctx.f2.u64);
    std::optional<double> value = Fmod(ctx.f1.f64, ctx.f2.f64);
    if (!value)
        return std::nullopt;
    return Result(*value);
})

// frexp(f1, r4 int* exponent) (sub_820C43E8); records the r1 + 16 .. 23
// work area's final image, then the exponent.
H3_REPLACE_STORES_DOUBLE(820C43E8, frexp, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    uint32_t out = ctx.r4.u32;
    uint32_t spill = ctx.r1.u32 + 16;
    if (out + 4 > spill && out < spill + 8)
        return std::nullopt;  // the exponent would land in the work area
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    FrexpResult result = Frexp(ctx.f1.f64);
    stores.Store64(spill, result.spill);
    stores.Store32(out, uint32_t(result.exponent));
    return Result(result.mantissa);
})

// frexp_mantissa_scale(f1, r4 n) (sub_820C44E8): see MantissaScale;
// records the stfd f1,16(r1) (name unconfirmed).
H3_REPLACE_STORES_DOUBLE(820C44E8, frexp_mantissa_scale, {
    static_cast<void>(run);
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    stores.Store64(ctx.r1.u32 + 16, ctx.f1.u64);
    return Result(MantissaScale(ctx.f1.f64, ctx.r4.u32));
})

// atan2(f1 y, f2 x) (sub_82081228); records the y / x spills at r1 + 16
// / 24.
H3_REPLACE_STORES_DOUBLE(82081228, atan2, {
    static_cast<void>(run);
    if (Declines(ctx, ctx.f1.f64, ctx.f2.f64))
        return std::nullopt;
    stores.Store64(ctx.r1.u32 + 16, ctx.f1.u64);
    stores.Store64(ctx.r1.u32 + 24, ctx.f2.u64);
    return Result(ArcTangent2(ctx.f1.f64, ctx.f2.f64));
})

// asin_acos(f1, r4 0: asin / 1: acos) (sub_8258F188): the CRT's shared
// kernel (name unconfirmed); other r4 values decline.
H3_REPLACE_DOUBLE(8258F188, asin_acos, {
    if (Declines(ctx, ctx.f1.f64) || ctx.r4.u32 > 1)
        return std::nullopt;
    return Result(ArcSineOrCosine(ctx.f1.f64, ctx.r4.u32));
})

// acos(f1) (sub_8209B148): li r4,1; b asin_acos. The original leaves r4 =
// 1 (callers don't read it after the call).
H3_REPLACE_DOUBLE(8209B148, acos, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(ArcSineOrCosine(ctx.f1.f64, 1));
})

// asin(f1) (sub_82144000).
H3_REPLACE_DOUBLE(82144000, asin, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(ArcSine(ctx.f1.f64));
})

// floor(f1) (sub_820EDED8).
H3_REPLACE_DOUBLE(820EDED8, floor, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(Floor(ctx.f1.f64));
})

// ceil(f1) (sub_820EDF18).
H3_REPLACE_DOUBLE(820EDF18, ceil, {
    if (Declines(ctx, ctx.f1.f64))
        return std::nullopt;
    return Result(Ceil(ctx.f1.f64));
})

// uint64_to_double(r3 64-bit) (sub_826F3680): normalized with cntlzd /
// sld, the bits below the 53rd dropped (truncated, not rounded); its
// stfd / lfd round trip is below r1 (name unconfirmed: the CRT's
// unsigned 64-bit conversion helper).
H3_REPLACE_DOUBLE(826F3680, uint64_to_double, {
    uint64_t value = ctx.r3.u64;
    uint64_t shift = Cntlzd(value);
    value = Sld(value, shift & 0x7F);
    if (value != 0)
    {
        uint64_t exponent = 1086 - shift;
        value = Rotl64(value, 53) & 0xFFFFFFFFFFFFFull;
        value = (Rotl64(exponent, 52) & 0x7FF0000000000000ull) | (value & 0x800FFFFFFFFFFFFFull);
    }
    return FromBits(value);
})

// log_real_scaled(r3 owner, r4 real* out) -> r3 0 (sub_8213AF70): *out =
// float(float(log(owner +116 real)) * 1.442695 (0x82000A20: 1 / ln 2 as
// a single)), so log2 of the owner's real (name unconfirmed). log's spill
// is in this function's frame (not recorded).
H3_REPLACE_STORES(8213AF70, log_real_scaled, {
    double x = double(objects::LoadFloat(ctx.r3.u32 + 116));
    if (Declines(ctx, x))
        return std::nullopt;
    double l = LogarithmNoSpill(x);
    if (std::isnan(l))
        return std::nullopt;
    double scaled = double(float(double(float(l)) * double(objects::LoadFloat(0x82000A20))));
    if (run == h3::native::Run::Check && ctx.r4.u32 >= 0x10000)
        stores.Watch(ctx.r4.u32, 4);
    stores.StoreFloat(ctx.r4.u32, float(scaled));
    return 0u;
})

// vector3d_to_angles(r3 real out[2], r4 real3 in) -> r3 (sub_820C1A90):
// out[0] = atan2(in.y, in.x), out[1] = atan2(in.z, sqrt(in.x^2 + in.y^2))
// in singles (fmuls / fmadds / fsqrts), the inputs reread after the first
// store (StoreOverlay: out may alias in). atan2's spills are in this
// function's frame (not recorded) (name unconfirmed: yaw / pitch of a
// vector).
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
    double yaw = ArcTangent2(y, x);
    if (std::isnan(yaw))
        return std::nullopt;
    memory.Store32(out + 0, objects::SingleBits(yaw));
    double a = double(memory.LoadFloat(in + 0));
    double xx = double(float(a * a));
    double b = double(memory.LoadFloat(in + 4));
    double z = double(memory.LoadFloat(in + 8));
    double sum = double(float(b * b + xx));
    double length = double(float(std::sqrt(sum)));
    if (std::isnan(z) || std::isnan(length))
        return std::nullopt;
    double pitch = ArcTangent2(z, length);
    if (std::isnan(pitch))
        return std::nullopt;
    memory.Store32(out + 4, objects::SingleBits(pitch));
    return out;
})

// pow(f1 x, f2 y) (sub_82098C90); records its stfd of y / x at r1 + 24 /
// + 16 (its callees' spills land in its own frame). Infinite x or y
// decline (sub_8258F2D0's special cases and errno).
H3_REPLACE_STORES_DOUBLE(82098C90, pow, {
    static_cast<void>(run);
    double x = ctx.f1.f64, y = ctx.f2.f64;
    if (Declines(ctx, x, y) || std::isinf(x) || std::isinf(y))
        return std::nullopt;
    stores.Store64(ctx.r1.u32 + 24, ctx.f2.u64);
    stores.Store64(ctx.r1.u32 + 16, ctx.f1.u64);
    return Result(Power(x, y));
})
