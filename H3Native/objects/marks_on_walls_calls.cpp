// Marks that hits leave on walls and things (scorch marks, holes, blood): where a point leaves a solid shape, the small pictures that burn
// on walls, how a mark is made and how it is laid around an edge.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "hooks/random_seed.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(82081358, math_sine);  // sine of f1
H3_GAME_FUNCTION(82081428, math_cosine);  // cosine of f1
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209E468, breakable_surface_set_get);
H3_GAME_FUNCTION(820A1150, clusters_find_connected);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(8210AE10, matrix_from_point_and_axes);
H3_GAME_FUNCTION(8212C528, matrix4x3_from_axis_angle);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(821B6C40, bsp_seam_get_other_cluster);
H3_GAME_FUNCTION(822270D0, shape_side_point_is_on_edge);
H3_GAME_FUNCTION(8222CC80, structure_bsp_get_instance_geometry);
H3_GAME_FUNCTION(8222D5C8, ray_hits_plain_surface);
H3_GAME_FUNCTION(8222D6C8, structure_iterator_next_near);
H3_GAME_FUNCTION(8222F760, decal_system_delete);
H3_GAME_FUNCTION(8222F808, mark_find_surfaces);
H3_GAME_FUNCTION(8222FF00, decal_has_room);
H3_GAME_FUNCTION(82230150, decal_new);
H3_GAME_FUNCTION(822321C0, particle_part_make_shapes);
H3_GAME_FUNCTION(822B1EF8, cylinder_test_point);
H3_GAME_FUNCTION(82459E40, draw_corners_with_own_programs);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    // A mesh {.., +16 planes, 16 bytes each, .., +64 surfaces, 12 bytes each {(16 bits) plane, its top bit says that it is turned around,
    // +2 an edge, +4 a material, .., +10 (byte) bits}, .., +76 edges, 12 bytes each {corner, .., +8 and +10 the surfaces on both sides},
    // .., +88 corners, 16 bytes each}
    constexpr uint32_t kPlanes = 16, kSurfaces = 64, kEdges = 76, kCorners = 88;

    // The tag's data of a part of the level
    uint32_t PartData(uint32_t part) { return TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12)); }
    uint32_t PartMesh(const PPCContext& ctx, uint32_t part) { return Load32(kStructureTable + (TlsSlot(ctx, tls::kThreadIndex) * 64 + part) * 4); }

    // Copies a surface's plane: as it is, or turned around. Turned around, `turned` says how many of its four numbers are written
    void CopyPlane(uint32_t to, uint32_t mesh, uint32_t surface, uint32_t turned)
    {
        const uint32_t which = Load16(surface), plane = Load32(mesh + kPlanes) + (which & 0x7FFF) * 16;
        if ((which & 0x8000) == 0)
            return Copy(to, plane, 16);
        for (uint32_t i = 0; i < turned * 4; i += 4)
            StoreFloat(to + i, ppc::Neg(Real(plane + i)));
    }

    using namespace h3::native::cseries::vectors;

    // Three products added up. The console rounds after each step, so the order counts
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }
    Vector Scaled(const Vector& v, double by) { return {Single(v.x * by), Single(v.y * by), Single(v.z * by)}; }
    // a * by + b
    Vector Along(const Vector& a, double by, const Vector& b)
    {
        return {Single(a.x * by + b.x), Single(a.y * by + b.y), Single(a.z * by + b.z)};
    }
    Vector Difference(const Vector& a, const Vector& b) { return {Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)}; }
    // Gives it the length 1, if it has one
    Vector WithLengthOne(const Vector& v, double squared)
    {
        const double length = Single(std::sqrt(squared));
        return std::fabs(length) < Real(kAlmostNothing) ? v : Scaled(v, Single(Real(kOne) / length));
    }

    // The game's own: gives a vector in memory the length 1, and says how long it was
    double Normalize(PPCContext& ctx, uint8_t* base, uint32_t vector)
    {
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    }
    double Cosine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    }
    double Sine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    }
}

