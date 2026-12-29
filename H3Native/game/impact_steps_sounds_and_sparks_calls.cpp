// What is seen and heard while two things touch: an impact is the record of such a contact. One function follows it from tick to tick (where is it,
// how fast do both move against each other), and the other one makes the sounds, sparks and dust for it.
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

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820F6D30, effect_new_data_initialize);
H3_GAME_FUNCTION(820F6DD8, effect_make);
H3_GAME_FUNCTION(820F8248, node_rotation_from_direction);
H3_GAME_FUNCTION(82109290, objects_get_blow);
H3_GAME_FUNCTION(82113B00, object_pair_find_parts);
H3_GAME_FUNCTION(82113D78, ai_point_near_or_facing);
H3_GAME_FUNCTION(82113E10, physics_part_get_point_velocity);
H3_GAME_FUNCTION(82113F00, body_get_speed_at_point);
H3_GAME_FUNCTION(82113FD8, impact_choose_way_of_touching);
H3_GAME_FUNCTION(821145A8, impact_show);
H3_GAME_FUNCTION(821153F8, point_lift_out_of_ground);
H3_GAME_FUNCTION(821154A8, biped_has_contacts);
H3_GAME_FUNCTION(821154F8, object_pair_make_effect);
H3_GAME_FUNCTION(82115880, constraint_update_points);
H3_GAME_FUNCTION(821FDA88, sound_begin);
H3_GAME_FUNCTION(821FE518, looping_sound_entry_new);
H3_GAME_FUNCTION(82234268, effect_start_on_object_with_strength);
H3_GAME_FUNCTION(8223B1E0, source_points_update);
H3_GAME_FUNCTION(822494B0, impact_lose_contact);
H3_GAME_FUNCTION(82249718, contact_group_measure);
H3_GAME_FUNCTION(82249D40, object_touches_other);
H3_GAME_FUNCTION(82249EE0, effect_links_stop);
H3_GAME_FUNCTION(822879A8, sound_effect_find);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    using namespace h3::native::cseries::vectors;
    // a.x * b.x + a.y * b.y + a.z * b.z, in the order in which the original adds them up here
    double Dot(const Vector& a, const Vector& b) { return Single(a.x * b.x + Single(a.z * b.z + Single(a.y * b.y))); }
    Vector Minus(const Vector& a, const Vector& b) { return {Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)}; }

    // Finds the body of an object in the physics: from the object's data, or from the object
    constexpr uint32_t kPartSize = 72, kContactSize = 68;
    uint32_t BodyOfData(uint32_t data)
    {
        constexpr uint32_t kBodySize = 144;
        return Load32(Load32(kPhysicsBodies) + 68) + (Load32(data + 160) & 0xFFFF) * kBodySize;
    }
    uint32_t BodyOf(const PPCContext& ctx, uint32_t object) { return BodyOfData(Data(ctx, object)); }
    // Goes through everything that touches an object, until the function gives true. The cursor is {+0 all of them?, +4 object, +8 part, +10 number}
    template <typename Function>
    void ForEachContact(PPCContext& ctx, uint8_t* base, uint32_t cursor, uint32_t object, Function&& function)
    {
        Store16(cursor + 8, 0);
        Store8(cursor, 0);
        Store32(cursor + 4, object);
        Store16(cursor + 10, 0xFFFF);
        for (;;)
        {
            Call(ctx, base, object_contact_iterator_next, cursor);
            if (!True(Call(ctx, base, object_contact_iterator_is_valid, cursor)))
                return;
            const uint32_t parts = Load32(BodyOf(ctx, Load32(cursor + 4)) + 32) + uint32_t(Short(cursor + 8)) * kPartSize;
            if (function(Load32(parts) + uint32_t(Short(cursor + 10)) * kContactSize))
                return;
        }
    }
}

