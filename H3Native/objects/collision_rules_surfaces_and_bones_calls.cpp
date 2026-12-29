// Which things of the physics may touch at all, how breakable surfaces and contacts are described for it, and bones that it moves.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cstdint>

H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820EFBA8, body_shape_is_dynamic);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(821040B0, structure_surface_is_there);
H3_GAME_FUNCTION(82104E40, havok_body_get_index);
H3_GAME_FUNCTION(821051B8, object_entry_pack_scaled);
H3_GAME_FUNCTION(82105678, shapes_touch);
H3_GAME_FUNCTION(82105700, shapes_are_level_and_soft);
H3_GAME_FUNCTION(82105B40, collision_ask_special_filter);
H3_GAME_FUNCTION(82105CA8, objects_soft_part_lets_through);
H3_GAME_FUNCTION(8210F3F8, bones_calculate);
H3_GAME_FUNCTION(82259B80, group_touching_counts);
H3_GAME_FUNCTION(8225EEB8, physics_shape_get_group);
PPC_EXTERN_FUNC(sub_826259B0);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;

    using namespace h3::native::cseries::vectors;

    // Shapes of the physics can have parts, which are described by {the shape, +4 its number, .., +12 what it is a part of, +16 (byte) from
    // here to the body, .., +24 (byte) 1 if that is a body, .., +28 filter: the lowest 5 bits are its kind}
    uint32_t WholeOf(uint32_t part)
    {
        while (const uint32_t whole = Load32(part + 12))
            part = whole;
        return part;
    }
    uint32_t BodyOf(uint32_t whole) { return Load8(whole + 24) == 1 ? whole + uint32_t(Byte(whole + 16)) : 0; }

    // The bodies of the level's parts, 16 at most
    bool IsLevel(uint32_t body)
    {
        for (uint32_t i = 0; i < 16; ++i)
            if (Load32(kPhysicsWorld + i * 4) == body)
                return true;
        return false;
    }

    // Kinds of shapes, as the physics library counts them (+12 of a shape)
    enum : uint32_t { kSoftKind = 25, kPassKind = 27 };

    // Asks a shape with parts for one of them
    uint32_t GetPart(PPCContext& ctx, uint8_t* base, uint32_t shape, uint32_t number, uint32_t room)
    {
        constexpr uint32_t kGetPart = 20;
        return CallMethod(ctx, base, shape, kGetPart, number, room);
    }

    // Four numbers at once, as the console's vector unit works with them: numbers that are almost 0 count as 0
    struct Four { float n[4]; };
    float Flushed(float value) { return std::fpclassify(value) == FP_SUBNORMAL ? std::copysign(0.0f, value) : value; }
    float Times(float a, float b) { const float product = Flushed(a) * Flushed(b); return Flushed(product); }
    float Plus(float a, float b) { const float sum = Flushed(a) + Flushed(b); return Flushed(sum); }
    float Number(uint32_t at) { return float(Real(at)); }
    Four LoadFour(uint32_t at) { return {Number(at), Number(at + 4), Number(at + 8), Number(at + 12)}; }
    template <typename Rule>
    Four Each(const Four& a, const Four& b, Rule rule)
    {
        return {rule(a.n[0], b.n[0]), rule(a.n[1], b.n[1]), rule(a.n[2], b.n[2]), rule(a.n[3], b.n[3])};
    }
    Four operator*(const Four& a, const Four& b) { return Each(a, b, Times); }
    Four operator+(const Four& a, const Four& b) { return Each(a, b, Plus); }
    Four operator*(const Four& a, float by) { return a * Four{by, by, by, by}; }
    double Dot4(const Four& a, const Four& b)
    {
        // The order matters for the last digit
        const float zw = Plus(Times(a.n[2], b.n[2]), Times(a.n[3], b.n[3]));
        return Plus(Times(a.n[0], b.n[0]), Plus(Times(a.n[1], b.n[1]), zw));
    }
}

