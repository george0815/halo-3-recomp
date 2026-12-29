// Bodies of the physics: how they are made for an object and moved with it, how large their shapes are, what touches what, and searches for
// what a line hits first or what is nearest to a place.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820EC098, physics_body_part_add_velocity);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82103258, placed_thing_get_transform);
H3_GAME_FUNCTION(82104E40, havok_body_get_index);
H3_GAME_FUNCTION(82108278, light_get_marker_matrix);
H3_GAME_FUNCTION(821084B8, object_get_scaled_timer_seconds);
H3_GAME_FUNCTION(82113F00, body_get_speed_at_point);
H3_GAME_FUNCTION(821ECBA0, matrix3x3_orthonormalize);
H3_GAME_FUNCTION(82250438, turned_box_get_bounds);
H3_GAME_FUNCTION(82250708, body_choose_how_it_moves);
H3_GAME_FUNCTION(82250FD0, contacts_add);
H3_GAME_FUNCTION(82251170, physics_delete_all);
H3_GAME_FUNCTION(82251388, group_place_body);
H3_GAME_FUNCTION(82251648, body_driver_step);
H3_GAME_FUNCTION(82251BE0, body_remove_from_world);
H3_GAME_FUNCTION(82251F00, physics_object_set_moving);
H3_GAME_FUNCTION(822583E8, body_make);
H3_GAME_FUNCTION(82258740, object_get_damage_reaction);
H3_GAME_FUNCTION(82259B80, group_touching_counts);
H3_GAME_FUNCTION(82259F50, list_48_destroy);
H3_GAME_FUNCTION(8225C140, collision_depth_get);
H3_GAME_FUNCTION(8225C1D8, shape_measure);
H3_GAME_FUNCTION(82349760, object_parts_call_140);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
PPC_EXTERN_FUNC(sub_8260A0E8);
H3_GAME_FUNCTION(8260A298, havok_memory_allocate);
H3_GAME_FUNCTION(8260C210, havok_array_grow);
H3_GAME_FUNCTION(82610EE0, havok_quaternion_from_axis_and_angle);
H3_GAME_FUNCTION(826111E8, havok_quaternion_from_matrix);
H3_GAME_FUNCTION(82612650, havok_transform_multiply);
PPC_EXTERN_FUNC(sub_826121D8);
H3_GAME_FUNCTION(82623088, havok_sphere_new);
H3_GAME_FUNCTION(8263AD08, havok_property_add);  // gives an object of the physics a note: a number and its value
H3_GAME_FUNCTION(8263AD98, havok_property_remove);  // takes a note away
H3_GAME_FUNCTION(82649B90, havok_body_set_transform);
PPC_EXTERN_FUNC(sub_8263D0E8);
PPC_EXTERN_FUNC(sub_82648EC8);
PPC_EXTERN_FUNC(sub_826491D0);
PPC_EXTERN_FUNC(sub_82649E58);
H3_GAME_FUNCTION(8264ACA0, havok_shape_phantom_new);
PPC_EXTERN_FUNC(sub_8264AD00);
PPC_EXTERN_FUNC(sub_8264B588);
PPC_EXTERN_FUNC(sub_8264B6A8);
H3_GAME_FUNCTION(8264C0F8, havok_motion_get_mass);  // how heavy a body of the physics is

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // All groups of bodies, one for each object that has any {.., +4 bits, +8 the object, .., +12 a byte, .., +32 the bodies' entries, +36
    // how many, .., +128 what it touches, .., +136 what stands for all of it}. An entry: .., +12 the nodes it belongs to, +16 how many, ..,
    // +64 the body, +68 bits. A body: .., +8 a number for the game, .., +16 its shape and place, .., +140 what drives it, .., +160 its
    // motion, +168 how it moves
    constexpr uint32_t kGroupBytes = 144, kEntryBytes = 72;
    enum : uint32_t { kMovesNever = 6, kMovedByGame = 7 };
    enum : uint32_t { kIsReady = 0x8, kIsInWorld = 0x100 };  // bits of a group
    constexpr uint32_t kUnturned = 0x8203AAC8;               // a place without rotation: 13 numbers {how large, 3 directions, a place}
    uint32_t Group(uint32_t handle) { return Load32(Load32(kPhysicsBodies) + 68) + (handle & 0xFFFF) * kGroupBytes; }
    uint32_t Entry(uint32_t group, uint32_t index) { return Load32(group + 32) + index * kEntryBytes; }
    uint32_t BodyOf(uint32_t group, uint32_t index) { return Load32(Entry(group, index) + 64); }
    // The data for the physics of an object: from its tag to its model to the model's physics
    uint32_t PhysicsData(const PPCContext& ctx, uint32_t object)
    {
        return TagData(Load32(TagData(Load32(TagData(Load32(Data(ctx, object))) + 64)) + 60));
    }
    bool IsPerson(const PPCContext& ctx, uint32_t object) { return (ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))) & 1) != 0; }
    double Smaller(double a, double b) { return a > b ? b : a; }
    double Larger(double a, double b) { return a > b ? a : b; }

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
    Four Next(const Four& v) { return {v.n[1], v.n[2], v.n[0], v.n[3]}; }      // y, z, x
    Four Previous(const Four& v) { return {v.n[2], v.n[0], v.n[1], v.n[3]}; }  // z, x, y
    double Dot3(const Four& a, const Four& b)
    {
        // The order matters for the last digit: x is added at the end
        const float yz = Plus(Times(a.n[1], b.n[1]), Times(a.n[2], b.n[2]));
        return Plus(Times(a.n[0], b.n[0]), yz);
    }
    double Dot4(const Four& a, const Four& b)
    {
        const float zw = Plus(Times(a.n[2], b.n[2]), Times(a.n[3], b.n[3]));
        return Plus(Times(a.n[0], b.n[0]), Plus(Times(a.n[1], b.n[1]), zw));
    }
    Four OneNumber(double value) { const float v = float(value); return {v, v, v, v}; }
    Four Vector(uint32_t at) { return {Number(at), Number(at + 4), Number(at + 8), 0}; }  // three numbers and a 0
    double Length(const Four& v) { return Single(std::sqrt(Dot3(v, v))); }
    void CopyFour(uint32_t to, uint32_t from, uint32_t count) { Copy(to, from, count * 16); }
}

