// Callers of the piecewise-linear function / vector leaves (docs/
// ROADMAP.md 6.4 simulation; addresses 8213B-8213C): a definition's
// curves evaluated into a state's outputs and weight table, and a pair
// of projected ratios, decompiled as H3_REPLACE_STORES (replace.h). The
// leaves are verified frameless natives inlined as their natives compute
// them: piecewise_linear_function_evaluate 8213C238
// (real_conversions.cpp: x = value / scale, the line through the first
// point past x from index 1, the last y past the end), vector3d_subtract
// 8213BE28 (real_math.cpp) and dot_product3d 8213D010 (real_vectors.cpp).
// A curve the caller builds in its frame (two points) is read back
// through a StoreOverlay. Float steps follow the listings one
// single-precision rounding at a time; NaN rules as the inlined natives
// (8213C238 declines a NaN result, only) and Batch 30's decline-any-NaN
// for the arithmetic here; declines in flush mode (ppc::FlushModeOn).
// Frames (saved registers, LR, back chain, frame vectors) are recorded.
// Names are guesses ("name unconfirmed").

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

    // lis -32256 (0x82000000) + 3080 = 0x82000C08 (0.75), + 2812 =
    // 0x82000AFC (1.0), + 2808 = 0x82000AF8 (0.0), + 2772 = 0x82000AD4
    // (6.2831855, a "no value" marker), + 2744 = 0x82000AB8 (2^-23).
    constexpr uint32_t kRealThreeQuarters = 0x82000C08;
    constexpr uint32_t kRealOne = 0x82000AFC;
    constexpr uint32_t kRealZero = 0x82000AF8;
    constexpr uint32_t kRealTwoPi = 0x82000AD4;
    constexpr uint32_t kRealEpsilon = 0x82000AB8;

    // Longest point list / table loop followed (stale counts decline).
    constexpr uint32_t kMaxSteps = 0x10000;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // piecewise_linear_function_evaluate (8213C238) as its native computes
    // it, reading through memory: nullopt for a NaN result or a runaway
    // count.
    std::optional<double> Evaluate(const StoreOverlay& memory, uint32_t list, double scale, double value)
    {
        double x = Single(value / scale);
        uint32_t count = memory.Load32(list + 4);
        uint32_t points = memory.Load32(list + 0);
        uint32_t i = 1;
        for (; i < count; i++)
        {
            if (i > kMaxSteps)
                return std::nullopt;
            if (Real(memory, points + i * 8) > x)
                break;
        }
        double result;
        if (!(i < count))
            result = Real(memory, (count << 3) + points - 4);
        else
        {
            uint32_t at = (i << 3) + points;
            double x0 = Real(memory, at - 8), y0 = Real(memory, at - 4);
            double offset = Single(x - x0);
            double dx = Single(Real(memory, at + 0) - x0);
            double dy = Single(Real(memory, at + 4) - y0);
            double slope = Single(dy / dx);
            result = Single(slope * offset + y0);
        }
        if (std::isnan(result))
            return std::nullopt;
        return result;
    }
}

