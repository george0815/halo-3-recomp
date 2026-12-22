// Numbers for a light that comes from all around, and the settings of a sound layer.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_820B5108);  // exp
PPC_EXTERN_FUNC(sub_820F9528);  // gain_to_decibels: a gain in decibels
PPC_EXTERN_FUNC(sub_820F9610);  // log: logarithm
PPC_EXTERN_FUNC(sub_82205B58);  // real_inverse_interpolate_scaled: a fade between two distances

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kGainScale = 0x820009BC;  // 0.1151293
    constexpr uint32_t kDoubleOne = 0x82000C88;  // 1 (64 bits)
    constexpr uint32_t kLogScale = 0x820586A0;  // 1.930337
    constexpr uint32_t kLayers = 0x827E3838;  // layers of sound, 88 bytes each
    constexpr uint32_t kSilent = 0xC2800000;  // -64.0

    double LoadDouble(const StoreOverlay& memory, uint32_t address)
    {
        uint64_t bits = uint64_t(memory.Load32(address)) << 32 | memory.Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
}

// Gets a light ready for drawing: how bright it is at its distance, and turned to the right side. The light is given
// by 6 times n numbers.
//   In:  r3 light {+0 numbers, +48 to +64 settings, +56 distance}; r4 n; r5 how it fades by distance; r6 {cosine,
//        sine} of the angle; r7 where to put it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822FA418, light_coefficients_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t light = ctx.r3.u32, n = ctx.r4.u32, fade = ctx.r5.u32, turn = ctx.r6.u32, out = ctx.r7.u32, sp = ctx.r1.u32;
    // What the original function leaves on the stack
    Store64(memory, sp - 64, ctx.f30.u64);
    Store64(memory, sp - 56, ctx.f31.u64);
    PushFrame(memory, ctx, 27, 144);
    if (int32_t(n) > 64)
        return std::nullopt;
    double distance = real(light + 56), start = real(fade + 28);
    // It fades out when one comes too near, and when one goes too far away
    if (distance < start)
    {
        double end = real(fade + 36);
        // Too near: count from the near end
        ctx.f3.f64 = Single(end - distance);
        ctx.f2.f64 = Single(end - real(fade + 24));
        ctx.f1.f64 = Single(end - start);
    }
    else
    {
        // Otherwise count from the far end
        ctx.f3.f64 = distance;
        ctx.f2.f64 = real(fade + 36);
        ctx.f1.f64 = real(fade + 32);
    }
    Call(ctx, base, sub_82205B58, light);
    // 0 to 1
    double amount = ctx.f1.f64, scale = real(fade + 20);
    int32_t count = int32_t(n * 6);
    memory.Store32(out + 144, uint32_t(count));
    memory.Store32(out + 164, SingleBits(Single(LoadDouble(memory, kDoubleOne) - Single(amount * scale))));
    memory.Store32(out + 148, SingleBits(Single(Single(real(light + 52) * amount) * scale)));
    // The shader wants the logarithm of this one
    ctx.f1.f64 = real(light + 48);
    Call(ctx, base, sub_820F9610, light);
    memory.Store32(out + 152, SingleBits(Single(ctx.f1.f64 * LoadDouble(memory, kLogScale))));
    memory.Store32(out + 156, FloatRegisterBits(memory.Load32(light + 60)));
    memory.Store32(out + 160, FloatRegisterBits(memory.Load32(light + 64)));
    for (int32_t i = 0; i < count; i++)
    {
        // The unrolled loop multiplies every fourth one the other way round.
        // All of them, times how bright it is. (The order matters for the last bit)
        double value = real(light + uint32_t(i) * 4);
        bool last = (i & 3) == 3;
        value = last ? Single(Single(amount * scale) * value) : Single(Single(value * amount) * scale);
        memory.Store32(out + uint32_t(i) * 4, SingleBits(value));
    }
    double cosine = real(turn), sine = real(turn + 4), least = real(kRealThousandth);
    // Turn two numbers like a point around the middle
    auto rotate = [&](uint32_t xAt, uint32_t yAt) {
        double x = real(xAt), y = real(yAt);
        double turnedY = Single(y * cosine + Single(x * sine)), square = Single(x * x + Single(y * y));
        double turnedX = Single(x * cosine + Single(turnedY * sine)), turned = Single(turnedX * turnedX + Single(turnedY * turnedY));
        // Rounding makes it a bit shorter or longer; put that right
        if (turned > least)
        {
            double rest = Single(std::sqrt(Single(square / turned)));
            turnedY = Single(rest * turnedY);
            turnedX = Single(rest * turnedX);
        }
        // y first, then x, like the original
        memory.Store32(yAt, SingleBits(turnedY));
        memory.Store32(xAt, SingleBits(turnedX));
    };
    // Four rows of numbers belong together in pairs: row 0 with row 1, and row 4 with row 5
    for (uint32_t i = 0; int32_t(i) < int32_t(n); i++)
    {
        rotate(out + i * 4, out + (n + i) * 4);
        rotate(out + (4 * n + i) * 4, out + (5 * n + i) * 4);
    }
    return light;
})