// Follows an impact for one tick: works out again where both things touch, how fast they move against each other, and in which way (hitting,
// sliding, rolling).
//   In:  r3 the impact {.., +12 how many contacts (u16), +17 what kind of thing touches (s8), .., +44 object, +48 the other one, .., +84 how strong
//        it was, +88 speed, +100 direction in which it slides, +112 the way out of the surface, +124 the place, +136 and +148 the place as both
//        objects see it, +160 largest speed of the middle, +164 for how long (s8), .., +176 what holds it, or 0xFFFF}; r4 its handle
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821134B0, impact_update, {
    constexpr uint32_t kUp = 0x8203AAE4;
    const uint32_t impact = ctx.r3.u32, handle = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t body = BodyOf(ctx, Load32(impact + 44)), firstPartAt = frame.Address(0), secondPartAt = frame.Address(4);
    Call(ctx, base, object_pair_find_parts, impact, handle, firstPartAt, secondPartAt);
    const uint32_t firstPart = Load32(firstPartAt), secondPart = Load32(secondPartAt), place = impact + 124, out = impact + 112;
    const auto Show = [&] {
        Call(ctx, base, impact_choose_way_of_touching, impact, handle, firstPart, secondPart);
        Call(ctx, base, impact_show, impact, handle, firstPart, secondPart);
        return ctx.r3.u32;
    };
    // Such things need none of this
    if (Load8(impact + 17) != 255)
        return Show();

    // Where is the place now? In the middle between where the one object and the other one see it
    const uint32_t matrix = frame.Address(96), speedAt = frame.Address(24), otherSpeedAt = frame.Address(40), newPlace = frame.Address(72);
    Call(ctx, base, body_part_get_place, body, firstPart, matrix);
    Call(ctx, base, matrix4x3_transform_point, matrix, impact + 136, place);
    const uint32_t other = Load32(impact + 48);
    if (other != kNone)
    {
        Call(ctx, base, body_part_get_place, BodyOf(ctx, other), secondPart, matrix);
        Call(ctx, base, matrix4x3_transform_point, matrix, impact + 148, speedAt);
        const Vector now = ReadVector(place), way = Minus(ReadVector(speedAt), now);
        const double half = Real(kHalf);
        WriteVector(place, {Single(way.x * half + now.x), Single(way.y * half + now.y), Single(way.z * half + now.z)});
    }
    const double zero = Real(kZero);
    StoreFloat(impact + 88, zero);
    StoreFloat(impact + 84, zero);
    if (Load16(impact + 176) == 0xFFFF)
    {
        // Looks at its contacts again: one that is still near the place can bring it up to date, and the others are no longer part of it
        bool isDone = false;
        ForEachContact(ctx, base, frame.Address(8), Load32(body + 8), [&](uint32_t contact) {
            // Another impact's contact
            if (Load32(contact + 4) != handle)
                return false;
            const uint32_t normal = contact + 36, at = contact + 24;
            if (!True(Call(ctx, base, ai_point_near_or_facing, place, out, at, normal, firstPartAt)))
            {
                Call(ctx, base, impact_lose_contact, impact, handle, 0u);
                Store32(contact + 4, kNone);
                return false;
            }
            if (isDone)
                return false;
            const auto Part = [&](uint32_t which) { return uint32_t(int32_t(int8_t(Load8(contact + which)))); };
            Call(ctx, base, physics_part_get_point_velocity, body, Part(65), speedAt, at);
            if (Part(66) != kNone && Load32(contact + 20) != kNone)
            {
                Call(ctx, base, physics_part_get_point_velocity, BodyOf(ctx, Load32(contact + 20)), Part(66), otherSpeedAt, at);
                WriteVector(speedAt, Minus(ReadVector(speedAt), ReadVector(otherSpeedAt)));
            }
            // Only while both move toward each other
            if (!(Dot(ReadVector(normal), ReadVector(speedAt)) < zero))
                return false;
            const uint32_t newOut = frame.Address(56);
            Call(ctx, base, objects_get_blow, body, Part(65), Load32(contact + 20), Part(66), secondPartAt, newPlace, newOut);
            if (const double strength = Real(secondPartAt); strength > Real(impact + 84))
            {
                StoreFloat(impact + 84, strength);
                Copy(out, newOut, 12);
                Copy(place, newPlace, 12);
                Call(ctx, base, constraint_update_points, impact, place, firstPart, secondPart);
                isDone = true;
            }
            return false;
        });
    }
    // It has lost its last contact
    if (Load16(impact + 12) == 0)
        return ctx.r3.u32;
    if (Load16(impact + 176) == 0xFFFF)
    {
        // How fast one slides over the other: their speed without the part that goes into the surface
        Call(ctx, base, body_get_speed_at_point, body, firstPart, speedAt, place);
        Vector speed;
        if (const uint32_t second = Load32(impact + 48); second != kNone)
        {
            Call(ctx, base, body_get_speed_at_point, BodyOf(ctx, second), secondPart, newPlace, place);
            speed = Minus(ReadVector(speedAt), ReadVector(newPlace));
        }
        else
            speed = ReadVector(speedAt);
        const Vector normal = ReadVector(out);
        const double into = Dot(normal, speed);
        const uint32_t slides = impact + 100;
        WriteVector(slides, Minus(speed, {Single(normal.x * into), Single(normal.y * into), Single(normal.z * into)}));
        Call(ctx, base, vector3d_normalize, slides);
        const double length = ctx.f1.f64;
        StoreFloat(impact + 88, length);
        if (length == zero)
            Copy(slides, kUp, 12);
    }

    // The largest speed of both middles in the last ticks
    const auto PartSpeed = [](uint32_t of, uint32_t part) { return ReadVector(Load32(of + 32) + part * kPartSize + 40); };
    Vector speed = PartSpeed(body, firstPart);
    if (const uint32_t second = Load32(impact + 48); second != kNone)
        speed = Minus(speed, PartSpeed(BodyOf(ctx, second), secondPart));
    const double square = Dot(speed, speed);
    constexpr int32_t kForgets = 3;
    // After three ticks the old largest one doesn't count any more
    if (int8_t(Load8(impact + 164)) >= kForgets)
    {
        StoreFloat(impact + 160, zero);
        Store8(impact + 164, 0);
    }
    if (square > Real(impact + 160))
    {
        StoreFloat(impact + 160, square);
        Store8(impact + 164, 0);
    }
    Store8(impact + 164, Load8(impact + 164) + 1);
    return Show();
})

