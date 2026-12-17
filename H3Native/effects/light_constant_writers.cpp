// Constants of lights and sound layers (docs/ROADMAP.md 6.4; addresses
// 8228, 822F), decompiled as H3_REPLACE_STORES (replace.h): an environment
// light's scaled and turned coefficients, a layer record's settings. The
// callees store only to their stack; they are called (guest_call.h). Frames
// are recorded (cseries/call_frame.h). Float natives turn flush mode off.
// Reads that follow a store go through a StoreOverlay. Names are guesses
// ("name unconfirmed").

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
PPC_EXTERN_FUNC(sub_820F9528);  // a gain in decibels
PPC_EXTERN_FUNC(sub_820F9610);  // logarithm
PPC_EXTERN_FUNC(sub_82205B58);  // a fade between two distances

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
    // lis -32254 (0x82020000) + 9500 0.0, + 8700 1.0; lis -32252 - 21896
    // 0.001; lis -32256 + 2492, + 3208 1.0 as a double; lis -32250 - 31072 a
    // double; lis -32130 + 14392 the layers.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealThousandth = 0x8203AA78;
    constexpr uint32_t kGainScale = 0x820009BC;
    constexpr uint32_t kDoubleOne = 0x82000C88;
    constexpr uint32_t kLogScale = 0x820586A0;
    constexpr uint32_t kLayers = 0x827E3838;
    constexpr uint32_t kSilent = 0xC2800000;  // -64.0

    double LoadDouble(const StoreOverlay& memory, uint32_t address)
    {
        uint64_t bits = uint64_t(memory.Load32(address)) << 32 | memory.Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
}

// light_coefficients_set(r3 light, r4 n, r5 fade, r6 {cosine, sine}, r7
// out) -> r3 as it came: the light's 6 n reals x its fade (by the distance
// +56 between the fade's +24 .. +36) x the scale +20; the first two and the
// fifth and sixth n turned in pairs, keeping their length; +144 how many,
// +148 its size, +152 the logarithm of +48, +156 / +160, +164 the rest of
// the fade. Saves r27-r31, f30 / f31, a 144-byte frame (name unconfirmed).
H3_REPLACE_STORES(822FA418, light_coefficients_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t light = ctx.r3.u32, n = ctx.r4.u32, fade = ctx.r5.u32, turn = ctx.r6.u32, out = ctx.r7.u32, sp = ctx.r1.u32;
    Store64(memory, sp - 64, ctx.f30.u64);
    Store64(memory, sp - 56, ctx.f31.u64);
    PushFrame(memory, ctx, 27, 144);
    if (int32_t(n) > 64)
        return std::nullopt;
    double distance = real(light + 56), start = real(fade + 28);
    if (distance < start)
    {
        double end = real(fade + 36);
        ctx.f3.f64 = Single(end - distance);
        ctx.f2.f64 = Single(end - real(fade + 24));
        ctx.f1.f64 = Single(end - start);
    }
    else
    {
        ctx.f3.f64 = distance;
        ctx.f2.f64 = real(fade + 36);
        ctx.f1.f64 = real(fade + 32);
    }
    Call(ctx, base, sub_82205B58, light);
    double amount = ctx.f1.f64, scale = real(fade + 20);
    int32_t count = int32_t(n * 6);
    memory.Store32(out + 144, uint32_t(count));
    memory.Store32(out + 164, SingleBits(Single(LoadDouble(memory, kDoubleOne) - Single(amount * scale))));
    memory.Store32(out + 148, SingleBits(Single(Single(real(light + 52) * amount) * scale)));
    ctx.f1.f64 = real(light + 48);
    Call(ctx, base, sub_820F9610, light);
    memory.Store32(out + 152, SingleBits(Single(ctx.f1.f64 * LoadDouble(memory, kLogScale))));
    memory.Store32(out + 156, FloatRegisterBits(memory.Load32(light + 60)));
    memory.Store32(out + 160, FloatRegisterBits(memory.Load32(light + 64)));
    for (int32_t i = 0; i < count; i++)
    {
        // The unrolled loop multiplies every fourth one the other way round.
        double value = real(light + uint32_t(i) * 4);
        bool last = (i & 3) == 3;
        value = last ? Single(Single(amount * scale) * value) : Single(Single(value * amount) * scale);
        memory.Store32(out + uint32_t(i) * 4, SingleBits(value));
    }
    double cosine = real(turn), sine = real(turn + 4), least = real(kRealThousandth);
    auto rotate = [&](uint32_t xAt, uint32_t yAt) {
        double x = real(xAt), y = real(yAt);
        double turnedY = Single(y * cosine + Single(x * sine)), square = Single(x * x + Single(y * y));
        double turnedX = Single(x * cosine + Single(turnedY * sine)), turned = Single(turnedX * turnedX + Single(turnedY * turnedY));
        if (turned > least)
        {
            double rest = Single(std::sqrt(Single(square / turned)));
            turnedY = Single(rest * turnedY);
            turnedX = Single(rest * turnedX);
        }
        memory.Store32(yAt, SingleBits(turnedY));
        memory.Store32(xAt, SingleBits(turnedX));
    };
    for (uint32_t i = 0; int32_t(i) < int32_t(n); i++)
    {
        rotate(out + i * 4, out + (n + i) * 4);
        rotate(out + (4 * n + i) * 4, out + (5 * n + i) * 4);
    }
    return light;
})

