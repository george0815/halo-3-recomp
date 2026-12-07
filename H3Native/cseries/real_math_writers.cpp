// Real math writers (docs/ROADMAP.md 6.4 simulation; cseries-shaped math
// called from object / AI code): a quaternion product, axis-angle
// rotation matrices (3x3 and scaled 4x3), a closest point on a segment, a
// quantized bounds dequantize, a byte-average pair, a plane record built
// through matrix4x3_transform_plane and a word bit iterator, decompiled as
// H3_REPLACE_STORES (replace.h). Float steps follow the listings one
// single-precision rounding at a time (fmadds / fmsubs / fnmsubs as the
// recompiler writes them: the double expression, then rounded); NaN per
// `fcmpu` + branch sense; operand order kept (it decides which NaN
// propagates). 820BA9B8 inlines the verified native 820BAAE8 as that
// computes it (NaN declines as there), so no body calls anything. Float
// natives decline when the host is in flush mode (ppc::FlushModeOn). Reads
// that follow a store go through a StoreOverlay; known stack writes are
// recorded. Names are guesses ("name unconfirmed").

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
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    // lis -32254 (0x82020000) + 8700: 1.0; + 9500: 0.0.
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    // lis -32256 (0x82000000) + 2868: 1 / 65535.
    constexpr uint32_t kHalfwordScale = 0x82000B34;
    // lis -32250 (0x82060000) - 31104: 1 / 1020 (four bytes' sum -> 0..1).
    constexpr uint32_t kFourBytesScale = 0x82058680;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    void StoreReal(StoreOverlay& memory, uint32_t address, double value) { memory.Store32(address, SingleBits(value)); }

    // A leaf with a frame (mflr; stw r12,-8(r1); stwu r1,-bytes(r1)).
    void StoreFrame(GuestStores& stores, const PPCContext& ctx, uint32_t bytes)
    {
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
        stores.Store32(ctx.r1.u32 - bytes, ctx.r1.u32);
    }

    // lwz x 4 then stw x 4 (raw words).
    void Copy16(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        uint32_t w0 = memory.Load32(from + 0), w1 = memory.Load32(from + 4);
        uint32_t w2 = memory.Load32(from + 8), w3 = memory.Load32(from + 12);
        memory.Store32(to + 0, w0);
        memory.Store32(to + 4, w1);
        memory.Store32(to + 8, w2);
        memory.Store32(to + 12, w3);
    }
}

// quaternion_multiply(r3 a, r4 b, r5 out) -> r3: out = a x b (i, j, k,
// w at +0..+12). An input that IS out is first copied to -16(r1) (raw
// words, recorded) and read from there; when both are, the second copy
// lands on the first (as the original). r3 = a's address as used (the
// stack copy when it was moved) (name unconfirmed).
H3_REPLACE_STORES(820FE1F0, quaternion_multiply, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t copy = ctx.r1.u32 - 16;
    // A NaN or infinite input: which NaN comes out (its sign: x86 makes
    // 0xFFC00000 where the PowerPC makes 0x7FC00000, and passes on the
    // operand the host compiler happened to put first) isn't the original's,
    // so the original runs.
    for (uint32_t o = 0; o < 16; o += 4)
        if (!std::isfinite(objects::LoadFloat(a + o)) || !std::isfinite(objects::LoadFloat(b + o)))
            return std::nullopt;
    StoreOverlay memory(stores);
    if (a == out)
    {
        Copy16(memory, copy, a);
        a = copy;
    }
    if (b == out)
    {
        Copy16(memory, copy, b);
        b = copy;
    }
    auto A = [&](uint32_t o) { return Real(memory, a + o); };
    auto B = [&](uint32_t o) { return Real(memory, b + o); };
    double f0 = Single(B(8) * A(4));
    f0 = Single(B(12) * A(0) + f0);
    f0 = Single(A(12) * B(0) + f0);
    f0 = Single(ppc::Fnmsub(B(4), A(8), f0));
    StoreReal(memory, out + 0, f0);
    f0 = Single(B(12) * A(4));
    f0 = Single(A(8) * B(0) + f0);
    f0 = Single(A(12) * B(4) + f0);
    f0 = Single(ppc::Fnmsub(A(0), B(8), f0));
    StoreReal(memory, out + 4, f0);
    f0 = Single(B(4) * A(0));
    f0 = Single(B(12) * A(8) + f0);
    f0 = Single(A(12) * B(8) + f0);
    f0 = Single(ppc::Fnmsub(B(0), A(4), f0));
    StoreReal(memory, out + 8, f0);
    f0 = Single(A(0) * B(0));
    f0 = Single(B(12) * A(12) - f0);
    f0 = Single(ppc::Fnmsub(B(4), A(4), f0));
    f0 = Single(ppc::Fnmsub(A(8), B(8), f0));
    StoreReal(memory, out + 12, f0);
    return a;
})

