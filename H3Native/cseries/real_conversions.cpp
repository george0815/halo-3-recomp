// Turning numbers into other kinds of numbers: floats into few bits and back, colours, and the curves that tags
// use for lights and effects (docs/ROADMAP.md 6.2).
//
// The results have to match the console to the last digit, so every step goes through Single(), which rounds to a
// float. H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kReal255 = 0x82000A2C;  // 255.0
    constexpr uint32_t kShortScaleFlags = 0x827C88A4;  // whether that factor is worked out
    constexpr uint32_t kShortScale = 0x827C8888;  // a factor, worked out the first time

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
}

// Turns a small whole number from a network message or film back into a float (see real_quantize).
//   In:  r3 the whole number; f1 lowest and f2 highest value; r6 how many bits it was sent in; r7 whether the
//        exact middle must be possible
//   Out: f1 the float
// (name unconfirmed)
H3_REPLACE_FLOAT(820A31C8, real_dequantize, {
    int32_t value = ctx.r3.s32;
    // With n bits there are 2 to the power n numbers, so one less than that many steps between them
    int32_t steps = int32_t(objects::ShiftBit(ctx.r6.u32) - 1);
    // Take one step off if needed, so the number of steps is even and the middle is exactly one of them
    if ((ctx.r7.u32 & 0xFF) != 0)
        steps -= steps % 2;
    // The two ends are given back exactly, without any rounding
    if (value == 0)
        return float(ctx.f1.f64);
    if (!(value < steps))
        return float(ctx.f2.f64);
    // Mix the two ends: the further along, the more of the highest and the less of the lowest
    double high = double(value) * ctx.f2.f64;
    double sum = double(int32_t(uint32_t(steps) - uint32_t(value))) * ctx.f1.f64 + high;
    return float(sum / double(steps));
})

// Turns a 16-bit whole number into a float with a fixed scale.
//   In:  r3 address of the number
//   Out: f1 the float
// (name unconfirmed)
H3_REPLACE_FLOAT(820E6368, short_to_real_scaled, {
    // The scale is set the first time it is needed. The original function does that
    if ((objects::Load32(kShortScaleFlags) & 1) == 0)
        return std::nullopt;
    double scale = Real(kShortScale);
    // Turn it into a float first, then multiply, with a rounding after each as in the original
    double value = double(float(double(objects::LoadS16(ctx.r3.u32))));
    return float(value * scale);
})

