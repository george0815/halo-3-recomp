// Small simulation-range leaves (docs/ROADMAP.md 6.4 simulation;
// addresses 8208B-822E0): a lazily cached per-record byte, a size-class
// free list push, an offset-linked list unlink, a motion record's change
// flag and offset copy, a wrapped range fraction, and indexed real
// scaling, decompiled as
// H3_REPLACE_STORES (replace.h). None of them calls anything; their
// stack stores (std of a register into the red zone or the caller's
// parameter area) are recorded. Float arithmetic that is stored follows
// the listings one single-precision rounding at a time and declines
// where host and PowerPC NaN bits could differ (two NaN operands, or a
// NaN made from non-NaN operands); a NaN that only picks a branch is
// followed as the recompiled branch does. Float ports decline in flush
// mode (ppc::FlushModeOn). Reads that follow a store go through a
// StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    // Longest count followed (stale counts decline).
    constexpr int32_t kMaxCount = 0x100000;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // a op b's result unless host NaN bits could differ from PowerPC's:
    // two NaN operands, or a NaN from two non-NaN operands (default NaN).
    std::optional<double> Exact(double a, double b, double result)
    {
        if (!std::isnan(result))
            return result;
        if (std::isnan(a) != std::isnan(b))
            return result;
        return std::nullopt;
    }
}

// record_cached_byte_get(r3 record) -> the byte: s16 +2 in [0, 4), else 0;
// index = (record - 0x831401E8) / 2512 (mulhw 0x342DA7F3, srawi 9, + the
// sign bit); the flag byte 0x83142B34 set -> the cached byte at 0x8319AE98
// + index; else the byte at 0x82806461 + 72 index, stored to the cache
// (name unconfirmed).
H3_REPLACE_STORES(8208B050, record_cached_byte_get, {
    // lis -31980 + 488 = 0x831401E8 (the records); + 10856 + 204 =
    // 0x83142B34 (the flag byte); lis -31974 - 20840 = 0x8319AE98 (the
    // cache); lis -32128 + 25696 + 1 = 0x82806461 (72-byte rows, +1).
    constexpr uint32_t kRecords = 0x831401E8;
    constexpr uint32_t kCachedFlag = 0x83142B34;
    constexpr uint32_t kCache = 0x8319AE98;
    constexpr uint32_t kRows = 0x82806461;
    uint32_t record = ctx.r3.u32;
    StoreOverlay memory(stores);
    int32_t kind = int16_t(memory.Load16(record + 2));
    if (kind < 0 || kind >= 4)
        return 0u;
    int32_t offset = int32_t(record - kRecords);
    int32_t high = int32_t((int64_t(offset) * int64_t(int32_t(0x342DA7F3))) >> 32);
    int32_t index = high >> 9;
    index += int32_t(uint32_t(index) >> 31);
    if (memory.Load8(kCachedFlag) != 0)
        return uint32_t(memory.Load8(kCache + uint32_t(index)));
    uint8_t value = memory.Load8(kRows + uint32_t(index) * 72);
    memory.Store8(kCache + uint32_t(index), value);
    return uint32_t(value);
})

// pool_free_block_push(r3 pool, r4 block, r5 size) -> r3: class = the s8
// at pool +2756 + size for sizes up to 512, else the word at pool + 4
// ((size - 1) >> 10 (arithmetic) + 818); words at pool + 4 (class + 832)
// -1, + 4 (class + 0xE1373) +1; *block = the class head (pool + 4 (class
// + 655)), head = block (name unconfirmed).
H3_REPLACE_STORES(822E0608, pool_free_block_push, {
    uint32_t pool = ctx.r3.u32, block = ctx.r4.u32;
    int32_t size = ctx.r5.s32;
    StoreOverlay memory(stores);
    uint32_t sizeClass;
    if (size <= 512)
        sizeClass = uint32_t(int32_t(int8_t(memory.Load8(uint32_t(size) + pool + 2756))));
    else
        sizeClass = memory.Load32(((uint32_t((size - 1) >> 10) + 818) << 2) + pool);
    uint32_t used = (sizeClass + 832) << 2;
    uint32_t freed = (sizeClass + 0xE1373) << 2;
    uint32_t head = (sizeClass + 655) << 2;
    uint32_t usedCount = memory.Load32(used + pool) - 1;
    uint32_t freedCount = memory.Load32(freed + pool) + 1;
    uint32_t first = memory.Load32(head + pool);
    memory.Store32(used + pool, usedCount);
    memory.Store32(freed + pool, freedCount);
    memory.Store32(block, first);
    memory.Store32(head + pool, block);
    return pool;
})

