// Numbers for a light that comes from all around, and the settings of a sound layer.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820F9610, game_log);  // log: logarithm
H3_GAME_FUNCTION(82205B58, real_inverse_interpolate_scaled);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;

    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kGainScale = 0x820009BC;  // 0.1151293
    constexpr uint32_t kDoubleOne = 0x82000C88;  // 1 (64 bits)
    constexpr uint32_t kLogScale = 0x820586A0;  // 1.442695 (a double): 1 / the natural logarithm of 2
    constexpr uint32_t kSilent = 0xC2800000;  // -64.0

    // How a sound plays: {(2 bytes) bits, (2 bytes) 1 if it has a place in the list, +4 its own channel as a bit, .., +44 how loud it is on all
    // loudspeakers, ..}. What comes from the settings unchanged: where to, and from where
    struct Copied
    {
        uint32_t to, from;
    };
    constexpr Copied kCopied[] = {{8, 100}, {12, 4}, {24, 68}, {28, 72}, {32, 76}, {36, 80}, {40, 12}, {44, 28}, {48, 88}, {52, 20}, {56, 24},
        {60, 32}, {64, 36}, {72, 104}, {76, 108}, {80, 112}, {84, 116}};
}

// Gets a light that comes from all sides ready for drawing: how bright it is at its distance, and turned to the right side. The light is given by
// six rows of numbers.
//   In:  r3 light {+0 the rows, +48 to +64 settings, +56 distance}; r4 how many numbers a row has; r5 how it fades with the distance {.., +20
//          how strong, +24, +28 where it begins when one comes too near, +32, +36 where it ends}; r6 {cosine, sine} of the angle; r7 where to put it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822FA418, light_coefficients_set, {
    const uint32_t light = ctx.r3.u32, columns = ctx.r4.u32, fade = ctx.r5.u32, turn = ctx.r6.u32, out = ctx.r7.u32;
    constexpr uint32_t kRows = 6;
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    // It fades out when one comes too near, and when one goes too far away
    const double distance = Real(light + 56), start = Real(fade + 28);
    if (distance < start)
    {
        // Too near: count from the near end
        const double end = Real(fade + 36);
        ctx.f3.f64 = Single(end - distance);
        ctx.f2.f64 = Single(end - Real(fade + 24));
        ctx.f1.f64 = Single(end - start);
    }
    else
    {
        ctx.f3.f64 = distance;
        ctx.f2.f64 = Real(fade + 36);
        ctx.f1.f64 = Real(fade + 32);
    }
    Call(ctx, base, real_inverse_interpolate_scaled);
    const double amount = ctx.f1.f64, strength = Real(fade + 20), both = Single(amount * strength);
    const uint32_t count = columns * kRows;
    Store32(out + 144, count);
    StoreFloat(out + 164, Single(ppc::LoadDouble(kDoubleOne) - both));
    StoreFloat(out + 148, Single(Single(Real(light + 52) * amount) * strength));
    // The shader wants the logarithm of this one
    ctx.f1.f64 = Real(light + 48);
    Call(ctx, base, game_log);
    StoreFloat(out + 152, Single(ctx.f1.f64 * ppc::LoadDouble(kLogScale)));
    StoreFloat(out + 156, Real(light + 60));
    StoreFloat(out + 160, Real(light + 64));
    // All numbers, times how bright it is. The original multiplies each fourth one in another order, which matters for the last bit
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const double number = Real(light + i * 4);
        StoreFloat(out + i * 4, i % 4 == 3 ? Single(both * number) : Single(Single(number * amount) * strength));
    }
    // Turns two numbers like a point around the middle
    const double cosine = Real(turn), sine = Real(turn + 4), least = Real(kRealThousandth);
    const auto Turn = [&](uint32_t xAt, uint32_t yAt) {
        const double x = Real(xAt), y = Real(yAt), before = Single(x * x + Single(y * y));
        double newY = Single(y * cosine + Single(x * sine)), newX = Single(x * cosine + Single(newY * sine));
        // Rounding makes it a bit shorter or longer: put that right
        const double after = Single(newX * newX + Single(newY * newY));
        if (after > least)
        {
            const double correction = Single(std::sqrt(Single(before / after)));
            newY = Single(correction * newY);
            newX = Single(correction * newX);
        }
        StoreFloat(yAt, newY);
        StoreFloat(xAt, newX);
    };
    // The first row belongs together with the second, and the fifth with the sixth
    const auto Place = [&](uint32_t row, uint32_t column) { return out + (row * columns + column) * 4; };
    for (uint32_t i = 0; int32_t(i) < int32_t(columns); ++i)
    {
        Turn(Place(0, i), Place(1, i));
        Turn(Place(4, i), Place(5, i));
    }
    return light;
})

// Fills in how a sound plays: how loud on each loudspeaker, how high, how much echo.
//   In:  r4 which one; r5 settings {.., +84 (2 bytes) its place in a list, or 0xFFFF, .., +96 bits, .., +104 how loud on each loudspeaker, in
//          decibels}; r6 who hears it {.., +1056 a channel of its own, or NONE, +1060 .., or NONE, +1064 (byte) a bit}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82288C88, sound_layer_set, {
    const uint32_t which = ctx.r4.u32, settings = ctx.r5.u32, listener = ctx.r6.u32;
    constexpr uint32_t kLayerBytes = 88, kHasOwnChannel = 0x200, kHasListenerBit = 0x800, kAddsLoudspeakers = 0x20;
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t layer = kSoundKinds + which * kLayerBytes, bits = Load32(settings + 96);
    Store16(layer, bits);
    Store16(layer + 2, Load16(settings + 84) != 0xFFFF ? 1 : 0);
    for (const Copied& copied : kCopied)
        Store32(layer + copied.to, Load32(settings + copied.from));
    StoreFloat(layer + 16, Real(settings + 8));
    StoreFloat(layer + 20, Real(settings + 64));
    // With a channel of its own it is silent (-64 decibels) in the usual ones
    const uint32_t channel = Load32(listener + 1056);
    Store32(layer + 4, channel != kNone ? ShiftBit(channel) : 0);
    if (channel != kNone)
    {
        Store16(layer, Load16(layer) | kHasOwnChannel);
        for (uint32_t at : {44u, 52u, 56u})
            Store32(layer + at, kSilent);
    }
    // Without a third number from who hears it, this bit makes its +20 count fully
    const bool hasBit = Load8(listener + 1064) != 0;
    Store16(layer, hasBit ? Load16(layer) | kHasListenerBit : Load16(layer) & ~kHasListenerBit);
    Store32(layer + 68, Load32(listener + 1060));
    if (hasBit && Load32(listener + 1060) == kNone)
        StoreFloat(layer + 20, Real(kOne));
    if ((bits & kAddsLoudspeakers) != 0)
    {
        // How loud all four loudspeakers are together. Decibels can't be added: make plain numbers of them, and add up their squares
        double sum = Real(kZero);
        for (uint32_t i = 0; i < 16; i += 4)
        {
            Store32(frame.Address(0), Load32(settings + 104 + i));
            ctx.f1.f64 = Single(Real(frame.Address(0)) * Real(kGainScale));
            Call(ctx, base, game_exp);
            const double loudness = Single(ctx.f1.f64);
            sum = Single(loudness * loudness + sum);
        }
        ctx.f1.f64 = Single(std::sqrt(sum));
        Store32(layer + 44, Call(ctx, base, gain_to_decibels));
    }
    return ctx.r3.u32;
})
