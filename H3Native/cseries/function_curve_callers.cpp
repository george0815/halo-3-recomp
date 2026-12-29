// Curves: a function that is given by a list of points, with straight lines between them. Used here for how loud a sound is
// on each loudspeaker, by how far away it is and from which direction it comes.
//
// These functions belong to a library for sound (XAudio's X3DAudio).
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>
#include <optional>

H3_GAME_FUNCTION(8213BE28, vector3d_subtract);
H3_GAME_FUNCTION(8213C238, piecewise_linear_function_evaluate);
H3_GAME_FUNCTION(8213D010, dot_product3d);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::Single;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kThreeQuarters = 0x82000C08;  // 0.75
    constexpr uint32_t kFullTurn = 0x82000AD4;  // 6.2831855: 2 pi, a full turn
    constexpr uint32_t kAlmostZero = 0x82000AB8;  // 0.000000119209: 2^-23, about 0.0000001
}

// Works out what a sound's distance does: how loud it is on each loudspeaker, how muffled, and how much echo it has.
//   In:  r3 listener {+8 which loudspeaker is for low sounds, or NONE}; r4 source {+60 how many channels, +68 their directions, +72 to +88
//          curves or 0: loudness, loudness of low sounds, and one for each of the three numbers, +92 scale of the distance}; r5 what to work out: 1
//          the table, 4, 8 and 16 the three numbers; r6 where to put it {+0 table, a row for each loudspeaker, +8 how many channels a row has, +12
//          how many rows, +16 how muffled, +20 the same for the echo, +24 how much echo, +36 (is read) distance}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8213BE80, x3daudio_calculate_distance_effects, {
    const uint32_t listener = ctx.r3.u32, source = ctx.r4.u32, wanted = ctx.r5.u32, result = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const double zero = Real(kZero), one = Real(kOne);
    // What a curve says for this distance
    const auto Read = [&](uint32_t curve) {
        ctx.f1.f64 = Real(source + 92);
        ctx.f2.f64 = Real(result + 36);
        Call(ctx, base, piecewise_linear_function_evaluate, curve);
        return ctx.f1.f64;
    };

    // Three numbers with a curve each. Where the source has no curve of its own there is a simple one, a straight line from (0, begin) to
    // (1, end), which is made here on the stack
    struct Number
    {
        uint32_t bit, curve, out, begin, end;
    };
    const Number numbers[] = {
        {4, 80, 16, kOne, kThreeQuarters},
        {8, 84, 20, kThreeQuarters, kThreeQuarters},
        {16, 88, 24, kOne, kZero},
    };
    for (const Number& number : numbers)
    {
        if ((wanted & number.bit) == 0)
            continue;
        uint32_t curve = Load32(source + number.curve);
        if (curve == 0)
        {
            curve = frame.Address(0);
            Store32(frame.Address(0), frame.Address(16));
            Store32(frame.Address(4), 2);
            StoreFloat(frame.Address(16), zero);
            StoreFloat(frame.Address(20), Real(number.begin));
            StoreFloat(frame.Address(24), one);
            StoreFloat(frame.Address(28), Real(number.end));
        }
        StoreFloat(result + number.out, Read(curve));
    }
    if ((wanted & 1) == 0)
        return ctx.r3.u32;

    // How loud is it at this distance? Without a curve: twice as far away is half as loud
    const auto Loudness = [&](uint32_t curve) {
        // The original leaves the curve in r3, also when there is none
        ctx.r3.u64 = curve;
        if (curve != 0)
            return Read(curve);
        const double distance = Real(result + 36);
        return distance > one ? Single(one / distance) : one;
    };
    const auto Place = [&](uint32_t row, uint32_t channel) { return Load32(result) + (Load32(result + 8) * row + channel) * 4; };
    const double loudness = Loudness(Load32(source + 72));
    const uint32_t forLowSounds = Load32(listener + 8);
    if (Load32(source + 60) == 1)
    {
        // One channel: it goes to the first loudspeaker (another function spreads it), and to the one for low sounds, which has its own curve
        StoreFloat(Load32(result), loudness);
        for (uint32_t row = 1; row < Load32(result + 12); row++)
            StoreFloat(Place(row, 0), zero);
        if (forLowSounds != kNone)
            StoreFloat(Load32(result) + forLowSounds * 4, Loudness(Load32(source + 76)));
        return ctx.r3.u32;
    }
    // Several channels. One of them can be meant for low sounds only: its direction is a full turn, which else doesn't occur
    std::optional<double> ofLowSounds;
    for (uint32_t channel = 0; channel < Load32(source + 60); channel++)
    {
        for (uint32_t row = 0; row < Load32(result + 12); row++)
            StoreFloat(Place(row, channel), zero);
        if (Real(Load32(source + 68) + channel * 4) != Real(kFullTurn))
        {
            StoreFloat(Place(0, channel), loudness);
        }
        else if (forLowSounds != kNone)
        {
            if (!ofLowSounds)
                ofLowSounds = Loudness(Load32(source + 76));
            StoreFloat(Place(forLowSounds, channel), *ofLowSounds);
        }
    }
    return ctx.r3.u32;
})

namespace
{
    // A number, but not farther from 0 than "most"
    double Limit(double number, double most)
    {
        return number > most ? most : number < -most ? -most : number;
    }
}

// Works out how a sound's pitch changes because it or the listener moves (the Doppler effect).
//   In:  r3 {+12 speed of sound, +16 greatest speed}; r4 listener {+24 position, +36 velocity}; r5 source {+28 position, +40 velocity, +96 how
//          strong}; r6 where to put it {+28 factor, +36 (is read) distance, +40 and +44 the speeds of the source and the listener}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8213CF20, x3daudio_calculate_doppler, {
    const uint32_t limits = ctx.r3.u32, listener = ctx.r4.u32, source = ctx.r5.u32, result = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Unless they are apart: no change
    double factor = Real(kOne), listenerSpeed = Real(kZero), sourceSpeed = Real(kZero);
    if (Real(result + 36) > Real(kAlmostZero))
    {
        // How fast does each move along the line from the source to the listener? (By the dot product, divided by how long the line is)
        Call(ctx, base, vector3d_subtract, listener + 24, source + 28, frame.Address(0));
        Call(ctx, base, dot_product3d, frame.Address(0), listener + 36);
        listenerSpeed = Single(ctx.f1.f64 / Real(result + 36));
        Call(ctx, base, dot_product3d, frame.Address(0), source + 40);
        sourceSpeed = Single(ctx.f1.f64 / Real(result + 36));
        // Not faster than the greatest speed, which is a bit less than that of sound
        const double strength = Real(source + 96), most = Real(limits + 16), sound = Real(limits + 12);
        const double ofListener = Limit(Single(strength * listenerSpeed), most), ofSource = Limit(Single(strength * sourceSpeed), most);
        // The factor, as in the textbook: (speed of sound - listener) / (speed of sound - source)
        factor = Single(Single(sound - ofListener) / Single(sound - ofSource));
    }
    StoreFloat(result + 28, factor);
    StoreFloat(result + 44, listenerSpeed);
    StoreFloat(result + 40, sourceSpeed);
    return ctx.r3.u32;
})
