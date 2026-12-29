// The physics library's view of the level: stand-ins of characters, shapes of the level's parts, memory for them, and turned-around contacts.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82088C60, tag_resource_data_get);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820F2DF0, matrix3x3_multiply);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82103258, placed_thing_get_transform);
H3_GAME_FUNCTION(821040B0, structure_surface_is_there);
H3_GAME_FUNCTION(821042E0, hashed_cache_find_or_insert);
H3_GAME_FUNCTION(821058A0, surface_shape_make);
H3_GAME_FUNCTION(8212C528, matrix4x3_from_axis_angle);
H3_GAME_FUNCTION(821BD5E0, physics_write_statistics);
H3_GAME_FUNCTION(822420E0, object_make_havok_proxy);  // object_hold_body
H3_GAME_FUNCTION(82242238, object_hanging_things_delete);
H3_GAME_FUNCTION(822422E0, body_move_to_place);
H3_GAME_FUNCTION(82242650, unit_has_player);
H3_GAME_FUNCTION(82242710, object_get_havok_proxy);
H3_GAME_FUNCTION(8225A3E8, directions_to_physics);
H3_GAME_FUNCTION(8225E550, memory_region_contains);
H3_GAME_FUNCTION(826111E8, havok_quaternion_from_matrix);
PPC_EXTERN_FUNC(sub_826126C0);
PPC_EXTERN_FUNC(sub_8261D6D0);
PPC_EXTERN_FUNC(sub_826206E0);  // hkMoppBvTreeShape__vf9
PPC_EXTERN_FUNC(sub_82620718);  // hkMoppBvTreeShape__vf10
PPC_EXTERN_FUNC(sub_826253A0);
PPC_EXTERN_FUNC(sub_82627E98);  // hkBvTreeStreamAgent__vf5
PPC_EXTERN_FUNC(sub_82638A48);  // hkBvAgent__vf5
H3_GAME_FUNCTION(8263B5A0, havok_body_is_awake);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    using namespace h3::native::cseries::vectors;

    // The parts of the level (108 bytes each) and the things that were placed in them often (120 bytes each)
    uint32_t PartData(uint32_t part) { return TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12)); }
    uint32_t PlacedThing(uint32_t part, uint32_t which) { return Load32(PartData(part) + 436) + which * 120; }

    // Four numbers at once, as the console's vector unit works with them: numbers that are almost 0 count as 0
    struct Four { float n[4]; };
    float Flushed(float value) { return std::fpclassify(value) == FP_SUBNORMAL ? std::copysign(0.0f, value) : value; }
    float Times(float a, float b) { const float product = Flushed(a) * Flushed(b); return Flushed(product); }
    float Plus(float a, float b) { const float sum = Flushed(a) + Flushed(b); return Flushed(sum); }
    float Number(uint32_t at) { return float(Real(at)); }
    Four LoadFour(uint32_t at) { return {Number(at), Number(at + 4), Number(at + 8), Number(at + 12)}; }
    void StoreFour(uint32_t at, const Four& v)
    {
        for (uint32_t i = 0; i < 4; ++i)
            StoreFloat(at + i * 4, v.n[i]);
    }
    template <typename Rule>
    Four Each(const Four& a, const Four& b, Rule rule)
    {
        return {rule(a.n[0], b.n[0]), rule(a.n[1], b.n[1]), rule(a.n[2], b.n[2]), rule(a.n[3], b.n[3])};
    }
    Four operator*(const Four& a, const Four& b) { return Each(a, b, Times); }
    Four operator+(const Four& a, const Four& b) { return Each(a, b, Plus); }
    Four operator-(const Four& a, const Four& b) { return Each(a, b, [](float x, float y) { return Plus(x, -y); }); }
    Four operator*(const Four& a, double by) { const float b = float(by); return a * Four{b, b, b, b}; }
    double Dot3(const Four& a, const Four& b)
    {
        // The order matters for the last digit: x is added at the end
        const float yz = Plus(Times(a.n[1], b.n[1]), Times(a.n[2], b.n[2]));
        return Plus(Times(a.n[0], b.n[0]), yz);
    }

    // Two bodies were looked at in the opposite order. So each contact found is given from the other one's side: its place moves along its
    // direction by the distance, and its direction is turned around.
    //   at: the contacts {place, +16 direction and distance, ..} (48 bytes each); foundAt: {where the last one ends, .., +12304 the first
    //   blow {.., +32 when}}; before: when the first blow was, before they were looked at
    void TurnContactsAround(PPCContext& ctx, uint8_t* base, uint32_t at, uint32_t foundAt, double before)
    {
        constexpr uint32_t kContactSize = 48, kSigns = 0x82001050, kFirstBlow = 12304;
        for (; at < Load32(foundAt); at += kContactSize)
        {
            const Four direction = LoadFour(at + 16);
            StoreFour(at, direction * direction.n[3] + LoadFour(at));
            for (uint32_t i = 16; i < 32; i += 4)
                Store32(at + i, Load32(at + i) ^ Load32(kSigns + i - 16));
        }
        if (before != Real(foundAt + kFirstBlow + 32))
            Call(ctx, base, sub_8261D6D0, foundAt + kFirstBlow);
    }
}

