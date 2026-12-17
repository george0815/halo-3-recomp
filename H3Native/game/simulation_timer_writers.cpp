// Simulation-range timer and table writers (docs/ROADMAP.md 6.4; addresses
// 821F-8233): a loading progress fraction, a keyed fade lookup, a keyed
// record slot find-or-add, a point's quantized position in a box, a pair
// of decaying counters, the camera globals' reset, a state machine's step
// and a collision surface reference's build (its plane fetched, negated
// by the surface's bit), decompiled as H3_REPLACE_STORES (replace.h). None
// of them calls anything (8233DEA8 / 8223BC40 save registers with
// __savegprlr_29 / 27, 8232FF10 stores r30 / r31 in the red zone, the
// conversions go through the red zone: all recorded). Float natives
// decline when the host is in flush mode (ppc::FlushModeOn); 8232FF10 and
// 82338E98 also decline the inputs that could make a NaN (host NaN bits /
// operand order). Loops whose counts are read from memory decline past
// the array's capacity. Reads that follow a store go through a
// StoreOverlay. Names are guesses ("name unconfirmed").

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

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kGameTime = 188;   // TLS 188: +4 s16 ticks per second, +12 game time
    constexpr uint32_t kFades = 300;      // TLS 300: 32 20-byte entries, keys at +640
    constexpr uint32_t kStates = 108;     // TLS 108: 1316-byte elements
    constexpr uint32_t kSurfaceSet = 116; // TLS 116: a table index
    constexpr uint32_t kStateBytes = 1316;

    // lis -32254 (0x82020000) + 8700 = 0x820221FC (1.0); + 800 =
    // 0x8202251C (0.0); 0x820221FC + 10000 = 0x8202490C (1e-4), + 3012 =
    // 0x82022DC0 (0.5), + 8412 = 0x820242D8 (2.0). lis -32254 + 10320 =
    // 0x82022850 (10.0), + 15412 more = 0x82026484 (1.5). lis -32253
    // (0x82030000) + 14064 = 0x820336F0 (1000.0, 8233E310's). lis -32256 (0x82000000) +
    // 2576 = 0x82000A10 (2.25), + 2688 = 0x82000A80 (65535.0).
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealEpsilon = 0x8202490C;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kRealTen = 0x82022850;
    constexpr uint32_t kRealOneAndHalf = 0x82026484;
    constexpr uint32_t kRealRadiusSquared = 0x82000A10;
    constexpr uint32_t kRealQuantizeScale = 0x82000A80;
    // lis -32098 (0x829E0000) - 15872 = 0x829DC200 (loading globals: +12300
    // / +12308 words, +12320 state, byte +12876); lis -32138 (0x82760000) -
    // 8596 = 0x8275DE6C (byte +21, word +8). lis -32116 (0x828C0000) +
    // 16368 = 0x828C3FF0 (camera globals). lis -32252 (0x82040000) - 21872
    // = 0x8203AA90 (0, 0, 0); + 56 + 4 = 0x8203AACC (1, 0, 0); + 56 + 16 =
    // 0x8203AAD8; + 108 + 28 = 0x8203AB18 (0, 0, -1). lis -32129
    // (0x827F0000) - 22304 = 0x827EA8E0 (a data array: 24-byte elements).
    constexpr uint32_t kLoadingGlobals = 0x829DC200;
    constexpr uint32_t kLoadingSource = 0x8275DE6C;
    constexpr uint32_t kCameraGlobals = 0x828C3FF0;
    constexpr uint32_t kVectorZero = 0x8203AA90;
    constexpr uint32_t kVectorForward = 0x8203AACC;
    constexpr uint32_t kVectorUpAxis = 0x8203AAD8;
    constexpr uint32_t kVectorDown = 0x8203AB18;
    constexpr uint32_t kStateKinds = 0x827EA8E0;
    // lis -32131 (0x827D0000) - 248 = 0x827CFF08 (structure globals: +24
    // 108-byte instances), - 244 = 0x827CFF0C (the tag table: 8-byte
    // entries, address at +4), - 2552 = 0x827CF608 (per-TLS-116 surface
    // tables: 256 words each, or 12-byte entries from +68 with a
    // reference). lis -32129 (0x827F0000) - 29624 = 0x827E8C48 (the
    // fetched plane).
    constexpr uint32_t kStructureGlobals = 0x827CFF08;
    constexpr uint32_t kTagTable = 0x827CFF0C;
    constexpr uint32_t kSurfaceTables = 0x827CF608;
    constexpr uint32_t kFetchedPlane = 0x827E8C48;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    float FloatFromBits(uint32_t bits)
    {
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
    uint32_t Tls(const PPCContext& ctx, uint32_t slot) { return objects::TlsSlot(ctx, slot); }

    // The clamp these originals share: x > 0 and !(x < 1) -> 1, x > 0 -> x,
    // else (NaN too) 0 (`ble` / `bge` / `bgt` chain).
    double ClampUnit(double x, double zero, double one)
    {
        if (x > zero)
            return x < one ? x : one;
        return zero;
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

// loading_progress_get(r3 out real or null) -> r3 1 when there is
// progress, else 0. Globals 0x829DC200: state +12320 == 0 -> 0.0, r3 =
// byte +12876 != 0. Below 15 -> 0.0, r3 = 1. Else byte +21 of 0x8275DE6C
// set: single(single(its +8) / single(+12308)) (unsigned words through
// fcfid; std both to -16 / -8, recorded), clamped to [0, 1] (NaN -> 0);
// clear -> 1.0 (the state <= 12 branch can't be reached) (name
// unconfirmed).
H3_REPLACE_STORES(821F5280, loading_progress_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, sp = ctx.r1.u32;
    double zero = Real(kRealZero), one = Real(kRealOne);
    double value = zero;
    uint32_t result = 0;
    int32_t state = int32_t(objects::Load32(kLoadingGlobals + 12320));
    if (state == 0)
    {
        result = objects::Load8(kLoadingGlobals + 12876) != 0 ? 1u : 0u;
    }
    else
    {
        if (state >= 15)
        {
            if (objects::Load8(kLoadingSource + 21) != 0)
            {
                uint32_t done = objects::Load32(kLoadingSource + 8);
                uint32_t total = objects::Load32(kLoadingGlobals + 12308);
                stores.Store64(sp - 16, done);
                stores.Store64(sp - 8, total);
                double a = Single(double(int64_t(done))), b = Single(double(int64_t(total)));
                value = Single(a / b);
            }
            else
            {
                value = one;
            }
        }
        result = 1;
        value = ClampUnit(value, zero, one);
    }
    if (out != 0)
        stores.Store32(out, SingleBits(value));
    return result;
})

// fade_value_get(r3 key, r4 owner, r5 out real, r6 out index) -> r3 1
// found, else 0. r30 / r31 to -16 / -8 (recorded); *r6 = NONE. TLS 300:
// 32 entries of 20 bytes (+0 owner, +4 from, +8 to, +12 start tick, +16
// ticks) with keys at +640: key and owner match -> elapsed = game time -
// start; elapsed >= ticks or ticks 0 -> *r5 = to (copied), else *r5 =
// single(single(single(elapsed) / single(ticks)) x single(to - from) +
// from) (std elapsed / ticks at -32 / -24, recorded); *r6 = the index.
// Declines non-finite or very large from / to on the blend (name
// unconfirmed).
H3_REPLACE_STORES(8232FF10, fade_value_get, {
    uint32_t sp = ctx.r1.u32, outReal = ctx.r5.u32, outIndex = ctx.r6.u32;
    int32_t key = ctx.r3.s32, owner = ctx.r4.s32;
    stores.Store64(sp - 16, ctx.r30.u64);
    stores.Store64(sp - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    memory.Store32(outIndex, 0xFFFFFFFF);
    if (key == -1)
        return 0u;
    uint32_t table = memory.Load32(memory.Load32(ctx.r13.u32) + kFades);
    for (uint32_t i = 0; i < 32; i++)
    {
        if (int32_t(memory.Load32(table + 640 + 4 * i)) != key || int32_t(memory.Load32(table + 20 * i)) != owner)
            continue;
        uint32_t tick = memory.Load32(memory.Load32(memory.Load32(ctx.r13.u32) + kGameTime) + 12);
        uint32_t entry = table + 20 * i;
        uint32_t start = memory.Load32(entry + 12);
        uint32_t fromBits = memory.Load32(entry + 4);
        int32_t ticks = int32_t(memory.Load32(entry + 16));
        uint32_t toBits = memory.Load32(entry + 8);
        int32_t elapsed = int32_t(tick - start);
        if (elapsed >= ticks || ticks == 0)
        {
            memory.Store32(outReal, FloatRegisterBits(toBits));
            memory.Store32(outIndex, i);
            return 1u;
        }
        if (ppc::FlushModeOn())
            return std::nullopt;
        float from = FloatFromBits(fromBits), to = FloatFromBits(toBits);
        if (!std::isfinite(from) || !std::isfinite(to) || std::fabs(from) > 1e30f || std::fabs(to) > 1e30f)
            return std::nullopt;
        double span = Single(double(to) - double(from));
        memory.Store32(outIndex, i);
        stores.Store64(sp - 32, uint64_t(int64_t(elapsed)));
        stores.Store64(sp - 24, uint64_t(int64_t(ticks)));
        double fraction = Single(Single(double(int64_t(elapsed))) / Single(double(int64_t(ticks))));
        memory.Store32(outReal, SingleBits(fraction * span + double(from)));
        return 1u;
    }
    return 0u;
})

// keyed_record_find_or_add(r3 table, r4 key record) -> r3 = the entry's
// index, or -1. Count +416 (at most 8), 52-byte entries from +0: word +0
// == key +0, bytes +4..+15 == key +8..+19, byte +16 == key byte +136,
// single(dx^2 + ...) < 2.25 (0x82000A10; `bge`) of +24..+32 against key
// +36..+44, and the key's s16 +32 among the entry's s16 +40.. (count +48,
// at most 4; a negative count matches) -> that index. None and count < 8
// -> +416 = count + 1, entry +20 = 0, the new index. __savegprlr_29
// recorded (name unconfirmed).
H3_REPLACE_STORES(8233DEA8, keyed_record_find_or_add, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    SaveGprLr(stores, ctx, 29);
    uint32_t table = ctx.r3.u32, record = ctx.r4.u32;
    StoreOverlay memory(stores);
    int32_t count = int32_t(memory.Load32(table + 416));
    if (count > 8)
        return std::nullopt;
    if (count > 0)
    {
        uint32_t key = memory.Load32(record + 0);
        double limit = Real(kRealRadiusSquared);
        for (int32_t i = 0; i < int32_t(memory.Load32(table + 416)); i++)
        {
            uint32_t entry = table + 52 * uint32_t(i);
            if (memory.Load32(entry + 0) != key)
                continue;
            bool same = true;
            for (uint32_t b = 0; b < 12 && same; b++)
                same = memory.Load8(entry + 4 + b) == memory.Load8(record + 8 + b);
            if (!same || memory.Load8(entry + 16) != memory.Load8(record + 136))
                continue;
            double dz = Single(Real(memory, entry + 32) - Real(memory, record + 44));
            double dx = Single(Real(memory, entry + 24) - Real(memory, record + 36));
            double dy = Single(Real(memory, entry + 28) - Real(memory, record + 40));
            dz = Single(dz * dz);
            double d = Single(dx * dx + dz);
            d = Single(dy * dy + d);
            if (!(d < limit))
                continue;
            int32_t halves = int32_t(memory.Load32(entry + 48));
            if (halves > 4)
                return std::nullopt;
            int32_t j = 0;
            if (halves > 0)
            {
                int32_t wanted = int16_t(memory.Load16(record + 32));
                for (; j < halves; j++)
                    if (int16_t(memory.Load16(entry + 40 + 2 * uint32_t(j))) == wanted)
                        break;
            }
            if (j != int32_t(memory.Load32(entry + 48)))
                return uint32_t(i);
        }
    }
    if (count >= 8)
        return 0xFFFFFFFFu;
    memory.Store32(table + 416, uint32_t(count + 1));
    memory.Store32(table + 52 * uint32_t(count) + 20, 0);
    return uint32_t(count);
})

// point_quantize_in_box(r3 out u16 x3, r4 box (min / max pairs at +0 / +8
// / +16), r5 point) -> r3 as it came. Outs = 0 first; per axis with
// extent = single(max - min) > 0: t = single(single(1.0 / extent) x
// single(p - min)) clamped to [0, 1] (`ble` / `bge`: NaN -> 0), out =
// low half of fctidz(single(t x 65535.0)) (stfd at -16 recorded, lhz -10)
// (name unconfirmed).
H3_REPLACE_STORES(82335F20, point_quantize_in_box, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, box = ctx.r4.u32, point = ctx.r5.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    double extent[3];
    for (uint32_t k = 0; k < 3; k++)
        extent[k] = Single(Real(memory, box + 8 * k + 4) - Real(memory, box + 8 * k));
    memory.Store16(out + 4, 0);
    memory.Store16(out + 2, 0);
    memory.Store16(out + 0, 0);
    double scale = Real(kRealQuantizeScale);
    double zero = Real(kRealZero), one = Real(kRealOne);
    for (uint32_t k = 0; k < 3; k++)
    {
        if (!(extent[k] > zero))
            continue;
        double low = Real(memory, box + 8 * k);
        double inverse = Single(one / extent[k]);
        double d = Single(Real(memory, point + 4 * k) - low);
        double t = Single(inverse * d);
        double f;
        if (t > zero && !(Single(d * inverse) < one))
            f = one;
        else
            f = Single(inverse * d) > zero ? Single(inverse * d) : zero;
        int64_t n = ppc::Fctidz(Single(f * scale));
        stores.Store64(sp - 16, uint64_t(n));
        memory.Store16(out + 2 * k, uint16_t(uint64_t(n)));
    }
    return out;
})