namespace
{
    // offset_list_unlink's body (82286040, a frameless leaf that keeps r5
    // .. r12): what it stores and returns; nullopt when two of its stored
    // words partly overlap (rule 10).
    std::optional<uint32_t> OffsetListUnlink(StoreOverlay& memory, uint32_t owner, uint32_t r4)
    {
        uint32_t offset = r4 - 16;
        uint32_t node = offset == 0 ? 0 : offset + owner;
        memory.Store32(owner + 44, memory.Load32(node + 0) + memory.Load32(owner + 44));
        uint32_t next = memory.Load32(node + 12);
        uint32_t first = next != 0 ? next + owner + 8 : owner + 52;
        memory.Store32(first, memory.Load32(node + 8));
        uint32_t previous = memory.Load32(node + 8);
        next = memory.Load32(node + 12);
        uint32_t second = previous != 0 ? previous + owner + 12 : owner + 56;
        memory.Store32(second, next);
        // GuestStores::Match pairs only stores at the same address: words
        // that partly overlap (stale, unaligned offsets) decline.
        const uint32_t at[3] = { owner + 44, first, second };
        for (uint32_t i = 0; i < 3; i++)
            for (uint32_t j = i + 1; j < 3; j++)
                if (at[i] != at[j] && (at[i] - at[j] < 4 || at[j] - at[i] < 4))
                    return std::nullopt;
        return owner;
    }
}

// offset_list_unlink(r3 owner, r4 node offset + 16) -> r3: node = owner +
// r4 - 16 (0 when r4 is 16); owner +44 += node +0; the next (node +12,
// an owner offset; 0 -> owner +52) takes node +8 as its +8; the previous
// (node +8 re-read; 0 -> owner +56) takes node +12 as its +12. Declines
// when two of the three stored words partly overlap (a stale unaligned
// offset: rule 10) (OffsetListUnlink; name unconfirmed).
H3_REPLACE_STORES(82286040, offset_list_unlink, {
    StoreOverlay memory(stores);
    return OffsetListUnlink(memory, ctx.r3.u32, ctx.r4.u32);
})

// object_delete_with_offset_entry(r3 object handle) -> datum_delete's r3
// (the objects array): the object's header (TLS 168, 16 bytes) +12 data
// pointer not 0 -> offset_list_unlink(TLS 8's pool, data - pool) (82286040,
// OffsetListUnlink, frameless) and header +12 = 0; then datum_delete(TLS
// 168, handle) (DatumDeleteCall, LR 0x8231CF60, r29 .. r31 as on entry).
// LR and the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(8231CF08, object_delete_with_offset_entry, {
    constexpr uint32_t kTlsPool = 8;
    constexpr uint32_t kTlsObjects = 168;
    uint32_t handle = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t header = memory.Load32(memory.Load32(tls + kTlsObjects) + 68) + ((handle << 4) & 0x000FFFF0);
    uint32_t data = memory.Load32(header + 12);
    if (data != 0)
    {
        uint32_t pool = memory.Load32(tls + kTlsPool);
        if (!OffsetListUnlink(memory, pool, data - pool))
            return std::nullopt;
        memory.Store32(header + 12, 0);
    }
    uint32_t array = memory.Load32(tls + kTlsObjects);
    if (!cseries::DatumDeleteCall(memory, frame, 0x8231CF60, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64, array, handle))
        return std::nullopt;
    return array;
})

namespace
{
    // motion_record_update_flags's body (822DFB90, a frameless leaf that
    // keeps r3 .. r5): what it stores and returns (r3 = source).
    std::optional<uint32_t> MotionRecordUpdateFlags(StoreOverlay& memory, uint32_t source, uint32_t out, uint32_t motion)
    {
        // lis -32250 - 30956 = 0x82058714 (0.01).
        constexpr uint32_t kRealHundredth = 0x82058714;
        bool changed = memory.Load16(source + 36) != memory.Load16(motion + 80) || memory.Load16(source + 38) != memory.Load16(motion + 82);
        if (!changed)
        {
            double d0 = Single(Real(memory, motion + 44) - Real(memory, motion + 56));
            double d1 = Single(Real(memory, motion + 52) - Real(memory, motion + 64));
            double d2 = Single(Real(memory, motion + 48) - Real(memory, motion + 60));
            double squared = Single(d1 * d1 + Single(d0 * d0));
            squared = Single(d2 * d2 + squared);
            if (squared > double(objects::LoadFloat(kRealHundredth)))
                memory.Store32(out + 0, memory.Load32(out + 0) | 4);
        }
        if (memory.Load8(source + 41) == 0)
            return source;
        for (uint32_t o = 0; o < 12; o += 4)
        {
            double a = Real(memory, motion + 248 + o), b = Real(memory, source + 12 + o);
            std::optional<double> sum = Exact(a, b, Single(a + b));
            if (!sum)
                return std::nullopt;
            memory.Store32(out + 88 + o, SingleBits(*sum));
        }
        memory.Store8(out + 84, 1);
        memory.Store8(source + 41, 0);
        return source;
    }
}