// Fills in how a sound plays: how loud on each loudspeaker, how high, how much echo.
//   In:  r4 which one; r5 settings; r6 who hears it {+1056 a channel, +1060, +1064}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82288C88, sound_layer_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t result = ctx.r3.u32, settings = ctx.r5.u32, listener = ctx.r6.u32, sp = ctx.r1.u32;
    uint32_t layer = kLayers + ctx.r4.u32 * 88, flags = memory.Load32(settings + 96), bus = memory.Load32(listener + 1056);
    // What the original function leaves on the stack
    Store64(memory, sp - 48, ctx.f30.u64);
    Store64(memory, sp - 40, ctx.f31.u64);
    PushFrame(memory, ctx, 29, 144);
    uint32_t words[22];
    for (uint32_t i = 0; i < 22; i++)
        words[i] = memory.Load32(layer + i * 4);
    // Most is just copied: {to, from}
    const uint32_t copies[][2] = { { 8, 100 }, { 12, 4 }, { 24, 68 }, { 28, 72 }, { 32, 76 }, { 36, 80 }, { 40, 12 }, { 44, 28 },
        { 48, 88 }, { 52, 20 }, { 56, 24 }, { 60, 32 }, { 64, 36 }, { 72, 104 }, { 76, 108 }, { 80, 112 }, { 84, 116 } };
    for (const auto& copy : copies)
        words[copy[0] / 4] = memory.Load32(settings + copy[1]);
    words[4] = FloatRegisterBits(memory.Load32(settings + 8));
    words[5] = FloatRegisterBits(memory.Load32(settings + 64));
    words[17] = memory.Load32(listener + 1060);
    words[1] = 0;
    // It goes to a channel of its own: -64 decibels = silent for the usual ones
    if (bus != kNone)
    {
        words[1] = objects::ShiftBit(bus);
        words[11] = words[13] = words[14] = kSilent;
        flags |= 0x200;
    }
    flags = memory.Load8(listener + 1064) != 0 ? flags | 0x800 : flags & ~0x800u;
    words[0] = flags << 16 | (memory.Load16(settings + 84) != 0xFFFF ? 1 : 0);
    if (words[17] == kNone && (flags & 0x800) != 0)
        words[5] = memory.Load32(kRealOne);
    // How loud all four loudspeakers are together. Loudness is in decibels, so that has to be turned into plain
    // numbers for adding up, and back again
    if ((flags & 0x20) != 0)
    {
        // Add up the squares of the four numbers, each changed by its own strength and made linear
        double sum = double(memory.LoadFloat(kRealZero));
        for (uint32_t i = 0; i < 4; i++)
        {
            ctx.f1.f64 = Single(double(memory.LoadFloat(settings + 104 + i * 4)) * double(memory.LoadFloat(kGainScale)));
            Call(ctx, base, sub_820B5108, result);
            double gain = Single(ctx.f1.f64);
            sum = Single(gain * gain + sum);
        }
        // The square root of it is the strength of all together
        ctx.f1.f64 = Single(std::sqrt(sum));
        result = Call(ctx, base, sub_820F9528, result);
        words[11] = result;
    }
    // Hand over all 22 words at once
    for (uint32_t i = 0; i < 22; i++)
        memory.Store32(layer + i * 4, words[i]);
    return result;
})
