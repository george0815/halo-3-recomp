// Curves: a function that is given by a list of points, with straight lines between them. Used here for how loud a sound is
// on each loudspeaker, by how far away it is and from which direction it comes.
//
// These functions belong to a library for sound (XAudio's X3DAudio). It has its own constants, which is why 0 and 1 are at
// other addresses than elsewhere.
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

    constexpr uint32_t kRealThreeQuarters = 0x82000C08;  // 0.75
    constexpr uint32_t kRealOne = 0x82000AFC;  // 1.0
    constexpr uint32_t kRealZero = 0x82000AF8;  // 0.0
    constexpr uint32_t kRealTwoPi = 0x82000AD4;  // 2 pi, a full turn
    constexpr uint32_t kRealEpsilon = 0x82000AB8;  // 2^-23, about 0.0000001

    // More than this can't be right: then the original function handles it
    constexpr uint32_t kMaxSteps = 0x10000;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // Reads a curve made of straight pieces, at one place. (The code of piecewise_linear_function_evaluate.) No
    // value when it can't be right
    std::optional<double> Evaluate(const StoreOverlay& memory, uint32_t list, double scale, double value)
    {
        // The curve goes from 0 to 1; the value has its own scale
        double x = Single(value / scale);
        uint32_t count = memory.Load32(list + 4);
        uint32_t points = memory.Load32(list + 0);
        // Which is the first point after x?
        uint32_t i = 1;
        for (; i < count; i++)
        {
            if (i > kMaxSteps)
                return std::nullopt;
            if (Real(memory, points + i * 8) > x)
                break;
        }
        double result;
        // After the last one it stays as it is
        if (!(i < count))
            result = Real(memory, (count << 3) + points - 4);
        else
        {
            uint32_t at = (i << 3) + points;
            // Between two points: a straight line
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

// Works out what a sound's distance does: how loud it is on each loudspeaker, how muffled, and how much echo it
// has.
//   In:  r3 listener {+8 which loudspeaker is for low sounds, or NONE}; r4 source {+60 how many channels, +68 their
//        directions, +72 to +88 curves, +92 scale}; r5 what to work out, one bit each; r6 where to put it {+0
//        table, +8 and
//        +12 its size, +16 to +24 numbers, +36 distance}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8213BE80, x3daudio_calculate_distance_effects, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t owner = ctx.r3.u32, definition = ctx.r4.u32, flags = ctx.r5.u32, state = ctx.r6.u32;
    uint32_t sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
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
    // Three numbers with a curve each. Without its own curve there is a simple one: from the first number to the
    // last
    const Curve curves[] = { { 0x4, 80, 16, oneBits, oneBits, threeQuartersBits },
        { 0x8, 84, 20, threeQuartersBits, oneBits, threeQuartersBits }, { 0x10, 88, 24, oneBits, oneBits, zeroBits } };
    for (const Curve& curve : curves)
    {
        // This one isn't wanted
        if ((flags & curve.bit) == 0)
            continue;
        r3 = memory.Load32(definition + curve.offset);
        // The definition has no curve of its own: make a straight line on the stack, from y0 to y1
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
        // Work out where the curve is now, and note it
        std::optional<double> value = evaluate(r3);
        if (!value)
            return std::nullopt;
        memory.Store32(state + curve.out, SingleBits(*value));
    }
    // The table isn't wanted
    if ((flags & 1) == 0)
        return r3;

    // Without a curve: twice as far away is half as loud
    auto inverseValue = [&]() -> uint32_t {
        double value = Real(memory, state + 36);
        if (value > one)
            return SingleBits(Single(one / value));
        return oneBits;
    };
    // The +76 curve's value, else inverseValue.
    // Low sounds can have their own curve
    auto ownerValue = [&]() -> std::optional<uint32_t> {
        r3 = memory.Load32(definition + 76);
        if (r3 == 0)
            return inverseValue();
        std::optional<double> value = evaluate(r3);
        if (!value)
            return std::nullopt;
        return SingleBits(*value);
    };
    // A number in the table: one row for each loudspeaker, one column for each channel of the sound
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

    // How loud is it at this distance?
    uint32_t weight;
    r3 = memory.Load32(definition + 72);
    if (r3 != 0)
    {
        std::optional<double> value = evaluate(r3);
        if (!value)
            return std::nullopt;
        weight = SingleBits(*value);
    }
    // It has no curve of its own: use the usual one
    else
        weight = inverseValue();

    uint32_t count = memory.Load32(definition + 60);
    // One channel: it goes to the first loudspeaker (another function spreads it), and to the one for low sounds
    if (count == 1)
    {
        // The first loudspeaker gets the sound; all the others get silence
        memory.Store32(memory.Load32(state + 0), weight);
        for (uint32_t row = 1; row < memory.Load32(state + 12); row++)
        {
            if (row > kMaxSteps)
                return std::nullopt;
            memory.Store32(table(memory.Load32(state + 8) * row), zeroBits);
        }
        // Is there a loudspeaker for low sounds? Then it gets its own share
        uint32_t column = memory.Load32(owner + 8);
        if (column == 0xFFFFFFFF)
            return r3;
        std::optional<uint32_t> value = ownerValue();
        if (!value)
            return std::nullopt;
        memory.Store32(table(column), *value);
        return r3;
    }

    // Several channels. One of them can be meant for low sounds only: its direction is a full turn, which else
    // doesn't occur
    double marker = double(objects::LoadFloat(kRealTwoPi));
    uint32_t column = 0;
    if (count != 0)
    {
        // Go over all channels, until the one that is meant for low sounds
        for (;; column++)
        {
            if (column > kMaxSteps)
                return std::nullopt;
            if (!zeroColumn(column))
                return std::nullopt;
            double real = Real(memory, memory.Load32(definition + 68) + (column << 2));
            // A usual channel gets the volume; at the marked one we stop, if there is a loudspeaker for low sounds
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
    // There was no marked channel: done
    if (!(column < memory.Load32(definition + 60)))
        return r3;
    // From this channel on, mind the loudspeaker for low sounds
    std::optional<uint32_t> value = ownerValue();
    if (!value)
        return std::nullopt;
    auto ownerSlot = [&](uint32_t at) { return table(memory.Load32(state + 8) * memory.Load32(owner + 8) + at); };
    memory.Store32(ownerSlot(column), *value);
    // The same for all channels that are left
    for (uint32_t next = column + 1; next < memory.Load32(definition + 60); next++)
    {
        if (next > kMaxSteps)
            return std::nullopt;
        if (!zeroColumn(next))
            return std::nullopt;
        double real = Real(memory, memory.Load32(definition + 68) + (next << 2));
        // The usual ones get the volume, a marked one goes to the loudspeaker for low sounds
        if (!(real == marker))
            memory.Store32(memory.Load32(state + 0) + (next << 2), weight);
        else
            memory.Store32(ownerSlot(next), *value);
    }
    return r3;
})

// Works out how a sound's pitch changes because it or the listener moves (the Doppler effect).
//   In:  r3 {+12 speed of sound, +16 greatest speed}; r4 listener {+24 position, +36 velocity}; r5 source {+28
//        position, +40 velocity, +96 how strong}; r6 where to put it {+28 factor, +36 distance, +40 and +44 the
//        speeds}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8213CF20, x3daudio_calculate_doppler, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t limits = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, state = ctx.r6.u32;
    uint32_t sp = ctx.r1.u32, frame = sp - 144;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    cseries::StoreRegister(memory, sp - 40, ctx.r28.u64);
    cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 48, ctx.f31.u64);
    memory.Store32(frame, sp);
    // Note when a number isn't valid
    bool nan = false;
    auto check = [&](double value) {
        if (std::isnan(value))
            nan = true;
        return value;
    };
    auto L = [&](uint32_t address) { return check(Real(memory, address)); };
    auto S = [&](double value) { return check(Single(value)); };
    // Unless they are apart: no change
    double ratio = double(objects::LoadFloat(kRealOne));
    double s = double(objects::LoadFloat(kRealZero));
    double t = s;
    double value = Real(memory, state + 36);
    uint32_t result = limits;
    if (value > double(objects::LoadFloat(kRealEpsilon)))
    {
        // The vector from the source to the listener
        uint32_t d = frame + 80;
        for (uint32_t o = 0; o < 12; o += 4)
        {
            double bv = L(b + 28 + o), av = L(a + 24 + o);
            memory.Store32(d + o, SingleBits(S(av - bv)));
        }
        // How much of a velocity goes in that direction?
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
        // Not faster than the greatest speed, which is a bit less than that of sound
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
        // The factor, as in the textbook: (speed of sound - listener) / (speed of sound - source)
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