// The box around a turned box.
//   In:  r3 a place: three directions and where it is, 4 numbers each; r4 how far the box reaches from its middle; r5 its middle; f1 how
//        much to add on all sides; r7 where to put the lowest and the highest corner
// (name unconfirmed)
H3_REPLACE_INT(82250438, turned_box_get_bounds, {
    const uint32_t place = ctx.r3.u32, bounds = ctx.r7.u32;
    const Four reach = LoadFour(ctx.r4.u32), middle = LoadFour(ctx.r5.u32), margin = OneNumber(ctx.f1.f64);
    const Four x = LoadFour(place), y = LoadFour(place + 16), z = LoadFour(place + 32), origin = LoadFour(place + 48);
    const auto Part = [](const Four& direction, float by) {
        Four part = direction * by;
        for (float& number : part.n)
            number = std::fabs(number);
        return part;
    };
    const Four turned = z * middle.n[2] + (y * middle.n[1] + x * middle.n[0]) + origin;
    const Four size = (Part(x, reach.n[0]) + Part(y, reach.n[1])) + (Part(z, reach.n[2]) + margin);
    // The fourth numbers mean nothing and may be no numbers at all; then the first one of the original's sum is what comes out: the
    // middle for the upper end, and for the lower end the size with its sign bit changed
    const Four high = Each(turned, size, [](float from, float by) { return std::isnan(from) ? from : Plus(from, by); });
    StoreFour(bounds + 16, high);
    const Four low = Each(size, turned, [](float by, float from) {
        return std::isnan(by) ? std::bit_cast<float>(std::bit_cast<uint32_t>(by) ^ 0x80000000u) : Plus(from, -by);
    });
    StoreFour(bounds, low);
    return ctx.r3.u32;
})

// Notes a number of the game at a body; an older one is taken away first.
//   In:  r3 the body {.., +76 what is noted: a key and a value, 16 bytes each, +80 how many}
//        r4 the number
// (name unconfirmed)
H3_REPLACE_INT(82250A20, body_note_number, {
    constexpr uint32_t kKey = 0x2004;
    const uint32_t body = ctx.r3.u32;
    const Whole number{uint64_t(int64_t(int32_t(ctx.r4.u32)))};
    GuestFrame frame(ctx, base, 32);
    const int32_t count = int32_t(Load32(body + 80));
    // Is there one with the same key already? Then remove it, because a key may only be there once
    for (int32_t i = 0; i < count; ++i)
    {
        if (Load32(Load32(body + 76) + uint32_t(i) * 16) != kKey)
            continue;
        Call(ctx, base, havok_property_remove, frame.Address(0), body, kKey);
        break;
    }
    // Add the new one
    return Call(ctx, base, havok_property_add, body, kKey, number);
})

// Tells the physics how large the box around an object is and where it is, for the group's stand-in.
//   In:  r3 the group {.., +136 the stand-in, or 0}
//        r4 the object's place
//        r5 the box: lowest and highest number for each of the three directions
// (name unconfirmed)
H3_REPLACE_INT(82250C48, group_set_bounds, {
    const uint32_t group = ctx.r3.u32, placeAt = ctx.r4.u32, box = ctx.r5.u32;
    GuestFrame frame(ctx, base, 144);
    if (Load32(group + 136) == 0)
        return ctx.r3.u32;
    const uint32_t middle = frame.Address(0), reach = frame.Address(16), bounds = frame.Address(32), place = frame.Address(64);
    const double half = Real(kHalf), zero = Real(kZero);
    // The physics want the middle of the box and how far it reaches from there
    for (uint32_t i = 0; i < 3; ++i)
    {
        const double lowest = Real(box + i * 8), highest = Real(box + i * 8 + 4);
        StoreFloat(middle + i * 4, Single(lowest + highest) * half);
        StoreFloat(reach + i * 4, Single(highest - lowest) * half);
    }
    StoreFloat(middle + 12, zero);
    StoreFloat(reach + 12, zero);
    Call(ctx, base, placed_thing_get_transform, place, placeAt);
    ctx.f1.f64 = zero;
    // The object can be turned, so look for the box in the level that holds its box
    Call(ctx, base, turned_box_get_bounds, place, reach, middle, 0u, bounds);
    return Call(ctx, base, sub_8264B588, Load32(group + 136), bounds);
})

// Puts a body of a group to a place.
//   In:  r3 the group; r4 which body; r5 the place, 64 bytes
// (name unconfirmed)
H3_REPLACE_INT(82251388, group_place_body, {
    const uint32_t group = ctx.r3.u32, index = ctx.r4.u32, from = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t place = frame.Address(0);
    CopyFour(place, from, 4);
    const uint32_t body = BodyOf(group, index);
    if (Load8(body + 168) != kMovedByGame || (Load32(group + 4) & kIsReady) == 0)
        return Call(ctx, base, havok_body_set_transform, body, place);
    // What the game moves must be taken out of the world for that
    Call(ctx, base, body_remove_from_world, group);
    Call(ctx, base, havok_body_set_transform, BodyOf(group, index), place);
    return Call(ctx, base, physics_object_set_moving, group);
})

// Pushes a body of a group at a place, so that it gets a speed however heavy it is.
//   In:  r3 the group; r4 which body; r5 the place; r6 the speed
// (name unconfirmed)
H3_REPLACE_INT(82251458, group_push_body, {
    constexpr uint32_t kPushAt = 72, kIsLimp = 2;  // a function of the body's motion; a bit of the entry
    const uint32_t group = ctx.r3.u32, index = ctx.r4.u32, placeAt = ctx.r5.u32, speed = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    if ((Load8(Entry(group, index) + 68) & kIsLimp) != 0)
        return Call(ctx, base, physics_body_part_add_velocity, group, index, speed);
    const uint32_t motion = BodyOf(group, index) + 160, place = frame.Address(16), push = frame.Address(32);
    StoreFour(place, Vector(placeAt));
    StoreFour(push, Vector(speed));
    Call(ctx, base, havok_motion_get_mass, motion);  // how heavy it is
    StoreFour(push, LoadFour(push) * ctx.f1.f64);
    return CallMethod(ctx, base, motion, kPushAt, push, place);
})

// Moves what drives a body for one tick, and turns it.
//   In:  r3 the driver {.., +16 and +48 two places, +32 and +64 their rotations, as four numbers}
//        r4 how it moves in a second, which is also the axis and the speed of its turning
// (name unconfirmed)
H3_REPLACE_INT(82251648, body_driver_step, {
    const uint32_t driver = ctx.r3.u32, moves = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t axis = frame.Address(16), turn = frame.Address(32), time = TlsSlot(ctx, tls::kGameTimeGlobals);
    const auto TickSeconds = [&] { return Real(time + 8); };
    // How far it gets in one tick
    const Four step = Vector(moves) * TickSeconds();
    Copy(axis, moves, 12);
    Call(ctx, base, vector3d_normalize, axis);  // makes it one long
    const double speed = ctx.f1.f64;
    if (speed != Real(kZero))
    {
        const Four direction = Vector(axis);
        StoreFour(turn, direction);
        StoreFour(axis, direction);
        // The angle for this tick. It and the axis make the rotation
        ctx.f1.f64 = Single(TickSeconds() * speed);
        Call(ctx, base, havok_quaternion_from_axis_and_angle, turn, axis);
        const Four by = LoadFour(turn);
        for (const uint32_t at : {driver + 32, driver + 64})
        {
            // One rotation after the other
            const Four old = LoadFour(at);
            const Four across = Next(old) * Previous(by) - Previous(old) * Next(by);
            StoreFour(at, old * by.n[3] + (by * old.n[3] + across));
            StoreFloat(at + 12, std::fma(double(by.n[3]), double(old.n[3]), -Dot3(old, by)));
        }
    }
    // And both places move on
    StoreFour(driver + 16, LoadFour(driver + 16) + step);
    StoreFour(driver + 48, LoadFour(driver + 48) + step);
    return ctx.r3.u32;
})