// Writes down a place where a body touches something, for the physics library: which way the surface looks, how far apart they are, friction and
// bounce.
//   In:  r3 the note {.., +24 place, +36 direction, +48 distance, .., +60 (16 bits) number of the contact}; r5 the place; r6 the direction; r7 who
//        knows the contacts, with functions of its own; r9 (byte) 1: seen from the other body; r10 the body
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821050D0, contact_note_fill, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kGetMaterial = 36, kGetPoint = 40 };  // functions of who knows the contacts
    constexpr uint32_t kMinusOne = 0x82032938;
    const uint32_t note = ctx.r3.u32, place = ctx.r5.u32, direction = ctx.r6.u32, contacts = ctx.r7.u32, body = ctx.r10.u32;
    const bool isTurned = (ctx.r9.u32 & 0xFF) != 0;
    GuestFrame frame(ctx, base, 64);
    const auto Ask = [&](uint32_t function) {
        return CallMethod(ctx, base, contacts, function, uint32_t(Load16(note + 60)));
    };
    const uint32_t point = Ask(kGetPoint), material = Ask(kGetMaterial);
    StoreFloat(note + 48, Real(point + 28));
    WriteVector(note + 24, ReadVector(place));
    WriteVector(note + 36, ReadVector(direction));
    if (!isTurned)
        return Call(ctx, base, object_entry_pack_scaled, note, material, body);
    // From the other side it looks the opposite way. Then nothing is noted about friction and bounce
    for (uint32_t axis = 36; axis < 48; axis += 4)
        StoreFloat(note + axis, Single(Real(note + axis) * Real(kMinusOne)));
    return ctx.r3.u32;
})

// May a thing touch a part of a shape that has many, such as the level?
//   In:  r3 where to put the answer (byte); r4 the physics' filter (its second half); r6 the thing and r7 the shape (see WholeOf); r8 who knows the
//        parts; r9 the part's number, or -1 for the whole shape
//   Out: r3 as it came
// (Havok: hkpCollisionFilter, isCollisionEnabled)
H3_REPLACE_INT(82105330, collision_filter_part_may_touch, {
    enum : uint32_t { kOwnMark = 0x75BCD15, kInnerMark = 0xCABCABB0 };  // 123456789; marks in shapes of the level
    constexpr uint32_t kKindBits = 0x1F, kEveryone = 5, kSpecialKind = 8;
    constexpr uint32_t kAlwaysTouch = 0x10622;  // one bit for each kind
    const uint32_t answer = ctx.r3.u32, filter = ctx.r4.u32 - 12, thing = ctx.r6.u32, shape = ctx.r7.u32;
    const uint32_t parts = ctx.r8.u32, number = ctx.r9.u32;
    const uint32_t wholeThing = WholeOf(thing), wholeShape = WholeOf(shape);
    GuestFrame frame(ctx, base, 624);
    const uint32_t special = frame.Address(0), room = frame.Address(16);
    const auto Part = [&] { return GetPart(ctx, base, parts, number, room); };
    Store8(special, 0);

    // A thing without an object, whose shape lets things through, doesn't touch another such shape
    const auto PassesThrough = [&] {
        if (Load32(Load32(thing) + 12) != kPassKind)
            return false;
        const uint32_t body = BodyOf(wholeThing);
        if (body == 0 || Call(ctx, base, havok_body_get_object, body) != kNone)
            return false;
        const uint32_t part = Part();
        return part != 0 && Load32(part + 12) == kPassKind;
    };
    // Only some kinds of things touch a shape of this special kind, unless the part is soft
    const auto IsWrongKind = [&] {
        if ((Load32(wholeShape + 28) & kKindBits) != kSpecialKind || number == kNone)
            return false;
        const uint32_t kind = Load32(wholeThing + 28) & kKindBits;
        return Load32(Part() + 12) != kSoftKind && (kAlwaysTouch >> kind & 1) == 0;
    };
    // The level: some surfaces are only there for one group of kinds (such as invisible walls for vehicles), others are broken
    const auto IsOpen = [&] {
        uint32_t level = Load32(shape);
        if (const uint32_t mark = Load32(level + 8); mark == kInnerMark)
            level = Load32(level + 28);
        else if (mark != kOwnMark)
            return false;
        if (level == 0)
            return false;
        const uint32_t group = number >> 16 & 0x1FFF;
        if (number >> 29 == 1 && group != kEveryone && Call(ctx, base, physics_shape_get_group,
            Load32(wholeThing + 28) & kKindBits) != group) return true;
        return !True(Call(ctx, base, structure_surface_is_there, Load32(level + 64), Load32(level + 68), 0u, number));
    };

    const auto Decide = [&]() -> uint32_t {
        if (PassesThrough() || IsWrongKind() || IsOpen())
            return 0;
        // Special rules first. They leave their answer in `special`
        if (True(Call(ctx, base, shapes_touch, filter, wholeThing, wholeShape, special)))
            return Load8(special);
        if (True(Call(ctx, base, shapes_are_level_and_soft, thing, shape, parts, number)))
            return Load8(special);
        const uint32_t part = number == kNone ? Load32(shape) : Part();
        if (True(Call(ctx, base, collision_ask_special_filter, filter, thing, shape, part, special)))
            return Load8(special);
        if (True(Call(ctx, base, objects_soft_part_lets_through, wholeThing, wholeShape, thing, shape, parts, number)))
            return 0;
        // The usual rule: a table of which kinds touch which
        Call(ctx, base, sub_826259B0, special, filter, Load32(wholeThing + 28), Load32(wholeShape + 28));
        return Load8(ctx.r3.u32) != 0 ? 1 : 0;
    };
    Store8(answer, Decide());
    return answer;
})

