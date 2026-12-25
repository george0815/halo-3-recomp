// Mathematics with vectors, matrices and quaternions (a way to write a rotation with four numbers).
//
// These versions follow the original step by step, in the same order: each step is rounded, and another order would give
// a slightly different last digit. That is why the variables have the names of the processor's registers (f0, f1...).
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kHalfwordScale = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kFourBytesScale = 0x82058680;  // 1 / 1020

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    void StoreReal(StoreOverlay& memory, uint32_t address, double value) { memory.Store32(address, SingleBits(value)); }

    // What a function leaves on the stack when it starts: where to return to, and where the stack was before
    void StoreFrame(GuestStores& stores, const PPCContext& ctx, uint32_t bytes)
    {
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
        stores.Store32(ctx.r1.u32 - bytes, ctx.r1.u32);
    }

    // Copies four numbers. All are read before the first is written, as in the original: the two places may overlap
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

// Puts two rotations together: first b, then a.
//   In:  r3 a; r4 b; r5 where to put the result
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820FE1F0, quaternion_multiply, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t copy = ctx.r1.u32 - 16;
    // "Not a number" (NaN) or infinity: they can come out with different bits here than on the console. Let the
    // original function handle it
    for (uint32_t o = 0; o < 16; o += 4)
        // With "not a number" ours could be another kind of it: let the original function handle it
        if (!std::isfinite(objects::LoadFloat(a + o)) || !std::isfinite(objects::LoadFloat(b + o)))
            return std::nullopt;
    StoreOverlay memory(stores);
    // The result goes over one of the two: work with a copy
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
    // x
    double f0 = Single(B(8) * A(4));
    f0 = Single(B(12) * A(0) + f0);
    f0 = Single(A(12) * B(0) + f0);
    f0 = Single(ppc::Fnmsub(B(4), A(8), f0));
    // y
    StoreReal(memory, out + 0, f0);
    f0 = Single(B(12) * A(4));
    f0 = Single(A(8) * B(0) + f0);
    f0 = Single(A(12) * B(4) + f0);
    f0 = Single(ppc::Fnmsub(A(0), B(8), f0));
    // z
    StoreReal(memory, out + 4, f0);
    f0 = Single(B(4) * A(0));
    f0 = Single(B(12) * A(8) + f0);
    f0 = Single(A(12) * B(8) + f0);
    f0 = Single(ppc::Fnmsub(B(0), A(4), f0));
    // w: how far it turns
    StoreReal(memory, out + 8, f0);
    f0 = Single(A(0) * B(0));
    f0 = Single(B(12) * A(12) - f0);
    f0 = Single(ppc::Fnmsub(B(4), A(4), f0));
    f0 = Single(ppc::Fnmsub(A(8), B(8), f0));
    StoreReal(memory, out + 12, f0);
    return a;
})

// Makes a matrix that turns around an axis.
//   In:  r3 matrix (9 numbers); r4 axis, 1 long; f1 sine of the angle; f2 its cosine
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8212BEC8, matrix3x3_from_axis_angle, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, axis = ctx.r4.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64;
    StoreOverlay memory(stores);
    // Rodrigues' formula. On the diagonal: x * x + (1 - x * x) * cosine, the same for y and z
    double f13 = Real(memory, axis + 0);
    double f9 = Single(f13 * f13);
    double f11 = Real(memory, axis + 4);
    double f10 = Real(memory, axis + 8);
    double f8 = Single(f11 * f11);
    double f7 = Single(f10 * f1);
    f10 = Single(f10 * f10);
    double f0 = Real(kRealOne);
    f11 = Single(f11 * f1);
    // What is needed several times: 1 - cosine, and each axis times the sine
    double f12 = Single(f0 - f2);
    f13 = Single(f13 * f1);
    // And 1 minus each square
    double f6 = Single(f0 - f9);
    double f5 = Single(f0 - f8);
    f0 = Single(f0 - f10);
    f9 = Single(f6 * f2 + f9);
    StoreReal(memory, out + 0, f9);
    // Beside it: x * y * (1 - cosine), once minus and once plus z * sine
    f9 = Real(memory, axis + 4);
    f8 = Single(f5 * f2 + f8);
    f6 = Real(memory, axis + 0);
    // x * y * (1 - cosine), and z * sine is in f7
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
    // The same for x and z...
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
    // ... and for y and z
    f0 = Real(memory, axis + 8);
    f11 = Real(memory, axis + 4);
    // y * z * (1 - cosine), and x * sine is in f13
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