// Moves a body that the game drives (a part of a machine, for example) and asks now and then if it touches what may stop it.
//   In:  r3 the group; r4 which body; r5 and r6 how it moves; r7 and r8 where to put the two answers: 0 not asked, 1 yes, -1 no
// (name unconfirmed)
H3_REPLACE_INT(82251958, group_drive_body, {
    constexpr uint32_t kUsualReach = 0x820242D4, kVeryLittle = 0x8203AA78, kDependsOnSize = 0x100;
    enum : uint32_t { kAskFirst = 8, kAskSecond = 12 };  // the driver's functions
    const uint32_t group = ctx.r3.u32, index = ctx.r4.u32, moves = ctx.r5.u32;
    const uint32_t firstAnswer = ctx.r7.u32, secondAnswer = ctx.r8.u32;
    GuestFrame frame(ctx, base, 128);
    Store32(firstAnswer, 0);
    Store32(secondAnswer, 0);
    const uint32_t body = BodyOf(group, index), settings = Load32(body + 8);  // {.., +208 and +212 how often to ask, in seconds}
    if (settings == 0)
        return ctx.r3.u32;
    const uint32_t driver = Load32(body + 140);
    const auto Time = [&] { return TlsSlot(ctx, tls::kGameTimeGlobals); };
    const double ticks = double(Short(Time() + 4));
    const auto InTicks = [&](uint32_t seconds) {
        return int32_t(ppc::Fctiwz(Single(std::fma(Real(seconds), ticks, Real(kHalf)))));
    };
    const int32_t firstTicks = InTicks(settings + 208), secondTicks = InTicks(settings + 212);

    // How far it reaches: +84 and +88 in one direction, +92 and +96 in the other
    const double a = Real(driver + 84), b = Real(driver + 88), c = Real(driver + 92), d = Real(driver + 96);
    double wide = Real(kUsualReach), high = wide;
    if ((Load32(group + 4) & kDependsOnSize) != 0)
    {
        const uint32_t data = PhysicsData(ctx, Load32(group + 8));  // {.., +8 how wide, +12 how high}
        if (Real(data + 12) > Real(kVeryLittle) && Real(data + 8) > Real(kVeryLittle))
        {
            wide = Single(Real(kUsualReach) / Real(data + 8));
            high = Single(Real(kUsualReach) / Real(data + 12));
        }
    }
    StoreFloat(driver + 84, a * wide);
    StoreFloat(driver + 92, c * high);
    StoreFloat(driver + 88, b * wide);
    StoreFloat(driver + 96, d * high);
    Call(ctx, base, body_driver_step, driver, moves);

    const auto Ask = [&](int32_t every, uint32_t function, uint32_t answer) {
        const int32_t now = int32_t(Load32(Time() + 12));
        if ((every != 0 ? now % every : now) != 0)
            return;
        const uint32_t touches = CallIndirect(ctx, base, Load32(Load32(driver) + function), frame.Address(0), driver, body);
        Store32(answer, Load8(touches) != 0 ? 1 : kNone);
    };
    Ask(firstTicks, kAskFirst, firstAnswer);
    Ask(secondTicks, kAskSecond, secondAnswer);

    // Without a node to hold on to it never touches
    const uint32_t search = frame.Address(8);  // {a byte, +4 the object, +8 and +10 where the search is}
    Store16(search + 8, 0);
    Store8(search, 0);
    Store32(search + 4, Load32(group + 8));
    Store16(search + 10, kNone);
    Call(ctx, base, object_contact_iterator_next, search);
    if (!True(Call(ctx, base, object_contact_iterator_is_valid, search)))
    {
        Store32(firstAnswer, kNone);
        Store32(secondAnswer, kNone);
    }
    StoreFloat(driver + 84, a);
    StoreFloat(driver + 92, c);
    StoreFloat(driver + 88, b);
    StoreFloat(driver + 96, d);
    return ctx.r3.u32;
})

// Notes that a body of a group touches another group; the list counts how often each pair of parts does.
//   In:  r3 the group {.., +128 the list, or 0}
//        r4 its handle
//        r5 which part of it
//        r7 the body that is touched
//        r8 a number for how
// (name unconfirmed)
H3_REPLACE_INT(82252550, group_note_touching, {
    constexpr uint32_t kGet = 12, kListBytes = 12, kPairBytes = 12;
    constexpr uint32_t kIsOwnRoom = 0x80000000, kSmallSize = 2, kListMemory = 21;
    const uint32_t group = ctx.r3.u32, handle = ctx.r4.u32, part = ctx.r5.u32, body = ctx.r7.u32, how = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t other = Call(ctx, base, havok_body_get_object, body), otherPart = Call(ctx, base, havok_body_get_index, body);
    // It has to be another object of the game, and one for which touching counts
    if (other == kNone || other == handle || !True(Call(ctx, base, group_touching_counts, handle, other, otherPart, how)))
        return ctx.r3.u32;
    const uint32_t object = Load32(Group(other) + 8);
    if (Load32(group + 128) == 0)
    {
        // The first one: make the list {the pairs, +4 how many, +8 for how many there is room}. Small pieces that were given back are used
        // again: the thread's store has {.., +72 the first of them, +76 how many}
        uint32_t list;
        const uint32_t store = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        if (Load32(kPhysicsMemoryKind) == 1)
            list = CallMethod(ctx, base, kPhysicsMemoryManager, kGet, kListBytes, kListMemory);
        else if ((list = Load32(store + 72)) != 0)
        {
            Store32(store + 76, Load32(store + 76) - 1);
            Store32(store + 72, Load32(list));
        }
        else
            list = Call(ctx, base, sub_8260A0E8, store, kSmallSize);
        if (list != 0)
        {
            Store32(list, 0);
            Store32(list + 4, 0);
            Store32(list + 8, kIsOwnRoom);
        }
        Store32(group + 128, list);
    }
    // A pair {how, +1 the other's part, +2 the own part, +4 the other object, +8 how often}
    const uint32_t list = Load32(group + 128);
    const int32_t count = int32_t(Load32(list + 4));
    uint32_t pair = 0;
    for (int32_t i = 0; i < count && pair == 0; ++i)
    {
        const uint32_t at = Load32(list) + uint32_t(i) * kPairBytes;
        if (Load32(at + 4) == object && uint32_t(Byte(at + 2)) == part && uint32_t(Byte(at + 1)) == otherPart && uint32_t(Byte(at)) == how)
            pair = at;
    }
    // Not in the list yet: add it, and make more room first when it is full
    if (pair == 0)
    {
        if (uint32_t(count) == (Load32(list + 8) & 0x3FFFFFFF))
            Call(ctx, base, havok_array_grow, list, kPairBytes);
        const uint32_t number = Load32(list + 4);
        pair = Load32(list) + number * kPairBytes;
        Store32(list + 4, number + 1);
        Store8(pair + 2, part);
        Store8(pair, how);
        Store8(pair + 1, otherPart);
        Store32(pair + 8, 0);
        Store32(pair + 4, object);
    }
    Store32(pair + 8, Load32(pair + 8) + 1);
    return ctx.r3.u32;
})

