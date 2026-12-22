// Changes to objects that the network has to know about: velocities, aiming, camouflage.
//
// In a network game the host tells the other consoles about every change. object_changed does that, and the functions
// here end with it. This version doesn't do network games: there it lets the original function handle it.
//
// Some functions work with numbers that aren't valid (NaN, "not a number") differently than C++ would; when they see one,
// they also let the original handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kLeastFade = 0x82022838;  // 0.05
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealFour = 0x8202A1A4;  // 4.0
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kVisibilityRate = 0x820008D8;  // 0.3333333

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

// Tells the network simulation that something about an object has changed.
//   In:  r3 object; r4 what, one bit for each kind of change
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820A8988, object_changed, {
    StoreOverlay memory(stores);
    return Changed(memory, ctx);
})

// Sets how fast an object moves and turns.
//   In:  r3 object; r4 velocity, or 0; r5 how it turns, or 0; r6 1 to not tell the network
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82318C60, object_set_velocities, {
    StoreOverlay memory(stores);
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    // The velocity (x, y, z), and how it turns, if they are given
    if (ctx.r4.u32 != 0)
        CopyWords(memory, data + 120, ctx.r4.u32);
    if (ctx.r5.u32 != 0)
        CopyWords(memory, data + 132, ctx.r5.u32);
    // Nobody has to hear about it, or nothing has changed
    if ((ctx.r6.u32 & 0xFF) != 0 || (ctx.r4.u32 == 0 && ctx.r5.u32 == 0))
        return ctx.r3.u32;
    // Note that the others in a network game have to hear about it
    return Changed(memory, ctx);
})

// Sets the vector at +192 of an object (where it is thrown or pulled to, perhaps).
//   In:  r3 object; r4 vector; r5 1 to do it in any case, without telling the network
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820F53B0, object_set_vector_192, {
    StoreOverlay memory(stores);
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    bool force = (ctx.r5.u32 & 0xFF) != 0;
    // Not for a projectile (type 5, so bit 5: 0x20), or when the definition forbids it
    if (!force && ((objects::ShiftBit(uint32_t(int32_t(int8_t(memory.Load8(data + 154))))) & 0x20) != 0 ||
                      ((memory.Load16(objects::RawTagAddress(memory.Load32(data)) + 2) >> 2) & 1) != 0))
        return ctx.r3.u32;
    CopyWords(memory, data + 192, ctx.r4.u32);
    if (force)
        return ctx.r3.u32;
    return Changed(memory, ctx);
})

// Sets a unit's two directions at +412 and +448 (where it wants to aim and look).
//   In:  r3 unit; r4 the first; r5 the second
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820D8058, unit_set_aiming_and_looking, {
    StoreOverlay memory(stores);
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    CopyWords(memory, data + 412, ctx.r4.u32);
    CopyWords(memory, data + 448, ctx.r5.u32);
    return Changed(memory, ctx);
})

// Makes an invisible unit show a little: when it shoots or is hit.
//   In:  r3 unit {+856 how invisible it is, +868 how fast that changes}; f1 by how much; f2 seconds, 0 for the
//        standard
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8232DBB8, unit_fade_reduce, {
    // This version only knows the maths with very small numbers kept: let the original function handle the other
    // case
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    double seconds = ctx.f2.f64, tick = real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
    double rate = real(data + 868), level = real(data + 856);
    if (std::isnan(seconds) || std::isnan(tick) || std::isnan(rate) || std::isnan(level) || std::isnan(ctx.f1.f64))
        return std::nullopt;
    // The standard is 4 seconds; at least one tick
    if (seconds == real(kRealZero))
        seconds = real(kRealFour);
    seconds = seconds > tick ? seconds : tick;
    // How much in one second
    double wanted = Single(real(kRealOne) / seconds);
    memory.Store32(data + 868, SingleBits(wanted > rate ? rate : wanted));
    level = Single(level - ctx.f1.f64);
    memory.Store32(data + 856, SingleBits(level));
    // While the camouflage is on (flag 3), a little of it stays
    if (((memory.Load32(data + 372) >> 3) & 1) != 0 && level < real(kLeastFade))
        memory.Store32(data + 856, SingleBits(real(kLeastFade)));
    return Changed(memory, ctx);
})

