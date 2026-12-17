// UI-range sort and blend writers (docs/ROADMAP.md 6.4; addresses
// 8244-824A): a widget's timed smoothstep blend and flag step, a sorted
// sixteen-entry insert, a draw-order comparison with a plane test and an
// array lerp, decompiled as H3_REPLACE_STORES (replace.h). None of them
// calls anything (824A3A30 saves registers with __savegprlr_29; the others
// convert or copy through the red zone: all recorded). Float natives
// decline when the host is in flush mode (ppc::FlushModeOn); 8244D7D8 and
// 824A3A30 also decline non-finite or very large inputs to their
// arithmetic (no NaN or infinity is generated then). Reads that follow a
// store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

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

    // lis -32254 (0x82020000) + 9500 = 0x8202251C (0.0). lis -32256
    // (0x82000000) + 4696 = 0x82001258 (double 2.0), + 3176 = 0x82000C68
    // (double 3.0), + 3208 = 0x82000C88 (double 1.0). lis -32116
    // (0x828C0000) + 18508 = 0x828C484C (u16 sort mode).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kDoubleTwo = 0x82001258;
    constexpr uint32_t kDoubleThree = 0x82000C68;
    constexpr uint32_t kDoubleOne = 0x82000C88;
    constexpr uint32_t kSortMode = 0x828C484C;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    float FloatFromBits(uint32_t bits)
    {
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    // __savegprlr_N: rN .. r31 at -8 x (33 - N) .. -16 from the caller's
    // r1, LR (r12) at -8.
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }
}

// widget_blend_step(r3 widget) -> r3 as it came. Flags +0 bit 4: game
// time before +40 and +40 - +36 > 0 -> t = single(single(time - +36) /
// single(+40 - +36)) (std -16 / -8 recorded), s = single((3 - 2t) t t) in
// double (fnmsub, 2.0 / 3.0 doubles at 0x82001258 / 0x82000C68), +16 =
// single((1 - s) +20 + single(s +24)), +12 = single((1 - s) +28 +
// single(s +32)) (fmadd in double); else +16 = +24, +12 = +32 (copied),
// bit 4 cleared, +48 = 3. Then bit 2 = (+12 > 0.0 or bit 8 or s32 +48 >
// 0); +48 > 0 -> - 1; +44 > 0 -> - 1 and bit 1 set, else bit 1 cleared.
// Declines non-finite +20..+32 on the blend (name unconfirmed).
H3_REPLACE_STORES(8244D7D8, widget_blend_step, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t widget = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    uint32_t flags = memory.Load32(widget + 0);
    if (flags & 0x4)
    {
        int32_t end = int32_t(memory.Load32(widget + 40)), start = int32_t(memory.Load32(widget + 36));
        int32_t duration = int32_t(uint32_t(end) - uint32_t(start));
        int32_t time = int32_t(memory.Load32(objects::TlsSlot(ctx, kGameTime) + 12));
        if (time < end && duration > 0)
        {
            int32_t elapsed = int32_t(uint32_t(time) - uint32_t(start));
            double toFirst = Real(memory, widget + 24), toSecond = Real(memory, widget + 32);
            double fromFirst = Real(memory, widget + 20), fromSecond = Real(memory, widget + 28);
            for (double v : { toFirst, toSecond, fromFirst, fromSecond })
                if (!std::isfinite(v))
                    return std::nullopt;
            stores.Store64(sp - 16, uint64_t(int64_t(duration)));
            stores.Store64(sp - 8, uint64_t(int64_t(elapsed)));
            double t = Single(Single(double(int64_t(elapsed))) / Single(double(int64_t(duration))));
            double s = ppc::Fnmsub(t, ppc::LoadDouble(kDoubleTwo), ppc::LoadDouble(kDoubleThree));
            s = s * t;
            s = Single(s * t);
            double one = ppc::LoadDouble(kDoubleOne);
            double first = Single(toFirst * s);
            double second = Single(toSecond * s);
            double rest = one - s;
            memory.Store32(widget + 16, SingleBits(rest * fromFirst + first));
            memory.Store32(widget + 12, SingleBits(rest * fromSecond + second));
        }
        else
        {
            uint32_t first = FloatRegisterBits(memory.Load32(widget + 24));
            uint32_t second = FloatRegisterBits(memory.Load32(widget + 32));
            memory.Store32(widget + 16, first);
            memory.Store32(widget + 12, second);
            memory.Store32(widget + 0, flags & 0xFFFFFFFB);
            memory.Store32(widget + 48, 3);
        }
    }
    uint32_t current = memory.Load32(widget + 0);
    bool visible = Real(memory, widget + 12) > Real(kRealZero) || (current & 0x8) != 0 || int32_t(memory.Load32(widget + 48)) > 0;
    memory.Store32(widget + 0, visible ? (current | 2) : (current & 0xFFFFFFFD));
    int32_t hold = int32_t(memory.Load32(widget + 48));
    if (hold > 0)
        memory.Store32(widget + 48, uint32_t(hold - 1));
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

// sorted_insert_16(r3 value, r5 keys, r6 values, r7 count, f1 key) -> r3 =
// the slot, or -1. Count below 16: slot = count, count + 1; else (16; more
// declines) keys[15] `bge` f1 (not below it, NaN too) -> -1, else slot 15
// (the last dropped). Entries with keys below f1 (`bge` stops: NaN stops)
// move up one; keys[slot] = single(f1), values[slot] = r3 (name
// unconfirmed).
H3_REPLACE_STORES(8245D440, sorted_insert_16, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t value = ctx.r3.u32, keys = ctx.r5.u32, values = ctx.r6.u32, countAddress = ctx.r7.u32;
    double key = ctx.f1.f64;
    StoreOverlay memory(stores);
    int32_t count = int32_t(memory.Load32(countAddress));
    int32_t slot;
    if (count < 16)
    {
        slot = count;
        memory.Store32(countAddress, uint32_t(count + 1));
    }
    else
    {
        if (count > 16)
            return std::nullopt;
        if (!(Real(memory, keys + uint32_t(count) * 4 - 4) < key))
            return 0xFFFFFFFFu;
        slot = count - 1;
    }
    if (slot == -1)
        return 0xFFFFFFFFu;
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
    memory.Store32(keys + uint32_t(slot) * 4, SingleBits(key));
    memory.Store32(values + uint32_t(slot) * 4, value);
    return uint32_t(slot);
})