// sound_layer_set(r4 index, r5 settings, r6 listener): the 88-byte layer
// record from the settings; with a bus (the listener's +1056) its bit, flag
// 0x200 and -64.0 for three gains; flag 0x800 by byte +1064; with flag 0x20
// the gain +44 of the root of the sum of the four channels' squares. Saves
// r29-r31, f30 / f31, a 144-byte frame. Result: the r3 the last call leaves
// (name unconfirmed).
H3_REPLACE_STORES(82288C88, sound_layer_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t result = ctx.r3.u32, settings = ctx.r5.u32, listener = ctx.r6.u32, sp = ctx.r1.u32;
    uint32_t layer = kLayers + ctx.r4.u32 * 88, flags = memory.Load32(settings + 96), bus = memory.Load32(listener + 1056);
    Store64(memory, sp - 48, ctx.f30.u64);
    Store64(memory, sp - 40, ctx.f31.u64);
    PushFrame(memory, ctx, 29, 144);
    uint32_t words[22];
    for (uint32_t i = 0; i < 22; i++)
        words[i] = memory.Load32(layer + i * 4);
    const uint32_t copies[][2] = { { 8, 100 }, { 12, 4 }, { 24, 68 }, { 28, 72 }, { 32, 76 }, { 36, 80 }, { 40, 12 }, { 44, 28 },
        { 48, 88 }, { 52, 20 }, { 56, 24 }, { 60, 32 }, { 64, 36 }, { 72, 104 }, { 76, 108 }, { 80, 112 }, { 84, 116 } };
    for (const auto& copy : copies)
        words[copy[0] / 4] = memory.Load32(settings + copy[1]);
    words[4] = FloatRegisterBits(memory.Load32(settings + 8));
    words[5] = FloatRegisterBits(memory.Load32(settings + 64));
    words[17] = memory.Load32(listener + 1060);
    words[1] = 0;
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
    if ((flags & 0x20) != 0)
    {
        double sum = double(memory.LoadFloat(kRealZero));
        for (uint32_t i = 0; i < 4; i++)
        {
            ctx.f1.f64 = Single(double(memory.LoadFloat(settings + 104 + i * 4)) * double(memory.LoadFloat(kGainScale)));
            Call(ctx, base, sub_820B5108, result);
            double gain = Single(ctx.f1.f64);
            sum = Single(gain * gain + sum);
        }
        ctx.f1.f64 = Single(std::sqrt(sum));
        result = Call(ctx, base, sub_820F9528, result);
        words[11] = result;
    }
    for (uint32_t i = 0; i < 22; i++)
        memory.Store32(layer + i * 4, words[i]);
    return result;
})