// Finds which sides of a solid shape a point leaves it through, seen from one side: one side, the edge between two, or the corner between
// three. The way out slides along each side that is found, until no other one is in the way.
//   In:  r3 the shape {which side it begins with, +4 how near a side counts, .., +20 how many sides, .., +32 the sides, 32 bytes each
//        {where its direction is, +4 how deep, +8 how far away, +12 a point on it}}; r4 the point; r5 where to put the sides {how many, +4
//        up to three}; r6 where to put the direction to push into; r7 where to put how far the first side is; r8 where to put how much of
//        the way is left, squared; r9 (byte) 1: the point is meant from the other side
//   Out: r3 = 1 if the direction goes against the way of the point, else 0; also 0 if nothing was found
// (name unconfirmed)
H3_REPLACE_INT(822272A8, shape_find_way_out, {
    constexpr uint32_t kSlack = 0x82022DBC, kLargest = 0x82021694, kAgainst = 0x82000984;  // 0.1; the largest number; -0.001
    const uint32_t shape = ctx.r3.u32, point = ctx.r4.u32, found = ctx.r5.u32, out = ctx.r6.u32, distanceAt = ctx.r7.u32;
    const uint32_t leftAt = ctx.r8.u32, first = Load32(shape), sides = Load32(shape + 20);
    const bool isOther = True(ctx.r9.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    if (first == kNone)
        return 0;
    const double zero = Real(kZero), one = Real(kOne), against = Real(kAgainst), largest = Real(kLargest);
    const double near = Single(Real(shape + 4) + Real(kSlack));
    const uint32_t wayAt = frame.Address(0), list = frame.Address(32);
    Store32(list, 0);
    const auto Side = [&](uint32_t side) { return shape + 32 + side * 32; };
    const auto Direction = [&](uint32_t side) { return ReadVector(Load32(Side(side))); };
    // Is a side near enough, and does it touch the first one?
    const auto Counts = [&](uint32_t side) {
        return Real(Side(side) + 8) < near && True(Call(ctx, base, shape_side_point_is_on_edge, shape, first, side));
    };
    bool isInside = false;
    for (uint32_t side = 0; int32_t(side) < int32_t(sides) && !isInside; ++side)
        isInside = Counts(side) && Real(Side(side) + 4) < zero;
    if (!isInside)
        return 0;

    // The way: from the first side's point to this one
    Vector way = Difference(ReadVector(point), ReadVector(Side(first) + 12));
    if (isOther)
        way = Scaled(way, Real(kMinusOne));
    WriteVector(wayAt, way);
    if (Normalize(ctx, base, wayAt) == zero)
        return 0;
    way = ReadVector(wayAt);
    Vector left = way;
    uint32_t count = 0;
    const auto Found = [&](uint32_t i) { return Load32(list + 4 + i * 4); };
    for (uint32_t step = 0; step < 3; ++step)
    {
        // The side that is most against what is left of the way
        double most = largest;
        uint32_t best = kNone;
        for (uint32_t side = 0; int32_t(side) < int32_t(sides); ++side)
        {
            if (!Counts(side))
                continue;
            const Vector n = Direction(side);
            const double along = Sum(n.z, left.z, n.y, left.y, n.x, left.x);
            if (along < against && along < most)
            {
                most = along;
                best = side;
            }
        }
        if (best == kNone)
            break;
        Store32(list + 4 + count * 4, best);
        Store32(list, ++count);
        if (count == 1)
            left = Difference(way, Scaled(Direction(Found(0)), most));  // slides along the side
        else if (count == 2)
        {
            // Along the edge between both
            Vector edge = Cross(Direction(Found(0)), Direction(Found(1)));
            edge = WithLengthOne(edge, Sum(edge.y, edge.y, edge.z, edge.z, edge.x, edge.x));
            left = Scaled(edge, Sum(edge.y, way.y, edge.z, way.z, edge.x, way.x));
        }
    }
    if (count == 0)
        return 0;

    // Which of them is most against the whole way
    const uint32_t side = Side(Found(0));
    double most = largest;
    uint32_t strongest = 0;
    Copy(wayAt, Load32(side), 12);
    for (uint32_t i = 0; i < count; ++i)
    {
        if (!Counts(Found(i)))
            continue;
        const uint32_t direction = Load32(Side(Found(i)));
        const Vector n = ReadVector(direction);
        const double along = Sum(n.y, way.y, n.z, way.z, n.x, way.x);
        if (!(along < most))
            continue;
        most = along;
        strongest = i;
        Copy(wayAt, direction, 12);
    }
    StoreFloat(distanceAt, Real(side + 8));
    // The part of v that is at a right angle to an edge
    const auto Across = [](const Vector& edge, const Vector& v, bool isFirst) {
        return isFirst ? Cross(Cross(edge, v), edge) : Cross(edge, Cross(v, edge));
    };
    if (count == 1)
        Copy(out, Load32(side), 12);
    else
    {
        Vector edge = Cross(Direction(Found(0)), Direction(Found(1)));
        edge = WithLengthOne(edge, Sum(edge.x, edge.x, edge.y, edge.y, edge.z, edge.z));
        WriteVector(out, Across(edge, ReadVector(wayAt), strongest == 0));
        if (count == 3)
        {
            // The same with the third side
            const Vector n = Direction(Found(2)), o = ReadVector(out);
            const double ofOut = Sum(o.y, way.y, way.z, o.z, o.x, way.x), ofThird = Sum(n.x, way.x, n.y, way.y, n.z, way.z);
            edge = Cross(o, n);
            edge = WithLengthOne(edge, Sum(edge.x, edge.x, edge.y, edge.y, edge.z, edge.z));
            WriteVector(out, Across(edge, o, ofOut < ofThird));
        }
    }
    // Length 1; if it has none, straight along the way
    const Vector o = ReadVector(out);
    const double length = Single(std::sqrt(Sum(o.y, o.y, o.z, o.z, o.x, o.x)));
    bool hasLength = !(std::fabs(length) < Real(kAlmostNothing));
    if (hasLength)
    {
        WriteVector(out, Scaled(o, Single(one / length)));
        hasLength = length != zero;
    }
    if (!hasLength)
        WriteVector(out, Scaled(way, isOther ? one : Real(kMinusOne)));
    Copy(found, list, 16);
    StoreFloat(leftAt, Sum(left.z, left.z, left.y, left.y, left.x, left.x));
    const Vector last = ReadVector(out);
    return Sum(last.x, way.x, last.y, way.y, last.z, way.z) < against ? 1 : 0;
})

// Draws the small flames or sparks of up to 16 places on a wall that was hit a moment ago. Each is a flat picture, turned and sized by
// chance, but always the same for the same place, and it fades out.
//   In:  r3 a part of the level; r4 which thing in it, or -1: the level itself; r5 which group of places
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8222C618, wall_sparks_draw, {
    constexpr uint32_t kPlaceSize = 28, kGroupSize = 56, kPlacesAtOnce = 16;
    constexpr uint32_t kToUnit = 0x82000B34, kFull = 0x82000A2C;                      // 1 / 65535; 255
    constexpr uint32_t kUsualTime = 0x82032900, kPerSecond = 0x8203AA44;              // 20 seconds; 1/15
    constexpr uint32_t kLow = 0x8202AAF0, kHigh = 0x8203385C, kQuarter = 0x82033BC0;  // the corners: -0.2 and 0.2; 0.25
    constexpr uint32_t kSmallest = 0x8202B10C, kTurn = 0x820249C8;                    // 0.15; a whole turn
    constexpr uint32_t kTimes = 0x19660D, kPlus = 0x3C6EF35F;                         // how a random number becomes the next one
    const uint32_t part = ctx.r3.u32, thing = ctx.r4.u32, group = ctx.r5.u32;
    Store32(ctx.r1.u32 + 28, thing);  // The original leaves it on the stack; so do we
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 560);
    const uint32_t groups = Call(ctx, base, breakable_surface_set_get, part);
    if (groups == 0)
        return ctx.r3.u32;
    const uint32_t places = groups + group * kGroupSize;
    if (places == 0)
        return ctx.r3.u32;
    const uint32_t level = PartData(part), mesh = Call(ctx, base, structure_bsp_get_instance_geometry, part, thing, 0u);
    if (Load8(kMustForgetPictures) != 0)
    {
        // Other code has set textures: forget what this one knows about them
        Store32(kBlendWay, 13);
        Store32(kAlphaWay, 5);
        Store32(kDepthWay, 8);
        Store32(kStencilWay, 17);
        Call(ctx, base, large_memset, kChosenPictures, 0u, 104u);
    }
    const double zero = Real(kZero), one = Real(kOne), low = Real(kLow), high = Real(kHigh);
    const uint32_t texture = frame.Address(0), plane = frame.Address(16), offset = frame.Address(48), corners = frame.Address(64);
    const uint32_t corner = frame.Address(160), standsAt = frame.Address(176), turned = frame.Address(272);
    uint32_t material = 0, look = 0, pictures = 0;
    for (uint32_t i = 0; i < kPlacesAtOnce; ++i)
    {
        const int32_t which = Byte(places + 40 + i);
        if (which == -1)
            continue;
        // A place {.., +20 since when, .., +32 which surface, .., +36 where}
        const uint32_t place = TlsSlot(ctx, tls::kBreakableSurfaces) + uint32_t(which) * kPlaceSize, where = place + 36;
        const uint32_t time = TlsSlot(ctx, kGameTime);
        const double age = ToReal(Load32(time + 12) - Load32(place + 20));
        const double late = Single(age * Real(time + 8) - Real(kUsualTime));
        const double strength = ClampToUnit(Single(-(late * Real(kPerSecond) - one)));
        const uint32_t surface = Load32(mesh + kSurfaces) + uint32_t(Short(place + 32)) * 12;
        CopyPlane(plane, mesh, surface, 4);
        if (material == 0)
        {
            // All places of a group are on the same material: what it looks like is only asked once
            const int32_t kind = Short(Load32(level + 40) + uint32_t(Short(surface + 4)) * 24 + 16);
            const uint32_t globals = Load32(kGameGlobalsTag);
            material = 0;
            if (kind >= 0 && kind < int32_t(Load32(globals + 380)))
                material = Load32(globals + 384) + uint32_t(kind) * 368;
            look = TagData(Load32(material + 60));
            if (Load32(look + 64) == kNone)
                return ctx.r3.u32;
            const uint32_t bitmap = TagData(Load32(look + 80));
            if (Load32(bitmap + 84) == 0)
                return ctx.r3.u32;
            pictures = Load32(bitmap + 88);
            if (Load32(pictures + 52) == 0)
                return ctx.r3.u32;
        }
        // One of its pictures by chance
        const uint32_t alpha = ToWhole(Single(strength * Real(kFull)));
        uint32_t random = uint32_t(which) * 0x10100 * kTimes + kPlus;
        const int32_t count = int32_t(Load32(pictures + 52));
        const uint32_t picture = Load32(pictures + 56) + uint32_t(int32_t(random >> 16) % count) * 32;
        const uint32_t color = alpha << 24 | 0xFFFFFF;
        // Four corners {place, +12 where in the picture, +20 color}
        const auto SetCorner = [&](uint32_t to, double x, double z, uint32_t u, uint32_t v) {
            StoreFloat(to, x);
            StoreFloat(to + 4, zero);
            StoreFloat(to + 8, z);
            StoreFloat(to + 12, Real(picture + u));
            StoreFloat(to + 16, Real(picture + v));
            Store32(to + 20, color);
        };
        SetCorner(corners, low, high, 12, 8);
        SetCorner(corners + 24, high, high, 12, 12);
        SetCorner(corners + 48, low, low, 8, 8);
        SetCorner(corners + 72, high, low, 8, 12);
        Store32(texture, kNone);
        const uint32_t bitmaps = Load32(look + 80);
        Call(ctx, base, bitmap_get_image_texture, bitmaps, uint32_t(Short(picture)), texture, frame.Address(240), 0u);
        Call(ctx, base, device_choose_texture, 0u, texture);
        Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
        if (Load32(kSamplerSettings) != 2)
        {
            Store32(kSamplerSettings, 2);
            Call(ctx, base, texture_set_filter_mode, Load32(kGraphicsDevice), 0u, 2u, 2u);  // (the device)
        }
        // Where the wall is: a thing can stand anywhere in the level
        if (thing == kNone)
        {
            StoreFloat(standsAt, one);
            for (uint32_t row = 0; row < 4; ++row)
            {
                for (uint32_t axis = 0; axis < 3; ++axis)
                    StoreFloat(standsAt + 4 + row * 12 + axis * 4, row == axis ? one : zero);
            }
        }
        else
            Call(ctx, base, memory_copy, standsAt, Load32(PartData(part) + 436) + thing * 120, 52u);
        const uint32_t edge = Load32(mesh + kEdges) + uint32_t(Load16(surface + 2)) * 12;
        Call(ctx, base, matrix4x3_transform_point, standsAt, Load32(mesh + kCorners) + uint32_t(Load16(edge)) * 16, corner);
        Call(ctx, base, matrix4x3_transform_vector, standsAt, plane, plane);
        // The picture lies on the wall, turned by chance: its side points to a corner of the surface
        random = random * kTimes + kPlus;
        WriteVector(offset, Difference(ReadVector(corner), ReadVector(where)));
        const double angle = Single(Single(Single(double(random >> 16)) * Real(kToUnit)) * Real(kTurn));
        const double cosine = Cosine(ctx, base, angle), sine = Sine(ctx, base, angle);
        ctx.f1.f64 = sine;
        ctx.f2.f64 = cosine;
        Call(ctx, base, vector3d_rotate_about_axis, offset, plane);
        Call(ctx, base, matrix_from_point_and_axes, turned, where, offset, plane);
        random = random * kTimes + kPlus;
        const double size = Single(Single(double(random >> 16)) * Real(kToUnit));
        StoreFloat(turned, Single(size * Real(kQuarter) + Real(kSmallest)));
        for (uint32_t at = corners; at < corners + 96; at += 24)
            Call(ctx, base, matrix4x3_transform_point, turned, at, at);
        Call(ctx, base, draw_corners_with_own_programs, corners);
    }
    return ctx.r3.u32;
})