// Is one of two things the level, and the other one a soft shape (such as a ball around a character)? Then the usual rules don't count.
//   In:  r3 the first and r4 the second thing (see WholeOf); r5 who knows the second one's parts; r6 which part
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82105700, shapes_are_level_and_soft, {
    const uint32_t first = ctx.r3.u32, parts = ctx.r5.u32, number = ctx.r6.u32, wholeFirst = WholeOf(first);
    GuestFrame frame(ctx, base, 528);
    if (IsLevel(BodyOf(WholeOf(ctx.r4.u32))) && Load32(Load32(first) + 12) == kSoftKind)
        return 1;
    if (!IsLevel(BodyOf(wholeFirst)))
        return 0;
    const uint32_t part = GetPart(ctx, base, parts, number, frame.Address(0));
    return part != 0 && Load32(part + 12) == kSoftKind ? 1 : 0;
})

// Makes a shape for the physics from one flat surface of the level. What walks there may sink in a little, such as in snow: each corner is lower by
// that.
//   In:  r3 where to make it; r4 its number (see level_shape_get_child); r5 a number for what it belongs to; r6 the surfaces {.., +64 surfaces (12
//        bytes each), .., +76 edges (12 bytes each), .., +88 corners (16 bytes each)}; f1 size, if it isn't placed; r8 and r9 two bits for +31; r10
//        for +32; on the stack: which surface, how the thing is placed that it belongs to {size, +4 directions, +40 place} or 0, and which limit for
//        sinking
//   Out: r3 as it came
//        the shape {functions, .., +6 (16 bits) 1, +8 number, +12 kind, +16 thickness, +20 surface, +24 to +31 what it is, +32 .., +36 size, .., +48
//        its corners, 16 bytes each}
// (name unconfirmed)
H3_REPLACE_INT(821058A0, surface_shape_make, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFunctions = 0x82001698, kSurfaceKind = 30, kThickness = 0x827246FC, kUnit = 0x820010C8;
    constexpr uint32_t kSinkUnit = 0x82000954;  // 0.2 / 32767
    constexpr uint32_t kCornerNumber = 0x3F000000;
    const uint32_t shape = ctx.r3.u32, surfaces = ctx.r6.u32;
    const uint32_t surface = Load32(ctx.r1.u32 + 84), thing = Load32(ctx.r1.u32 + 92), limit = Load32(ctx.r1.u32 + 100);
    // What the level knows about this surface {.., +2 its first edge, +4 (16 bits) and +10 (byte) passed on, +11 (byte)}
    const uint32_t info = Load32(surfaces + 64) + surface * 12;
    Store32(shape, kFunctions);
    Store16(shape + 6, 1);
    Store32(shape + 12, kSurfaceKind);
    StoreFloat(shape + 16, Single(Real(kThickness) * Real(kUnit)));
    Store32(shape + 20, surface);
    Store16(shape + 24, ctx.r5.u32);
    Store8(shape + 26, 0);
    Store8(shape + 27, Load8(info + 11));
    Store8(shape + 31, (ctx.r9.u32 << 1 & 0x1FE) | (ctx.r8.u32 & 0xFF));
    Store32(shape + 32, ctx.r10.u32);
    StoreFloat(shape + 36, thing != 0 ? Real(kZero) : ctx.f1.f64);

    // Where a corner is in the level
    const auto Place = [&](uint32_t cornerAt) {
        const Vector corner = ReadVector(cornerAt);
        if (thing != 0)
        {
            const double size = Real(thing), x = Single(size * corner.x), y = Single(corner.y * size), z = Single(corner.z * size);
            const auto Turn = [&](uint32_t axis) {
                const double turned = Single(Real(thing + 16 + axis) * y + Single(Real(thing + 28 + axis) * z));
                return Single(Single(Real(thing + 4 + axis) * x + turned) + Real(thing + 40 + axis));
            };
            return Vector{Turn(0), Turn(4), Turn(8)};
        }
        const double size = Real(shape + 36);
        if (size == Real(kZero))
            return corner;
        return Vector{Single(corner.x * size), Single(corner.y * size), Single(corner.z * size)};
    };

    // Goes around the surface from edge to edge {two corners, +4 the next edge on each side, +8 the surface on each side} (16 bits each)
    const uint32_t first = Load16(info + 2);
    uint32_t edge = first;
    do
    {
        const uint32_t edgeAt = Load32(surfaces + 76) + edge * 12;
        const uint32_t side = uint32_t(Short(edgeAt + 10)) == surface ? 2 : 0;
        const uint32_t cornerAt = Load32(surfaces + 88) + Load16(edgeAt + side) * 16;  // {place, .., +14 how deep one sinks in}
        Vector place = Place(cornerAt);
        const double most = Real(Load32(Load32(kScenario) + 1920) + limit * 4);
        double sinks = Single(double(float(Short(cornerAt + 14))) * Real(kSinkUnit));
        if (sinks > most)
            sinks = most;
        place.z = Single(place.z - sinks);
        const int32_t count = Byte(shape + 26);
        const uint32_t out = shape + 48 + uint32_t(count) * 16;
        WriteVector(out, place);
        Store32(out + 12, uint32_t(count) | kCornerNumber);
        Store8(shape + 26, uint32_t(count) + 1);
        edge = Load16(edgeAt + 4 + side);
    } while (edge != first);

    // The rest of what it is: which material and so on
    Store16(shape + 28, Load16(info + 4));
    Store32(shape + 8, ctx.r4.u32);
    Store8(shape + 30, Load8(info + 10));
    return shape;
})

