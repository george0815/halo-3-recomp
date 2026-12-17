// User-interface-range render state writers (docs/ROADMAP.md 6.4;
// addresses 8244-824E): the 112-byte draw state initializers (a 1.0
// color, 0.0 transforms) and their copies of a source's fields, record
// clears, scaled bounds, a centered rectangle, a five-entry gradient table
// and a clamped angle, decompiled as H3_REPLACE_STORES (replace.h). None
// of them calls anything; every original is frameless (8248E160 builds
// its 16-byte default in the red zone, 824562C0 converts its index there:
// both recorded). Float natives with arithmetic decline when the host is
// in flush mode (ppc::FlushModeOn) and where two NaN operands could meet
// (the host picks the NaN by operand order). Reads that follow a store go
// through a StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    // lis -32254 (0x82020000) + 9500 = 0x8202251C (0.0); - 800 from it:
    // 0x820221FC (1.0), + 2212: 0x82022DC0 (0.5). + 8700 = 0x820221FC, +
    // 800 more: 0.0. 0x82022DC0 + 29668 = 0x8202A1A4 (4.0). 0x820221FC +
    // 11736 = 0x82024FD4 (pi / 180). lis -32250 (0x82060000) - 31212 =
    // 0x82058614 (179.9).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealFour = 0x8202A1A4;
    constexpr uint32_t kDegreesToRadians = 0x82024FD4;
    constexpr uint32_t kMaximumAngle = 0x82058614;
    // lis -32256 (0x82000000) + 2496 = 0x820009C0; lis 30561 | 25444 =
    // 0x77616364: 8248E160's red-zone default.
    constexpr uint32_t kDefaultPointer = 0x820009C0;
    constexpr uint32_t kDefaultTag = 0x77616364;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // The 112-byte draw state's defaults (8248B028 / 824E5638 / 824E6908's
    // shared prefix): +32..+44 = 1.0; +48 / +52 / +56 = 0.0, +60 / +64 =
    // 1.0, +68..+80 = 0.0, +84 = 1.0, +88..+100 = 0.0; u16 +104 / +106 and
    // +108 = 0 (wordFirst: +108 before the halves, as 824E5638 stores).
    void DrawStateDefaults(StoreOverlay& memory, uint32_t state, bool wordFirst)
    {
        uint32_t one = objects::Load32(kRealOne), zero = objects::Load32(kRealZero);
        for (uint32_t o = 32; o <= 44; o += 4)
            memory.Store32(state + o, one);
        const uint32_t offsets[] = { 48, 52, 56, 60, 64, 68, 72, 76, 80, 84, 88, 92, 96, 100 };
        for (uint32_t o : offsets)
            memory.Store32(state + o, (o == 60 || o == 64 || o == 84) ? one : zero);
        if (wordFirst)
            memory.Store32(state + 108, 0);
        memory.Store16(state + 104, 0);
        memory.Store16(state + 106, 0);
        if (!wordFirst)
            memory.Store32(state + 108, 0);
    }
}

// draw_state_initialize(r4 state) -> r3 as it came: the defaults
// (+32..+44 = 1.0 at 0x820221FC, +60 / +64 / +84 = 1.0, the other reals
// +48..+100 = 0.0 at 0x8202251C, u16 +104 / +106 and +108 = 0) (name
// unconfirmed).
H3_REPLACE_STORES(8248B028, draw_state_initialize, {
    StoreOverlay memory(stores);
    DrawStateDefaults(memory, ctx.r4.u32, false);
    return ctx.r3.u32;
})

// draw_state_initialize_from_word(r3 source, r4 state) -> r3 as it came:
// the defaults (+108 stored before the halves), +32..+44 = 1.0 again,
// +108 = source +288 (name unconfirmed).
H3_REPLACE_STORES(824E5638, draw_state_initialize_from_word, {
    uint32_t source = ctx.r3.u32, state = ctx.r4.u32;
    StoreOverlay memory(stores);
    DrawStateDefaults(memory, state, true);
    uint32_t one = objects::Load32(kRealOne);
    for (uint32_t o = 32; o <= 44; o += 4)
        memory.Store32(state + o, one);
    memory.Store32(state + 108, memory.Load32(source + 288));
    return source;
})

// draw_state_initialize_from_pair(r3 source, r4 state) -> r3 as it came:
// the defaults, then u16 +104 = source +276, u16 +106 = source +278 (name
// unconfirmed).
H3_REPLACE_STORES(824E6908, draw_state_initialize_from_pair, {
    uint32_t source = ctx.r3.u32, state = ctx.r4.u32;
    StoreOverlay memory(stores);
    DrawStateDefaults(memory, state, false);
    memory.Store16(state + 104, memory.Load16(source + 276));
    memory.Store16(state + 106, memory.Load16(source + 278));
    return source;
})

