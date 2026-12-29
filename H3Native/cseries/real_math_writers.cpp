// Mathematics with rotations, lines and boxes, and two small things beside it.
//
// The game's computer rounds after each step, and another order of the steps would give a slightly different last digit. That is why each
// step has its own Single(...) here: it rounds a number as the original does.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cstdint>

H3_GAME_FUNCTION(820BAAE8, matrix4x3_transform_plane);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kHalfwordScale = 0x82000B34;   // 1 / 65535
    constexpr uint32_t kFourBytesScale = 0x82058680;  // 1 / 1020: divides by 4 and by 255

    // a1 * b1 + a2 * b2 + a3 * b3 - a4 * b4
    double ThreeLessOne(double a1, double b1, double a2, double b2, double a3, double b3, double a4, double b4)
    {
        const double sum = Single(a3 * b3 + Single(a2 * b2 + Single(a1 * b1)));
        return Single(ppc::Fnmsub(a4, b4, sum));
    }

    // Writes the nine numbers of a rotation around an axis that is 1 long (Rodrigues' formula)
    void WriteRotation(uint32_t out, uint32_t axis, double sine, double cosine)
    {
        const double one = Real(kOne), x = Real(axis), y = Real(axis + 4), z = Real(axis + 8), rest = Single(one - cosine);
        // On the diagonal: x * x + (1 - x * x) * cosine, the same for y and z
        const auto Diagonal = [&](double part) {
            const double square = Single(part * part);
            return Single(Single(one - square) * cosine + square);
        };
        StoreFloat(out, Diagonal(x));
        StoreFloat(out + 16, Diagonal(y));
        StoreFloat(out + 32, Diagonal(z));
        // Beside it: x * y * (1 - cosine), once plus and once minus z * sine. The same with the other pairs
        const auto Pair = [&](double first, double second, double third, uint32_t plusAt, uint32_t minusAt) {
            const double shared = Single(Single(first * second) * rest), turned = Single(third * sine);
            StoreFloat(out + plusAt, Single(shared + turned));
            StoreFloat(out + minusAt, Single(shared - turned));
        };
        Pair(x, y, z, 4, 12);
        Pair(x, z, y, 24, 8);
        Pair(y, z, x, 20, 28);
    }
}

// Puts two rotations together: first b, then a. Each is a quaternion {x, y, z, w}: four numbers that say around which axis and how far something is
// turned.
//   In:  r3 a; r4 b; r5 where to put the result
//   Out: r3 = the address of a, or of its copy
// (name unconfirmed)
H3_REPLACE_INT(820FE1F0, quaternion_multiply, {
    const uint32_t out = ctx.r5.u32, copy = ctx.r1.u32 - 16;
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The result goes over one of the two: the original works with a copy of that one
    for (uint32_t* one : { &a, &b })
        if (*one == out)
        {
            Copy(copy, out, 16);
            *one = copy;
        }
    const double ax = Real(a), ay = Real(a + 4), az = Real(a + 8), aw = Real(a + 12);
    const double bx = Real(b), by = Real(b + 4), bz = Real(b + 8), bw = Real(b + 12);
    StoreFloat(out, ThreeLessOne(ay, bz, ax, bw, aw, bx, az, by));
    StoreFloat(out + 4, ThreeLessOne(ay, bw, az, bx, aw, by, ax, bz));
    StoreFloat(out + 8, ThreeLessOne(ax, by, az, bw, aw, bz, ay, bx));
    // The last one tells how far it turns
    double w = Single(aw * bw - Single(ax * bx));
    w = Single(ppc::Fnmsub(ay, by, w));
    StoreFloat(out + 12, Single(ppc::Fnmsub(az, bz, w)));
    return a;
})

// Makes a matrix that turns around an axis.
//   In:  r3 matrix (9 numbers); r4 axis, 1 long; f1 sine of the angle; f2 its cosine
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8212BEC8, matrix3x3_from_axis_angle, {
    ppc::FlushModeOff flushModeOff(ctx);
    WriteRotation(ctx.r3.u32, ctx.r4.u32, ctx.f1.f64, ctx.f2.f64);
    return ctx.r3.u32;
})

// Makes a whole matrix {size, +4 rotation, +40 place} that turns around an axis, with the size 1 and the place 0.
//   In:  r3 matrix (13 numbers); r4 axis, 1 long; f1 sine of the angle; f2 its cosine
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8212C528, matrix4x3_from_axis_angle, {
    const uint32_t matrix = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    StoreFloat(matrix, Real(kOne));
    WriteRotation(matrix + 4, ctx.r4.u32, ctx.f1.f64, ctx.f2.f64);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(matrix + 40 + i, Real(kZero));
    return matrix;
})

// Gives the point on a line that is nearest to another point. The original has a mistake: the sign is the wrong way round, so it often gives the
// end. We do the same.
//   In:  r3 where the line begins; r4 where it ends; r5 point; r6 where to put it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82552C50, segment_closest_point, {
    const uint32_t begin = ctx.r3.u32, end = ctx.r4.u32, point = ctx.r5.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero);
    const auto Way = [](uint32_t to, uint32_t from, uint32_t i) { return Single(Real(to + i) - Real(from + i)); };
    // first dot second: how much two directions have in common
    const auto Dot = [](double x1, double y1, double z1, double x2, double y2, double z2) {
        return Single(y1 * y2 + Single(x1 * x2 + Single(z1 * z2)));
    };
    const double x = Way(end, begin, 0), y = Way(end, begin, 4), z = Way(end, begin, 8), square = Dot(x, y, z, x, y, z);
    // The line has no length: its begin is as good as its end
    if (!(square > zero))
    {
        Copy(out, begin, 12);
        return begin;
    }
    // At what part of the line is it? 0 at the beginning, 1 at the end. (Here is the mistake: it has to be the way from the begin to the point)
    const double part = Single(Dot(Way(begin, point, 0), Way(begin, point, 4), Way(begin, point, 8), x, y, z) / square);
    if (part < zero || part > Real(kOne))
    {
        Copy(out, end, 12);
        return begin;
    }
    StoreFloat(out, Single(x * part + Real(begin)));
    StoreFloat(out + 4, Single(y * part + Real(begin + 4)));
    StoreFloat(out + 8, Single(z * part + Real(begin + 8)));
    return begin;
})