// Two objects of which one has a soft shape: should they pass through each other?
//   In:  r3 the first and r4 the second one, as a whole (see WholeOf); r7 who knows the second one's parts; r8 which part
//   Out: r3 = 1 if they don't touch, else 0
// (name unconfirmed)
H3_REPLACE_INT(82105CA8, objects_soft_part_lets_through, {
    enum : uint32_t { kMovedByGame = 6, kFixed = 7 };
    const uint32_t first = ctx.r3.u32, softBody = BodyOf(ctx.r4.u32), parts = ctx.r7.u32, number = ctx.r8.u32;
    GuestFrame frame(ctx, base, 544);
    if (softBody == 0 || IsLevel(softBody))
        return 0;
    const uint32_t part = GetPart(ctx, base, parts, number, frame.Address(0));
    if (Load32(part + 12) != kSoftKind)
        return 0;
    const uint32_t softObject = Call(ctx, base, havok_body_get_object, softBody);
    if (softObject == kNone)
        return 0;
    // Things that the physics doesn't move always pass through
    const uint32_t body = BodyOf(first);
    if (const uint32_t moves = Load8(body + 168); moves == kFixed || moves == kMovedByGame)
        return 1;
    const uint32_t object = Call(ctx, base, havok_body_get_object, body);
    // The level, or the soft thing itself
    if (object == kNone || object == softObject)
        return 0;
    // Does the soft thing take notice of this body?
    const uint32_t group = Load32(Load32(part + 24) + 8), which = Call(ctx, base, havok_body_get_index, body);
    return True(Call(ctx, base, group_touching_counts, softObject, object, which, group)) ? 0 : 1;
})