// draw_record_initialize(r3 record) -> r3 as it came: words +4..+72 = 0
// (+24 as one std), +76 / +80 = 0.0, +84 = 1.0, +88..+100 = 0, u16 +104
// / +106 and +108 = 0, then +32..+44 / +60 / +64 = 1.0 and +96 / +100 =
// 0.0, in the original's order (1.0 at 0x820221FC, 0.0 800 past it) (name
// unconfirmed).
H3_REPLACE_STORES(824E4C10, draw_record_initialize, {
    uint32_t record = ctx.r3.u32;
    uint32_t one = objects::Load32(kRealOne), zero = objects::Load32(kRealOne + 800);
    for (uint32_t o = 4; o <= 16; o += 4)
        stores.Store32(record + o, 0);
    stores.Store64(record + 24, 0);
    for (uint32_t o = 32; o <= 72; o += 4)
        stores.Store32(record + o, 0);
    stores.Store32(record + 76, zero);
    stores.Store32(record + 80, zero);
    stores.Store32(record + 84, one);
    for (uint32_t o = 88; o <= 100; o += 4)
        stores.Store32(record + o, 0);
    stores.Store32(record + 32, one);
    stores.Store16(record + 104, 0);
    stores.Store32(record + 36, one);
    stores.Store16(record + 106, 0);
    stores.Store32(record + 40, one);
    stores.Store32(record + 108, 0);
    stores.Store32(record + 44, one);
    stores.Store32(record + 64, one);
    stores.Store32(record + 60, one);
    stores.Store32(record + 100, zero);
    stores.Store32(record + 96, zero);
    return record;
})

// record_104_clear(r3 record) -> r3 as it came: words +0..+28 = 0, +16..
// +28 = 0.0 (0x8202251C), +48 = NONE, +52..+96 = 0, +100 = NONE, then
// +52 / +56 / +64 / +68 / +76 / +80 / +88 / +92 = 0 again (name
// unconfirmed).
H3_REPLACE_STORES(824E18B8, record_104_clear, {
    uint32_t record = ctx.r3.u32;
    uint32_t zero = objects::Load32(kRealZero);
    for (uint32_t o = 0; o <= 28; o += 4)
        stores.Store32(record + o, 0);
    stores.Store32(record + 28, zero);
    stores.Store32(record + 48, 0xFFFFFFFF);
    stores.Store32(record + 24, zero);
    stores.Store32(record + 20, zero);
    stores.Store32(record + 16, zero);
    for (uint32_t o = 52; o <= 96; o += 4)
        stores.Store32(record + o, 0);
    stores.Store32(record + 100, 0xFFFFFFFF);
    const uint32_t again[] = { 52, 56, 64, 68, 76, 80, 88, 92 };
    for (uint32_t o : again)
        stores.Store32(record + o, 0);
    return record;
})

// record_44_initialize(r3 record) -> r3 as it came: +0 / +4 / +12..+40 =
// 0, u16 +8 / +10 = 0; a 16-byte default built in the red zone (-32..-26
// halves 0, -16 = 0x77616364, -12 = 0x820009C0, -8 = 0, -4 = NONE; all
// recorded) read back: +12 / +20 = the 8 bytes at -32 (std), +28..+40 =
// the 16 at -16 (name unconfirmed).
namespace
{
    // record_44_initialize's body (8248E160, frameless) at the stack
    // pointer sp (its red-zone default) through memory.
    uint32_t Record44Initialize(StoreOverlay& memory, uint32_t record, uint32_t sp)
    {
        memory.Store32(record + 0, 0);
        memory.Store32(sp - 12, kDefaultPointer);
        memory.Store32(record + 4, 0);
        memory.Store16(record + 8, 0);
        memory.Store16(record + 10, 0);
        memory.Store16(sp - 32, 0);
        memory.Store32(record + 12, 0);
        memory.Store16(sp - 30, 0);
        memory.Store32(record + 16, 0);
        memory.Store16(sp - 28, 0);
        memory.Store32(record + 20, 0);
        memory.Store16(sp - 26, 0);
        memory.Store32(record + 24, 0);
        memory.Store32(sp - 16, kDefaultTag);
        memory.Store32(sp - 8, 0);
        memory.Store32(sp - 4, 0xFFFFFFFF);
        uint32_t high = memory.Load32(sp - 32), low = memory.Load32(sp - 28);
        uint32_t a = memory.Load32(sp - 16), b = memory.Load32(sp - 12), c = memory.Load32(sp - 8);
        memory.Store32(record + 28, 0);
        uint32_t d = memory.Load32(sp - 4);
        memory.Store32(record + 32, 0);
        memory.Store32(record + 36, 0);
        memory.Store32(record + 40, 0);
        memory.Store32(record + 12, high);
        memory.Store32(record + 16, low);
        memory.Store32(record + 20, high);
        memory.Store32(record + 24, low);
        memory.Store32(record + 28, a);
        memory.Store32(record + 32, b);
        memory.Store32(record + 36, c);
        memory.Store32(record + 40, d);
        return record;
    }
}