// How many things a group of bodies touches.
//   In:  r3 the group
//   Out: r3 = that
// (name unconfirmed)
H3_REPLACE_INT(82254D30, group_count_touching, {
    const uint32_t list = Load32(ctx.r3.u32 + 128);
    return list != 0 ? Load32(list + 4) : 0;
})

// Moves a group's bodies to where its object is now.
//   In:  r3 the group {.., +4 bits, +8 its object, .., +36 how many bodies}
//        r4 its handle
//        r6 1 if a body that stays upright shall be turned nevertheless
// (name unconfirmed)
H3_REPLACE_INT(82254D48, group_follow_object, {
    constexpr uint32_t kIsMadeAnew = 0x80, kHasOneBody = 0x40, kStaysUpright = 2, kHasFollowed = 0x800;
    const uint32_t group = ctx.r3.u32, handle = ctx.r4.u32, turnsAlways = ctx.r6.u32 & 0xFF;
    GuestFrame frame(ctx, base, 496);
    const uint32_t bits = Load32(group + 4);
    // Such a group isn't moved: its bodies are thrown away and made again at the new place
    if ((bits & kIsMadeAnew) != 0)
    {
        const bool isReady = (bits & kIsReady) != 0;
        if (isReady)
            Call(ctx, base, body_remove_from_world, group);
        Call(ctx, base, physics_delete_all, group);
        Call(ctx, base, object_place_with_children, Load32(group + 8));
        Call(ctx, base, body_choose_how_it_moves, handle);
        if (isReady)
            Call(ctx, base, physics_object_set_moving, group);
        return ctx.r3.u32;
    }
    const uint32_t bodyPlace = frame.Address(208);  // 4 times 4 numbers
    // One body: it stands where the object does. A person's body can be a bit lower, by the height of the feet
    if ((bits & kHasOneBody) != 0)
    {
        const uint32_t place = frame.Address(144);  // {how large, 3 directions, +40 where}
        Call(ctx, base, object_get_world_matrix, Load32(group + 8), place);
        const uint32_t object = Load32(group + 8), feet = frame.Address(0);
        if (IsPerson(ctx, object) && True(Call(ctx, base, object_get_scaled_timer_seconds, object, feet)))
            StoreFloat(place + 48, Real(place + 48) - Real(feet));
        else
            Call(ctx, base, object_parts_call_140, object, place);
        // Take its turning away
        if ((Load8(Entry(group, 0) + 68) & kStaysUpright) != 0 && turnsAlways == 0)
            Copy(place + 4, kUnturned + 4, 36);
        Call(ctx, base, placed_thing_get_transform, bodyPlace, place);
        return Call(ctx, base, group_place_body, group, 0u, bodyPlace);
    }

    // Several: each keeps its place relative to the node that the group hangs on
    const uint32_t step = frame.Address(80), other = frame.Address(272), move = frame.Address(336), node = frame.Address(400);
    Call(ctx, base, light_get_marker_matrix, group, node);
    Call(ctx, base, object_get_world_matrix, Load32(group + 8), other);
    Call(ctx, base, matrix4x3_inverse, node, step);
    Call(ctx, base, matrix4x3_multiply, other, step, move);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(group + 36)); ++i)
    {
        Call(ctx, base, body_part_get_place, group, i, other);
        Call(ctx, base, matrix4x3_multiply, move, other, step);
        Call(ctx, base, matrix3x3_orthonormalize, step + 4);
        for (uint32_t row = 0; row < 4; ++row)
            StoreFour(bodyPlace + row * 16, Vector(step + 4 + row * 12));
        Call(ctx, base, group_place_body, group, i, bodyPlace);
    }
    Store32(group + 4, Load32(group + 4) | kHasFollowed);
    return ctx.r3.u32;
})

// The box around all bodies of a group, with the nodes that they belong to.
//   In:  r3 the group
//        r4 where to put it: lowest and highest number for each of the three directions
//   Out: r3 = 1 if there are bodies
// (name unconfirmed)
H3_REPLACE_INT(82255000, group_get_bounds, {
    constexpr uint32_t kGetBounds = 40, kNodeBytes = 176;  // a function of the world's search; the nodes: .., +160 how far they reach
    const uint32_t group = ctx.r3.u32, result = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t bits = Load32(group + 4), lowest = frame.Address(0), highest = frame.Address(16);
    // Only bodies that are in the world have a box there
    if ((bits & kIsReady) == 0 || (bits & kIsInWorld) == 0)
        return 0;
    const uint32_t data = PhysicsData(ctx, Load32(group + 8));
    Four low = LoadFour(lowest), high = LoadFour(highest);
    bool hasAny = false;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(group + 36)); ++i)
    {
        hasAny = true;
        const uint32_t entry = Entry(group, i), body = Load32(entry + 64);
        // How far do the nodes of this body reach? The farthest of them counts for all sides
        double reach = Real(kZero);
        const int32_t nodes = int32_t(Load32(entry + 16));
        for (int32_t k = 0; k < nodes; ++k)
        {
            const uint32_t node = Load32(data + 92) + uint32_t(Byte(Load32(entry + 12) + uint32_t(k))) * kNodeBytes;
            reach = Larger(reach, Real(node + 160));
        }
        const uint32_t search = Load32(Load32(kHavokWorld) + 84);
        CallMethod(ctx, base, search, kGetBounds, body + 36, lowest);
        if (reach != Real(kZero))
        {
            for (uint32_t k = 0; k < 12; k += 4)
            {
                StoreFloat(lowest + k, Real(lowest + k) - reach);
                StoreFloat(highest + k, Real(highest + k) + reach);
            }
        }
        const Four its = LoadFour(lowest), itsHigh = LoadFour(highest);
        // One box around both
        low = i == 0 ? its : Each(low, its, [](float a, float b) { return a < b ? a : b; });
        high = i == 0 ? itsHigh : Each(high, itsHigh, [](float a, float b) { return a > b ? a : b; });
    }
    if (!hasAny)
        return 0;
    for (uint32_t k = 0; k < 3; ++k)
    {
        // In the order of the game: first both numbers of x, then of y and z
        StoreFloat(result + k * 8, low.n[k]);
        StoreFloat(result + k * 8 + 4, high.n[k]);
    }
    return 1;
})