// Keeps the physics stand-ins of characters up to date. Those that need none any more lose theirs, others get one; there are 16 at most. Then
// each stand-in is told to move to where the character's body will be in one tick.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82102C08, characters_update_stand_ins, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kStandInSize = 68, kSmallest = 0x8202490C;
    constexpr uint32_t kCharacterTypes = 0x1003;  // bipeds, vehicles and creatures
    constexpr int32_t kMostStandIns = 16, kFewLeft = 2;
    constexpr uint32_t kHasStandIn = 1 << 14, kAwake = 1 << 7;
    GuestFrame frame(ctx, base, 528);

    // Who needs one, and who doesn't?
    const uint32_t search = frame.Address(48);
    BeginObjectSearch(search, kCharacterTypes);
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        const uint32_t data = Load32(search), object = Load32(search + 20), flags = Load32(data + 172);
        const uint32_t entry = TlsElement(ctx, tls::kObjects, object, 16);
        const bool needsOne = (Load8(entry + 2) & 1) != 0 && (flags & kAwake) != 0 && (Load32(data + 276) >> 2 & 1) == 0;
        const int32_t left = kMostStandIns - int32_t(Load32(TlsSlot(ctx, tls::kPhysicsProxies) + 60));
        if ((flags & kHasStandIn) != 0)
        {
            const uint32_t which = Call(ctx, base, object_get_havok_proxy, object);
            if (needsOne)
            {
                // It only loses its one if they are getting few, and it has had it for a second, and nobody plays it
                if (left >= kFewLeft)
                    continue;
                const uint32_t time = TlsSlot(ctx, kGameTime), madeAt = Load32(TlsElement(ctx, tls::kPhysicsProxies, which, kStandInSize) + 64);
                if (int32_t(Load32(time + 12)) <= int32_t(madeAt + uint32_t(Short(time + 4))))
                    continue;
                if (True(Call(ctx, base, unit_has_player, object)))
                    continue;
            }
            Call(ctx, base, object_hanging_things_delete, object, 1u);
            continue;
        }
        if (!needsOne)
            continue;
        // The last ones are for players
        if (left <= kFewLeft && (left == 0 || !True(Call(ctx, base, unit_has_player, object))))
            continue;
        if ((Load32(Load32(entry + 12) + 172) & kHasStandIn) == 0)
            Call(ctx, base, object_make_havok_proxy, object, 1u);
    }

    const double tick = Real(TlsSlot(ctx, kGameTime) + 8), ticksPerSecond = Single(Real(kOne) / tick);
    const uint32_t isFixedAt = frame.Address(0), axis = frame.Address(8), speedAt = frame.Address(48), standIns = frame.Address(84);
    const uint32_t placeNow = frame.Address(96), rotation = frame.Address(240), matrix = frame.Address(256), turn = frame.Address(320);
    BeginTableSearch(standIns, TlsSlot(ctx, tls::kPhysicsProxies));
    // {.., +4 its body in the physics library, .., +60 the character}
    while (const uint32_t standIn = Call(ctx, base, data_iterator_next, standIns))
    {
        const uint32_t data = Data(ctx, Load32(standIn + 60)), bodies = Load32(data + 160), held = Load32(standIn + 4);
        if (bodies == kNone || held == 0)
            continue;
        // Not needed for one that can't move, if the character is in a certain state
        Call(ctx, base, havok_body_is_awake, isFixedAt, held);
        if (Load8(ctx.r3.u32) == 0 && (Load32(data + 172) >> 9 & 1) != 0)
            continue;

        // The character's main body: where it is, how it moves and turns
        const uint32_t body = Element(Load32(kPhysicsBodies), bodies, 144);
        int32_t part = Byte(body + 12);
        if (part < 0 || part >= int32_t(Load32(body + 36)))
            part = -1;
        Call(ctx, base, body_part_get_place, body, uint32_t(part), placeNow);
        const uint32_t moving = Load32(Load32(body + 32) + uint32_t(part) * 72 + 64);
        constexpr uint32_t kCantMove = 7;
        const bool moves = Load8(moving + 168) != kCantMove;
        const Vector speed = ReadVector(moves ? moving + 384 : kZeroVector), turning = ReadVector(moves ? moving + 400 : kZeroVector);

        // How it will be turned after this tick
        const double fast = Single(std::sqrt(Single(turning.y * turning.y + Single(turning.x * turning.x + Single(turning.z * turning.z)))));
        if (!(std::fabs(fast) < Real(kSmallest)))
        {
            const double shorten = Single(Real(kOne) / fast);
            WriteVector(axis, {Single(turning.x * shorten), Single(turning.y * shorten), Single(turning.z * shorten)});
            if (fast != Real(kZero))
            {
                const double angle = Single(fast * tick);
                ctx.f1.f64 = angle;
                Call(ctx, base, math_cosine);
                const double cosine = Single(ctx.f1.f64);
                ctx.f1.f64 = angle;
                Call(ctx, base, math_sine);
                ctx.f1.f64 = Single(ctx.f1.f64);
                ctx.f2.f64 = cosine;
                Call(ctx, base, matrix4x3_from_axis_angle, turn, axis);
                Call(ctx, base, matrix3x3_multiply, turn + 4, placeNow + 4, placeNow + 4);
            }
        }

        // The physics library wants the three directions and the place with a fourth number each, and the rotation as four numbers
        for (uint32_t row = 0; row < 3; ++row)
        {
            WriteVector(matrix + row * 16, ReadVector(placeNow + 4 + row * 12));
            StoreFloat(matrix + row * 16 + 12, Real(kZero));
        }
        const Vector now = ReadVector(placeNow + 40);
        const uint32_t place = matrix + 48;
        WriteVector(place, {Single(speed.x * tick + now.x), Single(speed.y * tick + now.y), Single(speed.z * tick + now.z)});
        StoreFloat(place + 12, Real(kZero));
        Call(ctx, base, havok_quaternion_from_matrix, rotation, matrix);
        WriteVector(speedAt, speed);
        StoreFloat(speedAt + 12, Real(kZero));
        ctx.f1.f64 = ticksPerSecond;
        Call(ctx, base, body_move_to_place, place, rotation, 0u, speedAt, Load32(standIn + 4));
    }
    return ctx.r3.u32;
})