// decay_counters_step(r3 rates or null, r4 clear, r5 / r6 reals, r7 s8
// counter) -> r3 1, 0 when the counter is -1 (nothing stored). Rates
// (r3 +48..+60; null: 0.0 / 2.0 / 2.0 / 2.0 at 0x8202251C / 0x820242D8).
// Counter = min(counter + 1, 127). Per real (r5 with +48 / +52, r6 with
// +56 / +60): value > 0.0 -> tps = s16 TLS 188 +4 (std -16), limit =
// fctiwz(single(tps x rate + 0.5)) (stfiwx -16, recorded); counter >= limit:
// step > 1e-4 (`ble`) -> value = single(value - single(1.0 / single(tps x
// step))) stored, then max 0.0 (`bge`: NaN kept) stored again; else value
// = 0.0. r4 set: *r5 = 0.0. Both 0.0 -> counter = -1. Declines infinite
// values / steps (inf - inf) (name unconfirmed).
H3_REPLACE_STORES(82338E98, decay_counters_step, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t rates = ctx.r3.u32, first = ctx.r5.u32, second = ctx.r6.u32, counter = ctx.r7.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    int32_t current = int8_t(memory.Load8(counter));
    if (current == -1)
        return 0u;
    double zero = Real(kRealZero), two = Real(kRealTwo);
    double rateFirst = zero, stepFirst = two, rateSecond = two, stepSecond = two;
    if (rates != 0)
    {
        rateFirst = Real(memory, rates + 48);
        stepFirst = Real(memory, rates + 52);
        rateSecond = Real(memory, rates + 56);
        stepSecond = Real(memory, rates + 60);
    }
    if (std::isinf(stepFirst) || std::isinf(stepSecond) || std::isinf(Real(memory, first)) || std::isinf(Real(memory, second)))
        return std::nullopt;
    int32_t next = current + 1;
    if (next > 127)
        next = 127;
    memory.Store8(counter, uint8_t(next));
    double epsilon = Real(kRealEpsilon), half = Real(kRealHalf), one = Real(kRealOne);
    auto step = [&](uint32_t value, double rate, double decay) {
        if (!(Real(memory, value) > zero))
            return;
        int32_t tps = int16_t(memory.Load16(Tls(ctx, kGameTime) + 4));
        int32_t count = int8_t(memory.Load8(counter));
        stores.Store64(sp - 16, uint64_t(int64_t(tps)));
        double ticks = Single(double(int64_t(tps)));
        int32_t limit = ppc::Fctiwz(Single(ticks * rate + half));
        stores.Store32(sp - 16, uint32_t(limit));
        if (count < limit)
            return;
        if (!(decay > epsilon))
        {
            memory.Store32(value, SingleBits(zero));
            return;
        }
        double f = Single(ticks * decay);
        double v = Real(memory, value);
        f = Single(one / f);
        f = Single(v - f);
        memory.Store32(value, SingleBits(f));
        if (f < zero)
            f = zero;
        memory.Store32(value, SingleBits(f));
    };
    step(first, rateFirst, stepFirst);
    step(second, rateSecond, stepSecond);
    if (ctx.r4.u8 != 0)
        memory.Store32(first, SingleBits(zero));
    else if (Real(memory, first) != zero)
        return 1u;
    if (Real(memory, second) != zero)
        return 1u;
    memory.Store8(counter, 0xFF);
    return 1u;
})

