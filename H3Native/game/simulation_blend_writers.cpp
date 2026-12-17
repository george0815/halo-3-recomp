// Simulation-range blend target writers (docs/ROADMAP.md 6.4; addresses
// 8223E7E0 / 8223E908): a clamped color-like triple and a timed blend
// start, decompiled as H3_REPLACE_STORES (replace.h). The two originals
// differ only in the mode byte they store (0 / 1). Frameless; the
// conversions go through the red zone (-16, recorded). Declines when the
// host is in flush mode (ppc::FlushModeOn). Reads that follow a store go
// through a StoreOverlay. Names are guesses ("name unconfirmed").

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

    // lis -32254 (0x82020000) + 11712 = 0x82022DC0 (0.5); - 2212 =
    // 0x8202251C (0.0), - 3012 = 0x820221FC (1.0). lis -32253 (0x82030000)
    // - 20780 = 0x8202AED4 (1/30). lis -32129 (0x827F0000) - 22316 =
    // 0x827EA8D4 (the triple).
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealThirtieth = 0x8202AED4;
    constexpr uint32_t kTriple = 0x827EA8D4;

    // The shared body: game time missing or not running -> nothing. Else
    // the triple (0x827EA8D4) = f1 / f2 / f3 each clamped to [0, 1]
    // (`ble` 0.0: NaN -> 0.0, `bge` 1.0); the target (TLS 204) u16 +4 =
    // low half of fctiwz(single(single(tps) x single(single(r6) x 1/30)) +
    // 0.5), byte +6 = mode, +0 = game time. r6 and tps go through std -16,
    // the fctiwz through stfiwx -16 (recorded). r3 is left as it came.
    std::optional<uint32_t> BlendStart(const PPCContext& ctx, GuestStores& stores, uint8_t mode)
    {
        if (ppc::FlushModeOn())
            return std::nullopt;
        uint32_t time = objects::TlsSlot(ctx, kGameTime);
        if (time == 0)
            return ctx.r3.u32;
        StoreOverlay memory(stores);
        if (memory.Load8(time) == 0)
            return ctx.r3.u32;
        uint32_t sp = ctx.r1.u32;
        auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
        int64_t frames = int16_t(ctx.r6.u32);
        memory.Store32(sp - 16, uint32_t(uint64_t(frames) >> 32));
        memory.Store32(sp - 12, uint32_t(frames));
        double zero = real(kRealZero), one = real(kRealOne);
        double duration = Single(Single(double(frames)) * real(kRealThirtieth));
        const double inputs[3] = { ctx.f1.f64, ctx.f2.f64, ctx.f3.f64 };
        for (uint32_t i = 0; i < 3; i++)
        {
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
        int64_t ticks = int16_t(memory.Load16(time + 4));
        uint32_t target = objects::TlsSlot(ctx, kBlendTarget);
        memory.Store32(sp - 16, uint32_t(uint64_t(ticks) >> 32));
        memory.Store32(sp - 12, uint32_t(ticks));
        int32_t count = ppc::Fctiwz(Single(Single(double(ticks)) * duration + real(kRealHalf)));
        memory.Store32(sp - 16, uint32_t(count));
        memory.Store16(target + 4, uint16_t(count));
        memory.Store8(target + 6, mode);
        memory.Store32(target + 0, memory.Load32(time + 12));
        return ctx.r3.u32;
    }
}

// blend_start(f1 / f2 / f3 values, r6 frames at 30 per second): mode 0
// (name unconfirmed).
H3_REPLACE_STORES(8223E7E0, blend_start, { return BlendStart(ctx, stores, 0); })

// blend_start_mode_1: the same with mode 1 (name unconfirmed).
H3_REPLACE_STORES(8223E908, blend_start_mode_1, { return BlendStart(ctx, stores, 1); })
