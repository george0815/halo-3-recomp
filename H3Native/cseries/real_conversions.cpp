// Real / integer conversions (docs/ROADMAP.md 6.2, cseries: real/int
// conversions): dequantizing integers to reals, real colors to packed
// pixels, linear interpolation with a clamp. Decompiled as
// H3_REPLACE_FLOAT / H3_REPLACE_INT (replace.h); the arithmetic follows
// the recompiled ops (Single for single-precision results, the double
// ops of fmadd / fdiv rounded once by frsp). Names are guesses ("name
// unconfirmed").

#include "objects/object_reads.h"
#include "replace.h"

#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using objects::Single;

    // lis -32254 + 8700 (1.0), + 9500 (0.0).
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    // lis -32256 + 2604: 255.0.
    constexpr uint32_t kReal255 = 0x82000A2C;
    // lis -32131 - 30556: lazy-init flags word (bit 0: the scale below is
    // set); - 30584: the scale (set from 0x82000A04 on first use).
    constexpr uint32_t kShortScaleFlags = 0x827C88A4;
    constexpr uint32_t kShortScale = 0x827C8888;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
}

// real_dequantize(r3 value, f1 low, f2 high, r6 bits, r7 exact midpoint)
// -> f1: value of (2^bits - 1) steps (one fewer, even, with r7) between
// low and high: low for 0, high at or past the last step, else
// ((steps - value) low + value high) / steps in double (name unconfirmed).
H3_REPLACE_FLOAT(820A31C8, real_dequantize, {
    int32_t value = ctx.r3.s32;
    int32_t steps = int32_t(objects::ShiftBit(ctx.r6.u32) - 1);
    if ((ctx.r7.u32 & 0xFF) != 0)
        steps -= steps % 2;
    if (value == 0)
        return float(ctx.f1.f64);
    if (!(value < steps))
        return float(ctx.f2.f64);
    double high = double(value) * ctx.f2.f64;
    double sum = double(int32_t(uint32_t(steps) - uint32_t(value))) * ctx.f1.f64 + high;
    return float(sum / double(steps));
})

// short_to_real_scaled(r3 pointer to s16) -> f1: the s16 times a scale
// constant set on first use (the original runs until it is set) (name
// unconfirmed).
H3_REPLACE_FLOAT(820E6368, short_to_real_scaled, {
    if ((objects::Load32(kShortScaleFlags) & 1) == 0)
        return std::nullopt;
    double scale = Real(kShortScale);
    double value = double(float(double(objects::LoadS16(ctx.r3.u32))));
    return float(value * scale);
})