// function_curves_evaluate(r3 owner, r4 definition, r5 flags, r6 state) ->
// what r3 last held (the owner, a curve pointer or frame +80): for flag
// bits 0x4 / 0x8 / 0x10 the definition's curve +80 / +84 / +88 (or, when
// 0, a two-point curve built at frame +80: points at +96 = (0, 1) / (0,
// 0.75) / (0, 1) and (1, 0.75) / (1, 0.75) / (1, 0), count 2) at state
// +36 / definition +92 -> state +16 / +20 / +24. Bit 0x1: w = curve +72,
// else 1 / +36 when +36 > 1.0 (`ble`), else 1.0. A definition count (+60)
// of 1: table [0] = w, rows 1 .. state +12 of column 0 (stride +8) =
// 0.0, then the owner's +8 column = curve +76 (or that 1 / +36). Other
// counts: per column, rows zeroed and [column] = w unless the reals
// +68 [column] are 6.2831855 (`beq`), where an owner +8 not NONE stops;
// from that column, [owner +8 x stride + column] = the +76 value, and
// later columns are zeroed with [column] = w or (6.2831855) the +76 value
// at the owner's row. LR, r31 and the 128-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(8213BE80, function_curves_evaluate, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t owner = ctx.r3.u32, definition = ctx.r4.u32, flags = ctx.r5.u32, state = ctx.r6.u32;
    uint32_t sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t r3 = owner;
    uint32_t zeroBits = objects::FloatRegisterBits(objects::Load32(kRealZero));
    uint32_t oneBits = objects::FloatRegisterBits(objects::Load32(kRealOne));
    uint32_t threeQuartersBits = objects::FloatRegisterBits(objects::Load32(kRealThreeQuarters));
    double one = double(objects::LoadFloat(kRealOne));
    auto evaluate = [&](uint32_t list) { return Evaluate(memory, list, Real(memory, definition + 92), Real(memory, state + 36)); };

    // Flag curves: the definition's, else a two-point default in the frame.
    struct Curve
    {
        uint32_t bit, offset, out, y0, y1, last;
    };
    const Curve curves[] = { { 0x4, 80, 16, oneBits, oneBits, threeQuartersBits },
        { 0x8, 84, 20, threeQuartersBits, oneBits, threeQuartersBits }, { 0x10, 88, 24, oneBits, oneBits, zeroBits } };
    for (const Curve& curve : curves)
    {
        if ((flags & curve.bit) == 0)
            continue;
        r3 = memory.Load32(definition + curve.offset);
        if (r3 == 0)
        {
            memory.Store32(frame + 96, zeroBits);
            memory.Store32(frame + 100, curve.y0);
            memory.Store32(frame + 104, curve.y1);
            memory.Store32(frame + 84, 2);
            memory.Store32(frame + 108, curve.last);
            memory.Store32(frame + 80, frame + 96);
            r3 = frame + 80;
        }
        std::optional<double> value = evaluate(r3);
        if (!value)
            return std::nullopt;
        memory.Store32(state + curve.out, SingleBits(*value));
    }
    if ((flags & 1) == 0)
        return r3;

    // 1 / +36 above 1.0, else 1.0 (NaN too).
    auto inverseValue = [&]() -> uint32_t {
        double value = Real(memory, state + 36);
        if (value > one)
            return SingleBits(Single(one / value));
        return oneBits;
    };
    // The +76 curve's value, else inverseValue.
    auto ownerValue = [&]() -> std::optional<uint32_t> {
        r3 = memory.Load32(definition + 76);
        if (r3 == 0)
            return inverseValue();
        std::optional<double> value = evaluate(r3);
        if (!value)
            return std::nullopt;
        return SingleBits(*value);
    };
    auto table = [&](uint32_t index) { return memory.Load32(state + 0) + (index << 2); };
    auto zeroColumn = [&](uint32_t column) -> bool {
        for (uint32_t row = 0; row < memory.Load32(state + 12); row++)
        {
            if (row > kMaxSteps)
                return false;
            memory.Store32(table(memory.Load32(state + 8) * row + column), zeroBits);
        }
        return true;
    };

    uint32_t weight;
    r3 = memory.Load32(definition + 72);
    if (r3 != 0)
    {
        std::optional<double> value = evaluate(r3);
        if (!value)
            return std::nullopt;
        weight = SingleBits(*value);
    }
    else
        weight = inverseValue();

    uint32_t count = memory.Load32(definition + 60);
    if (count == 1)
    {
        memory.Store32(memory.Load32(state + 0), weight);
        for (uint32_t row = 1; row < memory.Load32(state + 12); row++)
        {
            if (row > kMaxSteps)
                return std::nullopt;
            memory.Store32(table(memory.Load32(state + 8) * row), zeroBits);
        }
        uint32_t column = memory.Load32(owner + 8);
        if (column == 0xFFFFFFFF)
            return r3;
        std::optional<uint32_t> value = ownerValue();
        if (!value)
            return std::nullopt;
        memory.Store32(table(column), *value);
        return r3;
    }

    double marker = double(objects::LoadFloat(kRealTwoPi));
    uint32_t column = 0;
    if (count != 0)
    {
        for (;; column++)
        {
            if (column > kMaxSteps)
                return std::nullopt;
            if (!zeroColumn(column))
                return std::nullopt;
            double real = Real(memory, memory.Load32(definition + 68) + (column << 2));
            if (!(real == marker))
                memory.Store32(memory.Load32(state + 0) + (column << 2), weight);
            else if (memory.Load32(owner + 8) != 0xFFFFFFFF)
                break;
            if (!(column + 1 < memory.Load32(definition + 60)))
            {
                column++;
                break;
            }
        }
    }
    if (!(column < memory.Load32(definition + 60)))
        return r3;
    std::optional<uint32_t> value = ownerValue();
    if (!value)
        return std::nullopt;
    auto ownerSlot = [&](uint32_t at) { return table(memory.Load32(state + 8) * memory.Load32(owner + 8) + at); };
    memory.Store32(ownerSlot(column), *value);
    for (uint32_t next = column + 1; next < memory.Load32(definition + 60); next++)
    {
        if (next > kMaxSteps)
            return std::nullopt;
        if (!zeroColumn(next))
            return std::nullopt;
        double real = Real(memory, memory.Load32(definition + 68) + (next << 2));
        if (!(real == marker))
            memory.Store32(memory.Load32(state + 0) + (next << 2), weight);
        else
            memory.Store32(ownerSlot(next), *value);
    }
    return r3;
})

