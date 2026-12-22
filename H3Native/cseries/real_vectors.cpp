// 3D maths: directions, planes, boxes and matrices (docs/ROADMAP.md 6.2).
//
// A vector is three floats: x, y, z. A plane is the direction it faces and its distance from the origin. A matrix
// here is a scale, three axes (forward, left, up) and a position, 13 floats together.
//
// The results have to match the console to the last digit, because small differences grow during a game. That is
// why every step goes through Single(), which rounds to a float, and why sums are added up in an odd order.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // Stores a number as 32 bits
    void StoreReal(StoreOverlay& memory, uint32_t address, double value) { memory.Store32(address, SingleBits(value)); }
    // Copies a number, the way the console's float registers do it: a few special NaN values change
    void CopyReal(StoreOverlay& memory, uint32_t address, uint32_t from)
    {
        memory.Store32(address, objects::FloatRegisterBits(memory.Load32(from)));
    }

    void Watch(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }

    // Whether a number is infinite or "not a number" (NaN): then all 8 bits of its exponent are set
    bool NotFinite(uint32_t address) { return (objects::Load32(address) & 0x7F800000u) == 0x7F800000u; }
}

// Gives how far a point is from a plane (an endless flat surface): positive in front of it, negative behind.
//   In:  r3 plane {+0 the direction it faces, +12 its distance from the origin}; r4 point
//   Out: f1 the distance
// (name unconfirmed)
H3_REPLACE_FLOAT(8209BCB8, plane3d_distance_to_point, {
    uint32_t plane = ctx.r3.u32, p = ctx.r4.u32;
    // Multiply y, z and x of the point with the plane's direction and add them up: how far along that direction the
    // point is. The order (y, z, x) is the original's, and changes the last digit of the result
    double f0 = Single(Real(plane + 4) * Real(p + 4));
    f0 = Single(Real(plane + 8) * Real(p + 8) + f0);
    f0 = Single(Real(plane + 0) * Real(p + 0) + f0);
    // Take off how far along the plane itself is
    double result = Single(f0 - Real(plane + 12));
    // Not a number: let the original function handle it
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// Gives the dot product of two directions: for directions of length 1, it is 1 when they point the same way,
// 0 when they are square to each other, and -1 when they are opposite.
//   In:  r3 and r4 the directions
//   Out: f1 the dot product
// (name unconfirmed)
H3_REPLACE_FLOAT(8213D010, dot_product3d, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // Multiply y, z and x and add them up, in the original's order, rounding at each step as the console does
    double f0 = Single(Real(a + 4) * Real(b + 4));
    f0 = Single(Real(a + 8) * Real(b + 8) + f0);
    double result = Single(Real(a + 0) * Real(b + 0) + f0);
    // Not a number: let the original function handle it
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// Gives the cross product of two directions: a third one that is square to both.
//   In:  r3 and r4 the directions
//   Out: r5 the result; r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(8213C7F8, cross_product3d, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 12);
    // The overlay lets us read back what we have just stored: the result may go over one of the inputs
    StoreOverlay memory(stores);
    // (i, j, k): out[i] = a[j] b[k] - a[k] b[j].
    // Each result uses the other two axes: x from y and z, y from z and x, z from x and y
    const uint32_t axes[3][3] = { { 0, 4, 8 }, { 4, 8, 0 }, { 8, 0, 4 } };
    for (const auto& axis : axes)
    {
        uint32_t j = axis[1], k = axis[2];
        // a.j * b.k - a.k * b.j
        double product = Single(Real(memory, b + j) * Real(memory, a + k));
        double value = Single(Real(memory, a + j) * Real(memory, b + k) - product);
        if (std::isnan(value))
            return std::nullopt;
        StoreReal(memory, out + axis[0], value);
    }
    return ctx.r3.u32;
})

// Gives the length of a vector.
//   In:  r3 the vector
//   Out: f1 its length
// (name unconfirmed)
H3_REPLACE_FLOAT(8213BE60, magnitude3d, {
    uint32_t v = ctx.r3.u32;
    // Pythagoras in three dimensions: the root of y*y + z*z + x*x. Here the console only rounds at the end
    double y = Real(v + 4), z = Real(v + 8), x = Real(v + 0);
    double squared = y * y;
    squared = z * z + squared;
    squared = x * x + squared;
    double result = Single(std::sqrt(squared));
    if (std::isnan(result))
        return std::nullopt;
    return float(result);
})

// Tells whether a point is inside a box.
//   In:  r3 the point; r4 the box {least x, most x, least y, most y, least z, most z}
//   Out: r3 = 1 when it is inside or on the edge
// (name unconfirmed)
H3_REPLACE_INT(8209E400, real_rectangle3d_contains_point, {
    uint32_t p = ctx.r3.u32, bounds = ctx.r4.u32;
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        // Outside as soon as one axis is outside. The box keeps least and most next to each other for each axis
        double value = Real(p + axis * 4);
        if (value < Real(bounds + axis * 8))
            return 0;
        if (value > Real(bounds + axis * 8 + 4))
            return 0;
    }
    return 1;
})