// function_interpolate_linear(r3 owner, f1 t) -> f1: lerp between the
// reals at +4 / +8 of the owner's +12 definition, t clamped to [0, 1]
// when its flags byte (+1) has bit 2; f1 unchanged when byte +2 is set
// (name unconfirmed).
H3_REPLACE_FLOAT(820EAA18, function_interpolate_linear, {
    uint32_t definition = objects::Load32(ctx.r3.u32 + 12);
    double t = ctx.f1.f64;
    if (objects::Load8(definition + 2) != 0)
        return float(t);
    double low = Real(definition + 4), high = Real(definition + 8);
    if ((objects::Load8(definition + 1) & 4) != 0)
    {
        double zero = Real(kRealZero), one = Real(kRealOne);
        t = t > zero ? (t >= one ? one : t) : zero;
    }
    double range = Single(high - low);
    double result = Single(range * t + low);
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// real_argb_color_to_pixel32(r3 color a r g b) -> each component times
// 255 truncated (fctiwz) and packed a r g b, shifted 8 bits each, as
// 32-bit words (out-of-range values spill as the original's do) (name
// unconfirmed).
H3_REPLACE_INT(8218B4D0, real_argb_color_to_pixel32, {
    uint32_t color = ctx.r3.u32;
    double scale = Real(kReal255);
    uint32_t result = 0;
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t component = uint32_t(objects::TruncateToInt32(Single(Real(color + i * 4) * scale)));
        result = i == 0 ? component : (result << 8) | component;
    }
    return result;
})

// real_quantize(f1 value, f2 low, f3 high, r6 bits, r7 exact midpoint, r8
// exact endpoints) -> the step of (2^bits - 1) steps (one fewer, even,
// with r7) nearest the value: (value - low) / ((high - low) / steps) +
// 0.5 truncated. With r8, a value off low never quantizes to 0 and one
// off high never to the last step (real_dequantize's inverse; name
// unconfirmed).
H3_REPLACE_INT(820A2B80, real_quantize, {
    // lis -32254 + 11712: 0.5.
    constexpr uint32_t kRealHalf = 0x82022DC0;
    int32_t steps = int32_t(objects::ShiftBit(ctx.r6.u32 & 0x3F) - 1);
    if ((ctx.r7.u32 & 0xFF) != 0)
        steps -= steps % 2;
    double value = ctx.f1.f64, low = ctx.f2.f64, high = ctx.f3.f64;
    double range = Single(high - low);
    double offset = Single(value - low);
    double count = Single(double(int64_t(steps)));
    double step = Single(range / count);
    double scaled = Single(offset / step);
    scaled = Single(scaled + Real(kRealHalf));
    int32_t result = objects::TruncateToInt32(scaled);
    if ((ctx.r8.u32 & 0xFF) == 0)
        return uint32_t(result);
    if (result == 0 && !(value == low))
        return 1;
    if (result != steps || value == high)
        return uint32_t(result);
    return uint32_t(result - 1);
})

// Batch 16: function evaluators over byte tables and point lists, a
// clamped inverse interpolation, pixel unpacking and a CRT double test.
namespace
{
    // fctidz / fctid as the recompiled code does them (truncating /
    // rounding in the host's mode; LLONG_MAX above the range, LLONG_MIN
    // below it and for NaN).
    int64_t TruncateToInt64(double value)
    {
        return value > double(LLONG_MAX) ? LLONG_MAX : simde_mm_cvttsd_si64(simde_mm_load_sd(&value));
    }
    int64_t RoundToInt64(double value)
    {
        return value > double(LLONG_MAX) ? LLONG_MAX : simde_mm_cvtsd_si64(simde_mm_load_sd(&value));
    }
    // fctiwz (cvttsd: INT_MIN below the range and for NaN).
    int32_t TruncateToInt32(double value)
    {
        return value > double(INT_MAX) ? INT_MAX : simde_mm_cvttsd_si32(simde_mm_load_sd(&value));
    }

    // lis -32253 - 28012 (= lis -32252 + ...): 1/255.
    constexpr uint32_t kRealOver255 = 0x82039294;
    // lis -32254 + 11028: 0.75; lis -32253 + 15296: 0.25; 0x82022DC0 0.5.
    constexpr uint32_t kRealThreeQuarters = 0x82022B14;
    constexpr uint32_t kRealQuarter = 0x82033BC0;
    constexpr uint32_t kRealOneHalf = 0x82022DC0;

    // A table byte as the code converts it (std, lfd, fcfid, frsp) times
    // 1/255.
    double TableReal(uint32_t address) { return Single(Single(double(objects::Load8(address))) * Real(kRealOver255)); }
}

// periodic_function_evaluate(r3 s16 function, f1 t) -> f1: 1.0 for
// function 0, else the function's 1024-byte table (0x827460B8 + function
// * 1024) sampled at t * (1024 / 28) (0x82000A64), linearly interpolated
// between neighbouring bytes / 255; functions 6 and 7 wrap from high to
// low through 1 (name unconfirmed).
H3_REPLACE_FLOAT(821169F0, periodic_function_evaluate, {
    // lis -32256 + 2660; lis -32140 + 24760.
    constexpr uint32_t kScale = 0x82000A64;
    constexpr uint32_t kTables = 0x827460B8;
    int32_t function = int16_t(ctx.r3.u16);
    double one = Real(kRealOne);
    if (function == 0)
        return float(one);
    double scaled = Single(ctx.f1.f64 * Real(kScale));
    uint32_t table = (uint32_t(function) << 10) + kTables;
    uint8_t low = uint8_t(function);
    bool wraps = (((low & 0x20) != 0 ? 0u : (1u << (low & 0x3F))) & 0xC0) != 0;
    double fraction = Single(scaled - double(TruncateToInt64(scaled)));
    double whole = Single(scaled - fraction);
    int32_t index = TruncateToInt32(Single(whole + Real(kRealOneHalf)));
    uint32_t i0 = uint32_t(index) & 0x3FF, i1 = (i0 + 1) & 0x3FF;
    double a = TableReal(table + i0), b = TableReal(table + i1);
    double result;
    if (!wraps)
    {
        double rest = Single(one - fraction);
        result = Single(rest * a + Single(b * fraction));
    }
    else
    {
        if (a > Real(kRealThreeQuarters) && b < Real(kRealQuarter))
            b = Single(b + one);
        double rest = Single(one - fraction);
        result = Single(rest * a + Single(b * fraction));
        if (result > one)
            result = Single(result - one);
    }
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// transition_function_evaluate(r3 s16 function, f1 t) -> f1: t clamped to
// [0, 1]; for function 0 that, else the function's 1024-byte table
// (0x827490B8 + function * 1024) at t * 1023 (index rounded from t * 1023
// - 0.1), linearly interpolated between bytes / 255 and clamped to
// [0, 1] (NaN -> 0) (name unconfirmed).
H3_REPLACE_FLOAT(8209B150, transition_function_evaluate, {
    // lis -32256 + 2716: 1023.0; 0x82022DC0 - 4: 0.1; lis -32139 - 28488.
    constexpr uint32_t kScale = 0x82000A9C;
    constexpr uint32_t kBias = 0x82022DBC;
    constexpr uint32_t kTables = 0x827490B8;
    double zero = Real(kRealZero), one = Real(kRealOne);
    double t = ctx.f1.f64;
    if (t < zero)
        t = zero;
    else if (t > one)
        t = one;
    int32_t function = int16_t(ctx.r3.u16);
    if (function == 0)
    {
        // f1 = the clamped input as a double: only a float-exact one fits.
        if (std::isnan(t) || double(float(t)) != t)
            return std::nullopt;
        return float(t);
    }
    uint32_t table = (uint32_t(function) << 10) + kTables;
    double scaled = Single(t * Real(kScale));
    double biased = Single(Single(scaled - Real(kBias)) + Real(kRealOneHalf));
    int32_t index = int16_t(uint16_t(TruncateToInt32(biased)));
    double fraction = Single(scaled - double(TruncateToInt64(scaled)));
    double value;
    if (index == 1023)
        value = TableReal(table + 1023);
    else
    {
        uint32_t at = uint32_t(index) + table;
        double rest = Single(one - fraction);
        double a = TableReal(at), b = TableReal(at + 1);
        value = Single(a * rest + Single(b * fraction));
    }
    if (!(value > zero))
        return float(zero);
    if (!(value < one))
        return float(one);
    return float(value);
})

namespace
{
    // real_inverse_interpolate_clamped's body (sub_820F9318), shared with
    // 82205B58.
    double InverseInterpolateClamped(double a, double b, double x, uint32_t flag)
    {
        // 0x820221FC + 10000: 1e-4.
        constexpr uint32_t kEpsilon = 0x8202490C;
        double one = Real(kRealOne), zero = Real(kRealZero);
        double difference = std::fabs(Single(a - b));
        if (difference < Real(kEpsilon))
        {
            uint32_t below = x < a ? 1u : 0u;
            return below != (flag & 0xFF) ? one : zero;
        }
        double t = Single(Single(x - a) / Single(b - a));
        if (!(t > zero))
            return zero;
        if (!(t < one))
            return one;
        return t;
    }
}

// real_inverse_interpolate_clamped(f1 a, f2 b, f3 x, r6 flag) -> f1:
// (x - a) / (b - a) clamped to [0, 1]; when |a - b| < 1e-4, 1 if (x < a)
// differs from the flag byte, else 0 (name unconfirmed).
H3_REPLACE_FLOAT(820F9318, real_inverse_interpolate_clamped, {
    return float(InverseInterpolateClamped(ctx.f1.f64, ctx.f2.f64, ctx.f3.f64, ctx.r6.u32));
})

// real_inverse_interpolate_scaled(f1 a, f2 b, f3 c) -> f1: t =
// real_inverse_interpolate_clamped(b, a, c, 0), times max(a, 1e-4) /
// (a if a > max(c, 1e-4), else max(c, 1e-4)) in singles (fdivs, fmuls)
// (name unconfirmed).
H3_REPLACE_FLOAT(82205B58, real_inverse_interpolate_scaled, {
    // lis -32254 + 18700: 1e-4.
    constexpr uint32_t kEpsilon = 0x8202490C;
    double a = ctx.f1.f64, b = ctx.f2.f64, c = ctx.f3.f64;
    double t = InverseInterpolateClamped(b, a, c, 0);
    double epsilon = Real(kEpsilon);
    double numerator = a > epsilon ? a : epsilon;
    double floor = c > epsilon ? c : epsilon;
    double ratio;
    if (a > floor)
        ratio = Single(numerator / a);
    else if (c > epsilon)
        ratio = Single(numerator / c);
    else
        ratio = Single(numerator / epsilon);
    double result = Single(ratio * t);
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// piecewise_linear_function_evaluate(r3 {points (x, y), count}, f1 scale,
// f2 value) -> f1: at x = value / scale, the line between the point before
// the first one past x (from index 1) and that point; past the last one,
// the last y (name unconfirmed).
H3_REPLACE_FLOAT(8213C238, piecewise_linear_function_evaluate, {
    constexpr uint32_t kMaxPoints = 1u << 16;
    uint32_t list = ctx.r3.u32;
    double x = Single(ctx.f2.f64 / ctx.f1.f64);
    uint32_t count = objects::Load32(list + 4);
    uint32_t points = objects::Load32(list + 0);
    uint32_t i = 1;
    for (; i < count; i++)
    {
        if (i > kMaxPoints)
            return std::nullopt;
        if (Real(points + i * 8) > x)
            break;
    }
    double result;
    if (!(i < count))
        result = Real((count << 3) + points - 4);
    else
    {
        uint32_t at = (i << 3) + points;
        double x0 = Real(at - 8), y0 = Real(at - 4);
        double offset = Single(x - x0);
        double dx = Single(Real(at + 0) - x0);
        double dy = Single(Real(at + 4) - y0);
        double slope = Single(dy / dx);
        result = Single(slope * offset + y0);
    }
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// pixel32_to_real_rgba_color(r3 pixel a r g b, r4 out): out = (r, g, b,
// a) / 255 (name unconfirmed).
H3_REPLACE_STORES(8249F130, pixel32_to_real_rgba_color, {
    uint32_t pixel = ctx.r3.u32, out = ctx.r4.u32;
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 16);
    double scale = Real(kRealOver255);
    auto component = [&](uint32_t shift) { return Single(Single(double((pixel >> shift) & 0xFF)) * scale); };
    stores.Store32(out + 4, objects::SingleBits(component(8)));
    stores.Store32(out + 0, objects::SingleBits(component(16)));
    stores.Store32(out + 8, objects::SingleBits(component(0)));
    stores.Store32(out + 12, objects::SingleBits(component(24)));
    return ctx.r3.u32;
})

// double_integer_parity(f1 value) -> 0 when the double is not an integer
// (or is denormal / infinite / NaN), 2 for an even integer, 1 for an odd
// one (a pow helper; the CRT's name unknown). The original stores f1 at
// its caller's r1 + 16 (recorded) (name unconfirmed).
H3_REPLACE_STORES(82099190, double_integer_parity, {
    // lis -32256 + 3296: 0.5 (double).
    constexpr uint32_t kDoubleHalf = 0x82000CE0;
    uint64_t bits = ctx.f1.u64;
    stores.Store64(ctx.r1.u32 + 16, bits);
    double value = ctx.f1.f64;
    uint32_t high = uint32_t(bits >> 32), low = uint32_t(bits);
    if (((high >> 16) & 0x7FF0) == 0 && ((high & 0xFFFFF) != 0 || low != 0))
        return 0;
    if (!(double(RoundToInt64(value)) == value))
        return 0;
    uint64_t halfBits = uint64_t(objects::Load32(kDoubleHalf)) << 32 | objects::Load32(kDoubleHalf + 4);
    double half;
    std::memcpy(&half, &halfBits, sizeof(half));
    double halved = value * half;
    return double(RoundToInt64(halved)) == halved ? 2u : 1u;
})

// ---------------------------------------------------------------------------
// Batch 17: a real clamped to -64 .. 0, passed and returned as bits.

// real_clamp_minus_64_to_0(r3 real bits) -> r3: the real clamped to -64.0
// (0x8203AA58) .. 0.0 as bits: r3 itself strictly inside, 0.0 (0) at or
// above 0, -64.0 (0xC2800000) at or below -64 and for NaN. The original
// moves r3 to f0 through its caller's r1 + 20 (recorded) (name
// unconfirmed; likely a sound gain in decibels).
H3_REPLACE_STORES(820F9790, real_clamp_minus_64_to_0, {
    // lis -32252 - 21928.
    constexpr uint32_t kRealMinus64 = 0x8203AA58;
    uint32_t bits = ctx.r3.u32;
    stores.Store32(ctx.r1.u32 + 20, bits);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    double x = double(value);
    if (!(x > Real(kRealMinus64)))
        return 0xC2800000u;  // lis r3,-15744
    if (!(x < Real(kRealZero)))
        return 0u;
    return bits;
})