// function_state_project_ratios(r3 limits, r4 a, r5 b, r6 state) -> r3
// or frame +80: state +36 above 2^-23 (`ble`: NaN skips) -> d = a +24 - b
// +28 (vector3d_subtract 8213BE28 into frame +80), s = d . a +36 / +36, t
// = d . b +40 / +36 (dot_product3d 8213D010); u = b +96 s, v = b +96 t,
// each clamped to [-limits +16, limits +16] (`ble` / `bge` / `bgt` / `bge`
// as listed); +28 = (limits +12 - u) / (limits +12 - v), +44 = s, +40 =
// t. Else +28 = 1.0, +44 / +40 = 0.0. __savegprlr_28, f31 at -48 and
// the 144-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(8213CF20, function_state_project_ratios, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t limits = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, state = ctx.r6.u32;
    uint32_t sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    cseries::StoreRegister(memory, sp - 40, ctx.r28.u64);
    cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 48, ctx.f31.u64);
    memory.Store32(frame, sp);
    bool nan = false;
    auto check = [&](double value) {
        if (std::isnan(value))
            nan = true;
        return value;
    };
    auto L = [&](uint32_t address) { return check(Real(memory, address)); };
    auto S = [&](double value) { return check(Single(value)); };
    double ratio = double(objects::LoadFloat(kRealOne));
    double s = double(objects::LoadFloat(kRealZero));
    double t = s;
    double value = Real(memory, state + 36);
    uint32_t result = limits;
    if (value > double(objects::LoadFloat(kRealEpsilon)))
    {
        uint32_t d = frame + 80;
        for (uint32_t o = 0; o < 12; o += 4)
        {
            double bv = L(b + 28 + o), av = L(a + 24 + o);
            memory.Store32(d + o, SingleBits(S(av - bv)));
        }
        auto dot = [&](uint32_t u, uint32_t v) {
            double f0 = S(L(u + 4) * L(v + 4));
            f0 = S(L(u + 8) * L(v + 8) + f0);
            return S(L(u + 0) * L(v + 0) + f0);
        };
        double dotA = dot(d, a + 36);
        s = S(dotA / L(state + 36));
        double dotB = dot(d, b + 40);
        t = S(dotB / L(state + 36));
        double scale = L(b + 96);
        double u = S(scale * s);
        double limit = L(limits + 16);
        double v = S(scale * t);
        if (u > limit)
            u = limit;
        else if (u < ppc::Neg(limit))
            u = ppc::Neg(limit);
        if (v > limit)
            v = limit;
        else if (v < ppc::Neg(limit))
            v = ppc::Neg(limit);
        double top = L(limits + 12);
        ratio = S(S(top - u) / S(top - v));
        if (nan)
            return std::nullopt;
        result = frame + 80;
    }
    memory.Store32(state + 28, SingleBits(ratio));
    memory.Store32(state + 44, SingleBits(s));
    memory.Store32(state + 40, SingleBits(t));
    return result;
})