// Gives the place and rotation of something that was placed in the level in the form that the physics library uses.
//   In:  r3 where to put it: three directions and the place, with a fourth number, 0, each; r4 the thing {.., +4 directions, +40 place}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82103258, placed_thing_get_transform, {
    const uint32_t out = ctx.r3.u32, thing = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, directions_to_physics, out, thing + 4);
    Copy(out + 48, thing + 40, 12);
    StoreFloat(out + 60, Real(kZero));
    return ctx.r3.u32;
})

// Looks where two bodies touch, when the one with a tree of shapes (such as the level) is the second: does it the other way round and turns
// the results around.
//   In:  r3 who looks after this pair; r4 first and r5 second body; r6 settings of this step; r7 what is found (see TurnContactsAround)
//   Out: r3 is a leftover, which nobody uses
// (Havok: hkpSymmetricAgent, processCollision)
H3_REPLACE_INT(821037F8, tree_agent_process_turned, {
    const uint32_t found = ctx.r7.u32, first = Load32(found);
    const double before = Real(found + 12336);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, sub_82627E98, ctx.r3.u32, ctx.r5.u32, ctx.r4.u32, ctx.r6.u32, found);
    TurnContactsAround(ctx, base, first, found, before);
    return ctx.r3.u32;
})

// A shape with a tree around another shape: gives a question on to that shape.
//   In:  r3 the tree's shape {.., +20 the shape inside}; the others are for the inner shape
//   Out: what it answers
// (Havok: hkpMoppBvTreeShape; which question is unconfirmed)
H3_REPLACE_INT(821038A8, tree_shape_ask_inner, {
    constexpr uint32_t kQuestion = 16;
    const uint32_t inner = Load32(ctx.r3.u32 + 20);
    return CallMethod(ctx, base, inner, kQuestion);
})