// matrix3x3_from_axis_angle(r3 out, r4 axis, f1 sine, f2 cosine) -> r3
// as it came: the rotation about the unit axis (Rodrigues: diagonal
// a^2 + (1 - a^2) cos, off-diagonal a b (1 - cos) -+ c sin), the
// off-diagonal pairs stored first as the shared product and then
// overwritten, as listed (name unconfirmed).
H3_REPLACE_STORES(8212BEC8, matrix3x3_from_axis_angle, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, axis = ctx.r4.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64;
    StoreOverlay memory(stores);
    double f13 = Real(memory, axis + 0);
    double f9 = Single(f13 * f13);
    double f11 = Real(memory, axis + 4);
    double f10 = Real(memory, axis + 8);
    double f8 = Single(f11 * f11);
    double f7 = Single(f10 * f1);
    f10 = Single(f10 * f10);
    double f0 = Real(kRealOne);
    f11 = Single(f11 * f1);
    double f12 = Single(f0 - f2);
    f13 = Single(f13 * f1);
    double f6 = Single(f0 - f9);
    double f5 = Single(f0 - f8);
    f0 = Single(f0 - f10);
    f9 = Single(f6 * f2 + f9);
    StoreReal(memory, out + 0, f9);
    f9 = Real(memory, axis + 4);
    f8 = Single(f5 * f2 + f8);
    f6 = Real(memory, axis + 0);
    f9 = Single(f9 * f6);
    StoreReal(memory, out + 16, f8);
    f10 = Single(f0 * f2 + f10);
    f0 = Single(f9 * f12);
    StoreReal(memory, out + 4, f0);
    f9 = f0;
    f0 = Single(f0 - f7);
    StoreReal(memory, out + 12, f0);
    f9 = Single(f9 + f7);
    StoreReal(memory, out + 4, f9);
    f0 = Real(memory, axis + 8);
    f9 = Real(memory, axis + 0);
    f0 = Single(f0 * f9);
    StoreReal(memory, out + 32, f10);
    f0 = Single(f0 * f12);
    StoreReal(memory, out + 8, f0);
    f10 = f0;
    f0 = Single(f0 + f11);
    StoreReal(memory, out + 24, f0);
    f11 = Single(f10 - f11);
    StoreReal(memory, out + 8, f11);
    f0 = Real(memory, axis + 8);
    f11 = Real(memory, axis + 4);
    f0 = Single(f0 * f11);
    f0 = Single(f0 * f12);
    StoreReal(memory, out + 20, f0);
    f12 = f0;
    f0 = Single(f0 - f13);
    StoreReal(memory, out + 28, f0);
    f13 = Single(f12 + f13);
    StoreReal(memory, out + 20, f13);
    return ctx.r3.u32;
})