// Makes a point from three numbers of 0 to 65535 that say how far it is in a box. The opposite of point_quantize_in_box.
//   In:  r3 three times 16 bits; r4 box {smallest and largest x, the same for y and z}; r5 where to put the point
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82335E48, bounds_dequantize_point, {
    const uint32_t numbers = ctx.r3.u32, box = ctx.r4.u32, out = ctx.r5.u32, stackPlace = ctx.r1.u32 - 16;
    ppc::FlushModeOff flushModeOff(ctx);
    // Where the box has no size, the point gets its smallest value
    const auto Least = [&](uint32_t i) { return Real(box + i * 8); };
    const double sizes[3] = { Single(Real(box + 4) - Least(0)), Single(Real(box + 12) - Least(1)), Single(Real(box + 20) - Least(2)) };
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(out + i * 4, Least(i));
    for (uint32_t i = 0; i < 3; ++i)
        if (sizes[i] > Real(kZero))
        {
            const uint32_t number = Load16(numbers + i * 2);
            Store64(stackPlace, number);  // the original leaves it there
            const double part = Single(double(number) * Real(kHalfwordScale));
            StoreFloat(out + i * 4, Single(part * sizes[i] + Least(i)));
        }
    return numbers;
})

// Gives two averages of four bytes each, 0 to 1.
//   In:  r3 record; r4 where to put that of +12 to +15; r5 that of +16 to +19
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82377030, byte_quads_average, {
    const uint32_t record = ctx.r3.u32, firstTo = ctx.r4.u32, secondTo = ctx.r5.u32, stack = ctx.r1.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The original leaves a register and each of the bytes below its stack; so do we
    constexpr uint32_t kStackPlaces[8] = { 80, 72, 48, 32, 64, 56, 40, 24 };
    Store64(stack - 8, ctx.r31.u64);
    uint32_t sums[2] = { 0, 0 };
    for (uint32_t i = 0; i < 8; ++i)
    {
        const uint32_t byte = Load8(record + 12 + i);
        Store64(stack - kStackPlaces[i], byte);
        sums[i / 4] += byte;
    }
    const double scale = Real(kFourBytesScale);
    StoreFloat(firstTo, Single(double(sums[0]) * scale));
    StoreFloat(secondTo, Single(double(sums[1]) * scale));
    return record;
})

// Fills in a hit on a surface: how far, plane, material. When the surface belongs to an object, its plane has to be moved and turned with it.
//   In:  r3 where to put it {+4 how far, +36 plane, +76 which surface, +88 flags, +92 material}
//        r4 what was found: {how far, +4 the plane, +8 the surface, .., +16 bits, +20 flags, .., +1052 material}
//        r5 the object's matrix, or 0
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(820BA9B8, collision_plane_result_build, {
    constexpr uint32_t kIsOtherSide = 0x8000;
    const uint32_t out = ctx.r3.u32, found = ctx.r4.u32, matrix = ctx.r5.u32, plane = out + 36;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    StoreFloat(out + 4, Real(found));
    uint32_t result = out;
    if (matrix != 0)
        result = Call(ctx, base, matrix4x3_transform_plane, matrix, Load32(found + 4), plane);
    else
        Copy(plane, Load32(found + 4), 16);
    // Two surfaces can share a plane, one for each side. For the other side it has to be turned round
    if ((Load32(found + 16) & kIsOtherSide) != 0)
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(plane + i, ppc::Neg(Real(plane + i)));
    // The rest is copied as it is
    Copy(out + 76, found + 8, 12);
    Copy(out + 88, found + 20, 4);
    Store8(out + 92, Load8(found + 1052));
    return result;
})

// Goes on to the next bit that is set in a list of words.
//   In:  r3 cursor {how many words, +2 which word, +4 what is left of it, +8 address}; r4 where to put the bit's number
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(820D5A40, bit_word_iterator_next, {
    const uint32_t cursor = ctx.r3.u32, numberTo = ctx.r4.u32;
    const auto HasWord = [&] { return Short(cursor + 2) < Short(cursor); };
    // Nothing left in this word: on to the next one that isn't 0
    while (Load32(cursor + 4) == 0)
    {
        Store16(cursor + 2, Load16(cursor + 2) + 1);
        if (!HasWord())
            break;
        Store32(cursor + 4, Load32(Load32(cursor + 8) + uint32_t(Short(cursor + 2)) * 4));
    }
    if (!HasWord())
        return 0;
    // Take out its lowest bit
    const uint32_t word = Load32(cursor + 4), bit = word != 0 ? uint32_t(std::countr_zero(word)) : kNone;
    Store32(numberTo, uint32_t(Short(cursor + 2)) * 32 + bit);
    Store32(cursor + 4, word & ~ShiftBit(bit));
    return 1;
})