// Goes in a straight line from one value to another: the simplest of the tags' "functions".
//   In:  r3 owner {+12 the function {+1 flags, +2 not linear, +4 from, +8 to}}; f1 how far, 0 to 1
//   Out: f1 the value; f1 unchanged for a function that isn't linear
// (name unconfirmed)
H3_REPLACE_FLOAT(820EAA18, function_interpolate_linear, {
    uint32_t definition = objects::Load32(ctx.r3.u32 + 12);
    double t = ctx.f1.f64;
    // Another kind of function: give f1 back as it is
    if (objects::Load8(definition + 2) != 0)
        return float(t);
    // The value at 0 and the value at 1
    double low = Real(definition + 4), high = Real(definition + 8);
    // Flag bit 2: don't go past either end
    if ((objects::Load8(definition + 1) & 4) != 0)
    {
        double zero = Real(kRealZero), one = Real(kRealOne);
        t = t > zero ? (t >= one ? one : t) : zero;
    }
    // From the first value, go `t` of the way to the second
    double range = Single(high - low);
    double result = Single(range * t + low);
    // Not a number: let the original function handle it
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// Turns a colour from four floats (0 to 1) into four bytes (0 to 255) in one word.
//   In:  r3 {alpha, red, green, blue}
//   Out: r3 = the colour, alpha in the top byte
// (name unconfirmed)
H3_REPLACE_INT(8218B4D0, real_argb_color_to_pixel32, {
    uint32_t color = ctx.r3.u32;
    double scale = Real(kReal255);
    uint32_t result = 0;
    for (uint32_t i = 0; i < 4; i++)
    {
        // Times 255, dropping what comes after the point
        uint32_t component = uint32_t(objects::TruncateToInt32(Single(Real(color + i * 4) * scale)));
        // Push the colours so far up by one byte and put this one at the bottom
        result = i == 0 ? component : (result << 8) | component;
    }
    return result;
})

// Turns a float into a small whole number, to send it in only a few bits. Some precision is lost.
// The range from lowest to highest is cut into equal steps, and the answer is the nearest one.
//   In:  f1 the float; f2 lowest and f3 highest value; r6 how many bits; r7 whether the exact middle must be
//        possible; r8 whether only the exact lowest and highest may become the first and last step
//   Out: r3 = the step
// (name unconfirmed)
H3_REPLACE_INT(820A2B80, real_quantize, {
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    // With n bits there are 2 to the power n numbers, so one less than that many steps between them
    int32_t steps = int32_t(objects::ShiftBit(ctx.r6.u32 & 0x3F) - 1);
    // Take one step off if needed, so the number of steps is even and the middle is exactly one of them
    if ((ctx.r7.u32 & 0xFF) != 0)
        steps -= steps % 2;
    double value = ctx.f1.f64, low = ctx.f2.f64, high = ctx.f3.f64;
    // How large one step is, and how many of them fit between the lowest value and ours
    double range = Single(high - low);
    double offset = Single(value - low);
    double count = Single(double(int64_t(steps)));
    double step = Single(range / count);
    double scaled = Single(offset / step);
    // Adding a half before dropping what comes after the point gives the nearest step
    scaled = Single(scaled + Real(kRealHalf));
    int32_t result = objects::TruncateToInt32(scaled);
    // The caller doesn't mind if a value close to an end becomes that end
    if ((ctx.r8.u32 & 0xFF) == 0)
        return uint32_t(result);
    // Not exactly the lowest, so it may not become 0: use the first step instead
    if (result == 0 && !(value == low))
        return 1;
    // The same for the highest: one step back unless it is exactly that
    if (result != steps || value == high)
        return uint32_t(result);
    return uint32_t(result - 1);
})

namespace
{
    // From a real number to a whole one of 64 bits: cut off, or rounded. What is too large becomes the largest
    // one; what is too small, or no number (NaN), becomes the smallest one
    int64_t TruncateToInt64(double value)
    {
        // A number that is too large gives the largest there is, as on the console. The host's own instruction gives
        // the smallest for that, and is only right for the other cases
        return value > double(LLONG_MAX) ? LLONG_MAX : simde_mm_cvttsd_si64(simde_mm_load_sd(&value));
    }
    int64_t RoundToInt64(double value)
    {
        return value > double(LLONG_MAX) ? LLONG_MAX : simde_mm_cvtsd_si64(simde_mm_load_sd(&value));
    }
    // The same with 32 bits, cut off
    int32_t TruncateToInt32(double value)
    {
        return value > double(INT_MAX) ? INT_MAX : simde_mm_cvttsd_si32(simde_mm_load_sd(&value));
    }

    constexpr uint32_t kRealOver255 = 0x82039294;  // 1 / 255
    constexpr uint32_t kRealThreeQuarters = 0x82022B14;  // 0.75
    constexpr uint32_t kRealQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kRealOneHalf = 0x82022DC0;  // 0.5

    // A byte of the table, as a number from 0 to 1
    double TableReal(uint32_t address) { return Single(Single(double(objects::Load8(address))) * Real(kRealOver255)); }
}

// Gives the value of a function that repeats, such as a wave, a flicker or a slide. Lights and effects use them.
//   In:  r3 which function; 0 is always 1; f1 the time
//   Out: f1 the value, 0 to 1, from a table made beforehand
// (name unconfirmed)
H3_REPLACE_FLOAT(821169F0, periodic_function_evaluate, {
    constexpr uint32_t kScale = 0x82000A64;  // 36.57143
    constexpr uint32_t kTables = 0x827460B8;  // tables of waves, 1024 bytes for each
    int32_t function = int16_t(ctx.r3.u16);
    double one = Real(kRealOne);
    // Function 0 doesn't move
    if (function == 0)
        return float(one);
    // The table's 1024 places are for a time of 28
    double scaled = Single(ctx.f1.f64 * Real(kScale));
    // Each function has a table of 1024 bytes, one after the other (<< 10 is times 1024)
    uint32_t table = (uint32_t(function) << 10) + kTables;
    uint8_t low = uint8_t(function);
    // 0xC0 has bits 6 and 7 on: functions 6 and 7 rise slowly and then jump back to 0
    bool wraps = (((low & 0x20) != 0 ? 0u : (1u << (low & 0x3F))) & 0xC0) != 0;
    // Split the place into a whole number and what is left
    double fraction = Single(scaled - double(TruncateToInt64(scaled)));
    double whole = Single(scaled - fraction);
    int32_t index = TruncateToInt32(Single(whole + Real(kRealOneHalf)));
    // The two places in the table around it. & 0x3FF starts again after 1023, because the function repeats
    uint32_t i0 = uint32_t(index) & 0x3FF, i1 = (i0 + 1) & 0x3FF;
    double a = TableReal(table + i0), b = TableReal(table + i1);
    double result;
    // Mix the two by how close each is
    if (!wraps)
    {
        double rest = Single(one - fraction);
        result = Single(rest * a + Single(b * fraction));
    }
    else
    {
        // Between a high value and a low one, the function is just jumping back. Mixing those would give a wrong
        // value in the middle, so pretend that the second one is above 1, and take the 1 off again at the end
        if (a > Real(kRealThreeQuarters) && b < Real(kRealQuarter))
            b = Single(b + one);
        double rest = Single(one - fraction);
        result = Single(rest * a + Single(b * fraction));
        if (result > one)
            result = Single(result - one);
    }
    // Not a number: let the original function handle it
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// Gives how far along a change is, for changes that start or end slowly instead of going in a straight line.
//   In:  r3 which kind; 0 is the straight line; f1 how far in time, 0 to 1
//   Out: f1 how far the change is, 0 to 1, from a table made beforehand
// (name unconfirmed)
H3_REPLACE_FLOAT(8209B150, transition_function_evaluate, {
    constexpr uint32_t kScale = 0x82000A9C;  // 1023.0
    constexpr uint32_t kBias = 0x82022DBC;  // 0.1
    constexpr uint32_t kTables = 0x827490B8;  // tables of ways to go from 0 to 1, 1024 bytes for each
    double zero = Real(kRealZero), one = Real(kRealOne);
    double t = ctx.f1.f64;
    // Keep the time between 0 and 1
    if (t < zero)
        t = zero;
    else if (t > one)
        t = one;
    // Kind 0 is the straight line: the answer is the time itself
    int32_t function = int16_t(ctx.r3.u16);
    if (function == 0)
    {
        // f1 = the clamped input as a double: only a float-exact one fits.
        if (std::isnan(t) || double(float(t)) != t)
            return std::nullopt;
        return float(t);
    }
    // Each kind has a table of 1024 bytes, one after the other (<< 10 is times 1024)
    uint32_t table = (uint32_t(function) << 10) + kTables;
    // Where in the table that is. The original finds the place by taking off 0.1, adding 0.5 and dropping what comes
    // after the point
    double scaled = Single(t * Real(kScale));
    double biased = Single(Single(scaled - Real(kBias)) + Real(kRealOneHalf));
    int32_t index = int16_t(uint16_t(TruncateToInt32(biased)));
    // How far it is to the next place
    double fraction = Single(scaled - double(TruncateToInt64(scaled)));
    double value;
    // The last place has no next one
    if (index == 1023)
        value = TableReal(table + 1023);
    else
    {
        uint32_t at = uint32_t(index) + table;
        // Mix the two places around it by how close each is
        double rest = Single(one - fraction);
        double a = TableReal(at), b = TableReal(at + 1);
        value = Single(a * rest + Single(b * fraction));
    }
    // Keep the answer between 0 and 1
    if (!(value > zero))
        return float(zero);
    if (!(value < one))
        return float(one);
    return float(value);
})

namespace
{
    // How far a number is on the way from a to b, from 0 to 1. (The code of real_inverse_interpolate_clamped)
    double InverseInterpolateClamped(double a, double b, double x, uint32_t flag)
    {
        // 0x820221FC + 10000: 1e-4.
        constexpr uint32_t kEpsilon = 0x8202490C;  // 0.0001
        double one = Real(kRealOne), zero = Real(kRealZero);
        // The two numbers are (nearly) the same, and dividing by their difference would go wrong. So only answer
        // which side the value is on: 0 or 1. The flag turns that around
        double difference = std::fabs(Single(a - b));
        if (difference < Real(kEpsilon))
        {
            uint32_t below = x < a ? 1u : 0u;
            return below != (flag & 0xFF) ? one : zero;
        }
        // How far the value is from the first, as a part of the whole way
        double t = Single(Single(x - a) / Single(b - a));
        // Not past either end
        if (!(t > zero))
            return zero;
        if (!(t < one))
            return one;
        return t;
    }
}

// Tells how far a value is on the way from one number to another: 0 at the first, 1 at the second.
//   In:  f1 the first number; f2 the second; f3 the value; r6 which way to answer when the two are equal
//   Out: f1 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(820F9318, real_inverse_interpolate_clamped, {
    return float(InverseInterpolateClamped(ctx.f1.f64, ctx.f2.f64, ctx.f3.f64, ctx.r6.u32));
})

// Like real_inverse_interpolate_clamped, made smaller by how much one number is of another.
//   In:  f1 the value; f2 where it gives 0; f3 where it gives 1
//   Out: f1 the result
// (name unconfirmed: what it is for isn't known)
H3_REPLACE_FLOAT(82205B58, real_inverse_interpolate_scaled, {
    constexpr uint32_t kEpsilon = 0x8202490C;  // 0.0001
    double a = ctx.f1.f64, b = ctx.f2.f64, c = ctx.f3.f64;
    // How far `a` is on the way from b to c
    double t = InverseInterpolateClamped(b, a, c, 0);
    double epsilon = Real(kEpsilon);
    // Never use less than 0.0001, so that nothing is divided by 0
    double numerator = a > epsilon ? a : epsilon;
    double floor = c > epsilon ? c : epsilon;
    double ratio;
    // Divide by whichever is larger, so the ratio is never above 1
    if (a > floor)
        ratio = Single(numerator / a);
    else if (c > epsilon)
        ratio = Single(numerator / c);
    else
        ratio = Single(numerator / epsilon);
    double result = Single(ratio * t);
    // Not a number: let the original function handle it
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// Gives the value of a curve made of points with straight lines between them.
//   In:  r3 {+0 the points {x, y}, +4 how many}; f1 what one unit of x is; f2 where
//   Out: f1 the height there; after the last point, that point's
// (name unconfirmed)
H3_REPLACE_FLOAT(8213C238, piecewise_linear_function_evaluate, {
    constexpr uint32_t kMaxPoints = 1u << 16;
    uint32_t list = ctx.r3.u32;
    // The place on the curve in the points' own unit
    double x = Single(ctx.f2.f64 / ctx.f1.f64);
    uint32_t count = objects::Load32(list + 4);
    uint32_t points = objects::Load32(list + 0);
    uint32_t i = 1;
    // Look for the first point past that place (each point is 8 bytes: x and y)
    for (; i < count; i++)
    {
        // More points than this can't be right: let the original function handle it
        if (i > kMaxPoints)
            return std::nullopt;
        if (Real(points + i * 8) > x)
            break;
    }
    double result;
    // Past all of them: use the last point's height
    if (!(i < count))
        result = Real((count << 3) + points - 4);
    else
    {
        uint32_t at = (i << 3) + points;
        // Between two points: how steep the line between them is, and how far along it we are
        double x0 = Real(at - 8), y0 = Real(at - 4);
        double offset = Single(x - x0);
        double dx = Single(Real(at + 0) - x0);
        double dy = Single(Real(at + 4) - y0);
        double slope = Single(dy / dx);
        result = Single(slope * offset + y0);
    }
    // Not a number: let the original function handle it
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// Turns a colour from four bytes (0 to 255 each) into four floats (0 to 1), with alpha last.
//   In:  r3 the colour, alpha in the top byte
//   Out: r4 {red, green, blue, alpha}; r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(8249F130, pixel32_to_real_rgba_color, {
    uint32_t pixel = ctx.r3.u32, out = ctx.r4.u32;
    // Only for the replay check: also compare the four floats with what the original leaves there
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 16);
    double scale = Real(kRealOver255);
    // Move one byte to the bottom, keep only that (0xFF), and multiply by 1/255 so that 255 becomes 1
    auto component = [&](uint32_t shift) { return Single(Single(double((pixel >> shift) & 0xFF)) * scale); };
    // The word has alpha at the top (24), then red (16), green (8) and blue (0)
    stores.Store32(out + 4, objects::SingleBits(component(8)));
    stores.Store32(out + 0, objects::SingleBits(component(16)));
    stores.Store32(out + 8, objects::SingleBits(component(0)));
    stores.Store32(out + 12, objects::SingleBits(component(24)));
    return ctx.r3.u32;
})

// Tells whether a number is whole, and even or odd. Raising a negative number to a power needs to know.
//   In:  f1 the number
//   Out: r3 = 0 when it isn't whole, 1 when it is odd, 2 when it is even
// (name unconfirmed)
H3_REPLACE_STORES(82099190, double_integer_parity, {
    constexpr uint32_t kDoubleHalf = 0x82000CE0;  // 0.5 (64 bits)
    uint64_t bits = ctx.f1.u64;
    // The original puts the number on the stack to look at its bits; the check compares that
    stores.Store64(ctx.r1.u32 + 16, bits);
    double value = ctx.f1.f64;
    uint32_t high = uint32_t(bits >> 32), low = uint32_t(bits);
    // The exponent bits are all 0 but the others aren't: a number far too small to be whole
    if (((high >> 16) & 0x7FF0) == 0 && ((high & 0xFFFFF) != 0 || low != 0))
        return 0;
    // Rounding it changes it, so it isn't whole
    if (!(double(RoundToInt64(value)) == value))
        return 0;
    // Half of an even number is whole as well; half of an odd one isn't
    uint64_t halfBits = uint64_t(objects::Load32(kDoubleHalf)) << 32 | objects::Load32(kDoubleHalf + 4);
    double half;
    std::memcpy(&half, &halfBits, sizeof(half));
    double halved = value * half;
    return double(RoundToInt64(halved)) == halved ? 2u : 1u;
})

// Keeps a number between -64 and 0. Probably a loudness in decibels: 0 is full, -64 is silence.
//   In:  r3 the float's raw bits
//   Out: r3 = the result's raw bits
// (name unconfirmed)
H3_REPLACE_STORES(820F9790, decibels_clamp, {
    constexpr uint32_t kRealMinus64 = 0x8203AA58;  // -64.0
    uint32_t bits = ctx.r3.u32;
    // The original puts the bits on the stack to look at them as a float; the check compares that
    stores.Store32(ctx.r1.u32 + 20, bits);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    double x = double(value);
    // -64 or lower, or not a number: the bits of -64.0
    if (!(x > Real(kRealMinus64)))
        return 0xC2800000u;
    // 0 or higher: the bits of 0.0
    if (!(x < Real(kRealZero)))
        return 0u;
    return bits;
})