// Gets a piece of memory for the physics library.
//   In:  r4 where to put its address (0 if there is none); r5 and r6 how many of what size; nothing happens if one of them is 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821038C0, physics_memory_get_many, {
    constexpr uint32_t kGet = 4;
    const uint32_t addressAt = ctx.r4.u32, count = ctx.r5.u32, size = ctx.r6.u32;
    if (int32_t(count) <= 0 || int32_t(size) <= 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const auto Ask = [&](uint32_t store) {
        CallMethod(ctx, base, store, kGet, addressAt, count, size);
        return Load32(addressAt) != 0;
    };
    // There are three stores of memory. Which one comes first depends on what the physics does at the moment
    if (Load32(kPhysicsMemoryKind) == 1)
    {
        Ask(Load32(kPhysicsStoreFirst));
        return ctx.r3.u32;
    }
    // Then the second, then the third
    if (Ask(Load32(kPhysicsStoreSecond)) || Ask(Load32(kPhysicsStoreThird)))
        return ctx.r3.u32;
    // Nothing left: writes down who uses how much. The original then stops the game by asking a store that doesn't exist
    Call(ctx, base, physics_write_statistics);
    Ask(0);
    return ctx.r3.u32;
})

// Gives one shape of the level to the physics library. The library only knows its number and asks for the shape itself when it needs it.
//   In:  r3 the level's shape {.., +48 which part of the level, +52 ..}; r4 the number {upper 3 bits: 1 a surface, 2 a thing that was placed there,
//        3 a part of such a thing; 13 bits and 16 bits: which}; r5 where the shape can be made
//   Out: r3 = the shape, or 0
// (Havok: hkpShapeContainer, getChildShape)
H3_REPLACE_INT(82103D80, level_shape_get_child, {
    enum : uint32_t { kSurface = 1, kThing = 2, kPartOfThing = 3 };
    constexpr uint32_t kKeepShapes = 0x8275DD2E, kThickness = 0x8203385C, kIsBroken = 2;
    const uint32_t level = ctx.r3.u32, key = ctx.r4.u32, room = ctx.r5.u32, part = Load32(level + 48);
    // The two numbers in the key
    const uint32_t low = key & 0xFFFF, middle = key >> 16 & 0x1FFF;
    GuestFrame frame(ctx, base, 176);
    const uint32_t shapeAt = frame.Address(32), transform = frame.Address(48);
    // A surface that was broken (such as glass) isn't there any more
    const bool isThere = True(Call(ctx, base, structure_surface_is_there, part, Load32(level + 52), 0u, key));

    // Shapes that were made before may still be there. Then only whether it is broken has to be brought up to date
    const auto IsKept = [&] {
        Store32(shapeAt, room);
        if (Load8(kKeepShapes) == 0 || !True(Call(ctx, base, hashed_cache_find_or_insert, Load32(level + 48), key, shapeAt)))
            return false;
        const uint32_t flags = Load32(shapeAt) + 31;
        Store8(flags, isThere ? Load8(flags) & ~kIsBroken : Load8(flags) | kIsBroken);
        ctx.r3.u64 = Load32(shapeAt);
        return true;
    };
    // Makes the shape of a surface. The last three arguments lie on the stack
    const auto Make = [&](uint32_t which, uint32_t surfaces, uint32_t material, uint32_t surface, uint32_t thing, uint32_t more) {
        Store32(frame.Address(4), surface);
        Store32(frame.Address(12), thing);
        Store32(frame.Address(20), more);
        return Call(ctx, base, surface_shape_make, Load32(shapeAt), key, which, surfaces, 0u, 1u, isThere ? 0u : 1u, material);
    };

    switch (key >> 29)
    {
    // One of the level's own surfaces
    case kSurface:
    {
        if (IsKept())
            return ctx.r3.u32;
        if (Load32(shapeAt) == 0)
            return 0;
        // The surfaces are in the part's own data, or in a piece that is loaded when it is needed
        const uint32_t now = Load32(level + 48), data = PartData(now) + 880;
        const uint32_t list = Load32(data + 20) == 0 ? Load32(data + 4) : Call(ctx, base, tag_resource_data_get, data + 12);
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(kThickness);
        return Make(now, Load32(list + 4), kNone, low, 0, middle);
    }
    // A thing that was placed in the level, as a whole. Its own shape is moved to its place
    case kThing:
    {
        const uint32_t thing = PlacedThing(Load32(level + 48), low), shape = Load32(thing + 100) + 80;
        // The library counts who uses a shape. Here one use ends; those that came with the level are never deleted
        if (Load16(shape + 4) != 0)
        {
            const uint32_t uses = (Load16(shape + 6) - 1) & 0xFFFF;
            Store16(shape + 6, uses);
            // Nobody uses it any more: delete it, unless it lies in the level's own memory
            if (uses == 0)
            {
                if (True(Call(ctx, base, memory_region_contains, shape)))
                    Store16(shape + 6, 1);
                else
                    CallMethod(ctx, base, shape, 0, 1u);
            }
        }
        Call(ctx, base, placed_thing_get_transform, transform, thing);
        if (room == 0)
            return 0;
        return Call(ctx, base, sub_826253A0, room, shape, transform);
    }
    // A single surface of such a thing
    case kPartOfThing:
    {
        if (IsKept())
            return ctx.r3.u32;
        const uint32_t thing = PlacedThing(Load32(level + 48), low), form = Load32(thing + 100);
        if (Load32(shapeAt) == 0)
            return 0;
        ctx.f1.f64 = Real(form + 76);
        ctx.f2.f64 = Real(kZero);
        return Make(uint32_t(Byte(form + 72)), Load32(form + 68), Load32(form + 64), middle, thing, 0);
    }
    default:
        return 0;
    }
})