// matrix4x3_from_axis_angle(r3 out, r4 axis, f1 sine, f2 cosine) -> r3
// as it came: scale +0 = 1.0, the 3x3 rotation at +4..+36 (as 8212BEC8,
// one slot later; the last sum is f13 + f12 here), position +40..+48 =
// 0.0 (stored 48, 44, 40) (name unconfirmed).
H3_REPLACE_STORES(8212C528, matrix4x3_from_axis_angle, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, axis = ctx.r4.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64;
    StoreOverlay memory(stores);
    double f13 = Real(memory, axis + 0);
    double f8 = Single(f13 * f13);
    double f11 = Real(memory, axis + 4);
    double f10 = Real(memory, axis + 8);
    double f7 = Single(f11 * f11);
    double f6 = Single(f10 * f1);
    f10 = Single(f10 * f10);
    f11 = Single(f11 * f1);
    double f0 = Real(kRealOne);
    f13 = Single(f13 * f1);
    StoreReal(memory, out + 0, f0);
    double f12 = Single(f0 - f2);
    double f9 = Real(kRealZero);
    double f5 = Single(f0 - f8);
    double f4 = Single(f0 - f7);
    f0 = Single(f0 - f10);
    f8 = Single(f5 * f2 + f8);
    StoreReal(memory, out + 4, f8);
    f8 = Real(memory, axis + 4);
    f5 = Real(memory, axis + 0);
    f7 = Single(f4 * f2 + f7);
    f8 = Single(f8 * f5);
    StoreReal(memory, out + 20, f7);
    f10 = Single(f0 * f2 + f10);
    f0 = Single(f8 * f12);
    StoreReal(memory, out + 8, f0);
    f8 = f0;
    f0 = Single(f0 - f6);
    StoreReal(memory, out + 16, f0);
    f8 = Single(f8 + f6);
    StoreReal(memory, out + 8, f8);
    f0 = Real(memory, axis + 8);
    f8 = Real(memory, axis + 0);
    f0 = Single(f0 * f8);
    StoreReal(memory, out + 36, f10);
    f0 = Single(f0 * f12);
    StoreReal(memory, out + 12, f0);
    f10 = f0;
    f0 = Single(f0 + f11);
    StoreReal(memory, out + 28, f0);
    f11 = Single(f10 - f11);
    StoreReal(memory, out + 12, f11);
    f0 = Real(memory, axis + 8);
    f11 = Real(memory, axis + 4);
    f0 = Single(f0 * f11);
    StoreReal(memory, out + 48, f9);
    StoreReal(memory, out + 44, f9);
    StoreReal(memory, out + 40, f9);
    f0 = Single(f0 * f12);
    StoreReal(memory, out + 24, f0);
    f12 = f0;
    f0 = Single(f0 - f13);
    StoreReal(memory, out + 32, f0);
    f13 = Single(f13 + f12);
    StoreReal(memory, out + 24, f13);
    return ctx.r3.u32;
})

// segment_closest_point(r3 a, r4 b, r5 point, r6 out) -> r3 as it came:
// d = b - a; |d|^2 not above 0.0 -> out = a (raw words); else t = ((a -
// point) . d) / |d|^2 (that sign, as listed): t < 0 or t > 1 -> out = b
// (raw words), else out = a + d t (NaN interpolates) (name unconfirmed).
H3_REPLACE_STORES(82552C50, segment_closest_point, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, p = ctx.r5.u32, out = ctx.r6.u32;
    StoreOverlay memory(stores);
    double f0 = Real(memory, a + 8);
    double f12 = Single(Real(memory, b + 8) - f0);
    double f10 = Real(memory, a + 0);
    double f13 = Single(Real(memory, b + 0) - f10);
    double f9 = Real(memory, a + 4);
    double f11 = Single(Real(memory, b + 4) - f9);
    double f7 = Real(kRealZero);
    double f8 = Single(f12 * f12);
    f8 = Single(f13 * f13 + f8);
    f8 = Single(f11 * f11 + f8);
    auto copy = [&](uint32_t from) {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(out + o, memory.Load32(from + o));
    };
    if (!(f8 > f7))
    {
        copy(a);
        return ctx.r3.u32;
    }
    f0 = Single(f0 - Real(memory, p + 8));
    double f6 = Single(f10 - Real(memory, p + 0));
    f9 = Single(f9 - Real(memory, p + 4));
    f0 = Single(f0 * f12);
    f0 = Single(f6 * f13 + f0);
    f0 = Single(f9 * f11 + f0);
    f0 = Single(f0 / f8);
    if (f0 < f7 || f0 > Real(kRealOne))
    {
        copy(b);
        return ctx.r3.u32;
    }
    StoreReal(memory, out + 0, Single(f13 * f0 + f10));
    StoreReal(memory, out + 4, Single(f11 * f0 + Real(memory, a + 4)));
    StoreReal(memory, out + 8, Single(f12 * f0 + Real(memory, a + 8)));
    return ctx.r3.u32;
})