// camera_globals_reset(r3 source) -> r3 as it came. 0x828C3FF0: +0 = 1.0,
// +4..+12 = (0, 0, -1), +16..+24 = 0x8203AAD8, +28..+36 = (1, 0, 0), +40..+48
// = (0, 0, 0); f = single(source +64 x 1.5), +56 > f (`ble`) -> +56 (NaN
// keeps f); +52 = 10.0, +56 = +60 = f. __savegprlr_27 recorded (name
// unconfirmed).
H3_REPLACE_STORES(8223BC40, camera_globals_reset, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    SaveGprLr(stores, ctx, 27);
    StoreOverlay memory(stores);
    uint32_t g = kCameraGlobals;
    memory.Store32(g + 0, FloatRegisterBits(objects::Load32(kRealOne)));
    const uint32_t sources[] = { kVectorDown, kVectorUpAxis, kVectorForward, kVectorZero };
    for (uint32_t v = 0; v < 4; v++)
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(g + 4 + 12 * v + i, objects::Load32(sources[v] + i));
    uint32_t bits = SingleBits(Real(memory, ctx.r3.u32 + 64) * Real(kRealOneAndHalf));
    uint32_t currentBits = memory.Load32(g + 56);
    if (double(FloatFromBits(currentBits)) > double(FloatFromBits(bits)))
        bits = FloatRegisterBits(currentBits);
    memory.Store32(g + 52, FloatRegisterBits(objects::Load32(kRealTen)));
    memory.Store32(g + 56, bits);
    memory.Store32(g + 60, bits);
    return ctx.r3.u32;
})