// Makes the one body of an object that is moved as a whole: a person or a small thing (as a capsule, for example).
//   In:  r3 the group
//        r4 the description {bits, .., +16 how heavy, .., +36, +48 and +60 its shapes}
//        r5 the state {.., +2 how it moves, .., +8 its place, .., +26 which shape}
//        r6 which kinds of things it meets while it lives
//        r7 the same for a dead one
//        r8 1 for the second shape
//        r9 1 if it is dead
//        r10 1 if nothing shall push it
// (name unconfirmed)
H3_REPLACE_INT(82257E80, group_make_one_body, {
    constexpr uint32_t kMeetsLittle = 0x40, kHasNone = 0x20, kSmallKind = 12, kPlaceBytes = 52, kVeryHeavy = 0x8205894C;
    enum : uint32_t { kIsCapsule = 7, kIsMoved = 12 };         // kinds of shapes
    enum : uint32_t { kIsAlive = 2, kIsFlying = 0x20, kHasOneBody = 0x40 };  // bits of the group
    const uint32_t group = ctx.r3.u32, model = ctx.r4.u32, state = ctx.r5.u32;
    const uint32_t second = ctx.r8.u32 & 0xFF, dead = ctx.r9.u32 & 0xFF, isFixed = ctx.r10.u32 & 0xFF;
    uint32_t meetsAlive = ctx.r6.u32, meetsDead = ctx.r7.u32;
    GuestFrame frame(ctx, base, 416);
    const uint32_t bits = Load32(model);
    // Two bits of the description: it meets only little things, or has no body at all
    if ((bits & kMeetsLittle) != 0)
        meetsAlive = meetsDead = kSmallKind;
    if ((bits & kHasNone) != 0)
    {
        Store8(group + 12, kNone);
        return ctx.r3.u32;
    }
    const uint32_t object = Load32(group + 8), kind = frame.Address(64), feet = frame.Address(68), middle = frame.Address(80);
    const uint32_t place = frame.Address(96), speeds = frame.Address(160), bodyPlace = frame.Address(208);
    Store8(kind, kNone);
    const uint32_t motionKind = ((~uint32_t(Load8(ObjectEntry(ctx, object) + 2)) << 1) & 2) | 5;
    Call(ctx, base, memory_copy, place, kUnturned, kPlaceBytes);

    // Which shape: each description of one has two, for each of the ways to make it
    uint32_t shape;
    const uint32_t isFirstWay = bits & 1;
    if (dead != 0)
        shape = Load32(model + 36) + Load8(state + 26) * 112 + (isFirstWay != 0 ? 32 : 64);
    else if (Load32(model + 44) != 0)
        shape = Load32(model + 48) + (second != 0 ? 96 : 0) + 32;
    else
        shape = Load32(model + 60) + (second != 0 ? 112 : 0) + (isFirstWay != 0 ? 32 : 64);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFour(speeds + i * 16, OneNumber(Real(kZero)));
    Store32(group + 4, (dead == 0 ? Load32(group + 4) | kIsAlive : Load32(group + 4) & ~kIsAlive) | kHasOneBody);
    const auto Flies = [&] { return Load8(state + 2) == 4 || Load8(state + 2) == 5; };
    Store32(group + 4, Flies() ? Load32(group + 4) | kIsFlying : Load32(group + 4) & ~kIsFlying);

    // Where it is
    const uint32_t origin = place + 40;
    if (Flies())
        Copy(origin, state + 8, 12);
    else
    {
        Call(ctx, base, object_get_origin, object, origin);
        if (IsPerson(ctx, object) && True(Call(ctx, base, object_get_scaled_timer_seconds, object, feet)))
            StoreFloat(origin + 8, Real(origin + 8) - Real(feet));
        else
            Call(ctx, base, object_parts_call_140, object, place);
    }
    Call(ctx, base, placed_thing_get_transform, bodyPlace, place);
    const double mass = isFixed != 0 ? Real(kVeryHeavy) : Real(model + 16);

    // The middle of its weight
    Four weight = OneNumber(Real(kZero));
    if (Load32(shape + 12) == kIsCapsule)
        weight = (LoadFour(shape + 32) + LoadFour(shape + 48)) * Real(kHalf);
    else if (Load32(shape + 12) == kIsMoved)
        weight = LoadFour(shape + 32);
    StoreFour(middle, weight);

    // More arguments than there are registers for
    Store32(frame.Address(28), dead != 0 ? meetsDead : meetsAlive);
    Store32(frame.Address(12), motionKind);
    Store8(frame.Address(47), 0);
    Store8(frame.Address(39), 1);
    Store32(frame.Address(20), bodyPlace);
    ctx.f1.f64 = Real(kOne);
    ctx.f2.f64 = dead != 0 ? Real(kOne) : Real(kZero);
    ctx.f3.f64 = Real(kZero);
    ctx.f4.f64 = mass;
    ctx.f5.f64 = Real(kZero);
    ctx.f6.f64 = Real(kZero);
    const uint32_t body = Call(ctx, base, body_make, group, shape, 0u, 0u, middle, 0u, 0u, bodyPlace);
    // If the physics move it, it begins without any speed
    if (Load8(body + 168) != kMovedByGame && Load8(body + 168) != kMovesNever)
        Call(ctx, base, sub_826491D0, body, speeds);
    Call(ctx, base, contacts_add, group, body, kind, 1u, 1u, 1u, 0u);
    Store8(group + 12, 0);
    return ctx.r3.u32;
})