// Puts the bones of a dead or falling character where the physics has moved them.
//   In:  r3 its bodies {.., +4 flags: bit 8 the physics moves it, bit 6 not now, +8 the object, .., +32 bodies (72 bytes each {.., +12 which of the
//        model's bodies are joined in it (a byte each), +16 how many, .., +64 the library's body}), +36 how many}; r4 bits of the bones whose place
//        is known already, gets more; f1 how much higher they are drawn
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82107888, bones_follow_physics, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPhysicsMoves = 1 << 8, kNotNow = 1 << 6, kMatrixSize = 52, kModelBodySize = 176, kStopsHere = 1, kNoPoses = 0xFFFF;
    const uint32_t bodies = ctx.r3.u32, known = ctx.r4.u32, flags = Load32(bodies + 4);
    const double higher = ctx.f1.f64;
    // Another way moves it now, or it has no bodies
    if ((flags & kNotNow) != 0 || (flags & kPhysicsMoves) == 0 || int32_t(Load32(bodies + 36)) <= 0)
        return bodies;
    GuestFrame frame(ctx, base, 800);
    const uint32_t joined = frame.Address(16), wanted = frame.Address(80), room = frame.Address(112);

    // The object's model: which bodies it has, and its bones {.., +4 (16 bits) flags, +6 (16 bits) the bone it hangs on} (12 bytes each)
    const uint32_t data = Data(ctx, Load32(bodies + 8)), model = TagData(Load32(TagData(Load32(data)) + 64));
    const uint32_t physics = TagData(Load32(model + 60)), animations = TagData(Load32(model + 12));
    const uint32_t matrices = data + uint32_t(Short(data + 316));
    const auto Bone = [&](int32_t which) { return Load32(physics + 316) + uint32_t(which) * 12; };
    const auto BoneOfBody = [&](uint32_t modelBody) { return Load32(physics + 92) + modelBody * kModelBodySize; };
    const auto Set = [&](uint32_t bits, int32_t bone) {
        const uint32_t word = bits + uint32_t(bone >> 5) * 4;
        Store32(word, Load32(word) | 1u << (bone & 31));
    };
    // How the bones are bent, if that is stored: 32 bytes each
    uint32_t poses = 0;
    if (Load16(data + 312) != kNoPoses)
    {
        poses = data + uint32_t(Short(data + 312));
    }
    for (uint32_t i = 0; i < 32; i += 4)
        Store32(wanted + i, 0);

    bool hasMoved = false;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(bodies + 36)); ++i)
    {
        const uint32_t offset = i * 72, main = BoneOfBody(uint32_t(Byte(Load32(Load32(bodies + 32) + offset + 12))));
        for (uint32_t j = 0; int32_t(j) < int32_t(Load32(Load32(bodies + 32) + offset + 16)); ++j)
        {
            const uint32_t own = BoneOfBody(uint32_t(Byte(Load32(Load32(bodies + 32) + offset + 12) + j)));
            const int32_t bone = Short(own), mainBone = Short(main);
            if (bone == -1 || !True(Call(ctx, base, body_shape_is_dynamic, bodies, i)))
                continue;
            if ((Load32(known + uint32_t(bone >> 5) * 4) >> (bone & 31) & 1) != 0)
                continue;
            // A bone that hangs on the body's main bone moves with it. That is done below
            int32_t above = bone;
            while (above != mainBone && above != -1)
                above = Short(Bone(above) + 6);
            if (above == mainBone && bone != mainBone)
                continue;

            const int32_t parent = Short(Bone(bone) + 6);
            const uint32_t matrix = matrices + uint32_t(bone) * kMatrixSize;
            Call(ctx, base, body_part_get_place, bodies, i, matrix);
            StoreFloat(matrix + 48, Single(Real(matrix + 48) + higher));
            if (Load16(own) != Load16(main))
            {
                // Several shapes in one body: each knows its place in it {.., +48 three directions and the place, 16 bytes each}
                const uint32_t shapes = Load32(Load32(Load32(bodies + 32) + offset + 64) + 16) + 16;
                const uint32_t place = GetPart(ctx, base, shapes, j, room) + 48;
                StoreFloat(joined, Real(kOne));
                for (uint32_t row = 0; row < 4; ++row)
                    WriteVector(joined + 4 + row * 12, ReadVector(place + row * 16));
                Call(ctx, base, matrix4x3_multiply, matrix, joined, matrix);
            }
            Set(known, Short(own));
            Set(wanted, Short(own));
            hasMoved = true;
            // All bones up to the root have to follow, too
            if ((Load16(Bone(bone) + 4) & kStopsHere) == 0)
                for (int32_t next = parent; next != -1; next = Short(Bone(next) + 6))
                    Set(wanted, next);
        }
    }
    if (!hasMoved)
        return ctx.r3.u32;
    if (int32_t(Load32(animations + 48)) > 0)
        Call(ctx, base, bones_calculate, bodies, 0u, known, wanted, poses);

    // The physics knows no sizes
    if (Real(data + 144) != Real(kOne))
    {
        const uint32_t now = Data(ctx, Load32(bodies + 8)), first = now + uint32_t(Short(now + 316));
        const uint32_t count = uint32_t(Short(now + 314)) / kMatrixSize;
        for (uint32_t i = 0; i < count; ++i)
            StoreFloat(first + i * kMatrixSize, Real(data + 144));
    }
    return ctx.r3.u32;
})