// bounds_dequantize_point(r3 u16 x 3, r4 bounds (x0, x1, y0, y1, z0,
// z1), r5 out) -> r3 as it came: out = (x0, y0, z0) stored first; then
// per axis whose extent (x1 - x0 ...) is above 0.0 (NaN excluded), out
// = single(u16) / 65535 x extent + the low bound (reread). Each u16 goes
// through -16(r1) (std, fcfid): recorded (name unconfirmed).
H3_REPLACE_STORES(82335E48, bounds_dequantize_point, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t q = ctx.r3.u32, bounds = ctx.r4.u32, out = ctx.r5.u32;
    StoreOverlay memory(stores);
    double f12 = Real(memory, bounds + 0);
    double f11 = Single(Real(memory, bounds + 4) - f12);
    double f0 = Real(memory, bounds + 8);
    double f13 = Real(memory, bounds + 16);
    double f10 = Real(memory, bounds + 12);
    double f9 = Real(memory, bounds + 20);
    StoreReal(memory, out + 0, f12);
    f12 = Single(f10 - f0);
    StoreReal(memory, out + 4, f0);
    f10 = Single(f9 - f13);
    f0 = Real(kRealZero);
    StoreReal(memory, out + 8, f13);
    f13 = Real(kHalfwordScale);
    auto axis = [&](uint32_t qAt, uint32_t lowAt, uint32_t outAt, double extent) {
        uint32_t value = memory.Load16(q + qAt);
        double low = Real(memory, bounds + lowAt);
        stores.Store64(ctx.r1.u32 - 16, uint64_t(value));
        double scaled = Single(Single(double(int64_t(value))) * f13);
        StoreReal(memory, out + outAt, Single(scaled * extent + low));
    };
    if (f11 > f0)
        axis(0, 0, 0, f11);
    if (f12 > f0)
        axis(2, 8, 4, f12);
    if (f10 > f0)
        axis(4, 16, 8, f10);
    return ctx.r3.u32;
})

// byte_quads_average(r3 record, r4 out, r5 out) -> r3 as it came: *r4 =
// (bytes +12 + +13 + +14 + +15) / 1020, *r5 = (bytes +16 .. +19) / 1020,
// summed in the listing's order. Every byte goes through the red zone
// (std at -80 .. -24, the order the listing stores them) and r31 is saved
// at -8: recorded (name unconfirmed).
H3_REPLACE_STORES(82377030, byte_quads_average, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32;
    auto byte = [&](uint32_t o) { return uint64_t(objects::Load8(record + o)); };
    stores.Store64(sp - 8, ctx.r31.u64);
    uint64_t b12 = byte(12), b13 = byte(13), b16 = byte(16), b17 = byte(17), b18 = byte(18);
    stores.Store64(sp - 80, b12);
    stores.Store64(sp - 72, b13);
    uint64_t b14 = byte(14), b15 = byte(15), b19 = byte(19);
    stores.Store64(sp - 64, b16);
    stores.Store64(sp - 56, b17);
    stores.Store64(sp - 40, b18);
    stores.Store64(sp - 48, b14);
    stores.Store64(sp - 32, b15);
    stores.Store64(sp - 24, b19);
    auto single = [](uint64_t value) { return Single(double(int64_t(value))); };
    double f0 = Single(single(b12) + single(b13));
    double f13 = Single(single(b16) + single(b17));
    f0 = Single(f0 + single(b14));
    double f11 = Single(f13 + single(b18));
    f13 = Single(f0 + single(b15));
    double scale = Real(kFourBytesScale);
    double f12 = Single(f11 + single(b19));
    stores.Store32(ctx.r4.u32, SingleBits(Single(f13 * scale)));
    stores.Store32(ctx.r5.u32, SingleBits(Single(f12 * scale)));
    return ctx.r3.u32;
})