// Makes a whole matrix (size, rotation, position) that turns around an axis: size 1, position 0.
//   In:  r3 matrix (13 numbers); r4 axis, 1 long; f1 sine of the angle; f2 its cosine
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8212C528, matrix4x3_from_axis_angle, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, axis = ctx.r4.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64;
    StoreOverlay memory(stores);
    // As above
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
    // The size
    StoreReal(memory, out + 0, f0);
    double f12 = Single(f0 - f2);
    double f9 = Real(kRealZero);
    double f5 = Single(f0 - f8);
    double f4 = Single(f0 - f7);
    f0 = Single(f0 - f10);
    f8 = Single(f5 * f2 + f8);
    StoreReal(memory, out + 4, f8);
    // Beside the diagonal: x and y...
    f8 = Real(memory, axis + 4);
    f5 = Real(memory, axis + 0);
    f7 = Single(f4 * f2 + f7);
    // x * y * (1 - cosine), and z * sine is in f6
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
    // ... x and z...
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
    // ... y and z
    f0 = Real(memory, axis + 8);
    f11 = Real(memory, axis + 4);
    f0 = Single(f0 * f11);
    // The position
    StoreReal(memory, out + 48, f9);
    StoreReal(memory, out + 44, f9);
    StoreReal(memory, out + 40, f9);
    // y * z * (1 - cosine), and x * sine is in f13
    f0 = Single(f0 * f12);
    StoreReal(memory, out + 24, f0);
    f12 = f0;
    f0 = Single(f0 - f13);
    StoreReal(memory, out + 32, f0);
    f13 = Single(f13 + f12);
    StoreReal(memory, out + 24, f13);
    return ctx.r3.u32;
})

// Gives the point on a line that is nearest to another point. (The original has a mistake: the sign is the wrong way
// round, so that it often gives the end. We do the same.)
//   In:  r3 where the line begins; r4 where it ends; r5 point; r6 where to put it
//   Out: r3 as it came
// (name unconfirmed)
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
    // How long is it? By Pythagoras, but without the root
    double f8 = Single(f12 * f12);
    f8 = Single(f13 * f13 + f8);
    f8 = Single(f11 * f11 + f8);
    auto copy = [&](uint32_t from) {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(out + o, memory.Load32(from + o));
    };
    // Beginning and end are the same
    if (!(f8 > f7))
    {
        copy(a);
        return ctx.r3.u32;
    }
    // At what part of the line is it? 0 at the beginning, 1 at the end
    f0 = Single(f0 - Real(memory, p + 8));
    double f6 = Single(f10 - Real(memory, p + 0));
    f9 = Single(f9 - Real(memory, p + 4));
    f0 = Single(f0 * f12);
    f0 = Single(f6 * f13 + f0);
    f0 = Single(f9 * f11 + f0);
    f0 = Single(f0 / f8);
    // Not on the line: the end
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

// Makes a point from three numbers of 0 to 65535 that say how far it is in a box. The opposite of
// point_quantize_in_box.
//   In:  r3 three times 16 bits; r4 box {smallest and largest x, y, z}; r5 where to put the point
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82335E48, bounds_dequantize_point, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t q = ctx.r3.u32, bounds = ctx.r4.u32, out = ctx.r5.u32;
    StoreOverlay memory(stores);
    // The original mixes reading, calculating and writing; the order matters if the places overlap
    double f12 = Real(memory, bounds + 0);
    double f11 = Single(Real(memory, bounds + 4) - f12);
    double f0 = Real(memory, bounds + 8);
    double f13 = Real(memory, bounds + 16);
    double f10 = Real(memory, bounds + 12);
    double f9 = Real(memory, bounds + 20);
    // Unless the box has a size in this direction: its smallest value
    StoreReal(memory, out + 0, f12);
    f12 = Single(f10 - f0);
    StoreReal(memory, out + 4, f0);
    f10 = Single(f9 - f13);
    f0 = Real(kRealZero);
    StoreReal(memory, out + 8, f13);
    // 1 / 65535: makes the whole number to a part of the box
    f13 = Real(kHalfwordScale);
    auto axis = [&](uint32_t qAt, uint32_t lowAt, uint32_t outAt, double extent) {
        uint32_t value = memory.Load16(q + qAt);
        double low = Real(memory, bounds + lowAt);
        // The original leaves the number on the stack; so do we
        stores.Store64(ctx.r1.u32 - 16, uint64_t(value));
        double scaled = Single(Single(double(int64_t(value))) * f13);
        StoreReal(memory, out + outAt, Single(scaled * extent + low));
    };
    // Only where the box has a size
    if (f11 > f0)
        axis(0, 0, 0, f11);
    if (f12 > f0)
        axis(2, 8, 4, f12);
    if (f10 > f0)
        axis(4, 16, 8, f10);
    return ctx.r3.u32;
})