// motion_record_update_flags(r3 source, r4 out, r5 motion) -> r3: the u16
// pair motion +80 / +82 equal to source +36 / +38 and |motion (+44, +48,
// +52) - (+56, +60, +64)|^2 above 0.01 (0x82058714, `ble`: NaN skips) ->
// out +0 |= 4. Source byte +41 set -> out +88 .. +96 = motion +248 ..
// +256 + source +12 .. +20 (fadds), byte out +84 = 1, source +41 = 0
// (MotionRecordUpdateFlags; name
// unconfirmed).
H3_REPLACE_STORES(822DFB90, motion_record_update_flags, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return MotionRecordUpdateFlags(memory, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
})

// motion_record_extrapolate(r3 source, r4 out, r5 motion) -> r3 (as
// 822DFB90 leaves it: source): motion_record_update_flags (822DFB90,
// MotionRecordUpdateFlags, frameless); dt = TLS 188 +8, n = its s16 +4
// (fcfid of its std at frame +80, frsp); d = ((motion +68 .. +76 x dt +
// +56 .. +64) - +44 .. +52) x n stored at frame +80 / +84 / +88 (x, y, z:
// stored y, z, x); e = d - motion +68 .. +76; |e|^2 (e.y^2, + e.z^2, +
// e.x^2) below (dt / 2)^2 (`blt`) or the u16 pair motion +80 / +82 not
// source +36 / +38 -> out +12 .. +20 = the frame words; else out +12 ..
// = motion +68 .. + e x ((dt / 2) / (sqrt |e|^2 x dt)). Then source +24
// .. +32 = motion +68 .. +76 words, u16 source +36 / +38 = motion +80 /
// +82. LR, f30 / f31 (stfd) and the 128-byte frame recorded; any NaN
// declines (name unconfirmed).
H3_REPLACE_STORES(822DF9E0, motion_record_extrapolate, {
    // lis -32254 + 11712 = 0x82022DC0 (0.5).
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kTlsGameTime = 188;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t source = ctx.r3.u32, out = ctx.r4.u32, motion = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.f30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.f31.u64);
    memory.Store32(frame, sp);
    std::optional<uint32_t> result = MotionRecordUpdateFlags(memory, source, out, motion);
    if (!result)
        return std::nullopt;
    bool nan = false;
    auto check = [&](double value) {
        if (std::isnan(value))
            nan = true;
        return value;
    };
    auto load = [&](uint32_t address) { return check(Real(memory, address)); };
    uint32_t time = objects::TlsSlot(ctx, kTlsGameTime);
    double dt = load(time + 8);
    int64_t tickCount = int16_t(memory.Load16(time + 4));
    cseries::StoreRegister(memory, frame + 80, uint64_t(tickCount));
    double ticks = Single(double(tickCount));
    double vx = load(motion + 68), vy = load(motion + 72), vz = load(motion + 76);
    double y = check(Single(vy * dt + load(motion + 60)));
    double z = check(Single(vz * dt + load(motion + 64)));
    double x = check(Single(vx * dt + load(motion + 56)));
    y = check(Single(y - load(motion + 48)));
    z = check(Single(z - load(motion + 52)));
    double halfStep = check(Single(dt * double(objects::LoadFloat(kRealHalf))));
    x = check(Single(x - load(motion + 44)));
    double limit = check(Single(halfStep * halfStep));
    y = check(Single(y * ticks));
    z = check(Single(z * ticks));
    x = check(Single(x * ticks));
    double ey = check(Single(y - vy)), ez = check(Single(z - vz)), ex = check(Single(x - vx));
    double squared = check(Single(ey * ey));
    squared = check(Single(ez * ez + squared));
    squared = check(Single(ex * ex + squared));
    if (nan)
        return std::nullopt;
    memory.Store32(frame + 84, SingleBits(y));
    memory.Store32(frame + 88, SingleBits(z));
    memory.Store32(frame + 80, SingleBits(x));
    bool copy = squared < limit;
    if (!copy)
        copy = memory.Load16(motion + 80) != memory.Load16(source + 36) || memory.Load16(motion + 82) != memory.Load16(source + 38);
    if (copy)
    {
        uint32_t a = memory.Load32(frame + 80), b = memory.Load32(frame + 84), c = memory.Load32(frame + 88);
        memory.Store32(out + 12, a);
        memory.Store32(out + 16, b);
        memory.Store32(out + 20, c);
    }
    else
    {
        double length = check(Single(std::sqrt(squared)));
        double scale = check(Single(halfStep / check(Single(length * dt))));
        double px = check(Single(scale * ex)), py = check(Single(ey * scale)), pz = check(Single(ez * scale));
        double ox = check(Single(load(motion + 68) + px));
        if (nan)
            return std::nullopt;
        memory.Store32(out + 12, SingleBits(ox));
        double oy = check(Single(load(motion + 72) + py));
        if (nan)
            return std::nullopt;
        memory.Store32(out + 16, SingleBits(oy));
        double oz = check(Single(load(motion + 76) + pz));
        if (nan)
            return std::nullopt;
        memory.Store32(out + 20, SingleBits(oz));
    }
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(source + 24 + o, memory.Load32(motion + 68 + o));
    memory.Store16(source + 36, memory.Load16(motion + 80));
    memory.Store16(source + 38, memory.Load16(motion + 82));
    return *result;
})