// Copies some corners of a shape, the last one first.
//   In:  r3 the shape {.., +48 its corners, 16 bytes each}; r4 which ones (16 bits each); r5 how many; r6 where to
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821043D8, small_shape_get_corners, {
    constexpr uint32_t kCornerSize = 16;
    const uint32_t shape = ctx.r3.u32, which = ctx.r4.u32, out = ctx.r6.u32;
    for (int32_t i = int32_t(ctx.r5.u32) - 1; i >= 0; --i)
        Copy(out + uint32_t(i) * kCornerSize, shape + (Load16(which + uint32_t(i) * 2) + 3) * kCornerSize, kCornerSize);
    return shape;
})

// Gives a piece of memory of the physics library back to the store that it came from.
//   In:  r4 where its address is; r5 and r6 how many of what size; nothing happens if one of them is 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82104420, physics_memory_give_back, {
    constexpr uint32_t kGiveBack = 8;
    if (int32_t(ctx.r5.u32) <= 0 || int32_t(ctx.r6.u32) <= 0)
        return ctx.r3.u32;
    const uint32_t address = Load32(ctx.r4.u32);
    // The memory of a store lies in the store itself, behind its own data
    const auto IsIn = [&](uint32_t store, uint32_t begin, uint32_t end) { return address >= store + begin && address <= store + end; };
    const uint32_t first = Load32(kPhysicsStoreSecond), spare = Load32(kPhysicsStoreFirst);
    if (IsIn(first, 3408, 0x384D50))
        return CallMethod(ctx, base, first, kGiveBack);
    if (IsIn(spare, 2672, 0x25670))
        return CallMethod(ctx, base, spare, kGiveBack);
    return spare;
})