// Transposes a rotation (swaps its rows and columns), which gives the rotation that undoes it.
//   In:  r4 three rows of four floats; the fourth of each isn't used
//   Out: r3 the result, with 0 as the fourth of each row; r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(82611CE8, matrix3x4_transpose_rotation, {
    constexpr uint32_t kRealZero = 0x82000AF8;  // 0.0
    uint32_t out = ctx.r3.u32, m = ctx.r4.u32;
    Watch(stores, run, out, 48);
    StoreOverlay memory(stores);
    // The numbers on the diagonal stay where they are (each row is 16 bytes)
    CopyReal(memory, out + 0, m + 0);
    CopyReal(memory, out + 20, m + 20);
    uint32_t diagonal = objects::FloatRegisterBits(memory.Load32(m + 40));
    // The fourth number of each row becomes 0
    uint32_t zero = objects::FloatRegisterBits(memory.Load32(kRealZero));
    memory.Store32(out + 40, diagonal);
    memory.Store32(out + 12, zero);
    memory.Store32(out + 28, zero);
    memory.Store32(out + 44, zero);
    // The other six change places across the diagonal: where to, where from
    const uint32_t pairs[6][2] = { { 4, 16 }, { 16, 4 }, { 8, 32 }, { 32, 8 }, { 24, 36 }, { 36, 24 } };
    for (const auto& pair : pairs)
        CopyReal(memory, out + pair[0], m + pair[1]);
    return ctx.r3.u32;
})

// Moves a plane along with a matrix (its scale, rotation and position).
//   In:  r3 matrix {+0 scale, +4 forward, +16 left, +28 up, +40 position}; r4 plane {direction, distance}
//   Out: r5 the moved plane; r3 = r5
// (name unconfirmed)
H3_REPLACE_STORES(820BAAE8, matrix4x3_transform_plane, {
    uint32_t m = ctx.r3.u32, plane = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 16);
    StoreOverlay memory(stores);
    // First turn the direction the plane faces
    double ny = Real(memory, plane + 4), nz = Real(memory, plane + 8), nx = Real(memory, plane + 0);
    double rotated[3];
    for (uint32_t axis = 0; axis < 3; axis++)
    {
        uint32_t o = axis * 4;
        // Each result is how much of the matrix's left, up and forward axes to use, added up
        double value = Single(Real(memory, m + 16 + o) * ny);
        value = Single(Real(memory, m + 28 + o) * nz + value);
        value = Single(Real(memory, m + 4 + o) * nx + value);
        if (std::isnan(value))
            return std::nullopt;
        StoreReal(memory, out + o, value);
        rotated[axis] = value;
    }
    // Then the distance: the old one times the scale, plus how far the matrix's position is along the new direction
    double x = Real(memory, out + 0), y = Real(memory, out + 4);
    double d = Single(Real(memory, m + 44) * y);
    d = Single(Real(memory, plane + 12) * Real(memory, m + 0) + d);
    d = Single(Real(memory, m + 48) * rotated[2] + d);
    d = Single(Real(memory, m + 40) * x + d);
    if (std::isnan(d))
        return std::nullopt;
    StoreReal(memory, out + 12, d);
    return out;
})

// Tells whether all three numbers of a vector are normal ones, and not infinity or NaN ("not a number").
//   In:  r3 the vector
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82205AF8, vector3d_is_finite, {
    uint32_t v = ctx.r3.u32;
    for (uint32_t o = 0; o < 12; o += 4)
        if (NotFinite(v + o))
            return 0;
    return 1;
})

// Tells whether a point could be in the game's world: normal numbers, from -50000 to 50000.
//   In:  r3 the point
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8212B8F8, vector3d_in_world_bounds, {
    constexpr uint32_t kLow = 0x82035D8C;  // -50000.0
    constexpr uint32_t kHigh = 0x82035D90;  // 50000.0
    uint32_t v = ctx.r3.u32;
    for (uint32_t o = 0; o < 12; o += 4)
    {
        // Infinity or NaN: no
        if (NotFinite(v + o))
            return 0;
        // The two limits are numbers in the game's own data
        double value = Real(v + o);
        if (value < Real(kLow) || value > Real(kHigh))
            return 0;
    }
    return 1;
})