// Goes from a surface over one of its edges to the next one, so that a mark can go on there.
//   In:  r3 from: where it is: {the level part's data, +4 its mesh, +8 which part, +12 which thing in it, or -1, +16 which surface, +20
//          that surface, +24 its direction, .., +40 which edge}
//        r4 begin: one end of the edge
//        r5 end: the other end
//        r6 to: what is filled in: {which part, +4 which thing, +8 which surface, +12 its direction, +24 the edge's first end, +36 its
//          direction}
//        r7 isFlat: 1: only if both lie in one plane (1 byte)
//        r8 sameMaterial: 1: only if both are of the same material (1 byte)
//   Out: r3 = 1 if it can go on, else 0
// (name unconfirmed)
H3_REPLACE_INT(8222DB40, mark_cross_edge, {
    constexpr uint32_t kNoDirection = 0x8203AA90, kNoMarks = 59;
    const uint32_t from = ctx.r3.u32, begin = ctx.r4.u32, end = ctx.r5.u32, to = ctx.r6.u32;
    const bool isFlat = True(ctx.r7.u32), sameMaterial = True(ctx.r8.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // Nothing is found yet
    for (uint32_t at = 0; at < 12; at += 4)
        Store32(to + at, kNone);
    for (uint32_t at = 12; at < 48; at += 12)
        Copy(to + at, kNoDirection, 12);
    // Seams are the surfaces where two parts of the level meet
    const auto IsSeam = [](uint32_t level, int32_t material) {
        return Load16(Load32(level + 40) + uint32_t(material) * 24 + 20) != 0xFFFF;
    };
    const uint32_t edge = Load32(from + 40), edgeAt = edge == kNone ? 0 : Load32(Load32(from + 4) + kEdges) + edge * 12;
    // The surface on the edge's other side
    const uint32_t other = uint32_t(Short(edgeAt + (Short(edgeAt + 10) == int32_t(Load32(from + 16)) ? 8 : 10)));
    const int32_t material = Short(Load32(Load32(from + 4) + kSurfaces) + other * 12 + 4);
    if (material != -1)
    {
        if (Load32(from + 12) == kNone && IsSeam(Load32(from), material))
        {
            // A way into another part of the level: the same edge is there, too
            const uint32_t edgeThere = frame.Address(0), partThere = frame.Address(4);
            if (True(Call(ctx, base, bsp_seam_get_other_cluster, Load32(from + 8), edge, partThere, edgeThere)))
            {
                const uint32_t part = Load32(partThere), level = PartData(part), mesh = PartMesh(ctx, part);
                const uint32_t itsEdge = Load32(mesh + kEdges) + Load32(edgeThere) * 12;
                // Go on with that one of its two surfaces that isn't the seam itself
                for (uint32_t side = 0; side < 2; ++side)
                {
                    const uint32_t surface = uint32_t(Short(itsEdge + 8 + side * 2));
                    const int32_t its = Short(Load32(mesh + kSurfaces) + surface * 12 + 4);
                    if (its == -1 || IsSeam(level, its))
                        continue;
                    Store32(to, part);
                    Store32(to + 4, kNone);
                    Store32(to + 8, surface);
                    break;
                }
            }
        }
        else
        {
            Store32(to, Load32(from + 8));
            Store32(to + 8, other);
            Store32(to + 4, Load32(from + 12));
        }
    }
    const uint32_t surface = Load32(to + 8), part = Load32(to);
    if (surface == kNone)
        return 0;
    const bool isSamePart = part == Load32(from + 8);
    const uint32_t level = isSamePart ? Load32(from) : PartData(part), mesh = isSamePart ? Load32(from + 4) : PartMesh(ctx, part);
    const uint32_t surfaceAt = Load32(mesh + kSurfaces) + surface * 12;
    // Some surfaces take no marks, such as those that nobody can see
    if ((Load8(surfaceAt + 10) & kNoMarks) != 0 || Load16(surfaceAt + 4) == 0xFFFF)
        return 0;
    const auto Kind = [](uint32_t ofLevel, uint32_t ofSurface) {
        return Load16(Load32(ofLevel + 40) + uint32_t(Short(ofSurface + 4)) * 24 + 16);
    };
    // Not onto another material, or around a corner, if that isn't wanted
    if (sameMaterial && Kind(level, surfaceAt) != Kind(Load32(from), Load32(from + 20)))
        return 0;
    const uint32_t direction = frame.Address(16);
    CopyPlane(direction, mesh, surfaceAt, 3);
    if (isFlat)
        for (uint32_t axis = 0; axis < 12; axis += 4)
            if (!(std::fabs(Single(Real(direction + axis) - Real(from + 24 + axis))) < Real(kAlmostNothing)))
                return 0;
    // It can go on: note the surface and the edge
    Copy(to + 12, direction, 12);
    Copy(to + 24, begin, 12);
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(to + 36 + axis, Single(Real(end + axis) - Real(begin + axis)));
    Normalize(ctx, base, to + 36);
    return 1;
})

// Bends a mark's directions around an edge, onto the next surface. If the surface turns away too much, the mark is only turned as far as
// is allowed.
//   In:  r3 the mark's place {scale, +4 forward, +16 left, +28 up, +40 place, .., +56 below this it isn't bent at all, .., +64 below this
//        it is turned, +68 bits: 2 done, 4 was turned, 8 mirrored, 16 make all directions fit again}; r4 the edge {.., +12 the next
//        surface's direction, +24 a point on the edge, +36 its direction}
//   Out: r3 = 1, or 0 if it can't be bent so far
// (name unconfirmed)
H3_REPLACE_INT(8222E0A8, mark_bend_around_edge, {
    constexpr uint32_t kDone = 2, kWasTurned = 4, kIsMirrored = 8, kMustFit = 16;
    const uint32_t mark = ctx.r3.u32, edge = ctx.r4.u32, forward = mark + 4, side = mark + 16, up = mark + 28, bits = mark + 68;
    const uint32_t along = edge + 36;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const double zero = Real(kZero), one = Real(kOne);
    const Vector next = ReadVector(edge + 12), old = ReadVector(forward);
    const double facing = ppc::Neg(Sum(next.y, old.y, next.z, old.z, next.x, old.x));
    if (facing < Real(mark + 56))
        return 0;
    if ((Load32(bits) & kIsMirrored) == 0)
    {
        WriteVector(side, Cross(ReadVector(up), ReadVector(forward)));
        Normalize(ctx, base, side);
        WriteVector(up, Cross(ReadVector(forward), ReadVector(side)));
    }
    else
    {
        WriteVector(side, Cross(ReadVector(forward), ReadVector(up)));
        Normalize(ctx, base, side);
        WriteVector(up, Cross(ReadVector(side), ReadVector(forward)));
    }
    if (facing < Real(mark + 64))
    {
        // Too sharp. First, which direction it would have at the limit
        const double limit = ppc::Neg(Real(mark + 64));
        Store32(bits, Load32(bits) | kWasTurned);
        const Vector n = ReadVector(forward), axis = ReadVector(along), across = Cross(next, axis);
        const double straight = Sum(axis.y, n.y, axis.z, n.z, axis.x, n.x);
        const Vector part = Along(next, limit, Scaled(axis, straight));
        const double way = Sum(across.y, n.y, n.z, across.z, across.x, n.x), sign = way < zero ? Real(kMinusOne) : one;
        // From the square of a sine to the cosine, or the other way
        const auto Other = [&](double squared) { return Single(Single(std::sqrt(Single(one - ClampToUnit(squared)))) * sign); };
        const Vector wanted = Along(across, Other(Sum(part.z, part.z, part.y, part.y, part.x, part.x)), part);
        // Then the angle around the edge between the old direction and that one
        const Vector before = Cross(axis, n), after = Cross(axis, wanted);
        const double size = Sum(before.y, before.y, before.z, before.z, before.x, before.x);
        const double cosine = Single(Sum(after.y, before.y, after.z, before.z, after.x, before.x) / size);
        const double sine = ppc::Neg(Other(Single(cosine * cosine)));
        // Turns the mark around the edge
        const uint32_t turn = frame.Address(0), place = mark + 40, middle = edge + 24;
        ctx.f1.f64 = sine;
        ctx.f2.f64 = cosine;
        Call(ctx, base, matrix4x3_from_axis_angle, turn, along);
        WriteVector(place, Difference(ReadVector(place), ReadVector(middle)));
        Call(ctx, base, matrix4x3_multiply, turn, mark, mark);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(place + i) + Real(middle + i)));
        if ((Load32(bits) & kMustFit) != 0)
        {
            // Make the three directions stand at right angles again
            Normalize(ctx, base, forward);
            WriteVector(side, Cross(ReadVector(up), ReadVector(forward)));
            Normalize(ctx, base, side);
            WriteVector(up, Cross(ReadVector(forward), ReadVector(side)));
            Normalize(ctx, base, up);
            if ((Load32(bits) & kIsMirrored) != 0)
            {
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(side + i, ppc::Neg(Real(side + i)));
            }
        }
    }
    Store32(bits, Load32(bits) | kDone);
    return 1;
})