// draw_order_compare(r3 / r4 entry indices, r5 entries) -> r3 1 when the
// first draws after the second, else 0. Entries 164 bytes at r5 + 164
// (index & 0xFFFF): s32 +36 differ -> first > second (signed). Same, sort
// mode u16 0x828C484C == 2 and exactly one of the bytes +0 set: the set
// one's plane (+20..+32: normal, distance) against the other's point
// (+8..+16), both copied through the red zone (-32..-24 / -16..-4,
// recorded): single(single(single(n.x p.x) + p.y n.y) + p.z n.z) - d < 0.0
// -> (first set ? 1 : 0), else the opposite. Otherwise +4 reals: first >
// second (name unconfirmed).
H3_REPLACE_STORES(82463400, draw_order_compare, {
    uint32_t sp = ctx.r1.u32;
    uint32_t a = ctx.r5.u32 + (ctx.r3.u32 & 0xFFFF) * 164, b = ctx.r5.u32 + (ctx.r4.u32 & 0xFFFF) * 164;
    int32_t layerA = int32_t(objects::Load32(a + 36)), layerB = int32_t(objects::Load32(b + 36));
    if (layerA != layerB)
        return layerA > layerB ? 1u : 0u;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint8_t flagA = objects::Load8(a + 0);
    if (objects::Load16(kSortMode) != 2 || uint32_t(flagA) + objects::Load8(b + 0) != 1)
        return Real(a + 4) > Real(b + 4) ? 1u : 0u;
    uint32_t point = flagA != 0 ? b + 8 : a + 8;
    uint32_t plane = flagA != 0 ? a + 20 : b + 20;
    uint32_t below = flagA != 0 ? 1u : 0u, above = flagA != 0 ? 0u : 1u;
    uint32_t p[3], n[4];
    for (uint32_t i = 0; i < 3; i++)
        p[i] = objects::Load32(point + 4 * i);
    for (uint32_t i = 0; i < 4; i++)
        n[i] = objects::Load32(plane + 4 * i);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(sp - 32 + 4 * i, p[i]);
    for (uint32_t i = 0; i < 4; i++)
        stores.Store32(sp - 16 + 4 * i, n[i]);
    auto f = [](uint32_t bits) { return double(FloatFromBits(bits)); };
    double d = Single(f(n[0]) * f(p[0]));
    d = Single(f(p[1]) * f(n[1]) + d);
    d = Single(f(p[2]) * f(n[2]) + d);
    d = Single(d - f(n[3]));
    return d < Real(kRealZero) ? below : above;
})

// array_lerp(r3 from, r4 to, r6 out, r7 count, f1 t) -> r3 as it came.
// out[i] = single(single(to[i] - from[i]) x t + from[i]) (fmadds), in
// order (the original unrolls by four; each element is read just before
// its store). __savegprlr_29 recorded. Declines non-finite or very large
// elements / t (name unconfirmed).
H3_REPLACE_STORES(824A3A30, array_lerp, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t from = ctx.r3.u32, to = ctx.r4.u32, out = ctx.r6.u32;
    int32_t count = ctx.r7.s32;
    double t = ctx.f1.f64;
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
        double span = Single(b - a);
        memory.Store32(out + 4 * uint32_t(i), SingleBits(span * t + a));
    }
    return from;
})
