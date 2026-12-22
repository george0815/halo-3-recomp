// Things for the menus: an element that fades in or out, two lists in order, and values between two others.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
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

    constexpr uint32_t kGameTime = 188;  // TLS 188: +12 game time

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kDoubleTwo = 0x82001258;  // 2 (64 bits)
    constexpr uint32_t kDoubleThree = 0x82000C68;  // 3 (64 bits)
    constexpr uint32_t kDoubleOne = 0x82000C88;  // 1 (64 bits)
    constexpr uint32_t kSortMode = 0x828C484C;  // how to sort what is drawn

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    float FloatFromBits(uint32_t bits)
    {
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    // What the original function leaves on the stack: its registers from "first" on, and the return address
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }
}

// Moves an element of the menu or display on by one tick, and works out whether it can be seen.
//   In:  r3 element {+0 flags, +12 and +16 its two values, +20 to +32 from and to, +36 and +40 begin and end, +44 and
//        +48 counters}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8244D7D8, widget_blend_step, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t widget = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    uint32_t flags = memory.Load32(widget + 0);
    // Is it changing now?
    if (flags & 0x4)
    {
        // It runs from the tick at +36 to the one at +40
        int32_t end = int32_t(memory.Load32(widget + 40)), start = int32_t(memory.Load32(widget + 36));
        int32_t duration = int32_t(uint32_t(end) - uint32_t(start));
        int32_t time = int32_t(memory.Load32(objects::TlsSlot(ctx, kGameTime) + 12));
        // How far along is it, and from where to where does it go?
        if (time < end && duration > 0)
        {
            int32_t elapsed = int32_t(uint32_t(time) - uint32_t(start));
            double toFirst = Real(memory, widget + 24), toSecond = Real(memory, widget + 32);
            double fromFirst = Real(memory, widget + 20), fromSecond = Real(memory, widget + 28);
            for (double v : { toFirst, toSecond, fromFirst, fromSecond })
                if (!std::isfinite(v))
                    return std::nullopt;
            // The original leaves its numbers on the stack; so do we
            stores.Store64(sp - 16, uint64_t(int64_t(duration)));
            stores.Store64(sp - 8, uint64_t(int64_t(elapsed)));
            // How much of the time has passed, 0 to 1
            double t = Single(Single(double(int64_t(elapsed))) / Single(double(int64_t(duration))));
            // Softly: 3t^2 - 2t^3 also goes from 0 to 1, but begins and ends slowly
            double s = ppc::Fnmsub(t, ppc::LoadDouble(kDoubleTwo), ppc::LoadDouble(kDoubleThree));
            s = s * t;
            s = Single(s * t);
            double one = ppc::LoadDouble(kDoubleOne);
            double first = Single(toFirst * s);
            double second = Single(toSecond * s);
            // That part of the way from one value to the other
            double rest = one - s;
            memory.Store32(widget + 16, SingleBits(rest * fromFirst + first));
            memory.Store32(widget + 12, SingleBits(rest * fromSecond + second));
        }
        else
        {
            // The time is over: the last values, and it no longer changes
            uint32_t first = FloatRegisterBits(memory.Load32(widget + 24));
            uint32_t second = FloatRegisterBits(memory.Load32(widget + 32));
            memory.Store32(widget + 16, first);
            memory.Store32(widget + 12, second);
            memory.Store32(widget + 0, flags & 0xFFFFFFFB);
            memory.Store32(widget + 48, 3);
        }
    }
    uint32_t current = memory.Load32(widget + 0);
    // Can it be seen? When it isn't completely clear, or a flag or counter says so
    bool visible = Real(memory, widget + 12) > Real(kRealZero) || (current & 0x8) != 0 || int32_t(memory.Load32(widget + 48)) > 0;
    memory.Store32(widget + 0, visible ? (current | 2) : (current & 0xFFFFFFFD));
    // Count both counters down
    int32_t hold = int32_t(memory.Load32(widget + 48));
    if (hold > 0)
        memory.Store32(widget + 48, uint32_t(hold - 1));
    // As long as this one runs, the flag is on; after that it is off
    int32_t pulse = int32_t(memory.Load32(widget + 44));
    if (pulse > 0)
    {
        uint32_t next = memory.Load32(widget + 0) | 1;
        memory.Store32(widget + 44, uint32_t(pulse - 1));
        memory.Store32(widget + 0, next);
    }
    else
    {
        memory.Store32(widget + 0, memory.Load32(widget + 0) & 0xFFFFFFFE);
    }
    return widget;
})