// Ends a unit's camouflage: it becomes visible in some seconds.
//   In:  r3 unit; f1 seconds
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8232DB50, unit_fade_restart, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    uint32_t flags = memory.Load32(data + 372) & ~8u;
    // Turn flags 3 and 4 off, one after the other as the original does
    memory.Store32(data + 372, flags);
    memory.Store32(data + 372, flags & ~0x10u);
    double seconds = ctx.f1.f64, tick = double(memory.LoadFloat(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8));
    if (std::isnan(seconds) || std::isnan(tick))
        return std::nullopt;
    seconds = seconds > tick ? seconds : tick;
    // How much in one second
    memory.Store32(data + 868, SingleBits(Single(double(memory.LoadFloat(kRealOne)) / seconds)));
    return Changed(memory, ctx);
})

// Counts something a unit does (0 to 15, then from the start), so that the other consoles see that it has happened
// again.
//   In:  r3 unit
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8232A6B0, unit_action_counter_advance, {
    StoreOverlay memory(stores);
    // Not when the network decides that
    if (memory.Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) == 4)
        return ctx.r3.u32;
    uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
    uint16_t next = uint16_t((memory.Load16(data + 600) + 1) & 15);
    memory.Store16(data + 600, next);
    memory.Store16(data + 604, next);
    return Changed(memory, ctx);
})

// Lets a unit's camouflage come and go, a little each tick.
//   In:  r3 unit {+372 flags, +856 level, +860 target, +864 how much of the effect is shown, +868 rate}
//   Out: r3 as it came, or what the network function left
// (name unconfirmed)
H3_REPLACE_STORES(82323BC8, unit_fade_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, unit = ctx.r3.u32, result = unit, data = ObjectData(memory, ctx, unit);
    // The original leaves its registers on the stack; so do we
    h3::native::cseries::Store64(memory, sp - 40, ctx.f30.u64);
    h3::native::cseries::Store64(memory, sp - 32, ctx.f31.u64);
    uint32_t frame = h3::native::cseries::PushFrame(memory, ctx, 30, 128);
    uint32_t flags = memory.Load32(data + 372);
    double tick = real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8), zero = real(kRealZero), one = real(kRealOne);
    double level = real(data + 856), target = real(data + 860), rate = real(data + 868), shown = real(data + 864);
    if (std::isnan(tick) || std::isnan(level) || std::isnan(target) || std::isnan(rate) || std::isnan(shown))
        return std::nullopt;
    bool reached;
    // Flag 3, it is on: go toward the target, up or down
    if (((flags >> 3) & 1) != 0)
    {
        bool up = level < target;
        level = Single(Single(tick * rate) * (up ? one : real(kRealMinusOne)) + level);
        reached = up ? level > target : level < target;
    }
    else
    {
        // It is off: go down to 0
        level = Single(-(tick * rate - level));
        target = zero;
        reached = level < zero;
    }
    memory.Store32(data + 856, SingleBits(level));
    // Don't go past the target. The network has to know that it is there
    if (reached)
    {
        memory.Store32(data + 856, SingleBits(target));
        std::optional<uint32_t> noticed = h3::native::game::ObjectChanged(memory, ctx, frame, 0x82323CE8, unit);
        if (!noticed)
            return std::nullopt;
        result = *noticed;
    }
    double step = real(kVisibilityRate);
    // The effect that is shown follows in the same way, up to 1 with flag 4 and otherwise down to 0
    if (((flags >> 4) & 1) != 0)
    {
        // As much as belongs to one tick
        shown = Single(tick * step + shown);
        memory.Store32(data + 864, SingleBits(shown));
        // Never over 1
        if (shown > one)
            memory.Store32(data + 864, SingleBits(one));
    }
    else
    {
        // And down again in the same way, but never below 0
        shown = Single(-(tick * step - shown));
        memory.Store32(data + 864, SingleBits(shown));
        if (shown < zero)
            memory.Store32(data + 864, SingleBits(zero));
    }
    return result;
})