// state_step(r3 index) -> r3 (as it came on the early paths, else the
// element + its s16 +16). TLS 108 element (1316 bytes): +8 NONE or -3 ->
// nothing; +8 = 0. Byte +29 bit 2: clear it, +8 = +12, set bit 32. Else
// node = element + s16 +16: its +36 handle names a 24-byte element of
// 0x827EA8E0's data with u16 +2 == 21 -> u16 +16 = node u16 +50, bit 32.
// Else node s16 +50 not NONE and that node's +36 likewise kind 21 -> the
// +50 step twice (the second through the new +16), bit 1 cleared; bit 32
// set either way (name unconfirmed).
H3_REPLACE_STORES(8224D940, state_step, {
    StoreOverlay memory(stores);
    uint32_t element = memory.Load32(Tls(ctx, kStates) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kStateBytes;
    int32_t word = int32_t(memory.Load32(element + 8));
    if (word == -1 || word == -3)
        return ctx.r3.u32;
    memory.Store32(element + 8, 0);
    uint8_t flags = memory.Load8(element + 29);
    if (flags & 2)
    {
        uint8_t cleared = flags & 253;
        uint32_t next = memory.Load32(element + 12);
        memory.Store8(element + 29, cleared);
        memory.Store32(element + 8, next);
        memory.Store8(element + 29, cleared | 32);
        return ctx.r3.u32;
    }
    uint32_t node = element + uint32_t(int32_t(int16_t(memory.Load16(element + 16))));
    uint32_t kinds = memory.Load32(kStateKinds);
    auto isKind21 = [&](uint32_t handle) {
        return memory.Load16(memory.Load32(kinds + kDataOffset) + (handle & 0xFFFF) * 24 + 2) == 21;
    };
    auto advance = [&]() {
        uint32_t base = memory.Load32(Tls(ctx, kStates) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kStateBytes;
        uint32_t at = base + uint32_t(int32_t(int16_t(memory.Load16(base + 16))));
        memory.Store16(base + 16, memory.Load16(at + 50));
    };
    uint32_t handle = memory.Load32(node + 36);
    if (handle != 0xFFFFFFFF && isKind21(handle))
    {
        advance();
        memory.Store8(element + 29, memory.Load8(element + 29) | 32);
        return node;
    }
    int32_t step = int16_t(memory.Load16(node + 50));
    if (step != -1)
    {
        uint32_t other = memory.Load32(element + uint32_t(step) + 36);
        if (other != 0xFFFFFFFF && isKind21(other))
        {
            advance();
            advance();
            memory.Store8(element + 29, memory.Load8(element + 29) & 0xFE);
        }
    }
    memory.Store8(element + 29, memory.Load8(element + 29) | 32);
    return node;
})

// surface_reference_build(r3 out, r4 instance, r5 reference or NONE, r6
// surface) -> r3 as it came. +0 = the tag table (0x827CFF0C) entry +4 for
// the instance's (0x827CFF08 +24, 108 bytes, +12) tag index; bsp = r5 NONE
// ? word (TLS 116 x 64 + r4) of 0x827CF608 : (0x827CF608 + 68 + (TLS 116
// << 8) + 12 r4)'s word + 184 r5 + 20; +4 = bsp, +8 / +12 / +16 = r4 /
// r5 / r6, +20 = bsp +64 + 12 r6 (the surface); plane = bsp +16 + 16 (s16
// surface +0 & 0x7FFF): bit 0x8000 -> 0x827E8C48 = -plane (fneg through
// float registers), else copied; +24..+36 = 0x827E8C48 (re-read), +40 =
// u16 surface +2 (name unconfirmed).
H3_REPLACE_STORES(8222D9D0, surface_reference_build, {
    uint32_t out = ctx.r3.u32, instance = ctx.r4.u32, reference = ctx.r5.u32, surface = ctx.r6.u32;
    StoreOverlay memory(stores);
    uint32_t tag = memory.Load32(memory.Load32(memory.Load32(kStructureGlobals) + 24) + instance * 108 + 12);
    memory.Store32(out + 0, memory.Load32(memory.Load32(kTagTable) + ((tag << 3) & 0x0007FFF8) + 4));
    uint32_t set = Tls(ctx, kSurfaceSet);
    uint32_t bsp;
    if (reference != 0xFFFFFFFF)
        bsp = memory.Load32(kSurfaceTables + 68 + (set << 8) + instance * 12) + reference * 184 + 20;
    else
        bsp = memory.Load32(kSurfaceTables + ((set << 6) + instance) * 4);
    memory.Store32(out + 4, bsp);
    memory.Store32(out + 8, instance);
    memory.Store32(out + 12, reference);
    memory.Store32(out + 16, surface);
    uint32_t entry = memory.Load32(bsp + 64) + surface * 12;
    memory.Store32(out + 20, entry);
    uint32_t half = uint32_t(int32_t(int16_t(memory.Load16(entry + 0))));
    uint32_t plane = ((half << 4) & 0x0007FFF0) + memory.Load32(bsp + 16);
    if (half & 0x8000)
    {
        if (ppc::FlushModeOn())
            return std::nullopt;
        for (uint32_t i = 0; i < 16; i += 4)
            memory.Store32(kFetchedPlane + i, FloatRegisterBits(memory.Load32(plane + i)) ^ 0x80000000u);
    }
    else
    {
        for (uint32_t i = 0; i < 16; i += 4)
            memory.Store32(kFetchedPlane + i, memory.Load32(plane + i));
    }
    for (uint32_t i = 0; i < 16; i += 4)
        memory.Store32(out + 24 + i, memory.Load32(kFetchedPlane + i));
    memory.Store32(out + 40, memory.Load16(memory.Load32(out + 20) + 2));
    return out;
})