// Gives two averages of four bytes each, 0 to 1.
//   In:  r3 record; r4 where to put that of +12 to +15; r5 that of +16 to +19
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82377030, byte_quads_average, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32;
    auto byte = [&](uint32_t o) { return uint64_t(objects::Load8(record + o)); };
    // The original leaves its numbers on the stack; so do we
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
    // From a byte to a float
    auto single = [](uint64_t value) { return Single(double(int64_t(value))); };
    double f0 = Single(single(b12) + single(b13));
    double f13 = Single(single(b16) + single(b17));
    f0 = Single(f0 + single(b14));
    double f11 = Single(f13 + single(b18));
    f13 = Single(f0 + single(b15));
    // Divided by 4 and by 255
    double scale = Real(kFourBytesScale);
    double f12 = Single(f11 + single(b19));
    stores.Store32(ctx.r4.u32, SingleBits(Single(f13 * scale)));
    stores.Store32(ctx.r5.u32, SingleBits(Single(f12 * scale)));
    return ctx.r3.u32;
})

// Fills in a hit on a surface: how far, plane, material. When the surface belongs to an object, its plane has to be
// moved and turned with it.
//   In:  r3 where to put it {+4 how far, +36 plane, +76 which surface, +88 flags, +92 material}; r4 what was found;
//        r5 the object's matrix, or 0
//   Out: r3 is what the original leaves there
// (name unconfirmed)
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
        // Turn the plane's vector as the object is turned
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
        // The plane's distance changes with size and place
        double d = Single(Real(memory, m + 44) * y);
        d = Single(Real(memory, plane + 12) * Real(memory, m + 0) + d);
        d = Single(Real(memory, m + 48) * rotated[2] + d);
        d = Single(Real(memory, m + 40) * x + d);
        if (std::isnan(d))
            return std::nullopt;
        StoreReal(memory, to + 12, d);
        result = to;
        // Two surfaces can share a plane, one for each side; the highest bit says that it is the other side: turn it
        // round
        if ((memory.Load32(source + 16) & 0x8000) != 0)
            for (uint32_t o = 0; o < 16; o += 4)
                StoreReal(memory, to + o, ppc::Neg(Real(memory, to + o)));
    }
    else
    {
        // Without a matrix it only has to be turned round Is this side of the shape turned round? Then the plane
        // looks the other way: change the sign of all four numbers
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
    // The rest is copied as it is
    memory.Store32(out + 76, memory.Load32(source + 8));
    memory.Store32(out + 80, memory.Load32(source + 12));
    memory.Store32(out + 84, memory.Load32(source + 16));
    memory.Store8(out + 88, memory.Load8(source + 20));
    memory.Store8(out + 92, memory.Load8(source + 1052));
    memory.Store8(out + 89, memory.Load8(source + 21));
    memory.Store16(out + 90, memory.Load16(source + 22));
    return result;
})

// Goes on to the next bit that is set in a list of words.
//   In:  r3 cursor {+0 how many words, +2 which word, +4 what is left of it, +8 address}; r4 where to put the bit's
//        number
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(820D5A40, bit_word_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    StoreOverlay memory(stores);
    // Nothing left in this word: on to the next that isn't 0
    if (memory.Load32(iterator + 4) == 0)
    {
        // This list has so many words of 32 bits each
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
    // Past the last word: there is nothing left
    int32_t index = int16_t(memory.Load16(iterator + 2));
    int32_t count = int16_t(memory.Load16(iterator + 0));
    if (index >= count)
        return 0u;
    uint32_t word = memory.Load32(iterator + 4);
    // Find the lowest one
    uint32_t bit = 0xFFFFFFFFu;
    if (word != 0)
    {
        bit = 0;
        if ((word & 1) == 0)
            do
                bit++;
            while ((objects::ShiftBit(bit) & word) == 0);
    }
    // 32 bits in each word. And take it out
    memory.Store32(ctx.r4.u32, (uint32_t(index) << 5) + bit);
    memory.Store32(iterator + 4, word & ~objects::ShiftBit(bit));
    return 1u;
})