// Makes a new mark where something was hit: takes a free entry, turns it by chance, looks what is around, and lays its pieces there.
//   In:  r3 which group it belongs to, a small number; r4 not used; r5 the mark's tag; r6 passed on; r7 (byte) 1: one of those that are
//        more important; r8 the point; r9 its direction; r10 what is up for it, or 0
//   Out: r3 the new mark, or -1
// (name unconfirmed)
H3_REPLACE_INT(8222F218, mark_new, {
    constexpr uint32_t kLast = 0x828C29D4, kWorked = 0x8319A418;
    constexpr uint32_t kIdentity = 0x8203AAC8, kNearlyOne = 0x82000910, kTurn = 0x820249C8;  // no turn at all; 0.9999; a whole turn
    constexpr uint32_t kUsual = 256, kImportant = 448, kFlipSide = 2, kFlipUp = 4;
    constexpr uint32_t kTurnedByChance = 1, kSideByChance = 2, kUpByChance = 4;  // the tag's bits
    const uint32_t group = ctx.r3.u32, tag = ctx.r5.u32, ignored = ctx.r6.u32, isImportant = ctx.r7.u32 & 0xFF;
    const uint32_t point = ctx.r8.u32, direction = ctx.r9.u32, wantedUp = ctx.r10.u32;
    const uint32_t seed = h3::hooks::LocalRandomSeedAddress();  // the one for what is only seen
    Store32(ctx.r1.u32 + 28, ctx.r4.u32);                       // The original leaves it on the stack; so do we
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1760);
    const uint32_t kind = TagData(tag);
    const auto Finish = [&](uint32_t result, bool works) {
        Store8(kWorked + (group & 0xFF), works ? 1 : 0);
        return result;
    };
    // Only so many in one step
    const uint32_t countAt = TlsSlot(ctx, tls::kDecalCounts) + isImportant * 16, count = Load32(countAt);
    if (count >= (isImportant != 0 ? kImportant : kUsual))
        return Finish(kNone, false);
    if (isImportant == 0 && count + 1 > Load32(Load32(Load32(Load32(kEffectLimits) + 4) + 272) + (group & 0xFF) * 16 + 12))
        return Finish(kNone, false);
    Store32(countAt, Load32(countAt) + 1);

    // A mark {.., +4 its tag, +8 the first piece, +12 bits, +16 where it is, .., +24 how it stands {scale, forward, left, up, place}, +76
    // how far it is turned}
    const uint32_t handle = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kDecalSystems)), mark = TlsElement(ctx, tls::kDecalSystems, handle, 80);
    const uint32_t forward = mark + 28, side = mark + 40, up = mark + 52, turn = mark + 76, bits = mark + 12;
    Store32(bits, 0);
    Store32(mark + 4, tag);
    Store32(mark + 8, kNone);
    Store32(bits, isImportant != 0 ? 1 : 0);
    for (uint32_t i = 0; i < 8; i += 2)
        Store16(mark + 16 + i, 0xFFFF);
    StoreFloat(mark + 24, Real(kOne));
    Copy(forward, direction, 12);
    Call(ctx, base, vector3d_normalize_with_fallback, forward, kIdentity + 4);
    const double zero = Real(kZero);
    if (wantedUp == 0)
    {
        // Any direction will do, if it isn't the same as forward
        const double height = Single(Single(Real(forward + 4) + Real(forward)) * zero + Real(forward + 8));
        Copy(up, kIdentity + (std::fabs(height) > Real(kNearlyOne) ? 16 : 28), 12);
    }
    else
    {
        Copy(up, wantedUp, 12);
        Normalize(ctx, base, up);
    }
    WriteVector(side, Cross(ReadVector(up), ReadVector(forward)));
    Normalize(ctx, base, side);
    WriteVector(up, Cross(ReadVector(forward), ReadVector(side)));

    // Turned and mirrored by chance, if the tag says so
    StoreFloat(turn, zero);
    if ((Load32(kind) & kTurnedByChance) != 0)
        StoreFloat(turn, Single(NextRandomUnit(seed) * Real(kTurn)));
    if ((Load32(kind) & kSideByChance) != 0 && int32_t(NextRandom(seed)) < 0)
        Store32(bits, Load32(bits) | kFlipSide);
    if ((Load32(kind) & kUpByChance) != 0 && int32_t(NextRandom(seed)) < 0)
        Store32(bits, Load32(bits) | kFlipUp);
    const uint32_t turned = frame.Address(0), around = frame.Address(64);
    Call(ctx, base, memory_copy, turned, kIdentity, 52u);
    const double cosine = Cosine(ctx, base, Real(turn)), sine = Sine(ctx, base, Real(turn));
    ctx.f1.f64 = sine;
    ctx.f2.f64 = cosine;
    Call(ctx, base, matrix4x3_from_axis_angle, turned, kIdentity + 4);
    const uint32_t flips = Load32(bits);
    const auto Flip = [](uint32_t vector) {
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(vector + axis, ppc::Neg(Real(vector + axis)));
    };
    if ((flips & kFlipSide) != 0)
        Flip(turned + 16);
    if ((flips & kFlipUp) != 0)
        Flip(turned + 28);
    Call(ctx, base, matrix4x3_multiply, mark + 24, turned, mark + 24);

    // What is around: up to 16 surfaces, 96 bytes each, and how many
    for (uint32_t i = 0; i < 16; ++i)
        Store16(around + 32 + i * 96, 0xFFFF);
    Store32(around + 1536, 0);
    if (True(Call(ctx, base, mark_find_surfaces, mark, point, forward, ignored, around)))
    {
        // One piece for each of the tag's layers, in a chain
        uint32_t before = 0;
        const auto Piece = [&](uint32_t piece) { return TlsElement(ctx, tls::kDecals, piece, 196); };
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kind + 20)); ++i)
        {
            const uint32_t piece = Call(ctx, base, decal_new, group, handle, i);
            if (piece == kNone)
                continue;  // no room for this one, but there may be for the next
            Store32(before != 0 ? before + 12 : mark + 8, piece);
            before = Piece(piece);
        }
        bool works = true;
        for (uint32_t piece = Load32(mark + 8); piece != kNone;)
        {
            const uint32_t data = Piece(piece);
            if (!True(Call(ctx, base, particle_part_make_shapes, data, group, around)))
                works = false;
            piece = Load32(data + 12);
        }
        if (works)
        {
            Store32(kLast, mark);
            return Finish(handle, true);
        }
    }
    Call(ctx, base, decal_system_delete, handle);
    return Finish(kNone, true);
})