// Makes a body for the physics.
//   In:  r3 its group; r4 its shape; f1 how much its weight counts, f2 and f3 how it bounces and rubs, f4 how heavy it is, f5 and f6 how
//        fast it gets slower; r6 1 if the shape has to stay as it is; r7 the middle of its weight; r10 how hard it is to turn, 3 times 4
//        numbers; on the stack how it moves (+92), its place (+100), and what it meets (+108)
//   Out: r3 = the body
// (name unconfirmed)
H3_REPLACE_INT(822583E8, body_make, {
    constexpr uint32_t kLeastMass = 0x8203AA78, kLeastSpeed = 0x8275DD40, kSmall = 0x82022838;
    constexpr uint32_t kBodyBytes = 512, kBodyMemory = 43, kLoosePart = 12, kLooseGroup = 2050, kHasTree = 27;
    enum : uint32_t { kMachineMoves = 4, kFixed = 3, kPersonal = 5 };
    const uint32_t group = ctx.r3.u32, shape = ctx.r4.u32, middle = ctx.r7.u32, turning = ctx.r10.u32, caller = ctx.r1.u32;
    uint32_t keepsShape = ctx.r6.u32 & 0xFF;
    const double share = ctx.f1.f64, bounces = ctx.f2.f64, rubs = ctx.f3.f64, slower = ctx.f5.f64, turnsSlower = ctx.f6.f64;
    const double mass = Larger(ctx.f4.f64, Real(kLeastMass));
    GuestFrame frame(ctx, base, 464);
    // The description that the library makes a body from {what it meets, +4 the shape, .., +16 the place, +32 the rotation, .., +80 how
    // hard it is to turn, +128 its middle, +144 how heavy .., +172 how fast it may be, +176 how it moves, .., +178 and +179 how exactly it
    // is checked}
    const uint32_t made = frame.Address(80);
    const uint32_t quality = frame.Address(0), massOf = frame.Address(16), speedAt = frame.Address(20), hasMass = frame.Address(24);
    const uint32_t extra = frame.Address(28), rotation = frame.Address(32), box = frame.Address(48), scale = frame.Address(64);
    uint32_t meets = (Load32(group + 8) & 0xFFFF) + 1;  // things with the same number don't meet each other
    Call(ctx, base, sub_82648EC8, made);
    const uint32_t place = Load32(caller + 100);
    Call(ctx, base, havok_quaternion_from_matrix, rotation, place);
    uint32_t layer = Load32(caller + 108);
    const uint32_t object = Load32(group + 8), entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    if (layer == kLoosePart)
        meets = kLooseGroup;
    const Four turned = LoadFour(rotation);
    StoreFour(rotation, turned * Single(Real(kOne) / Single(std::sqrt(Dot4(turned, turned)))));
    Call(ctx, base, collision_depth_get, shape, box, massOf, hasMass, extra);

    const uint32_t bits = Load32(data + 172);
    uint32_t moves = Load32(caller + 92);
    if (((bits >> 20) & 1) != 0 && moves == kMovedByGame)
    {
        // Something that the game moves, but that others may push
        keepsShape = 0;
        moves = kMachineMoves;
        layer = (ShiftBit(uint32_t(Load8(entry + 3))) & 0x40) != 0 ? 24 : 3;
    }
    if (((bits >> 6) & 1) != 0 || (Load32(hasMass) == 0 && moves != kMovesNever))
        moves = kMovedByGame;
    ctx.f1.f64 = Real(massOf);
    Call(ctx, base, object_get_damage_reaction, Load32(group + 8), quality, speedAt, moves, layer);
    const double fastest = Single(Real(speedAt) * share);
    const bool isSlow = ((bits >> 23) & 1) != 0 && moves != kMovedByGame && moves != kMovesNever;
    const uint32_t checks = isSlow ? 3 : Load32(quality);

    CopyFour(made + 128, middle, 1);
    StoreFloat(made + 156, bounces);
    StoreFloat(made + 160, rubs);
    Store32(made + 4, shape);
    CopyFour(made + 80, turning, 3);
    StoreFloat(made + 144, mass);
    Store8(made + 176, moves);
    CopyFour(made + 16, place + 48, 1);
    Store32(made, (meets << 16) | layer);
    CopyFour(made + 32, rotation, 1);
    StoreFloat(made + 148, slower);
    StoreFloat(made + 152, turnsSlower);
    StoreFloat(made + 172, Larger(fastest, Real(kLeastSpeed)));
    Store8(made + 179, checks);
    if (const uint32_t harder = Load8(data + 182))
    {
        // Harder to turn than its shape says
        StoreFour(scale, OneNumber(Single(double(harder) * Real(kSmall))));
        Call(ctx, base, sub_826121D8, made + 80, scale);
    }
    const uint32_t itsEntry = ObjectEntry(ctx, Load32(group + 8));
    const bool isPlayers = (ShiftBit(uint32_t(Load8(itsEntry + 3))) & 1) != 0 && ((Load32(Load32(itsEntry + 12) + 276) >> 2) & 1) != 0;
    Store8(made + 178, isPlayers ? kPersonal : kFixed);
    if (keepsShape == 0 && Load32(Load32(made + 4) + 12) == kHasTree)
        Store32(made + 4, Load32(Load32(made + 4) + 20));  // what is inside is enough
    const uint32_t store = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
    const uint32_t body = Call(ctx, base, havok_memory_allocate, store, kBodyBytes, kBodyMemory);
    Store16(body + 4, kBodyBytes);
    return Call(ctx, base, sub_82649E58, body, made);
})

// May a part of a group make a sound or a mark when it touches another group?
//   In:  r3 the group's handle; r4 the other's, or -1; r6 which part
//   Out: r3 = 1 if yes
// (name unconfirmed)
H3_REPLACE_INT(82259B80, group_touching_counts, {
    const uint32_t handle = ctx.r3.u32, other = ctx.r4.u32, part = ctx.r6.u32;
    if (other == kNone)
        return 0;
    // {.., +56 the materials, 104 bytes each: bits, +4 and +5 the lowest and the highest group that counts, .., +104 the parts, 12 bytes
    // each}
    const uint32_t data = PhysicsData(ctx, Load32(Group(handle) + 8)), otherGroup = Group(other);
    const uint32_t otherEntry = ObjectEntry(ctx, Load32(otherGroup + 8));
    const uint32_t material = Load32(data + 56) + uint32_t(Short(Load32(data + 104) + part * 12 + 8)) * 104;
    if (const int32_t number = Byte(otherGroup + 14))
    {
        if (number < Byte(material + 4) || number > Byte(material + 5))
            return 0;
    }
    return (Load32(material) & ShiftBit(uint32_t(Load8(otherEntry + 3)) + 5)) == 0 ? 1 : 0;  // a kind of object that doesn't count
})

// Copies three directions into the form of the physics: with a fourth number, 0, each.
//   In:  r3 where to put them; r4 the directions
// (name unconfirmed)
H3_REPLACE_INT(8225A3E8, directions_to_physics, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    for (uint32_t i = 0; i < 3; ++i)
        StoreFour(to + i * 16, Vector(from + i * 12));
    return ctx.r3.u32;
})

// How the body that a group hangs on has moved since the last time, as seen from another place.
//   In:  r3 the group's handle
//        r5 a place in the body
//        r6 the other place
//        r7 where to put the body's place, 52 bytes
//        r8 where the place in the body was the last time, which is changed
//        r9 where to put where it is now
//        r10 where to put the difference; on the stack where to put the directions
//   Out: r3 = 1 if there is such a body
// (name unconfirmed)
H3_REPLACE_INT(8225A478, group_get_movement, {
    constexpr uint32_t kPlaceBytes = 52;
    const uint32_t handle = ctx.r3.u32, inBody = ctx.r5.u32, seenFrom = ctx.r6.u32, placeResult = ctx.r7.u32;
    const uint32_t last = ctx.r8.u32, nowResult = ctx.r9.u32, difference = ctx.r10.u32, caller = ctx.r1.u32;
    GuestFrame frame(ctx, base, 272);
    if (handle == kNone)
        return 0;
    const uint32_t group = Group(handle);
    // The group's +12 says which body it hangs on; -1 for none
    const int32_t main = Byte(group + 12);
    if (main < 0 || main >= int32_t(Load32(group + 36)))
        return 0;
    const uint32_t now = frame.Address(0), relative = frame.Address(16), place = frame.Address(80), back = frame.Address(144);
    Call(ctx, base, body_part_get_place, group, uint32_t(main), place);
    // How the body is turned as seen from the other place
    Call(ctx, base, matrix4x3_inverse, place, back);
    Call(ctx, base, matrix4x3_multiply, seenFrom, back, relative);
    Call(ctx, base, matrix4x3_inverse, relative, relative);
    Copy(Load32(caller + 84), relative + 4, 36);
    // And what has changed since the last time
    Call(ctx, base, body_get_speed_at_point, group, uint32_t(main), now, inBody);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(difference + i, Real(now + i) - Real(last + i));
    Copy(nowResult, now, 12);
    Copy(last, now, 12);
    Call(ctx, base, memory_copy, placeResult, place, kPlaceBytes);
    return 1;
})