// Makes what is seen and heard of an impact: a blow gives one sound and a few sparks, but sliding and rolling give sounds and dust that go on as
// long as it does. All of them follow the place, and get louder and stronger with the speed.
//   In:  r3 the impact {.., +16 the way in which they touch (s8: 1 rests, 2 hits or rolls, 3 slides), .., +25 it is new, +32 how strong, +36 to +40
//        ticks since something happened and what was then, .., +56 and +64 sounds, +72 to +80 effects}; r4 its handle; r5 which part of the object;
//        r6 which part of the other one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821145A8, impact_show, {
    constexpr uint32_t kUp = 0x8203AAE4, kSoundSize = 28;
    constexpr uint32_t kAreShown = 0x8275DD37;  // whether impacts are shown at all
    constexpr uint32_t kQuarter = 0x82033BC0, kLeastSeconds = 0x82022518, kMinusOne = 0x82032938;
    enum : int32_t { kRests = 1, kRolls = 2, kSlides = 3 };  // names unconfirmed
    const uint32_t impact = ctx.r3.u32, handle = ctx.r4.u32, firstPart = ctx.r5.u32, secondPart = ctx.r6.u32, place = impact + 124;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 704);
    const uint32_t lifted = frame.Address(96), up = frame.Address(80), data = Data(ctx, Load32(impact + 44));
    Copy(lifted, place, 12);
    Copy(up, kUp, 12);

    // On the ground of the level: the plane of that surface, so that no spark goes through it
    uint32_t plane = 0;
    if (Load16(impact + 12) != 0 && Load32(impact + 48) == kNone)
        ForEachContact(ctx, base, frame.Address(48), Load32(impact + 44), [&](uint32_t contact) {
            constexpr uint32_t kWhich = 0xE0000000, kOfLevel = 0x20000000;  // what kind of surface its number means
            const uint32_t surface = Load32(contact);
            if (Load32(contact + 4) != handle || Load8(contact + 67) == 255 || surface == kNone || (surface & kWhich) != kOfLevel)
                return false;
            const uint32_t bsp = uint32_t(int32_t(int8_t(Load8(contact + 67))));
            const uint32_t structure = Load32(kStructureTable + (TlsSlot(ctx, tls::kThreadIndex) * 64 + bsp) * 4);
            const uint32_t number = Load16(Load32(structure + 64) + (surface & 0xFFFF) * 12), from = Load32(structure + 16) + (number & 0x7FFF) * 16;
            plane = frame.Address(384);
            if ((number & 0x8000) != 0)  // seen from the other side
                for (uint32_t i = 0; i < 4; ++i)
                    StoreFloat(plane + i * 4, -Real(from + i * 4));
            else
                Copy(plane, from, 16);
            return true;
        });
    Call(ctx, base, point_lift_out_of_ground, lifted, up);

    // Three places for the effects, each one {name, where, in which direction}
    const uint32_t places = frame.Address(176), room = frame.Address(40);
    Copy(places, lifted, 12);
    Copy(places + 12, impact + 112, 12);
    Store32(places + 24, 274);
    Copy(places + 28, lifted, 12);
    Copy(places + 40, up, 12);
    Store32(places + 52, 168);
    Copy(places + 56, lifted, 12);
    Copy(places + 68, kUp, 12);
    Store32(places + 80, 187);
    Call(ctx, base, cluster_reference_from_point, room, lifted);
    if (Load8(room) == 255)
        Store32(room, Load32(data + 28));  // not in a room: takes that of the object
    const uint32_t roomNumber = Load32(room);

    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    const auto Unit = [&](uint32_t at) {
        const double value = Real(at);
        return value > zero ? (value < one ? value : one) : zero;
    };
    const auto Way = [&](uint32_t at) { return int32_t(int8_t(Load8(impact + at))); };
    const auto Moves = [](int32_t way) { return way == kRolls || way == kSlides; };
    // found: two sounds and more, then three effects
    const uint32_t matrix = frame.Address(112), found = frame.Address(48), scratch = frame.Address(32);
    const auto Seconds = [&](uint32_t at) { return Single(Single(double(Way(at))) * Real(TlsSlot(ctx, kGameTime) + 8)); };
    const auto HasSome = [&] { return True(Call(ctx, base, biped_has_contacts, impact)); };
    const auto FindWhat = [&](uint32_t way) {
        Call(ctx, base, object_pair_make_effect, impact, place, uint32_t(Load16(impact + 52)), uint32_t(Load16(impact + 54)), way, found);
    };
    uint32_t blow = kNone, secondBlow = kNone;  // effects that begin now and end by themselves

    // A new one is not worth a blow while it slides already, or rolls
    const auto IsBlow = [&] {
        if (Load8(impact + 25) == 0 || Load8(kAreShown) == 0 || Way(36) <= 2)
            return false;
        const int32_t before = Way(37);
        return !Moves(before) || (before == kRolls && (Real(impact + 96) < half || Real(impact + 32) > Real(kQuarter)));
    };
    const auto StartBlow = [&] {
        const double strength = Unit(impact + 32);
        Copy(matrix, place, 12);
        Store32(impact + 20, Load32(TlsSlot(ctx, kGameTime) + 12));
        Call(ctx, base, node_rotation_from_direction, matrix, impact + 100);
        Store32(matrix + 40, Load32(data + 28));
        Copy(matrix + 28, kZeroVector, 12);
        FindWhat(0);
        const uint32_t record = frame.Address(272);
        for (uint32_t i = 0; i < 3; ++i)
        {
            const uint32_t sound = Load32(found + i * 4);
            if (sound == kNone)
                continue;
            Store32(record + 96, 0);
            Store8(record + 2, 0);
            Store16(record, 0);
            Call(ctx, base, memory_copy, record + 12, matrix, 44u);
            StoreFloat(record + 4, strength);
            Store8(record + 3, 17);
            Store32(record + 8, 0);
            Store32(record + 80, kNone);
            Store32(record + 76, Call(ctx, base, sound_effect_find, kNone));
            Store32(record + 88, 0);
            Store32(record + 84, 0);
            Store32(record + 92, 0);
            Call(ctx, base, sound_begin, sound, record);
        }
        if (Load16(impact + 176) == 0xFFFF)
            for (uint32_t i = 0; i < 3; ++i)
            {
                const uint32_t effect = Load32(found + 12 + i * 4), start = frame.Address(400);
                if (effect == kNone)
                    continue;
                Store32(start, 0);
                Call(ctx, base, effect_new_data_initialize, start);
                StoreFloat(start + 76, strength);
                StoreFloat(start + 80, strength);
                Store32(start, 0);
                Store32(start + 4, effect);
                Store32(start + 44, 3);
                Store32(start + 40, places);
                Store32(start + 108, plane);
                Store32(start + 100, roomNumber);
                Store32(start + 8, kNone);
                if (const uint32_t made = Call(ctx, base, effect_make, start); made != kNone)
                    (i == 0 ? blow : secondBlow) = made;
            }
        StoreFloat(impact + 172, strength);
        Store8(impact + 36, 0);
        Store8(impact + 24, 0);
        Store32(impact + 168, Load32(TlsSlot(ctx, kGameTime) + 12));
    };

    // What goes on as long as they slide or roll
    const auto MarkSound = [&](uint32_t sound) {
        constexpr uint32_t kIsSliding = 16;
        const uint32_t entry = TlsElement(ctx, tls::kLoopingSounds, sound, kSoundSize), bits = Load16(entry + 4);
        Store16(entry + 4, Load8(impact + 16) == kRolls ? bits & ~uint32_t(kIsSliding) : bits | kIsSliding);
    };
    const auto UpdateMoving = [&] {
        const int32_t way = Way(16), before = Way(37);
        if (way == kRests)
        {
            if (Seconds(38) > half && HasSome())
            {
                Call(ctx, base, effect_links_stop, impact, 1u, 1u);
                Store8(impact + 37, 0xFF);
                return;
            }
        }
        // It changes only if it stays like this for a moment
        if (!Moves(way) || Way(165) <= 2 || way == before || !(Seconds(38) > half))
            return;
        if (way != Way(39))
        {
            Store8(impact + 40, 0);
            Store8(impact + 39, uint32_t(way));
        }
        bool keepsSounds = false;
        if (Seconds(40) > Real(kLeastSeconds) || !HasSome())
        {
            if (HasSome())
            {
                keepsSounds = Moves(before);  // rolling to sliding, or back: the sounds go on
                Call(ctx, base, effect_links_stop, impact, 1u, keepsSounds ? 0u : 1u);
            }
            Store8(impact + 37, 0xFF);
        }
        if (Load8(kAreShown) == 0 || (HasSome() && !keepsSounds))
            return;

        // Who makes the sounds, and who the dust?
        const bool hasSounds = Way(17) == -1 || Load8(impact + 18) != 0;
        const bool hasEffects = (Way(17) == -1 || Load8(impact + 18) == 0) && Load16(impact + 176) == 0xFFFF;
        const double strength = Unit(impact + (way == kSlides ? 92 : 96));
        FindWhat(uint32_t(way));
        if (hasSounds)
            for (uint32_t i = 0; i < 2; ++i)
            {
                const uint32_t slot = impact + 56 + i * 8, sound = Load32(found + i * 4);
                if (keepsSounds)
                {
                    if (Load32(slot) != kNone)
                        MarkSound(Load32(slot));
                    continue;
                }
                if (sound == kNone || (Load32(impact + 4) == 1 && True(Call(ctx, base, object_touches_other, impact, handle, sound))))
                    continue;
                const uint32_t made = Call(ctx, base, looping_sound_entry_new, sound, handle);
                Store32(slot, made);
                if (made == kNone)
                    continue;
                Store32(slot + 4, sound);
                MarkSound(made);
            }
        if (hasEffects)
        {
            constexpr uint32_t kSources[3] = {12, 20, 16};
            for (uint32_t i = 0; i < 3; ++i)
            {
                const uint32_t effect = Load32(found + kSources[i]);
                if (effect == kNone)
                    continue;
                Store32(scratch, effect);
                Store32(frame.Address(12), 0);  // the last value goes on the stack
                ctx.f1.f64 = strength;
                Store32(impact + 72 + i * 4, Call(ctx, base, effect_start_on_object_with_strength, Load32(scratch), 0u, Load32(impact + 44),
                    0u, 3u, places, plane, room));
            }
        }
        if (HasSome())
        {
            Store8(impact + 38, 0);
            Store8(impact + 37, Load8(impact + 16));
        }
    };
    if (IsBlow())
        StartBlow();
    else
        UpdateMoving();

    for (const uint32_t at : {40u, 36u, 38u})
        Store8(impact + at, uint32_t(std::min(Way(at) + 1, 126)));
    const auto HasEffect = [&] {
        for (uint32_t i = 0; i < 3; ++i)
            if (Load32(impact + 72 + i * 4) != kNone)
                return true;
        return blow != kNone || secondBlow != kNone;
    };
    if (HasEffect())
    {
        // Moves the effects along {how large, forward, left, up, where}
        const double blowStrength = Unit(impact + 32), strength = Unit(impact + (Load8(impact + 37) == kSlides ? 92 : 96));
        const uint32_t speedAt = found, left = matrix + 16;
        Store8(frame.Address(23), 0);  // these three values go on the stack
        Store32(frame.Address(12), frame.Address(36));
        Store32(frame.Address(4), scratch);
        // Its body is found through the place that the object's data had at the beginning, even if an effect has moved the data since
        const uint32_t body = BodyOfData(data);
        Call(ctx, base, contact_group_measure, impact, handle, firstPart, secondPart, matrix + 40, matrix + 28, matrix + 4, left);
        const double minusOne = Real(kMinusOne);
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(left + i * 4, Single(Real(left + i * 4) * minusOne));

        // How fast it moves, compared to the other one. Some bodies don't move at all
        constexpr uint32_t kFixed = 7;
        const uint32_t part = Load32(Load32(body + 32) + firstPart * kPartSize + 64);
        Copy(speedAt, Load8(part + 168) == kFixed ? uint32_t(kZeroVector) : part + 384, 12);
        if (const uint32_t other = Load32(impact + 48); Load16(impact + 12) != 0 && other != kNone)
        {
            Call(ctx, base, physics_body_part_get_velocity, BodyOf(ctx, other), secondPart, up);
            WriteVector(speedAt, Minus(ReadVector(speedAt), ReadVector(up)));
        }
        const auto Move = [&](uint32_t effect, double first, double second) {
            ctx.f1.f64 = first;
            ctx.f2.f64 = second;
            return True(Call(ctx, base, source_points_update, effect, 0u, 0u, matrix, speedAt, scratch, plane));
        };
        for (uint32_t i = 0; i < 3; ++i)
            if (const uint32_t slot = impact + 72 + i * 4; Load32(slot) != kNone && !Move(Load32(slot), strength, zero))
                Store32(slot, kNone);
        for (const uint32_t effect : {blow, secondBlow})
            if (effect != kNone)
                Move(effect, blowStrength, blowStrength);
    }
    Store8(impact + 25, 0);
    return ctx.r3.u32;
})