// Puts something into a list of the 16 best.
//   In:  r3 what; f1 how good; r5 list of how good each is; r6 list of what; r7 where how many there are is
//   Out: r3 = its place, or NONE when the list is full of better ones
// (name unconfirmed)
H3_REPLACE_STORES(8245D440, best_sixteen_insert, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t value = ctx.r3.u32, keys = ctx.r5.u32, values = ctx.r6.u32, countAddress = ctx.r7.u32;
    double key = ctx.f1.f64;
    StoreOverlay memory(stores);
    int32_t count = int32_t(memory.Load32(countAddress));
    int32_t slot;
    // There is room: begin at the end
    if (count < 16)
    {
        slot = count;
        memory.Store32(countAddress, uint32_t(count + 1));
    }
    else
    {
        if (count > 16)
            return std::nullopt;
        // Full: it has to be better than the last one, which drops out
        if (!(Real(memory, keys + uint32_t(count) * 4 - 4) < key))
            return 0xFFFFFFFFu;
        slot = count - 1;
    }
    if (slot == -1)
        return 0xFFFFFFFFu;
    // Move all that are worse down by one
    while (slot > 0)
    {
        uint32_t previous = memory.Load32(keys + uint32_t(slot - 1) * 4);
        if (!(double(FloatFromBits(previous)) < key))
            break;
        uint32_t moved = memory.Load32(values + uint32_t(slot - 1) * 4);
        memory.Store32(keys + uint32_t(slot) * 4, FloatRegisterBits(previous));
        memory.Store32(values + uint32_t(slot) * 4, moved);
        slot--;
    }
    // And put it there
    memory.Store32(keys + uint32_t(slot) * 4, SingleBits(key));
    memory.Store32(values + uint32_t(slot) * 4, value);
    return uint32_t(slot);
})

// Whether one thing has to be drawn after another. Used for sorting things one can see through: they are drawn from
// back to front.
//   In:  r3 and r4 numbers of the two; r5 list (164 bytes each) {+0 has a plane, +4 distance, +8 point, +20 plane,
//        +36 layer}
//   Out: r3 = 1 when the first is drawn after the second, else 0
// (name unconfirmed)
H3_REPLACE_STORES(82463400, draw_order_compare, {
    uint32_t sp = ctx.r1.u32;
    uint32_t a = ctx.r5.u32 + (ctx.r3.u32 & 0xFFFF) * 164, b = ctx.r5.u32 + (ctx.r4.u32 & 0xFFFF) * 164;
    int32_t layerA = int32_t(objects::Load32(a + 36)), layerB = int32_t(objects::Load32(b + 36));
    // First by layer
    if (layerA != layerB)
        return layerA > layerB ? 1u : 0u;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint8_t flagA = objects::Load8(a + 0);
    // Then by distance, unless just one of them has a plane (a pane of glass, for example)
    if (objects::Load16(kSortMode) != 2 || uint32_t(flagA) + objects::Load8(b + 0) != 1)
        return Real(a + 4) > Real(b + 4) ? 1u : 0u;
    // Then it matters on which side of the plane the other one is
    uint32_t point = flagA != 0 ? b + 8 : a + 8;
    uint32_t plane = flagA != 0 ? a + 20 : b + 20;
    uint32_t below = flagA != 0 ? 1u : 0u, above = flagA != 0 ? 0u : 1u;
    uint32_t p[3], n[4];
    for (uint32_t i = 0; i < 3; i++)
        p[i] = objects::Load32(point + 4 * i);
    for (uint32_t i = 0; i < 4; i++)
        n[i] = objects::Load32(plane + 4 * i);
    for (uint32_t i = 0; i < 3; i++)
        // The original leaves its numbers on the stack; so do we
        stores.Store32(sp - 32 + 4 * i, p[i]);
    for (uint32_t i = 0; i < 4; i++)
        stores.Store32(sp - 16 + 4 * i, n[i]);
    auto f = [](uint32_t bits) { return double(FloatFromBits(bits)); };
    // How far is the point in front of the plane (below 0: behind)?
    double d = Single(f(n[0]) * f(p[0]));
    d = Single(f(p[1]) * f(n[1]) + d);
    d = Single(f(p[2]) * f(n[2]) + d);
    d = Single(d - f(n[3]));
    return d < Real(kRealZero) ? below : above;
})

// Gives the values between two lists of numbers.
//   In:  r3 from; r4 to; r6 where to put them; r7 how many; f1 which part of the way, 0 to 1
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(824A3A30, array_lerp, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t from = ctx.r3.u32, to = ctx.r4.u32, out = ctx.r6.u32;
    int32_t count = ctx.r7.s32;
    double t = ctx.f1.f64;
    // Numbers that can't be right are left to the original
    if (!std::isfinite(t) || std::fabs(t) > 1e18 || count > (1 << 20))
        return std::nullopt;
    SaveGprLr(stores, ctx, 29);
    StoreOverlay memory(stores);
    for (int32_t i = 0; i < count; i++)
    {
        double a = Real(memory, from + 4 * uint32_t(i));
        double b = Real(memory, to + 4 * uint32_t(i));
        if (!std::isfinite(a) || !std::isfinite(b) || std::fabs(a) > 1e18 || std::fabs(b) > 1e18)
            return std::nullopt;
        // That part of the way from one to the other
        double span = Single(b - a);
        memory.Store32(out + 4 * uint32_t(i), SingleBits(span * t + a));
    }
    return from;
})