// range_fraction_wrapped(f1 x, f2 low, f3 high, f4 period, r7 out) -> 1
// when x is in range: low above high (`bgt`) wraps: x not below low ->
// (x - low) / (period - low + high), else x not above high -> (period -
// low + x) / that; low <= x <= high -> (x - low) / (high - low), 1.0 for a
// span not above 0.0; then *out (re-read) is clamped to [0, 1] (`ble` /
// `bge`: NaN -> 0.0), also when x is out of range (r3 0) (name
// unconfirmed).
H3_REPLACE_STORES(8228FA80, range_fraction_wrapped, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    // lis -32254 + 8700 = 0x820221FC (1.0), + 800 = 0x8202251C (0.0).
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    uint32_t out = ctx.r7.u32;
    double x = ctx.f1.f64, low = ctx.f2.f64, high = ctx.f3.f64, period = ctx.f4.f64;
    StoreOverlay memory(stores);
    double zero = double(objects::LoadFloat(kRealZero));
    uint32_t oneBits = objects::FloatRegisterBits(objects::Load32(kRealOne));
    uint32_t zeroBits = objects::FloatRegisterBits(objects::Load32(kRealZero));
    uint32_t result = 0;
    bool clamp = true;
    if (low > high)
    {
        double span = Single(period - low);
        double total = Single(span + high);
        std::optional<double> numerator;
        if (!(x < low))
            numerator = Single(x - low);
        else if (!(x > high))
            numerator = Single(span + x);
        if (numerator)
        {
            double fraction = Single(*numerator / total);
            memory.Store32(out, SingleBits(fraction));
            result = 1;
        }
    }
    else if (!(x < low) && !(x > high))
    {
        double span = Single(high - low);
        result = 1;
        if (!(span > zero))
        {
            memory.Store32(out, oneBits);
            memory.Store32(out, oneBits);
            clamp = false;
        }
        else
            memory.Store32(out, SingleBits(Single(Single(x - low) / span)));
    }
    if (!clamp)
        return result;
    double value = Real(memory, out);
    if (!(value > zero))
        memory.Store32(out, zeroBits);
    else if (!(value < double(objects::LoadFloat(kRealOne))))
        memory.Store32(out, oneBits);
    else
        memory.Store32(out, objects::FloatRegisterBits(memory.Load32(out)));
    return result;
})

namespace
{
    // fmuls of a stored real by a scale, unless host and PowerPC NaN bits
    // could differ (see Exact).
    bool ScaleReal(StoreOverlay& memory, uint32_t address, double scale)
    {
        double value = Real(memory, address);
        std::optional<double> product = Exact(value, scale, Single(value * scale));
        if (!product)
            return false;
        memory.Store32(address, SingleBits(*product));
        return true;
    }
}