// collision_plane_result_build(r3 out, r4 source, r5 matrix or null) ->
// r3: out +4 = source real +0; out +36 plane = the source's +4 plane
// transformed by the matrix (matrix4x3_transform_plane 820BAAE8, inlined
// as its native; r3 = out + 36 then) and negated when source +16 has bit
// 0x8000; without a matrix the plane negated (same bit) or copied raw;
// then +76 / +80 / +84 = source words +8 / +12 / +16, bytes +88 = +20,
// +92 = +1052, +89 = +21, u16 +90 = +22. Its frame (LR, back chain at
// -96) is recorded, not 820BAAE8's (a native) (name unconfirmed).
H3_REPLACE_STORES(820BA9B8, collision_plane_result_build, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, source = ctx.r4.u32, m = ctx.r5.u32;
    uint32_t result = ctx.r3.u32;
    StoreFrame(stores, ctx, 96);
    StoreOverlay memory(stores);
    memory.Store32(out + 4, objects::FloatRegisterBits(memory.Load32(source + 0)));
    uint32_t to = out + 36;
    if (m != 0)
    {
        uint32_t plane = memory.Load32(source + 4);
        double ny = Real(memory, plane + 4), nz = Real(memory, plane + 8), nx = Real(memory, plane + 0);
        double rotated[3];
        for (uint32_t axis = 0; axis < 3; axis++)
        {
            uint32_t o = axis * 4;
            double value = Single(Real(memory, m + 16 + o) * ny);
            value = Single(Real(memory, m + 28 + o) * nz + value);
            value = Single(Real(memory, m + 4 + o) * nx + value);
            if (std::isnan(value))
                return std::nullopt;
            StoreReal(memory, to + o, value);
            rotated[axis] = value;
        }
        double x = Real(memory, to + 0), y = Real(memory, to + 4);
        double d = Single(Real(memory, m + 44) * y);
        d = Single(Real(memory, plane + 12) * Real(memory, m + 0) + d);
        d = Single(Real(memory, m + 48) * rotated[2] + d);
        d = Single(Real(memory, m + 40) * x + d);
        if (std::isnan(d))
            return std::nullopt;
        StoreReal(memory, to + 12, d);
        result = to;
        if ((memory.Load32(source + 16) & 0x8000) != 0)
            for (uint32_t o = 0; o < 16; o += 4)
                StoreReal(memory, to + o, ppc::Neg(Real(memory, to + o)));
    }
    else
    {
        bool flip = (memory.Load32(source + 16) & 0x8000) != 0;
        uint32_t plane = memory.Load32(source + 4);
        if (flip)
        {
            for (uint32_t o = 0; o < 16; o += 4)
                StoreReal(memory, to + o, ppc::Neg(Real(memory, plane + o)));
        }
        else
        {
            for (uint32_t o = 0; o < 16; o += 4)
                memory.Store32(to + o, memory.Load32(plane + o));
        }
    }
    memory.Store32(out + 76, memory.Load32(source + 8));
    memory.Store32(out + 80, memory.Load32(source + 12));
    memory.Store32(out + 84, memory.Load32(source + 16));
    memory.Store8(out + 88, memory.Load8(source + 20));
    memory.Store8(out + 92, memory.Load8(source + 1052));
    memory.Store8(out + 89, memory.Load8(source + 21));
    memory.Store16(out + 90, memory.Load16(source + 22));
    return result;
})

// bit_word_iterator_next(r3 iterator, r4 out) -> bool: iterator s16 +0
// count, s16 +2 index, +4 the current word, +8 the words. An empty
// current word moves on (index stored after each step; words read into
// +4) until a nonzero one or the count. At the count -> 0; else *r4 =
// index x 32 + the lowest set bit, that bit cleared in +4, 1 (name
// unconfirmed).
H3_REPLACE_STORES(820D5A40, bit_word_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    StoreOverlay memory(stores);
    if (memory.Load32(iterator + 4) == 0)
    {
        int32_t count = int16_t(memory.Load16(iterator + 0));
        int32_t index = int16_t(memory.Load16(iterator + 2));
        for (;;)
        {
            index = int16_t(uint16_t(index + 1));
            memory.Store16(iterator + 2, uint16_t(index));
            if (index >= count)
                break;
            uint32_t word = memory.Load32(memory.Load32(iterator + 8) + uint32_t(index) * 4);
            memory.Store32(iterator + 4, word);
            if (word != 0)
                break;
        }
    }
    int32_t index = int16_t(memory.Load16(iterator + 2));
    int32_t count = int16_t(memory.Load16(iterator + 0));
    if (index >= count)
        return 0u;
    uint32_t word = memory.Load32(iterator + 4);
    uint32_t bit = 0xFFFFFFFFu;
    if (word != 0)
    {
        bit = 0;
        if ((word & 1) == 0)
            do
                bit++;
            while ((objects::ShiftBit(bit) & word) == 0);
    }
    memory.Store32(ctx.r4.u32, (uint32_t(index) << 5) + bit);
    memory.Store32(iterator + 4, word & ~objects::ShiftBit(bit));
    return 1u;
})
