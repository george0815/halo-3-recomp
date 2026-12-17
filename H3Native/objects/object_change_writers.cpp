// Object setters that tell the network simulation (docs/ROADMAP.md 6.4
// simulation, objects; addresses 820A-823A): velocities, a fade, a scale,
// a counter, and the notices themselves, decompiled as H3_REPLACE_STORES
// (replace.h). The notice is a tail call in all of them
// (game/network_notify.h: its frame is recorded; in a network game the
// natives decline). Float natives decline when the host is in flush mode
// and on NaN inputs. Reads that follow a store go through a StoreOverlay.
// Names are guesses ("name unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "game/network_notify.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    // lis -32254 (0x82020000) + 10296: from it - 796 0.0, - 1596 1.0, +
    // 31084 4.0.
    constexpr uint32_t kLeastFade = 0x82022838;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealFour = 0x8202A1A4;
    constexpr uint32_t kRealMinusOne = 0x82032938;  // lis -32253 (0x82030000) + 10552
    constexpr uint32_t kVisibilityRate = 0x820008D8;  // lis -32256 (0x82000000) + 2264

    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }
    void CopyWords(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, memory.Load32(from + i));
    }
    // The tail call: object_changed with our caller's frame and LR.
    std::optional<uint32_t> Changed(StoreOverlay& memory, const PPCContext& ctx)
    {
        return h3::native::game::ObjectChanged(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r3.u32);
    }
}

// object_changed(r3 object, r4 what) -> r3 as it came outside network
// games (name unconfirmed). Its player twin (823A9FD8) has no recorded
// call: only the helper exists.
H3_REPLACE_STORES(820A8988, object_changed, {
    StoreOverlay memory(stores);
    return Changed(memory, ctx);
})

// object_set_velocities(r3 object, r4 optional linear, r5 optional
// angular, r6 bool quiet) -> r3 as it came: data +120 / +132; a notice
// unless quiet or nothing was given (name unconfirmed).
H3_REPLACE_STORES(82318C60, object_set_velocities, {
    StoreOverlay memory(stores);
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    if (ctx.r4.u32 != 0)
        CopyWords(memory, data + 120, ctx.r4.u32);
    if (ctx.r5.u32 != 0)
        CopyWords(memory, data + 132, ctx.r5.u32);
    if ((ctx.r6.u32 & 0xFF) != 0 || (ctx.r4.u32 == 0 && ctx.r5.u32 == 0))
        return ctx.r3.u32;
    return Changed(memory, ctx);
})

// object_set_vector_192(r3 object, r4 vector, r5 bool force) -> r3 as it
// came: data +192, for anything but a projectile or a definition with u16
// +2 bit 2 unless forced (forced: no notice) (name unconfirmed).
H3_REPLACE_STORES(820F53B0, object_set_vector_192, {
    StoreOverlay memory(stores);
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    bool force = (ctx.r5.u32 & 0xFF) != 0;
    if (!force && ((objects::ShiftBit(uint32_t(int32_t(int8_t(memory.Load8(data + 154))))) & 0x20) != 0 ||
                      ((memory.Load16(objects::RawTagAddress(memory.Load32(data)) + 2) >> 2) & 1) != 0))
        return ctx.r3.u32;
    CopyWords(memory, data + 192, ctx.r4.u32);
    if (force)
        return ctx.r3.u32;
    return Changed(memory, ctx);
})

// object_set_vectors_412_448(r3 object, r4, r5) -> r3 as it came: data
// +412 and +448, a notice (name unconfirmed).
H3_REPLACE_STORES(820D8058, object_set_vectors_412_448, {
    StoreOverlay memory(stores);
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    CopyWords(memory, data + 412, ctx.r4.u32);
    CopyWords(memory, data + 448, ctx.r5.u32);
    return Changed(memory, ctx);
})

// unit_fade_reduce(r3 unit, f1 amount, f2 seconds (0.0: 4.0)) -> r3 as it
// came: data +868 (the rate) at most 1.0 / seconds (at least one tick),
// +856 less the amount, not below [0x82022838] while +372 bit 3 is set; a
// notice (name unconfirmed).
H3_REPLACE_STORES(8232DBB8, unit_fade_reduce, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    double seconds = ctx.f2.f64, tick = real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
    double rate = real(data + 868), level = real(data + 856);
    if (std::isnan(seconds) || std::isnan(tick) || std::isnan(rate) || std::isnan(level) || std::isnan(ctx.f1.f64))
        return std::nullopt;
    if (seconds == real(kRealZero))
        seconds = real(kRealFour);
    seconds = seconds > tick ? seconds : tick;
    double wanted = Single(real(kRealOne) / seconds);
    memory.Store32(data + 868, SingleBits(wanted > rate ? rate : wanted));
    level = Single(level - ctx.f1.f64);
    memory.Store32(data + 856, SingleBits(level));
    if (((memory.Load32(data + 372) >> 3) & 1) != 0 && level < real(kLeastFade))
        memory.Store32(data + 856, SingleBits(real(kLeastFade)));
    return Changed(memory, ctx);
})