// reals_scale_indexed(r3 reals, r4 {count, indices} (a register pair),
// f1 scale) -> r3: std r4 at our caller's +24; reals[index] *= scale
// for each of the count indices (4 at a time, then one at a time, as
// listed; repeated indices see earlier products) (name unconfirmed).
H3_REPLACE_STORES(82289B90, reals_scale_indexed, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t reals = ctx.r3.u32;
    double scale = ctx.f1.f64;
    StoreOverlay memory(stores);
    cseries::StoreRegister(memory, ctx.r1.u32 + 24, ctx.r4.u64);
    int32_t count = int32_t(memory.Load32(ctx.r1.u32 + 24));
    uint32_t indices = memory.Load32(ctx.r1.u32 + 28);
    if (count > kMaxCount)
        return std::nullopt;
    for (int32_t i = 0; i < count; i++)
        if (!ScaleReal(memory, reals + (memory.Load32(indices + 4 * uint32_t(i)) << 2), scale))
            return std::nullopt;
    return reals;
})

// reals_scatter_scaled(r3 six reals, r4 out, r5 start, r6 stride, f1, f2)
// -> r3: out[start + k stride] = reals[k] for k = 0 .. 5 (lfs / stfs),
// then those at k = 1, 5, 2 times f1 and k = 0, 4, 3 times f2 (re-read:
// a 0 stride aliases them). std r31 at -8 recorded (name unconfirmed).
H3_REPLACE_STORES(82289C58, reals_scatter_scaled, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t reals = ctx.r3.u32, out = ctx.r4.u32, start = ctx.r5.u32, stride = ctx.r6.u32;
    StoreOverlay memory(stores);
    cseries::StoreRegister(memory, ctx.r1.u32 - 8, ctx.r31.u64);
    auto slot = [&](uint32_t k) { return out + ((k * stride + start) << 2); };
    for (uint32_t k = 0; k < 6; k++)
        memory.Store32(slot(k), objects::FloatRegisterBits(memory.Load32(reals + 4 * k)));
    for (uint32_t k : { 1u, 5u, 2u })
        if (!ScaleReal(memory, slot(k), ctx.f1.f64))
            return std::nullopt;
    for (uint32_t k : { 0u, 4u, 3u })
        if (!ScaleReal(memory, slot(k), ctx.f2.f64))
            return std::nullopt;
    return reals;
})