// Looks which surfaces are around a new mark: the one that was hit, the one behind it, and all that are near enough to be marked as well.
//   In:  r3 the mark; r4 the point; r5 the direction it came from; r6 an object that doesn't count; r7 what is filled in {up to 16
//        surfaces, 96 bytes each, +1536 how many}
//   Out: r3 = 1, or 0 if nothing is there
// (name unconfirmed)
H3_REPLACE_INT(8222F808, mark_find_surfaces, {
    constexpr uint32_t kBefore = 0x820334A8, kHalfHere = 0x82022DC0, kMinusHalf = 0x820254E4;         // 0.01; 0.5; -0.5
    constexpr uint32_t kMost = 16, kSurfaceSize = 96, kIsLevel = 1, kIsThing = 3;                     // the last two: what was hit
    constexpr uint32_t kNotLevel = 0x80, kNotThings = 0x100, kOnlyOne = 0x40 | 0x10 | 0x8, kSameOnly = 0x20;  // the tag's bits
    const uint32_t mark = ctx.r3.u32, point = ctx.r4.u32, direction = ctx.r5.u32, ignored = ctx.r6.u32, list = ctx.r7.u32;
    const uint32_t countAt = list + 1536;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 944);
    const double one = Real(kOne), half = Real(kHalfHere);
    // A line to test {what counts, 64 bits, +8 from where, +20 which way, +32 how thick, +36, +40 and +44 what doesn't count}
    const uint32_t line = frame.Address(64), second = frame.Address(112), third = frame.Address(0);
    const uint32_t scratch = frame.Address(48), stands = frame.Address(160), search = frame.Address(224);
    const uint32_t high = Load32(kLineTestSolid) | Load32(kLineTestObjects) | 0x4000,
        low = Load32(kLineTestSolid + 4) | Load32(kLineTestObjects + 4) | 1;
    const uint32_t kind = TagData(Load32(mark + 4));
    Store32(scratch, high);
    Store32(scratch + 4, low);
    Copy(line + 8, point, 12);
    Copy(line + 20, direction, 12);
    Copy(line, scratch, 8);
    Store32(line + 36, ignored);
    StoreFloat(line + 32, Real(kind + 32));
    Store32(line + 40, kNone);
    Store32(line + 44, kNone);
    if ((Load32(kind) & kNotLevel) != 0)
        Store32(line, high & ~1u);
    if ((Load32(kind) & kNotThings) != 0)
        Store32(line, Load32(line) & ~8u);
    // Begins a little before the point
    const auto Begin = [&](uint32_t of, const Vector& way, double step) {
        const Vector from = ReadVector(of + 8);
        WriteVector(of + 20, way);
        StoreFloat(of + 8, Single(-(way.x * step - from.x)));
        StoreFloat(of + 12, Single(-(way.y * step - from.y)));
        StoreFloat(of + 16, Single(-(way.z * step - from.z)));
    };
    const Vector way = ReadVector(line + 20);
    const double length = Single(std::sqrt(Sum(way.y, way.y, way.x, way.x, way.z, way.z)));
    Begin(line, Scaled(way, Single(one / length)), Real(kBefore));
    const auto Next = [&] { return list + Load32(countAt) * kSurfaceSize; };
    const auto Keep = [&] { Store32(countAt, Load32(countAt) + 1); };
    // What was hit {which kind, .., +8 where, .., +24 which part of the level, .., +36 its direction, .., +56 which object, .., +90 its
    // material}
    const uint32_t hit = Next(), where = hit + 8;
    if (!True(Call(ctx, base, ray_hits_plain_surface, line, hit)) || (Load32(hit) != kIsLevel && Load32(hit) != kIsThing) ||
        !True(Call(ctx, base, decal_has_room, mark, where)))
        return 0;
    Keep();
    Copy(mark + 64, where, 12);
    Store8(mark + 16, Load8(hit + 24));
    Store8(mark + 17, Load8(hit + 25));
    // The mark's box, and which parts of the level it reaches into
    Call(ctx, base, memory_copy, stands, mark + 24, 52u);
    const uint32_t widthAt = stands + 52, depthAt = stands + 56;
    StoreFloat(widthAt, Real(kind + 32));
    StoreFloat(depthAt, Real(kind + 32));
    const double width = Real(widthAt), least = Single(Real(depthAt) * half);
    Store32(scratch, 0);
    ctx.f1.f64 = width > least ? width : least;
    const uint32_t partHere = Load16(mark + 16);
    Call(ctx, base, clusters_find_connected, partHere, stands + 40, ctx.r5.u32, 4u, mark + 16, scratch);
    if ((Load32(kind) & kOnlyOne) != 0)
        return 1;
    const auto MayKeep = [&](uint32_t surface) {
        return (Load32(kind) & kSameOnly) == 0 || Load16(hit + 90) == Load16(surface + 90);
    };
    // A line like the first one, but from the place that was hit and straight into the surface
    const auto BeginStraight = [&](uint32_t of, uint32_t notThese) {
        Copy(of, line, 8);
        Copy(of + 8, where, 12);
        Copy(of + 20, hit + 36, 12);
        Copy(of + 32, line + 32, 16);
        Store32(of, Load32(line) & ~notThese);
        const Vector n = ReadVector(of + 20);
        const double size = Single(std::sqrt(Sum(n.z, n.z, n.x, n.x, n.y, n.y)));
        Begin(of, Scaled(n, Single(ppc::Neg(Real(depthAt)) / size)), half);
    };
    if (Load32(hit) == kIsThing)
    {
        // A thing: the level behind it can be marked, too
        BeginStraight(second, 8);
        const uint32_t behind = Next();
        if (True(Call(ctx, base, ray_hits_plain_surface, second, behind)))
        {
            ctx.f1.f64 = Real(widthAt);
            ctx.f2.f64 = Real(depthAt);
            if (True(Call(ctx, base, cylinder_test_point, behind + 8, stands, ctx.r5.u32, ctx.r6.u32, 0u)) && MayKeep(behind))
                Keep();
        }
    }
    BeginStraight(third, 3);

    // Then all objects near the mark, each once; the one that was hit is already marked as seen (one bit for each)
    const uint32_t object = Load32(hit) == kIsThing ? Load32(hit + 56) : kNone, seen = search + 40, current = search + 564;
    Store32(search + 4, mark + 16);
    Store32(search + 8, kNone);
    Store32(search + 12, 0);
    Store32(search + 28, 0);
    Store32(search + 32, 0);
    Store32(search, stands);
    Store32(search + 552, 0);
    Store32(search + 556, 0);
    Store32(search + 560, kNone);
    Store32(current, 0);
    Call(ctx, base, memory_fill, seen, 0u, 512u);
    if (object != kNone)
    {
        const uint32_t word = seen + uint32_t(int32_t(object) >> 5) * 4;
        Store32(word, Load32(word) | ShiftBit(object & 31));
    }
    Call(ctx, base, structure_iterator_next_near, search);
    for (; Load32(current) != 0; Call(ctx, base, structure_iterator_next_near, search))
    {
        if (Load32(countAt) == kMost)
            continue;
        // Aim at its middle, but only sideways, along the surface that was hit
        const uint32_t surface = Next();
        Store32(third + 40, Load32(search + 8) & 0xFFFF);
        Store32(third + 44, Load32(search + 560) & 0xFFFF);
        const Vector n = ReadVector(third + 20), to = Difference(ReadVector(Load32(current) + 64), ReadVector(where));
        const double size = Single(std::sqrt(Sum(n.z, n.z, n.x, n.x, n.y, n.y)));
        const double along = Single(Sum(to.z, n.z, n.x, to.x, to.y, n.y) / size);
        WriteVector(scratch, Along(n, along, to));
        Normalize(ctx, base, scratch);
        const Vector aside = ReadVector(scratch);
        const double step = Single(Real(line + 32) * half);
        WriteVector(third + 8, Along(aside, step, ReadVector(third + 8)));
        WriteVector(third + 20, Along(aside, step, n));
        if (True(Call(ctx, base, ray_hits_plain_surface, third, surface)) && MayKeep(surface))
            Keep();
        // Back again
        const double back = Single(Real(line + 32) * Real(kMinusHalf));
        WriteVector(third + 8, Along(aside, back, ReadVector(third + 8)));
        WriteVector(third + 20, Along(aside, back, ReadVector(third + 20)));
    }
    return 1;
})