// unit_fade_restart(r3 unit, f1 seconds) -> r3 as it came: +372 loses bits
// 3 and 4, +868 = 1.0 / seconds (at least one tick); a notice (name
// unconfirmed).
H3_REPLACE_STORES(8232DB50, unit_fade_restart, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    uint32_t flags = memory.Load32(data + 372) & ~8u;
    memory.Store32(data + 372, flags);
    memory.Store32(data + 372, flags & ~0x10u);
    double seconds = ctx.f1.f64, tick = double(memory.LoadFloat(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8));
    if (std::isnan(seconds) || std::isnan(tick))
        return std::nullopt;
    seconds = seconds > tick ? seconds : tick;
    memory.Store32(data + 868, SingleBits(Single(double(memory.LoadFloat(kRealOne)) / seconds)));
    return Changed(memory, ctx);
})

// unit_counter_600_advance(r3 unit) -> r3 as it came: unless game globals
// byte +20 is 4: u16 +600 and +604 = (+600 + 1) & 15; a notice (name
// unconfirmed).
H3_REPLACE_STORES(8232A6B0, unit_counter_600_advance, {
    StoreOverlay memory(stores);
    if (memory.Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) == 4)
        return ctx.r3.u32;
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    uint16_t next = uint16_t((memory.Load16(data + 600) + 1) & 15);
    memory.Store16(data + 600, next);
    memory.Store16(data + 604, next);
    return Changed(memory, ctx);
})

// unit_fade_update(r3 unit) -> r3 as it came: per tick, with +372 bit 3
// the level +856 goes to the target +860 at the rate +868 (per second),
// else down to 0.0; reaching it is a notice. +864 goes to 1.0 (bit 4 of
// +372) or 0.0 at [0x820008D8]. Saves r30 / r31, f30 / f31, a 128-byte
// frame (name unconfirmed).
H3_REPLACE_STORES(82323BC8, unit_fade_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, unit = ctx.r3.u32, result = unit, data = ObjectData(memory, ctx, unit);
    h3::native::cseries::Store64(memory, sp - 40, ctx.f30.u64);
    h3::native::cseries::Store64(memory, sp - 32, ctx.f31.u64);
    uint32_t frame = h3::native::cseries::PushFrame(memory, ctx, 30, 128);
    uint32_t flags = memory.Load32(data + 372);
    double tick = real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8), zero = real(kRealZero), one = real(kRealOne);
    double level = real(data + 856), target = real(data + 860), rate = real(data + 868), shown = real(data + 864);
    if (std::isnan(tick) || std::isnan(level) || std::isnan(target) || std::isnan(rate) || std::isnan(shown))
        return std::nullopt;
    bool reached;
    if (((flags >> 3) & 1) != 0)
    {
        bool up = level < target;
        level = Single(Single(tick * rate) * (up ? one : real(kRealMinusOne)) + level);
        reached = up ? level > target : level < target;
    }
    else
    {
        level = Single(-(tick * rate - level));
        target = zero;
        reached = level < zero;
    }
    memory.Store32(data + 856, SingleBits(level));
    if (reached)
    {
        memory.Store32(data + 856, SingleBits(target));
        std::optional<uint32_t> noticed = h3::native::game::ObjectChanged(memory, ctx, frame, 0x82323CE8, unit);
        if (!noticed)
            return std::nullopt;
        result = *noticed;
    }
    double step = real(kVisibilityRate);
    if (((flags >> 4) & 1) != 0)
    {
        shown = Single(tick * step + shown);
        memory.Store32(data + 864, SingleBits(shown));
        if (shown > one)
            memory.Store32(data + 864, SingleBits(one));
    }
    else
    {
        shown = Single(-(tick * step - shown));
        memory.Store32(data + 864, SingleBits(shown));
        if (shown < zero)
            memory.Store32(data + 864, SingleBits(zero));
    }
    return result;
})