// pool_block_allocate(r3 pool, r4 size) -> the block, 0 above 8192 bytes
// or when the page count (pool +0x384D80 + +0x384D84) reaches 450.
// 822E0608's sibling: class as there; the used counter (4 (c + 832)) + 1;
// a class head (4 (c + 655)) -> head = *block, the free counter (4 (c +
// 0xE1373)) - 1, the block. Else, small sizes (<= 512): the class block
// size (4 (c + 672)); cursor (+2616) + size above the limit (+2612,
// unsigned) -> a new 8 KB page (+0x384D80 count + 1, +3304 + 1, +2608 /
// +2616 = pool + 3408 + (count << 13), +2612 = that + 8128); the block =
// the cursor, cursor += size; then the rest of the page is carved onto the
// class list (each: used - 1, 4 (c + 0xE1362) + 1, free + 1, *block = head,
// head = block, cursor += size) while the running size is below 512 or
// has a nonzero low byte and the next block ends below the limit. Large
// sizes take a page from the top (+0x384D84 count + 1, +3304 + 1, block =
// pool + 0x384D50 - (count << 13)) and carve it the same way below 8192
// bytes. Both end with used = the value after the + 1 and 4 (c + 0xE1362)
// + 1. __savegprlr_24 (red zone) recorded; carving runs past 0x10000
// blocks decline (a zero class size: the original never ends) (name
// unconfirmed).
H3_REPLACE_STORES(82103AE8, pool_block_allocate, {
    uint32_t pool = ctx.r3.u32, sp = ctx.r1.u32;
    int32_t size = ctx.r4.s32;
    StoreOverlay memory(stores);
    const PPCRegister* saved[] = { &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (int n = 24; n <= 31; n++)
        cseries::StoreRegister(memory, sp - 8 * uint32_t(33 - n), saved[n - 24]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    if (size > 8192)
        return 0u;
    uint32_t sizeClass;
    if (size <= 512)
        sizeClass = uint32_t(int32_t(int8_t(memory.Load8(uint32_t(size) + pool + 2756))));
    else
        sizeClass = memory.Load32(((uint32_t((size - 1) >> 10) + 818) << 2) + pool);
    uint32_t used = ((sizeClass + 832) << 2) + pool;
    uint32_t head = ((sizeClass + 655) << 2) + pool;
    uint32_t freed = ((sizeClass + 0xE1373) << 2) + pool;
    uint32_t carved = ((sizeClass + 0xE1362) << 2) + pool;
    memory.Store32(used, memory.Load32(used) + 1);
    uint32_t block = memory.Load32(head);
    if (block != 0)
    {
        memory.Store32(head, memory.Load32(block));
        memory.Store32(freed, memory.Load32(freed) - 1);
        return block;
    }
    constexpr uint32_t kPagesLow = 0x384D80, kPagesHigh = 0x384D84;
    uint32_t blockSize = memory.Load32(((sizeClass + 672) << 2) + pool);
    uint32_t usedAfter;
    if (size <= 512)
    {
        uint32_t cursor = memory.Load32(pool + 2616) + blockSize;
        if (cursor > memory.Load32(pool + 2612))
        {
            uint32_t pages = memory.Load32(pool + kPagesLow);
            if (int32_t(memory.Load32(pool + kPagesHigh) + pages) >= 450)
                return 0u;
            uint32_t page = ((pages << 13) & 0xFFFFE000u) + pool + 3408;
            uint32_t total = memory.Load32(pool + 3304) + 1;
            memory.Store32(pool + kPagesLow, pages + 1);
            memory.Store32(pool + 3304, total);
            memory.Store32(pool + 2608, page);
            memory.Store32(pool + 2616, page);
            memory.Store32(pool + 2612, page + 8128);
        }
        block = memory.Load32(pool + 2616);
        cursor = block + blockSize;
        memory.Store32(pool + 2616, cursor);
        usedAfter = memory.Load32(used);
        uint32_t running = blockSize;
        for (uint32_t steps = 0;; steps++)
        {
            if (int32_t(running) >= 512 && (running & 0xFF) == 0)
                break;
            if (!(cursor + blockSize < memory.Load32(pool + 2612)))
                break;
            if (steps > 0x10000)
                return std::nullopt;
            uint32_t usedNow = memory.Load32(used) - 1;
            uint32_t first = memory.Load32(head);
            uint32_t carvedNow = memory.Load32(carved) + 1;
            memory.Store32(used, usedNow);
            uint32_t freedNow = memory.Load32(freed) + 1;
            running += blockSize;
            memory.Store32(carved, carvedNow);
            memory.Store32(freed, freedNow);
            memory.Store32(cursor, first);
            memory.Store32(head, cursor);
            cursor = memory.Load32(pool + 2616) + blockSize;
            memory.Store32(pool + 2616, cursor);
        }
    }
    else
    {
        uint32_t high = memory.Load32(pool + kPagesHigh);
        if (int32_t(memory.Load32(pool + kPagesLow) + high) >= 450)
            return 0u;
        uint32_t total = memory.Load32(pool + 3304) + 1;
        high += 1;
        memory.Store32(pool + kPagesHigh, high);
        memory.Store32(pool + 3304, total);
        usedAfter = memory.Load32(used);
        block = pool - ((high << 13) & 0xFFFFE000u) + 0x384D50;
        uint32_t at = block + blockSize;
        if (int32_t(blockSize) < 8192)
        {
            uint32_t offset = blockSize;
            for (uint32_t steps = 0;; steps++)
            {
                if (steps > 0x10000)
                    return std::nullopt;
                uint32_t carvedNow = memory.Load32(carved) + 1;
                uint32_t freedNow = memory.Load32(freed) + 1;
                offset += blockSize;
                uint32_t usedNow = memory.Load32(used) - 1;
                uint32_t first = memory.Load32(head);
                memory.Store32(carved, carvedNow);
                memory.Store32(freed, freedNow);
                memory.Store32(used, usedNow);
                memory.Store32(at, first);
                memory.Store32(head, at);
                at += blockSize;
                if (!(int32_t(offset) < 8192))
                    break;
            }
        }
    }
    memory.Store32(used, usedAfter);
    memory.Store32(carved, memory.Load32(carved) + 1);
    return block;
})

namespace
{
    // hashed_cache_insert's body (82260350, frameless: __savegprlr_29 in the
    // red zone below sp with r29 .. r31 as the caller holds them and LR):
    // what it stores, and r3.
    uint32_t HashedCacheInsert(StoreOverlay& memory, uint32_t kind, uint32_t key, uint32_t sp, uint32_t lr, uint64_t r29, uint64_t r30,
        uint64_t r31)
    {
        // lis -32017 - 27424 = 0x82EE94E0.
        constexpr uint32_t kCache = 0x82EE94E0;
        constexpr uint32_t kCount = 0x19800, kCursor = 0x19804;
        cseries::StoreRegister(memory, sp - 32, r29);
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(sp - 8, lr);
        auto slw = [&](uint32_t shift) { return (shift & 0x20) ? 0u : key << (shift & 0x1F); };
        auto srw = [&](uint32_t shift) { return (shift & 0x20) ? 0u : key >> (shift & 0x1F); };
        uint32_t cursor = memory.Load32(kCache + kCursor);
        int32_t count = int32_t(memory.Load32(kCache + kCount));
        uint32_t a = srw(kind + 12) | slw(kind + 20);
        uint32_t b = srw(kind + 24) | slw(kind + 8);
        uint32_t c = slw(kind + 36) | slw(kind - 4);
        uint32_t bucket = (a + b + c + key) & 0xFFF;
        uint32_t entry = cursor * 12 + kCache + 8192;
        auto entryAt = [](int32_t index, uint32_t offset) { return uint32_t(index) * 12 + kCache + offset; };
        bool evicted = count == 512;
        if (evicted)
        {
            int32_t previous = int16_t(memory.Load16(entry + 10));
            if (previous != -1)
                memory.Store16(entryAt(previous, 8200), memory.Load16(entry + 8));
            else
                memory.Store16((uint32_t(int32_t(int16_t(memory.Load16(entry + 6)))) << 1) + kCache, memory.Load16(entry + 8));
            int32_t next = int16_t(memory.Load16(entry + 8));
            if (next != -1)
                memory.Store16(entryAt(next, 8202), memory.Load16(entry + 10));
            memory.Store32(entry + 0, 0xFFFFFFFF);
            memory.Store32(entry + 4, 0xFFFFFFFF);
            memory.Store32(entry + 8, 0xFFFFFFFF);
        }
        else
            memory.Store32(kCache + kCount, uint32_t(count + 1));
        uint16_t self = uint16_t(cursor);
        int32_t head = int16_t(memory.Load16((bucket << 1) + kCache));
        memory.Store32(entry + 0, key);
        memory.Store16(entry + 4, uint16_t(kind));
        memory.Store16(entry + 6, uint16_t(bucket));
        memory.Store16(entry + 10, 0xFFFF);
        memory.Store16(entry + 8, uint16_t(head));
        memory.Store16((bucket << 1) + kCache, self);
        if (head != -1)
            memory.Store16(entryAt(head, 8202), self);
        uint32_t result = cursor * 176 + kCache + 14336;
        int32_t next = int32_t(memory.Load32(kCache + kCursor)) + 1;
        int32_t quotient = next >> 9;
        if (next < 0 && (next & 0x1FF) != 0)
            quotient += 1;
        memory.Store32(kCache + kCursor, uint32_t(next - (quotient << 9)));
        if (evicted)
        {
            memory.Store32(entry + 4, memory.Load32(entry + 4));
            memory.Store32(entry + 8, memory.Load32(entry + 8));
        }
        return result;
    }
}

// hashed_cache_insert(r3 kind, r4 key) -> the slot's 176-byte data (cache
// +14336 + 176 cursor). Cache 0x82EE94E0: +0 4096 s16 bucket heads, +8192
// 512 12-byte entries (+0 key, u16 +4 kind, +6 bucket, s16 +8 next, s16
// +10 previous), +0x19800 count, +0x19804 cursor. bucket = (key >> (r3 +
// 12) | key << (r3 + 20)) + (key >> (r3 + 24) | key << (r3 + 8)) + (key
// << (r3 + 36) | key << (r3 - 4)) + key, low 12 bits (slw / srw as
// recompiled: bit 0x20 of the count -> 0). Count 512 -> the cursor's
// entry is unlinked (its previous' next, or its bucket head, = its next;
// its next's previous = its previous) and set to NONE words; else count +
// 1. The entry = (key, kind, bucket, next = the bucket head, previous =
// -1), head = cursor, the old head's previous = cursor; cursor = (cursor
// + 1) % 512 (srawi / addze). __savegprlr_29 (red zone) recorded; the
// evicted entry's +4 / +8 words are recorded again with their final
// contents over the halfword stores (rule 10) (name unconfirmed).
H3_REPLACE_STORES(82260350, hashed_cache_insert, {
    StoreOverlay memory(stores);
    return HashedCacheInsert(memory, ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, uint32_t(ctx.lr), ctx.r29.u64, ctx.r30.u64, ctx.r31.u64);
})

// hashed_cache_find_or_insert(r3 kind, r4 key, r5 out) -> 1 found / 0
// inserted: the bucket hashed as hashed_cache_insert does (slw / srw as
// recompiled); the bucket's s16 chain (entry +8 next) for an entry with
// +0 == key and s16 +4 == r3 -> *out = cache + 14336 + 176 index; else
// HashedCacheInsert (LR 0x821043C0, r29 = r3 - 4, r30 = r5, r31 = 0 as
// held at the bl) and *out = its result. __savegprlr_29 and the 112-byte
// frame recorded; chains past 4096 entries decline (name unconfirmed).
H3_REPLACE_STORES(821042E0, hashed_cache_find_or_insert, {
    constexpr uint32_t kCache = 0x82EE94E0;
    constexpr uint32_t kMaxChain = 4096;
    uint32_t kind = ctx.r3.u32, key = ctx.r4.u32, out = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    auto slw = [&](uint32_t shift) { return (shift & 0x20) ? 0u : key << (shift & 0x1F); };
    auto srw = [&](uint32_t shift) { return (shift & 0x20) ? 0u : key >> (shift & 0x1F); };
    uint32_t a = srw(kind + 12) | slw(kind + 20);
    uint32_t b = srw(kind + 24) | slw(kind + 8);
    uint32_t c = slw(kind + 36) | slw(kind - 4);
    uint32_t bucket = (a + b + c + key) & 0xFFF;
    int32_t index = int16_t(memory.Load16((bucket << 1) + kCache));
    for (uint32_t steps = 0; index != -1; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t entry = uint32_t(index) * 12 + kCache + 8192;
        if (memory.Load32(entry + 0) == key && int32_t(int16_t(memory.Load16(entry + 4))) == int32_t(kind))
        {
            memory.Store32(out, uint32_t(index) * 176 + kCache + 14336);
            return 1u;
        }
        index = int16_t(memory.Load16(entry + 8));
    }
    uint32_t result = HashedCacheInsert(memory, kind, key, frame, 0x821043C0, ctx.r3.u64 - 4, ctx.r5.u64, 0);
    memory.Store32(out, result);
    return 0u;
})

// offset_list_insert(r3 owner, r4 block, r5 value, r8 previous node or 0,
// r9 next node or 0) -> the node: owner byte +63 set -> node = block + 16
// and the block's debug header (+4 / +8 = 0, +0 = 'head' 0x68656164, +12 =
// system_milliseconds (82080608 as its native: the kernel tick count,
// KeTimeStampBundle 0x82000630 +16; frameless)); else node = block. Node
// +0 = r5, +8 = previous - owner (0 without one), +12 = next - owner (0);
// the next's +8 (or owner +52 without one) and the previous' +12 (or
// owner +56) = node - owner. __savegprlr_25 and the 144-byte frame
// recorded (offset_list_unlink's sibling; name unconfirmed).
H3_REPLACE_STORES(822861E8, offset_list_insert, {
    constexpr uint32_t kTimeStampBundleImport = 0x82000630;
    constexpr uint32_t kTickCount = 16;
    uint32_t owner = ctx.r3.u32, block = ctx.r4.u32, previous = ctx.r8.u32, next = ctx.r9.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    const PPCRegister* saved[] = { &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 7; i++)
        cseries::StoreRegister(memory, sp - 64 + 8 * i, saved[i]->u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 144, sp);
    bool debug = memory.Load8(owner + 63) != 0;
    uint32_t node = debug ? block + 16 : block;
    if (debug && block != 0)
    {
        memory.Store32(block + 4, 0);
        memory.Store32(block + 8, 0);
        memory.Store32(block + 0, 0x68656164);
        memory.Store32(block + 12, memory.Load32(memory.Load32(kTimeStampBundleImport) + kTickCount));
    }
    memory.Store32(node + 0, ctx.r5.u32);
    memory.Store32(node + 8, previous != 0 ? previous - owner : 0);
    memory.Store32(node + 12, next != 0 ? next - owner : 0);
    uint32_t offset = node - owner;
    if (next == 0)
        memory.Store32(owner + 52, offset);
    else
        memory.Store32(next + 8, offset);
    if (previous == 0)
        memory.Store32(owner + 56, offset);
    else
        memory.Store32(previous + 12, offset);
    // Stored words that partly overlap (stale pointers) decline (rule 10).
    std::vector<uint32_t> at = { node + 0, node + 8, node + 12, next == 0 ? owner + 52 : next + 8, previous == 0 ? owner + 56 : previous + 12 };
    if (debug && block != 0)
        at.insert(at.end(), { block + 0, block + 4, block + 8, block + 12 });
    for (size_t i = 0; i < at.size(); i++)
        for (size_t j = i + 1; j < at.size(); j++)
            if (at[i] != at[j] && (at[i] - at[j] < 4 || at[j] - at[i] < 4))
                return std::nullopt;
    return node;
})