H3_REPLACE_STORES(8248E160, record_44_initialize, {
    StoreOverlay memory(stores);
    return Record44Initialize(memory, ctx.r3.u32, ctx.r1.u32);
})

// record_60_initialize(r3 record) -> r3: __savegprlr_29 and the 128-byte
// frame recorded. +0 .. +12 = 0; record_44_initialize(+16)
// (Record44Initialize at our frame); then a 16-byte default at frame +80
// (0x626D7033, 0x820009C0, 0, NONE; stored in the listing's order among
// the record's) copied to +0 .. +12; +16 +44 .. +56 / +84 / +88 = 0, u16
// +76 .. +82 = 0, +56 / +72 = NONE (offsets from +16; name unconfirmed).
H3_REPLACE_STORES(8248E0A8, record_60_initialize, {
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 128, inner = record + 16;
    h3::native::cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    h3::native::cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    h3::native::cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    for (uint32_t i = 0; i < 4; i++)
        memory.Store32(record + 4 * i, 0);
    Record44Initialize(memory, inner, frame);
    memory.Store32(frame + 88, 0);
    memory.Store32(inner + 44, 0);
    memory.Store32(inner + 48, 0);
    memory.Store32(inner + 52, 0);
    memory.Store32(inner + 56, 0);
    memory.Store16(inner + 76, 0);
    memory.Store32(frame + 84, kDefaultPointer);
    memory.Store32(frame + 80, 0x626D7033);
    memory.Store16(inner + 78, 0);
    memory.Store16(inner + 80, 0);
    memory.Store16(inner + 82, 0);
    memory.Store32(frame + 92, 0xFFFFFFFF);
    uint32_t words[4];
    for (uint32_t i = 0; i < 4; i++)
        words[i] = memory.Load32(frame + 80 + 4 * i);
    memory.Store32(inner + 84, 0);
    memory.Store32(inner + 88, 0);
    memory.Store32(inner + 56, 0xFFFFFFFF);
    memory.Store32(inner + 72, 0xFFFFFFFF);
    for (uint32_t i = 0; i < 4; i++)
        memory.Store32(record + 4 * i, words[i]);
    return record;
})

// ui_record_get_scaled_bounds(r3 record, r4 out) -> r4: out = the four
// words at +112 (each reread from out as stored), then out[i] =
// single(+272 + 4i x out[i]) (fmuls, the scale first). Two NaN operands
// decline (name unconfirmed).
H3_REPLACE_STORES(824E5F40, ui_record_get_scaled_bounds, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    double values[4];
    for (uint32_t i = 0; i < 4; i++)
    {
        memory.Store32(out + 4 * i, memory.Load32(record + 112 + 4 * i));
        values[i] = Real(memory, out + 4 * i);
    }
    // The last value is read again after the third product is stored.
    for (uint32_t i = 0; i < 4; i++)
    {
        double scale = Real(memory, record + 272 + 4 * i);
        double value = i == 3 ? Real(memory, out + 12) : values[i];
        if (std::isnan(scale) && std::isnan(value))
            return std::nullopt;
        memory.Store32(out + 4 * i, SingleBits(Single(scale * value)));
    }
    return out;
})