// Looks for what a line hits first in the world of the physics.
//   In:  r3 the line {where it begins, +12 how far it goes, +24 is changed: how far the nearest hit is}; r4 what counts; r5 where to put
//        the body; r6 where to put more
//   Out: r3 = 1 if it hits something
// (name unconfirmed)
H3_REPLACE_INT(8225BE68, line_hits_world, {
    constexpr uint32_t kNearestType = 0x820405DC;
    const uint32_t line = ctx.r3.u32, filter = ctx.r4.u32, body = ctx.r5.u32, more = ctx.r6.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t nearest = frame.Address(32);  // {functions, +4 how far, +8 the line, +12 and +16 the results, +20 1 if there is a hit}
    const uint32_t input = frame.Address(64);    // {from, +16 to, +32 1 if the filter counts, +36 the filter}
    Store32(input + 36, filter);
    Store32(nearest + 12, body);
    Store32(nearest + 16, more);
    Store32(nearest + 8, line);
    Store32(nearest, kNearestType);
    Store8(input + 32, 1);
    StoreFloat(nearest + 4, Real(kOne));
    for (uint32_t i = 0; i < 12; i += 4)
    {
        StoreFloat(input + i, Real(line + i));
        StoreFloat(input + 16 + i, Real(line + 12 + i) + Real(line + i));
    }
    StoreFloat(input + 12, Real(kZero));
    StoreFloat(input + 28, Real(kZero));
    StoreFloat(line + 24, Real(kLargest));
    Store8(nearest + 20, 0);
    Call(ctx, base, sub_8263D0E8, Load32(kHavokWorld), input, nearest);
    return Load8(nearest + 20);
})

// Looks for what a line hits first among the things that are near a stand-in of the physics; the line is cut off at its box.
//   In:  r3 the stand-in {.., +44 what counts, .., +112 the lowest corner of its box, +128 the highest one}
//        r4 the line, see line_hits_world
//        r5 where to put the body
//   Out: r3 = 1 if it hits something
// (name unconfirmed)
H3_REPLACE_INT(8225BFB0, line_hits_nearby, {
    constexpr uint32_t kNearestType = 0x820405DC;
    const uint32_t near = ctx.r3.u32, line = ctx.r4.u32, body = ctx.r5.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t nearest = frame.Address(32), input = frame.Address(64);  // see line_hits_world
    Store32(nearest + 8, line);
    Store32(nearest + 12, body);
    Store32(nearest, kNearestType);
    StoreFloat(nearest + 4, Real(kOne));
    Store32(nearest + 16, kNone);
    double from[3], to[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        // The line is a place and a way; the physics want both ends
        from[i] = Real(line + i * 4);
        to[i] = Single(Real(line + 12 + i * 4) + from[i]);
    }
    // Nothing hit yet, so as far away as possible
    StoreFloat(line + 24, Real(kLargest));
    Store32(input + 36, Load32(near + 44));
    Store8(nearest + 20, 0);
    Store8(input + 32, 1);
    for (uint32_t i = 0; i < 3; ++i)
    {
        // Both ends are moved into the box, because the stand-in only knows what is in there
        const double lowest = Real(near + 112 + i * 4), highest = Real(near + 128 + i * 4);
        const auto Inside = [&](double value) { return Larger(value, lowest) < highest ? Larger(value, lowest) : highest; };
        StoreFloat(input + i * 4, Inside(from[i]));
        StoreFloat(input + 16 + i * 4, Inside(to[i]));
    }
    StoreFloat(input + 12, Real(kZero));
    StoreFloat(input + 28, Real(kZero));
    Call(ctx, base, sub_8264B6A8, near, input, nearest);
    // Set by the search as soon as it has found something
    return Load8(nearest + 20);
})