// Puts a matrix in the layout shaders want: three rows of four floats.
//   In:  r4 matrix {+0 scale, +4 forward, +16 left, +28 up, +40 position}
//   Out: r3 the rows, each {forward, left, up (times the scale), position} for x, y and z; r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(82175898, matrix4x3_to_float4x3_transposed, {
    uint32_t out = ctx.r3.u32, m = ctx.r4.u32;
    Watch(stores, run, out, 48);
    StoreOverlay memory(stores);
    for (uint32_t row = 0; row < 3; row++)
    {
        uint32_t o = row * 4;
        for (uint32_t column = 0; column < 3; column++)
        {
            // Forward, left and up are 12 bytes apart. Each is multiplied by the matrix's scale
            double value = Single(Real(memory, m + 4 + column * 12 + o) * Real(memory, m + 0));
            if (std::isnan(value))
                return std::nullopt;
            StoreReal(memory, out + row * 16 + column * 4, value);
        }
        // The position goes at the end of the row, as it is
        CopyReal(memory, out + row * 16 + 12, m + 40 + o);
    }
    return ctx.r3.u32;
})

// Combines an object's matrix with a full 4x4 one (a camera's, for example) into one that does both.
//   In:  r3 matrix {+4 forward, +16 left, +28 up, +40 position}; its scale isn't used; r4 the 4x4 matrix
//   Out: r5 the 4x4 result; r3 unchanged
// (name unconfirmed)
H3_REPLACE_STORES(82152520, matrix4x4_multiply_matrix4x3, {
    uint32_t m = ctx.r3.u32 + 4, r = ctx.r4.u32, out = ctx.r5.u32;
    Watch(stores, run, out, 64);
    StoreOverlay memory(stores);
    // One row of the result for each column of the 4x4 matrix
    for (uint32_t i = 0; i < 4; i++)
    {
        // A column's four numbers are 16 bytes apart: at -16, 0, +16 and +32 from here
        uint32_t column = r + 16 + i * 4;  // r11: b; -16: a, +16: c, +32: d
        uint32_t row = out + i * 16;
        // forward, up, position: a m0 + c m2 + m1 b; left: c m2 + m1 b + a m0 in the listing's order. Forward, left,
        // up and position are 12 bytes apart. Multiply each with the column and add up
        for (uint32_t axis = 0; axis < 4; axis++)
        {
            uint32_t base = m + axis * 12;
            double value;
            // "Left" adds in another order than the rest, because the original's compiler did. It changes the last
            // digit
            if (axis == 1)
            {
                value = Single(Real(memory, column + 16) * Real(memory, base + 8));
                value = Single(Real(memory, base + 4) * Real(memory, column + 0) + value);
                value = Single(Real(memory, column - 16) * Real(memory, base + 0) + value);
            }
            else
            {
                value = Single(Real(memory, column - 16) * Real(memory, base + 0));
                value = Single(Real(memory, column + 16) * Real(memory, base + 8) + value);
                value = Single(Real(memory, base + 4) * Real(memory, column + 0) + value);
            }
            if (std::isnan(value))
                return std::nullopt;
            StoreReal(memory, row + axis * 4, value);
        }
        // Only the position also gets the column's fourth number, because only a position is moved
        double last = Single(Real(memory, column + 32) + Real(memory, row + 12));
        if (std::isnan(last))
            return std::nullopt;
        StoreReal(memory, row + 12, last);
    }
    return ctx.r3.u32;
})

// Tells whether a 2D point is inside a shape whose corners all point outward (convex).
//   In:  r3 how many corners; r4 the corners {x, y}; r5 the point; f1 how far outside still counts as inside
//   Out: r3 = 1 or 0; 1 for a shape without corners
// (name unconfirmed)
H3_REPLACE_INT(822202A0, polygon2d_contains_point, {
    int32_t count = int16_t(ctx.r3.u32 & 0xFFFF);
    uint32_t points = ctx.r4.u32, p = ctx.r5.u32;
    // Nothing to be outside of
    if (count <= 0)
        return 1;
    double px = Real(p + 0), py = Real(p + 4);
    // How far outside an edge the point may be
    double bound = -ctx.f1.f64;  // fneg of the caller's double, not rounded
    for (int32_t i = 0; i < count; i++)
    {
        // Each edge goes from one corner to the next, and the last one back to the first
        int32_t next = i + 1 < count ? i + 1 : 0;
        uint32_t a = points + uint32_t(i) * 8, b = points + uint32_t(next) * 8;
        double ax = Real(a + 0), ay = Real(a + 4);
        // From the corner to the point, and from the corner to the next one
        double toX = Single(px - ax), toY = Single(py - ay);
        double edgeY = Single(Real(b + 4) - ay), edgeX = Single(Real(b + 0) - ax);
        // The 2D cross product tells on which side of the edge the point is: negative is outside
        double cross = Single(edgeX * toY - Single(toX * edgeY));
        if (cross < bound)
            return 0;
    }
    return 1;
})