// rectangle_from_center_extents(r3 source, r4 out) -> r3 as it came: out
// +8 / +28..+40 = 0.0 (0x8202251C), +16 / +12 / +24 / +20 = source +24 /
// +20 / +16 / +12 (lfs / stfs: signaling NaNs come back quiet); out +4 =
// single(single(single(+8 + 1.0) x 0.5) x single(+64 - +60) + +60), out
// +0 = the same from +4, +56 - +52, +52 (fmadds unfused). Inputs: all
// finite but at most one NaN, else declined (no infinity, so no NaN is
// generated next to another) (name unconfirmed).
H3_REPLACE_STORES(8249D718, rectangle_from_center_extents, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t source = ctx.r3.u32, out = ctx.r4.u32;
    double sy = Real(source + 8), sx = Real(source + 4);
    double y0 = Real(out + 60), y1 = Real(out + 64), x0 = Real(out + 52), x1 = Real(out + 56);
    int nans = 0;
    for (double v : { sy, sx, y0, y1, x0, x1 })
    {
        if (std::isnan(v))
            nans++;
        else if (!std::isfinite(v))
            return std::nullopt;
    }
    if (nans > 1)
        return std::nullopt;
    uint32_t c24 = objects::Load32(source + 24), c20 = objects::Load32(source + 20);
    uint32_t c16 = objects::Load32(source + 16), c12 = objects::Load32(source + 12);
    double one = Real(kRealOne), half = Real(kRealHalf);
    uint32_t zero = SingleBits(Real(kRealZero));
    double fy = Single(sy + one), fx = Single(sx + one);
    stores.Store32(out + 8, zero);
    stores.Store32(out + 28, zero);
    stores.Store32(out + 32, zero);
    stores.Store32(out + 36, zero);
    stores.Store32(out + 40, zero);
    double dy = Single(y1 - y0);
    fy = Single(fy * half);
    stores.Store32(out + 16, objects::FloatRegisterBits(c24));
    fx = Single(fx * half);
    stores.Store32(out + 12, objects::FloatRegisterBits(c20));
    double dx = Single(x1 - x0);
    stores.Store32(out + 24, objects::FloatRegisterBits(c16));
    stores.Store32(out + 20, objects::FloatRegisterBits(c12));
    stores.Store32(out + 4, SingleBits(Single(fy * dy + y0)));
    stores.Store32(out + 0, SingleBits(Single(fx * dx + x0)));
    return source;
})

// gradient_table_build(r3 pairs, r4 out, f1, r6 byte flag) -> r3 + 40 (the
// original leaves its advanced pointer): for i = 0, 2, .., 8 and the pair
// (a, b) at r3 + 4i: s = single(b + a); s above 0.0 (`ble`: NaN not) ->
// v = single(single(single(i) - 4.0) - single(a / s)) (i converted through
// the red zone at -16, recorded), else v = 0.5. Out entry (16 bytes): +0
// / +4 = (v, f1) with the flag set, (f1, v) without; +8 = s, +12 = 0.0.
// Pairs with both values NaN decline (name unconfirmed).
H3_REPLACE_STORES(824562C0, gradient_table_build, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t pairs = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32;
    bool flag = uint8_t(ctx.r6.u32) != 0;
    double f1 = ctx.f1.f64;
    StoreOverlay memory(stores);
    double zero = Real(kRealZero), four = Real(kRealFour), half = Real(kRealHalf);
    uint32_t zeroBits = SingleBits(zero);
    for (int32_t i = 0; i < 10; i += 2, pairs += 8, out += 16)
    {
        double a = Real(memory, pairs + 0), b = Real(memory, pairs + 4);
        if (std::isnan(a) && std::isnan(b))
            return std::nullopt;
        double s = Single(b + a);
        double v = half;
        if (s > zero)
        {
            double q = Single(a / s);
            stores.Store64(sp - 16, uint64_t(int64_t(i)));
            double t = Single(Single(double(int64_t(i))) - four);
            v = Single(t - q);
        }
        memory.Store32(out + 0, SingleBits(flag ? v : f1));
        memory.Store32(out + 4, SingleBits(flag ? f1 : v));
        memory.Store32(out + 8, SingleBits(s));
        memory.Store32(out + 12, zeroBits);
    }
    return pairs;
})

// view_angle_set_degrees(f1 degrees) -> r3 as it came: TLS 164 +24 = 0,
// +88 = single(clamp(f1) x pi / 180) (0x82024FD4); clamp: f1 above 1.0
// (`ble`) and below 179.9 (0x82058614, `bge`) -> f1, above 1.0 otherwise
// -> 179.9, else (NaN included) 1.0 (name unconfirmed).
H3_REPLACE_STORES(8244D370, view_angle_set_degrees, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t globals = objects::TlsSlot(ctx, 164);
    double degrees = ctx.f1.f64;
    double clamped = Real(kRealOne);
    stores.Store32(globals + 24, 0);
    if (degrees > clamped)
    {
        clamped = Real(kMaximumAngle);
        if (degrees < clamped)
            clamped = degrees;
    }
    stores.Store32(globals + 88, SingleBits(Single(clamped * Real(kDegreesToRadians))));
    return ctx.r3.u32;
})