// How far a shape reaches from a point, and how thin and how thick it is; shapes that are made of others ask those.
//   In:  r3 the shape {functions, .., +12 its kind, +16 more}
//        f1 the farthest that was found so far
//        r5 its place, 4 times 4 numbers
//        r6 how thin, which is changed
//        r7 how thick, which is changed
//        r8 counts the shapes
//        r9 counts those that have no size
//   Out: f1 = how far it reaches
// (name unconfirmed)
H3_REPLACE_FLOAT(8225C1D8, shape_measure, {
    enum : uint32_t {
        kList = 2, kBall = 3, kTriangle = 5, kBox = 6, kCapsule = 7, kCorners = 8, kMesh = 10, kMoved = 12, kPlaced = 13, kBalls = 16,
        kOtherList = 18, kSizeless = 25, kWithTree = 27, kTurned = 28, kFlat = 30
    };
    const uint32_t shape = ctx.r3.u32, placeAt = ctx.r5.u32, thinAt = ctx.r6.u32, thickAt = ctx.r7.u32, countAt = ctx.r8.u32, others = ctx.r9.u32;
    double farthest = ctx.f1.f64;
    const uint32_t kind = Load32(shape + 12);
    constexpr uint64_t kKnown = 1ull << kList | 1ull << kBall | 1ull << kTriangle | 1ull << kBox | 1ull << kCapsule | 1ull << kCorners |
                                1ull << kMesh | 1ull << kMoved | 1ull << kPlaced | 1ull << kBalls | 1ull << kOtherList | 1ull << kSizeless |
                                1ull << kWithTree | 1ull << kTurned | 1ull << kFlat;
    // The original has no answer for other kinds either
    if (kind > kFlat || ((kKnown >> kind) & 1) == 0)
        return std::nullopt;
    GuestFrame frame(ctx, base, 960);
    const uint32_t place = frame.Address(128);
    CopyFour(place, placeAt, 4);
    const Four origin = LoadFour(place + 48);
    // Asks a shape inside of this one
    const auto Measure = [&](uint32_t inside, uint32_t where) {
        ctx.f1.f64 = farthest;
        Call(ctx, base, shape_measure, inside, 0u, where, thinAt, thickAt, countAt, others);
        return ctx.f1.f64;
    };
    // Keeps the thinnest and the thickest size of all shapes
    const auto NoteSize = [&](double thin, double thick) {
        StoreFloat(thinAt, Smaller(Real(thinAt), thin));
        StoreFloat(thickAt, Larger(Real(thickAt), thick));
    };
    constexpr uint32_t kTwo = 0x820242D8;

    switch (kind)
    {
        // Shapes with one other shape inside
        case kTurned:
            Call(ctx, base, havok_transform_multiply, frame.Address(256), place, shape + 48);
            return Measure(Load32(shape + 20), frame.Address(256));
        case kPlaced:
            Call(ctx, base, havok_transform_multiply, frame.Address(320), place, shape + 32);
            return Measure(Load32(shape + 24), frame.Address(320));
        case kMoved:
        {
            const uint32_t moved = frame.Address(192);
            CopyFour(moved, place, 3);
            StoreFour(moved + 48, origin + LoadFour(shape + 32));
            return Measure(Load32(shape + 24), moved);
        }
        case kWithTree: return Measure(Load32(shape + 20), place);

        case kBalls:  // several balls {.., +16 how many, .., +32 a middle and a radius each}
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(shape + 16)); ++i)
            {
                const uint32_t ball = shape + 32 + i * 16;
                // (The place of the whole shape isn't added here, only the ball's own middle; so it is in the original)
                const double reach = Single(Real(ball + 12) + Length(LoadFour(ball)));
                farthest = Larger(reach, farthest);
                const double size = Single(reach * Real(kTwo));
                NoteSize(size, size);
                Store32(countAt, Load32(countAt) + 1);
            }
            return farthest;

        case kList:
        case kMesh:
        case kOtherList:  // many shapes, with functions to go through them
        {
            enum : uint32_t { kFirst = 8, kNext = 12, kGet = 20 };
            const uint32_t list = shape + 16;
            const auto Function = [&](uint32_t which) { return Load32(Load32(list) + which); };
            uint32_t key = CallIndirect(ctx, base, Function(kFirst), list);
            while (key != kNone)
            {
                const uint32_t inside = CallIndirect(ctx, base, Function(kGet), list, key, frame.Address(384));
                farthest = Larger(Measure(inside, place), farthest);
                key = CallIndirect(ctx, base, Function(kNext), list, key);
            }
            return farthest;
        }

        case kSizeless:
            Store32(others, Load32(others) + 1);
            return Real(kZero);
        default: break;
    }

    // Simple shapes; +16 is the radius of the balls at their corners
    Store32(countAt, Load32(countAt) + 1);
    const double away = Length(origin), radius = Real(shape + 16), two = Real(kTwo);
    const auto Thinnest = [&] {
        const double x = Real(shape + 32), other = Smaller(Real(shape + 36), Real(shape + 40));
        return x > other ? other : x;
    };
    if (kind == kBall)
    {
        NoteSize(radius, Single(radius * two));
        return Single(radius + away);
    }
    if (kind == kTriangle)
    {
        double corner = Real(kZero);
        for (uint32_t i = 0; i < 3; ++i)
            corner = Larger(corner, Single(Length(LoadFour(shape + 32 + i * 16)) + radius));
        const double size = Single(radius * two);
        NoteSize(size, size);
        return Single(away + corner);
    }
    if (kind == kBox)
    {
        const double size = Single(Single(radius + Thinnest()) * two);
        NoteSize(size, size);
        return Single(away + Length(LoadFour(shape + 32)));
    }
    if (kind == kCapsule)
    {
        const double length = Length(LoadFour(shape + 32) - LoadFour(shape + 48)), size = Single(radius * two);
        NoteSize(size, size);
        return Single(Single(std::fma(length, Real(kHalf), away)) + radius);
    }
    if (kind == kCorners)
    {
        // Its box {+32 how far it reaches, +48 its middle}
        const double size = Single(Single(radius + Thinnest()) * two);
        const double reach = Single(Length(LoadFour(shape + 32)) + Length(LoadFour(shape + 48) + origin));
        NoteSize(size, size);
        return reach;
    }
    // Any other shape is asked for its box where nothing is turned or moved
    constexpr uint32_t kGetBox = 24;
    const uint32_t box = frame.Address(32), unturned = frame.Address(64);
    for (uint32_t i = 0; i < 64; i += 4)
        StoreFloat(unturned + i, i == 0 || i == 20 || i == 40 ? Real(kOne) : Real(kZero));
    ctx.f1.f64 = Real(kZero);
    CallMethod(ctx, base, shape, kGetBox, unturned, 0u, box);
    const Four size = LoadFour(box + 16) - LoadFour(box);
    const double largest = Larger(double(size.n[0]), Larger(double(size.n[1]), double(size.n[2])));
    NoteSize(largest, largest);
    return Single(away + largest);
})

// Finds the place on a group's bodies that is nearest to a point.
//   In:  r3 the group's handle
//        r4 the point
//        r5 where to put the place
//        r6 where to put the direction from there
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(8225CB30, group_find_nearest_place, {
    constexpr uint32_t kPointSize = 0x82022838, kFar = 0x820008C0, kCollectorType = 0x820405C4, kRoom = 0x80000008;
    constexpr uint32_t kHitBytes = 48, kSettingsBytes = 20;
    const uint32_t handle = ctx.r3.u32, point = ctx.r4.u32, nearPlace = ctx.r5.u32, direction = ctx.r6.u32;
    GuestFrame frame(ctx, base, 992);
    const uint32_t settings = frame.Address(16), place = frame.Address(48), ball = frame.Address(112), hits = frame.Address(144);
    const uint32_t search = frame.Address(560);
    Copy(settings, Load32(Load32(kHavokWorld) + 104), kSettingsBytes);
    const uint32_t group = Group(handle);
    if ((Load32(group + 4) & kIsReady) == 0)
        return 0;
    // A small ball around the point is compared with each body
    ctx.f1.f64 = Real(kPointSize);
    Call(ctx, base, havok_sphere_new, ball);
    for (uint32_t i = 0; i < 48; i += 4)
        StoreFloat(place + i, i == 0 || i == 20 || i == 40 ? Real(kOne) : Real(kZero));
    StoreFour(place + 48, Vector(point));
    Call(ctx, base, havok_shape_phantom_new, search, ball, place, 0u);
    double nearest = Real(kLargest);
    const uint32_t itsShape = Load32(search + 16);
    // Search as far as one can
    StoreFloat(settings + 4, nearest);
    uint32_t found = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(group + 36)); ++i)
    {
        // Bodies that only the game moves don't count
        if (Load8(BodyOf(group, i) + 168) == kMovedByGame)
            continue;
        // {functions, +4 how far counts, .., +16 the hits, +20 how many, +24 the room for them, .., the first room}
        StoreFloat(hits + 4, Real(kFar));
        Store32(hits, kCollectorType);
        Store32(hits + 24, kRoom);
        Store32(hits + 20, 0);
        Store32(hits + 16, hits + 32);
        // Which function fits these two kinds of shapes?
        const uint32_t target = BodyOf(group, i) + 16, functions = Load32(settings);
        const uint32_t pair = (Load32(itsShape + 12) << 5) + Load32(Load32(target) + 12);
        const uint32_t which = uint32_t(Load8(functions + pair + 404)) + 123;
        CallIndirect(ctx, base, Load32(functions + which * 20), search + 16, target, settings, hits);
        const int32_t count = int32_t(Load32(hits + 20));
        for (int32_t k = 0; k < count; ++k)
        {
            // {the place, .., +16 the direction, +28 how far}
            const uint32_t hit = Load32(hits + 16) + uint32_t(k) * kHitBytes;
            if (!(Real(hit + 28) < nearest))
                continue;
            nearest = Real(hit + 28);
            found = 1;
            for (uint32_t n = 0; n < 12; n += 4)
            {
                StoreFloat(nearPlace + n, Real(hit + n));
                StoreFloat(direction + n, Real(hit + 16 + n));
            }
        }
        Call(ctx, base, list_48_destroy, hits);
    }
    // Take the ball away again
    Call(ctx, base, sub_8264AD00, search);
    return found;
})
