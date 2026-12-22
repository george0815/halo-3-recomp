// Fading the whole picture to one color, or back from it. Scripts do that at the beginning and end of a scene.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kGameTime = 188;    // TLS 188: byte +0 running, +4 s16 ticks per second, +12 game time
    constexpr uint32_t kBlendTarget = 204; // TLS 204: +0 start tick, u16 +4 ticks, byte +6 mode

    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealThirtieth = 0x8202AED4;  // 1 / 30
    constexpr uint32_t kTriple = 0x827EA8D4;  // the usual color and strength, when nothing fades

    // Fading in and out do the same, except for the direction ("mode")
    std::optional<uint32_t> BlendStart(const PPCContext& ctx, GuestStores& stores, uint8_t mode)
    {
        if (ppc::FlushModeOn())
            return std::nullopt;
        // Only while a game runs
        uint32_t time = objects::TlsSlot(ctx, kGameTime);
        if (time == 0)
            return ctx.r3.u32;
        StoreOverlay memory(stores);
        if (memory.Load8(time) == 0)
            return ctx.r3.u32;
        uint32_t sp = ctx.r1.u32;
        auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
        // Scripts count time in 1/30 of a second
        int64_t frames = int16_t(ctx.r6.u32);
        memory.Store32(sp - 16, uint32_t(uint64_t(frames) >> 32));
        memory.Store32(sp - 12, uint32_t(frames));
        double zero = real(kRealZero), one = real(kRealOne);
        double duration = Single(Single(double(frames)) * real(kRealThirtieth));
        const double inputs[3] = { ctx.f1.f64, ctx.f2.f64, ctx.f3.f64 };
        for (uint32_t i = 0; i < 3; i++)
        {
            // Each part of the color is between 0 and 1
            double value = inputs[i];
            uint32_t bits;
            if (!(value > zero))
                bits = FloatRegisterBits(memory.Load32(kRealZero));
            else if (!(value < one))
                bits = FloatRegisterBits(memory.Load32(kRealOne));
            else
                bits = SingleBits(value);
            memory.Store32(kTriple + 4 * i, bits);
        }
        // Seconds times ticks per second, plus a half to round to the nearest
        int64_t ticks = int16_t(memory.Load16(time + 4));
        uint32_t target = objects::TlsSlot(ctx, kBlendTarget);
        memory.Store32(sp - 16, uint32_t(uint64_t(ticks) >> 32));
        memory.Store32(sp - 12, uint32_t(ticks));
        int32_t count = ppc::Fctiwz(Single(Single(double(ticks)) * duration + real(kRealHalf)));
        memory.Store32(sp - 16, uint32_t(count));
        // Note how long, in which direction, and when it began
        memory.Store16(target + 4, uint16_t(count));
        memory.Store8(target + 6, mode);
        memory.Store32(target + 0, memory.Load32(time + 12));
        return ctx.r3.u32;
    }
}

// Begins to fade the picture, in one direction.
//   In:  f1, f2 and f3 red, green, blue; r6 how long, in 1/30 of a second
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8223E7E0, screen_fade_start, { return BlendStart(ctx, stores, 0); })

// Begins to fade the picture, in the other direction.
//   In:  f1, f2 and f3 red, green, blue; r6 how long, in 1/30 of a second
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8223E908, blend_start_mode_1, { return BlendStart(ctx, stores, 1); })