// Which corner of a shape lies farthest in a direction?
//   In:  r3 the shape {.., +26 (byte) how many corners, 3 to 8, .., +48 the corners, 16 bytes each}; r4 the direction; r5 where to put the corner
//   Out: r3 as it came
// (Havok: getSupportingVertex)
H3_REPLACE_INT(821045F8, small_shape_get_farthest_corner, {
    constexpr uint32_t kLowest = 0x827C5EF0, kCorners = 48, kCornerSize = 16;
    constexpr int32_t kFewest = 3, kMost = 8;
    const uint32_t shape = ctx.r3.u32;
    const Four direction = LoadFour(ctx.r4.u32);
    // With a wrong number of corners the original gives whatever is on the stack
    uint32_t farthest = ctx.r1.u32 - 16;
    if (const int32_t count = Byte(shape + 26); count >= kFewest && count <= kMost)
    {
        double distance = Real(kLowest);
        for (int32_t i = count - 1; i >= 0; --i)
        {
            const uint32_t corner = shape + kCorners + uint32_t(i) * kCornerSize;
            const double along = Dot3(LoadFour(corner), direction);
            // Of two that are equally far, the one with the lower number. The eighth needs no comparison
            if (i == kMost - 1 || along >= distance)
            {
                farthest = corner;
                distance = along;
            }
        }
    }
    Copy(ctx.r5.u32, farthest, kCornerSize);
    return shape;
})

// Looks where two bodies touch, when the one with a simple shape around a complicated one is the second: does it the other way round and
// turns the results around.
//   In:  r3 who looks after this pair; r4 first and r5 second body; r6 settings of this step; r7 what is found (see TurnContactsAround); r8 ..
//   Out: r3 is a leftover, which nobody uses
// (Havok: hkpSymmetricAgent, processCollision)
H3_REPLACE_INT(82104818, bounded_agent_process_turned, {
    const uint32_t found = ctx.r7.u32, first = Load32(found);
    const double before = Real(found + 12336);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, sub_82638A48, ctx.r3.u32, ctx.r5.u32, ctx.r4.u32, ctx.r6.u32, found, ctx.r8.u32);
    TurnContactsAround(ctx, base, first, found, before);
    return ctx.r3.u32;
})