// Works out where a bone is in the world from where the one is that it hangs on, and how it is bent.
//   In:  r3 the other bone's matrix {size, +4 forward, +16 left, +28 up, +40 place}; r4 how this one is bent {rotation as four numbers, +16 place,
//        +28 size}; r5 where to put its matrix (it may be the same as r3)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82107DD8, matrix4x3_multiply_by_pose, {
    ctx.fpscr.enableFlushMode();  // as the console's vector unit does: numbers that are nearly 0 become 0
    constexpr uint32_t kTwo = 0x820394B0;
    const uint32_t parent = ctx.r3.u32, pose = ctx.r4.u32, out = ctx.r5.u32;
    const float one = Number(kTwo - 16);
    const Four q = LoadFour(pose), place = LoadFour(pose + 16);
    const float size = Number(parent);
    const auto Three = [](uint32_t at) { return Four{Number(at), Number(at + 4), Number(at + 8), 0}; };
    const Four forward = Three(parent + 4), left = Three(parent + 16), up = Three(parent + 28), origin = Three(parent + 40);

    // 2 / length of the rotation, squared: it needn't have the length 1. One more step makes the division exact, as in the original
    const float length = float(Dot4(q, q)), guess = Flushed(one / Flushed(length));
    const float error = -Plus(Times(guess, length), -one), inverse = Plus(Times(guess, error), guess);
    const Four twice = q * Times(inverse, Number(kTwo));
    const float xx = Times(q.n[0], twice.n[0]), yy = Times(q.n[1], twice.n[1]), zz = Times(q.n[2], twice.n[2]);
    const float xy = Times(twice.n[1], q.n[0]), xz = Times(twice.n[2], q.n[0]), yz = Times(twice.n[2], q.n[1]);
    const float wx = Times(q.n[3], twice.n[0]), wy = Times(q.n[3], twice.n[1]), wz = Times(q.n[3], twice.n[2]);

    // One direction, or the place, as the other bone sees it, turned into the world
    const auto Turn = [&](float x, float y, float z) { return up * z + (left * y + forward * x); };
    const Four newForward = Turn(Plus(one, -Plus(yy, zz)), Plus(xy, wz), Plus(xz, -wy));
    const Four newLeft = Turn(Plus(xy, -wz), Plus(one, -Plus(xx, zz)), Plus(yz, wx));
    const Four newUp = Turn(Plus(xz, wy), Plus(yz, -wx), Plus(one, -Plus(xx, yy)));
    const Four newPlace = Turn(place.n[0], place.n[1], place.n[2]) * size + origin;
    StoreFloat(out, Times(size, place.n[3]));
    uint32_t at = out + 4;
    for (const Four& row : {newForward, newLeft, newUp, newPlace})
        for (uint32_t i = 0; i < 3; ++i, at += 4)
            StoreFloat(at, row.n[i]);
    return parent;
})