// Which shapes of the level are in a box? A thing that was placed there counts as one shape at first; it is then replaced by those of its parts that
// are in the box.
//   In:  r3 the level's shape {.., +28 {.., +64 which part of the level}}; r4 the box {lowest, highest}; r5 the list of numbers {where they are, +4
//        how many, ..}, see level_shape_get_child
//   Out: r3 is a leftover, which nobody uses
// (Havok: hkpBvTreeShape, queryAabb)
H3_REPLACE_INT(821048C8, level_shape_find_in_box, {
    constexpr uint32_t kThing = 2, kPartOfThing = 0x60000000, kLittle = 0x8202490C;
    constexpr uint32_t kFindInTurnedBox = 36;
    constexpr int32_t kMostTriangles = 8192;
    const uint32_t level = ctx.r3.u32, box = ctx.r4.u32, list = ctx.r5.u32;
    GuestFrame frame(ctx, base, 368);
    const uint32_t halfSize = frame.Address(16), boxPlace = frame.Address(32), transform = frame.Address(96), inThing = frame.Address(160);
    const auto NumberAt = [&](int32_t i) { return Load32(list) + uint32_t(i) * 4; };
    const auto Count = [&] { return int32_t(Load32(list + 4)); };
    Call(ctx, base, sub_82620718, level, box, list);
    for (int32_t i = 0; i < Count(); ++i)
    {
        const uint32_t key = Load32(NumberAt(i)), which = key & 0xFFFF;
        if (key == kNone || key >> 29 != kThing)
            continue;
        const uint32_t part = Load32(Load32(level + 28) + 64), thing = PlacedThing(part, which);
        const uint32_t infos = Load32(kStructurePieces + TlsSlot(ctx, tls::kThreadIndex) * 256 + part * 12);
        if (int32_t(Load32(infos + uint32_t(Short(thing + 52)) * 184 + 80)) > kMostTriangles)
            continue;  // stays one shape
        const uint32_t form = Load32(thing + 100);

        // The box as the thing sees it: a middle, half its size, and how it is turned
        Call(ctx, base, placed_thing_get_transform, transform, thing);
        const Four lowest = LoadFour(box), half = (LoadFour(box + 16) - lowest) * Real(kHalf);
        const float one = Number(kOne);
        StoreFour(boxPlace, {one, 0, 0, 0});
        StoreFour(boxPlace + 16, {0, one, 0, 0});
        StoreFour(boxPlace + 32, {0, 0, one, 0});
        StoreFour(boxPlace + 48, lowest + half);
        StoreFour(halfSize, half);
        Call(ctx, base, sub_826126C0, inThing, transform, boxPlace);

        // Takes the thing out of the list, and adds its parts at the end
        Store32(list + 4, uint32_t(Count() - 1));
        for (int32_t next = i; next < Count(); ++next)
            Store32(NumberAt(next), Load32(NumberAt(next + 1)));
        const int32_t before = Count();
        --i;
        ctx.f1.f64 = Real(kLittle);
        CallMethod(ctx, base, form + 80, kFindInTurnedBox, inThing, halfSize, 0u, list);
        // The thing only knows its own numbers. So they get its number, too
        for (int32_t added = before; added < Count(); ++added)
            Store32(NumberAt(added), Load32(NumberAt(added)) << 16 | kPartOfThing | which);
    }
    return ctx.r3.u32;
})

// Which parts of a shape with a tree are in a turned box? If the shape is used larger or smaller than it was made, the question is asked in its own
// size.
//   In:  r3 the shape {.., +28 its size, 0 = as it was made}; r4 the box's directions and place (16 bytes each); r5 half its size; f1 how much
//        farther to look; r7 the list for the numbers of the parts
//   Out: r3 is a leftover, which nobody uses
// (Havok: hkpBvTreeShape, queryObb)
H3_REPLACE_INT(82104B40, scaled_tree_shape_find_in_turned_box, {
    const uint32_t shape = ctx.r3.u32, list = ctx.r7.u32;
    uint32_t place = ctx.r4.u32, halfSize = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    if (const double size = Real(shape + 28); size != Real(kZero))
    {
        // Make the box smaller or larger instead of the shape: its place, its size, and the distance to look
        const double shrink = Single(Real(kOne) / size);
        const uint32_t ownPlace = frame.Address(32), ownHalfSize = frame.Address(16);
        const Four half = LoadFour(halfSize) * shrink, middle = LoadFour(place + 48) * shrink;
        Copy(ownPlace, place, 48);
        StoreFour(ownPlace + 48, middle);
        StoreFour(ownHalfSize, half);
        ctx.f1.f64 = Single(shrink * ctx.f1.f64);
        place = ownPlace;
        halfSize = ownHalfSize;
    }
    return Call(ctx, base, sub_826206E0, shape, place, halfSize, 0u, list);
})
