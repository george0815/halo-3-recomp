// Functions for who gets the points when a player dies, what the physics engine Havok knows about objects, how much a multiplayer map may
// hold of a thing, texts with parts to fill in, and blocks of memory that change their size.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_statistics_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_matches.h"
#include "types/variables_objects.h"

#include <cstdint>
#include <cstring>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(82099D70, unit_get_aiming_object);
H3_GAME_FUNCTION(8209A2C8, object_find_seat_value);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209BC18, bsp3d_find_leaf);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209F390, collision_search_wants_object);
H3_GAME_FUNCTION(8209F668, object_get_collision_model_info);
H3_GAME_FUNCTION(8209F8F0, mapped_bytes_set);
H3_GAME_FUNCTION(8209F9D0, model_section_iterator_next);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820C7F60, object_or_parent_is_hidden);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820E8F68, body_part_set_speed);
H3_GAME_FUNCTION(820EB078, body_part_push);
H3_GAME_FUNCTION(82103258, placed_thing_get_transform);
H3_GAME_FUNCTION(82104E40, havok_body_get_index);
H3_GAME_FUNCTION(821159A0, body_count_impacts);
H3_GAME_FUNCTION(82144000, game_asin);  // asin
H3_GAME_FUNCTION(821BC038, geometry_add);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821D2878, map_variant_placement_to_scenario);
H3_GAME_FUNCTION(821D53B8, scenario_get_multiplayer_settings);
H3_GAME_FUNCTION(82244F60, statistics_count_kill);
H3_GAME_FUNCTION(82245168, statistics_add_kill_event);
H3_GAME_FUNCTION(8224F198, message_write_value_of_name);
H3_GAME_FUNCTION(82250980, physics_body_set_note_1);
H3_GAME_FUNCTION(82250AC0, physics_body_set_note_2);
H3_GAME_FUNCTION(8225E550, memory_region_contains);
H3_GAME_FUNCTION(82274638, map_variant_count_objects_of_kind);
H3_GAME_FUNCTION(82274A18, map_count_things_of_kind);
H3_GAME_FUNCTION(82275A98, player_was_killed);
H3_GAME_FUNCTION(82285DD0, heap_allocate);
H3_GAME_FUNCTION(82286040, offset_list_unlink);
H3_GAME_FUNCTION(8228A8F0, object_tree_contains_place);
H3_GAME_FUNCTION(82295D08, camera_track_evaluate);
H3_GAME_FUNCTION(82295FA8, camera_track_find_angle);
H3_GAME_FUNCTION(8229B5E8, points_add_to_player);
H3_GAME_FUNCTION(8229BFD8, points_player_has_killed);
H3_GAME_FUNCTION(8229C318, points_player_has_died);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258F570, game_wcschr);  // wcschr
H3_GAME_FUNCTION(8260A298, havok_memory_allocate);
H3_GAME_FUNCTION(82623088, havok_sphere_new);
PPC_EXTERN_FUNC(sub_8263BC28);
PPC_EXTERN_FUNC(sub_8263BCE0);
H3_GAME_FUNCTION(8263E6F0, havok_world_add_phantom);
H3_GAME_FUNCTION(826439D8, physics_world_add_joint);
PPC_EXTERN_FUNC(sub_82649180);
H3_GAME_FUNCTION(8264ACA0, havok_shape_phantom_new);
PPC_EXTERN_FUNC(sub_8264C2E0);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    using h3::native::Whole;
    namespace statistics = h3::native::game::statistics;  // the numbers that are kept of a match
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kPlayerSize = 880;
    constexpr uint32_t kUnitTypes = 4099, kVehicle = 2;  // one bit for each type of object: characters, vehicles and giants
    constexpr uint32_t kBodySize = 144;

    // slot 100: the present round of a multiplayer game
    // Is an object one of some types?
    bool IsType(const PPCContext& ctx, uint32_t object, uint32_t types)
    {
        return ((1u << (Load8(ObjectEntry(ctx, object) + 3) & 31)) & types) != 0;
    }

    // Takes memory for one of Havok's things. Its size is noted in it
    uint32_t NewForHavok(PPCContext& ctx, uint8_t* base, uint32_t size, uint32_t mark)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        const uint32_t thing = Call(ctx, base, havok_memory_allocate, memory, size, mark);
        Store16(thing + 4, size);
        return thing;
    }

    // One user less of one of Havok's things {functions, +4 (2 bytes) size, +6 (2 bytes) how many users}; the last one deletes it.
    // Gives what is in r3 afterwards
    uint32_t Release(PPCContext& ctx, uint8_t* base, uint32_t thing, uint32_t result)
    {
        if (Load16(thing + 4) == 0)
            return result;
        const uint32_t count = Load16(thing + 6) - 1u;
        Store16(thing + 6, count);
        if (uint16_t(count) != 0)
            return result;
        const uint32_t stays = Call(ctx, base, memory_region_contains, thing);  // things in this part of the memory are never deleted
        if (!True(stays))
            return CallMethod(ctx, base, thing, 0, 1u);
        Store16(thing + 6, 1);
        return stays;
    }


    namespace actions = h3::native::actions;  // what units do, with the game's own names
}

// A soft step from 0 to 1: slow at both ends, fast in the middle (half a wave of a cosine).
//   In:  f1 how far, 0 to 1
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(82242A50, curve_cosine, {
    constexpr uint32_t kPi = 0x82024F00;  // 3.1415927
    GuestFrame frame(ctx, base, 48);
    // Anything that isn't above the lower end (also "not a number") counts as the lower end
    const auto ToUnit = [](double x) { return x > Real(kZero) ? (x < Real(kOne) ? x : Real(kOne)) : Real(kZero); };
    ctx.f1.f64 = Single(ToUnit(ctx.f1.f64) * Real(kPi));
    Call(ctx, base, math_cosine);  // cosine
    ppc::FlushModeOff flushModeOff(ctx);
    return ToUnit(-Single(Single(ctx.f1.f64) * Real(kHalf) - Real(kHalf)));
})

// Does an object touch another one?
//   In:  r3 a record with the object {.., +44 object}; r4 a contact that doesn't count; r5 the other object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82249D40, object_touches_other, {
    constexpr uint32_t kListSize = 136;  // slot {.., +4 the contacts, ..}
    constexpr uint32_t kContactSize = 180;   // slot {.., +60 one object, .., +68 the other, ..}
    const uint32_t ignored = ctx.r4.u32, other = ctx.r5.u32;
    const uint32_t body = Element(Load32(kPhysicsBodies), Load32(Data(ctx, Load32(ctx.r3.u32 + 44)) + 160), kBodySize);
    GuestFrame frame(ctx, base, 48);
    const int32_t count = int32_t(Call(ctx, base, body_count_impacts, body));
    if (count <= 0)
        return 0;
    uint32_t touches = 0;
    const uint32_t contacts = TlsElement(ctx, tls::kImpactLists, Load32(body + 16), kListSize) + 4;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t handle = Load32(contacts + uint32_t(i) * 4);
        if (handle == ignored)
            continue;
        const uint32_t contact = TlsElement(ctx, tls::kImpacts, handle, kContactSize);
        if (Load32(contact + 60) == other || Load32(contact + 68) == other)
            touches = 1;
    }
    return touches;
})

// Copies a text, and fills in its parts of the form "#name" (small letters and _).
//   In:  r3 for whom the text is: a player, a user or a part of a menu; r4 the text; r5 the values that the names stand for, or 0;
//        r6 the size of the space, in characters; r7 the space
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8224EF98, text_fill_in_parts, {
    const uint32_t reader = ctx.r3.u32, values = ctx.r5.u32;
    uint32_t text = ctx.r4.u32, to = ctx.r7.u32;
    int32_t room = int32_t(ctx.r6.u32) - 1;
    GuestFrame frame(ctx, base, 64);
    // Copies up to `count` characters and the one after them, or until the 0 at the end
    const auto CopyText = [&](int32_t count) {
        for (int32_t i = 0; i <= count; ++i)
        {
            const uint32_t letter = Load16(text + uint32_t(i) * 2);
            Store16(to + uint32_t(i) * 2, letter);
            if (letter == 0)
                return;
        }
    };
    const auto Advance = [&](uint32_t count) {
        room -= int32_t(count);
        to += count * 2;
    };
    for (;;)
    {
        const uint32_t part = Call(ctx, base, game_wcschr, text, uint32_t('#'));
        if (part == 0)
        {
            // The rest has no more parts
            const uint32_t length = Call(ctx, base, ustrlen, text);
            CopyText(int32_t(length) > room ? room : int32_t(length));
            Advance(length);
            Store16(to, 0);
            return length;
        }
        // The name of the part: small letters and "_"
        uint32_t end = part + 2;
        for (uint32_t letter = Load16(end); (letter >= 'a' && letter <= 'z') || letter == '_'; letter = Load16(end))
            end += 2;
        int32_t before = int32_t(part - text) >> 1;
        if (before > room)
            before = room;
        CopyText(before);
        Advance(uint32_t(before));
        const uint32_t letters = uint32_t(int32_t(end - part) >> 1);
        const uint32_t written = Call(ctx, base, message_write_value_of_name, reader, part, letters, values, to, uint32_t(room));
        Advance(written);
        // Nobody knows this part: it is left out, together with the letter behind it
        text = written != 0 ? end : end + 2;
    }
})

// Makes an object's bodies move by themselves: they leave the groups that they were in, and get what limits their movement.
//   In:  r3 the object's part in the physics {.., +4 settings, +8 object, .., +32 bodies (72 bytes each), +36 how many, .., +116 links
//        between them (12 bytes each), +120 how many, .., +132 and +136 two more things in the world}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82251F00, physics_object_set_moving, {
    constexpr uint32_t kFunctions = 0x82040458;     // of what limits a body's movement
    constexpr uint32_t kIsNew = 1, kHasOwnGravity = 0x100, kIsMoving = 8, kDriven = 6, kFixed = 7;  // settings; two ways to move
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 160);
    uint32_t result = part;
    for (const uint32_t at : {136u, 132u})
        if (const uint32_t thing = Load32(part + at); thing != 0)
            result = Call(ctx, base, havok_world_add_phantom, Load32(kHavokWorld), thing);
    const uint32_t object = Data(ctx, Load32(part + 8));

    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(part + 36)); ++i)
    {
        const uint32_t body = Load32(Load32(part + 32) + i * 72 + 64), way = Load8(body + 168);
        const bool isFree = way != kFixed && way != kDriven;
        if (way != kFixed)
            Call(ctx, base, sub_8263BC28, body, Load32(kPhysicsListener));
        if ((Load32(part + 4) & kIsNew) != 0 && isFree)
        {
            const uint32_t group = Load32(kPhysicsListener);
            Call(ctx, base, sub_8263BCE0, body, group != 0 ? group + 4 : 0u);
            Store16(body + 106, 3);
        }
        Call(ctx, base, body_part_set_speed, part, i, object + 120);  // speed
        Call(ctx, base, body_part_push, part, i, object + 132);  // turning
        result = Call(ctx, base, geometry_add, body, Load32(object + 172) >> 9 & 1);
        if (!isFree)
            continue;

        const uint32_t limits = NewForHavok(ctx, base, 128, 41);
        const uint32_t handle = Load32(part + 8);
        Call(ctx, base, sub_8264C2E0, limits);
        Store32(limits + 112, handle);
        Store32(limits, kFunctions);
        Store32(limits + 116, Call(ctx, base, havok_body_get_index, body));
        if ((Load32(part + 4) & kHasOwnGravity) != 0)
        {
            // The object's model has numbers that change the limits: {.., +8 for the first two, +12 for the others}
            const uint32_t numbers = TagData(Load32(TagData(Load32(TagData(Load32(object)) + 64)) + 60));
            if (Real(numbers + 8) != Real(kOne) || Real(numbers + 12) != Real(kOne))
            {
                ppc::FlushModeOff flushModeOff(ctx);
                for (uint32_t k = 0; k < 4; ++k)
                    StoreFloat(limits + 84 + k * 4, Single(Real(limits + 84 + k * 4) * Real(numbers + (k < 2 ? 8 : 12))));
            }
        }
        result = Call(ctx, base, sub_82649180, body, limits);
        result = Release(ctx, base, limits, result);
    }
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(part + 120)); ++i)
        if (Load8(kPhysicsWorld + 85) == 0)
            result = Call(ctx, base, physics_world_add_joint, Load32(kHavokWorld), Load32(Load32(part + 116) + i * 12 + 8));
    Store32(part + 4, Load32(part + 4) | kIsMoving);
    return result;
})

// Puts a ball around an object into the physics' world, which notices what comes near, when the object's definition asks for that.
//   In:  r3 the object's part in the physics {.., +8 object, .., +132 where the ball goes}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82258270, physics_object_add_ball_around, {
    constexpr uint32_t kWantsBall = 0x400, kBallSize = 20, kThingSize = 320, kGroup = 22;
    const uint32_t part = ctx.r3.u32, handle = Load32(part + 8), object = Data(ctx, handle);
    if ((Load32(TagData(Load32(object)) + 248) & kWantsBall) == 0)
        return handle;
    GuestFrame frame(ctx, base, 176);
    // The ball is as large as the object
    const uint32_t matrix = frame.Address(0), havokMatrix = frame.Address(64);
    Call(ctx, base, object_get_world_matrix, handle, matrix);
    const double radius = Real(Data(ctx, Load32(part + 8)) + 44);
    // Havok's own memory: one piece for the ball, one for the thing that notices what comes near (20 and 320 bytes)
    const uint32_t memory = NewForHavok(ctx, base, kBallSize, 37);
    ctx.f1.f64 = radius;
    const uint32_t ball = Call(ctx, base, havok_sphere_new, memory);
    Call(ctx, base, placed_thing_get_transform, havokMatrix, matrix);
    const uint32_t thing = NewForHavok(ctx, base, kThingSize, 47);
    const uint32_t settings = (Load32(part + 8) + 1) << 16 | kGroup;  // it doesn't meet the object itself
    Store32(part + 132, Call(ctx, base, havok_shape_phantom_new, thing, ball, havokMatrix, settings));
    Call(ctx, base, physics_body_set_note_1, Load32(part + 132), Load32(object + 160));
    const uint32_t result = Call(ctx, base, physics_body_set_note_2, Load32(part + 132), kNone);
    return Release(ctx, base, ball, result);
})

// Finds where straight lines hit an object's body. When the points where they hit are known from before (seen from the surface they hit),
// those are used again; else the body's shape is asked, and the points are kept if there is a place for them.
//   In:  r3 the object's body; r5 the lines, 236 bytes each {.., +52 begin, ..}; r6 where to put the hits, 64 bytes each {(byte) is it a
//        hit, +4 how far, +8 (2 bytes) material, +12 place, +24 the surface's direction, +36, +40 object hit, +44 which of its bodies, +48
//        (byte), +52 speed}; r7 how many; r8 what is known, 44 bytes each {the line's begin, +12 the surface's direction, +24 where it is,
//        +28 (2 bytes) material, +30 (byte), +31 (byte) is it a hit, +32 which body, +36 object, +40}, or 0; r9 (byte) use those; f1 how
//        thick the lines are
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8225AD90, physics_body_test_lines, {
    constexpr uint32_t kLineSize = 236, kHitSize = 64, kKnownSize = 44;
    constexpr uint32_t kHasShape = 8, kQueryFunctions = 0x820405D0, kVeryFar = 0x820008C0;
    const uint32_t handle = ctx.r3.u32, lines = ctx.r5.u32, hits = ctx.r6.u32, allKnown = ctx.r8.u32;
    const int32_t count = int32_t(ctx.r7.u32);
    const bool useKnown = True(ctx.r9.u32);
    const double thickness = ctx.f1.f64;
    const uint32_t bodies = Load32(kPhysicsBodies), own = Element(bodies, handle, kBodySize);
    const uint32_t shape = (Load32(own + 4) & kHasShape) != 0 ? Load32(own + 132) : 0;
    GuestFrame frame(ctx, base, 96);
    const uint32_t query = frame.Address(0);
    uint32_t result = shape;

    // Begin with: no hit, as far away as possible
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t hit = hits + uint32_t(i) * kHitSize;
        Copy(hit + 4, kLargest, 4);
        Store8(hit, 0);
        Store32(hit + 40, kNone);
        Store32(hit + 44, kNone);
        Store16(hit + 8, Load16(kUsualMaterial));
        Store8(hit + 48, 0);
        Store32(hit + 36, 0);
    }

    if (useKnown)
    {
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t known = allKnown + uint32_t(i) * kKnownSize, hit = hits + uint32_t(i) * kHitSize;
            // (where the line begins; what was found before)
            const uint32_t begin = lines + uint32_t(i) * kLineSize + 52, wasHit = Load8(known + 31);
            if (wasHit == 0)
                continue;
            // Is what it hit still there?
            result = Load32(known + 36);
            if (result != kNone)
            {
                result = Call(ctx, base, object_try_and_get_and_verify_type, result, kNone);
                if (result == 0)
                    continue;
                const uint32_t body = Load32(result + 160);
                const int32_t which = int32_t(Load32(known + 32));
                if (body == kNone || which < 0 || which >= int32_t(Load32(Element(bodies, body, kBodySize) + 36)))
                    continue;
            }
            // It is. The surface counts as flat there, so a few products are enough
            Store8(hit, wasHit);
            ppc::FlushModeOff flushModeOff(ctx);
            // How far is the line's begin from the surface?
            double distance = Single(Real(known + 20) * Real(begin + 8));
            distance = Single(Real(begin) * Real(known + 12) + distance);
            distance = Single(Real(known + 16) * Real(begin + 4) + distance);
            distance = Single(distance - Real(known + 24));
            StoreFloat(hit + 4, distance);
            Store32(hit + 40, Load32(known + 36));
            Store32(hit + 44, Load32(known + 32));
            Store16(hit + 8, Load16(known + 28));
            Store8(hit + 48, Load8(known + 30));
            Store32(hit + 36, Load32(known + 40));
            Copy(hit + 24, known + 12, 12);
            Copy(hit + 52, kZeroVector, 12);
            for (uint32_t axis = 0; axis < 12; axis += 4)
                StoreFloat(hit + 12 + axis, Single(Real(known + 12 + axis) * -distance + Real(begin + axis)));
        }
        return result;
    }

    // No shape to ask
    if (shape == 0)
        return result;
    // What the shape needs to know: who takes the hits, how thick the lines are, how many, and for which object
    Store32(query, kQueryFunctions);
    Copy(query + 4, kVeryFar, 4);
    Store32(query + 8, hits);
    StoreFloat(query + 12, thickness);
    Store32(query + 16, uint32_t(count));
    Store32(query + 20, handle);
    result = CallMethod(ctx, base, shape, 52, query);
    // Nobody wants to keep them
    if (allKnown == 0)
        return result;

    // Keep them. The original does four at a time and adds each one's three products in another order, which can change the last bit
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t whole = count >= 4 ? count & ~3 : 0;
    constexpr uint32_t kOrders[4][3] = {{8, 4, 0}, {0, 8, 4}, {4, 8, 0}, {4, 8, 0}};
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t known = allKnown + uint32_t(i) * kKnownSize, hit = hits + uint32_t(i) * kHitSize;
        Store8(known + 31, Load8(hit));
        Copy(known, lines + uint32_t(i) * kLineSize + 52, 12);
        if (Load8(hit) == 0)
            continue;
        Copy(known + 12, hit + 24, 12);
        const auto& order = kOrders[i < whole ? i & 3 : 1];
        double where = Single(Real(known + 12 + order[0]) * Real(hit + 12 + order[0]));
        where = Single(Real(known + 12 + order[1]) * Real(hit + 12 + order[1]) + where);
        where = Single(Real(known + 12 + order[2]) * Real(hit + 12 + order[2]) + where);
        StoreFloat(known + 24, where);
        Store32(known + 36, Load32(hit + 40));
        Store32(known + 32, Load32(hit + 44));
        Store16(known + 28, Load16(hit + 8));
        Store8(known + 30, Load8(hit + 48));
        Store32(known + 40, Load32(hit + 36));
    }
    return result;
})

// Gives the note that the game made in one of Havok's shapes. Some shapes are only a wrapping: then the shape inside counts.
//   In:  r3 the shape {.., +8 note, +12 kind, .., +20 or +24 the shape inside}
//   Out: r3 = the note, or 0 when this kind has none, or the note is a small number (up to 16)
// (name unconfirmed)
H3_REPLACE_INT(82262590, havok_shape_get_note, {
    enum Kind : uint32_t { kWrapping12 = 12, kWrapping13 = 13, kWrapping28 = 28 };
    // The kinds that can have a note: 1, 3, 5, 6, 7, 8, 12 and 13
    constexpr uint32_t kKindsWithNote = 1u << 1 | 1u << 3 | 1u << 5 | 1u << 6 | 1u << 7 | 1u << 8 | 1u << 12 | 1u << 13;
    uint32_t shape = ctx.r3.u32;
    // Look into the wrapping
    if (const uint32_t kind = Load32(shape + 12); kind == kWrapping12 || kind == kWrapping13)
        shape = Load32(shape + 24);
    else if (kind == kWrapping28)
        shape = Load32(shape + 20);
    const uint32_t kind = Load32(shape + 12);
    if (kind > 31 || (kKindsWithNote >> kind & 1) == 0)
        return 0;
    // Small numbers aren't notes
    const uint32_t note = Load32(shape + 8);
    return note > 16 ? note : 0;
})

// May a multiplayer map hold one more of a thing? Each map says how many of each it needs at least and may have at most; the kind of game
// can have its own numbers for things that belong to it.
//   In:  r3 the map variant; r4 (2 bytes) which place of the map's list of things; r5 where to put (byte) whether there are
//        too few
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822747B0, map_may_hold_one_more, {
    constexpr uint32_t kMap = 120, kLimits = 0xD34C, kLimitSize = 12;  // in the slot; there: {what, +4 (byte) at least, +5 (byte) at most, ..}
    const uint32_t variant = ctx.r3.u32, place = uint32_t(int32_t(int16_t(ctx.r4.u32))), tooFew = ctx.r5.u32;
    const uint32_t map = TlsSlot(ctx, tls::kGameEngineGlobals) + kMap;
    GuestFrame frame(ctx, base, 160);
    const uint32_t kindAt = frame.Address(0), valueAt = frame.Address(4), record = frame.Address(16);
    Call(ctx, base, map_placement_construct, record);
    Store8(tooFew, 0);
    // There is no such place on the map
    if (!True(Call(ctx, base, map_variant_get_object, map, place, record)))
        return 0;
    const uint32_t which = Load32(record + 12);
    if (which == kNone)
        return 0;
    // What the map says about this kind of object, and how many there are now
    const uint32_t limits = map + kLimits + which * kLimitSize;
    int32_t count = int32_t(Call(ctx, base, map_variant_count_objects_of_kind, variant, place, Load32(limits)));
    int32_t most = int32_t(Load8(limits + 5)), least = int32_t(Load8(limits + 4));
    if (True(Call(ctx, base, map_variant_placement_to_scenario, map, place, kindAt, valueAt)))
        if (const uint32_t kind = Load32(kindAt); kind == 1 || kind == 2)
        {
            // It belongs to the kind of game
            const uint32_t value = Load32(valueAt);
            if (const uint32_t own = Call(ctx, base, scenario_get_multiplayer_settings, kind, value); own != 0)
            {
                least = Byte(own + 9);
                most = Byte(own + 10);
                count = int32_t(Call(ctx, base, map_count_things_of_kind, map, kind, value));
            }
        }
    if (least > 0)
        Store8(tooFew, count < least ? 1 : 0);
    return most <= 0 || count < most ? 1 : 0;
})

// Notes in a player's record which vehicle the character is just being thrown out of, and when, in a multiplayer game. Whoever comes back
// into the same vehicle within 10 seconds gets the achievement "Maybe Next Time Buddy". Clients leave that to the host.
//   In:  r3 the player's character
//        r4 the vehicle
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822757A8, player_note_lost_vehicle, {
    constexpr uint32_t kMultiplayer = 2;  // a kind of game
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32, game = TlsSlot(ctx, kGame), player = Load32(Data(ctx, unit) + 380);
    // Not in the campaign, not as a client, and only for characters of players
    if (Load32(game + 16) != kMultiplayer || Load8(game + 20) == simulation::kClient || player == kNone)
        return unit;
    GuestFrame frame(ctx, base, 16);
    if (const uint32_t isThrownOut = Call(ctx, base, unit_does_action, unit, actions::kVehicleEjection); !True(isThrownOut))
        return isThrownOut;
    const uint32_t entry = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), player);
    if (entry == 0)
        return 0;
    // The vehicle and the time in ticks
    Store32(entry + 800, vehicle);
    Store32(entry + 804, Load32(TlsSlot(ctx, kGameTime) + 12));
    return entry;
})

// Finds the object that a unit sits on: the vehicle, or the turret on it when the vehicle counts its turrets for themselves.
//   In:  r3 unit
//   Out: r3 = object, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8227AD98, unit_find_vehicle_or_turret, {
    constexpr uint32_t kTurretsCount = 0x800;  // a setting of a vehicle's definition
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t aiming = Call(ctx, base, unit_get_aiming_object, unit);
    uint32_t top = kNone;
    for (uint32_t object = aiming; object != kNone; object = Load32(Data(ctx, object) + 16))
        top = object;
    // From the weapon that it fires up to what that sits on
    uint32_t part = Call(ctx, base, object_find_seat_value, aiming, 0u);
    if (part == kNone)
        return top;
    uint32_t holder = Load32(Data(ctx, part) + 16);
    if (holder == unit)
        return top;
    while (holder != kNone && IsType(ctx, holder, kVehicle))
    {
        const uint32_t object = Data(ctx, holder);
        if ((Load32(TagData(Load32(object)) + 780) & kTurretsCount) != 0)
            return part;
        part = holder;
        holder = Load32(object + 16);
    }
    return top;
})

// Changes the size of a block of memory. If the place behind it is taken, the block moves.
//   In:  r3 heap {.., +40 size, +44 how much is free, +48 the last block, .., +60 (byte) don't tell anybody, .., +63 (byte) guarded, +64
//        whom to tell when a block moved}; r4 the block, counted from the heap's start; r5 the new size
//   Out: r3 = where the block is now, counted from the heap's start, or 0 when there is no room
// (name unconfirmed)
H3_REPLACE_INT(82285E70, heap_reallocate, {
    constexpr uint32_t kHeader = 16, kGuard = 16;     // before each block {size, +4 whose, +8 the next one, ..}; a guarded one has 16 bytes more
    const uint32_t heap = ctx.r3.u32, data = ctx.r4.u32, size = ctx.r5.u32;
    // In the heap 0 means "nothing"
    const auto At = [&](uint32_t offset) { return offset == 0 ? 0 : heap + offset; };
    const auto Guard = [&] { return Load8(heap + 63) != 0 ? kHeader + kGuard : kHeader; };
    const uint32_t block = At(data - kHeader);
    uint32_t wanted = size + Guard();
    if ((wanted & 15) != 0)
        wanted = (wanted | 15) + 1;
    GuestFrame frame(ctx, base, 64);
    const uint32_t next = Load32(block + 8), end = next != 0 ? heap + next : At(Load32(heap + 48)) + Load32(heap + 40);
    if (block + wanted <= end)
    {
        // There is room behind it
        Store32(heap + 44, Load32(block) - wanted + Load32(heap + 44));
        Store32(block, wanted);
        if (const uint32_t guard = block - kGuard; Load8(heap + 63) != 0 && guard != 0)
        {
            Store32(guard + 4, 0);
            Store32(guard + 8, 0);
            Store32(guard + 12, Call(ctx, base, system_milliseconds));  // when it was changed
        }
        if (block + kHeader != 0 && block + kHeader != heap)
            return block + kHeader - heap;
    }

    const uint32_t moved = Call(ctx, base, heap_allocate, heap, Load32(block + 4), size);
    if (moved == 0)
        return 0;
    Call(ctx, base, memory_copy, heap + moved, At(data), Load32(block) - Guard());
    Call(ctx, base, offset_list_unlink, heap, data);
    const uint32_t newBlock = At(moved - kHeader);
    if (Load8(heap + 60) == 0)
        CallIndirect(ctx, base, Load32(kMovedFunctions + Load32(heap + 64) * 4), Load32(newBlock + 4),
                     (newBlock != 0 ? newBlock - heap : 0) + kHeader);
    return moved;
})

// Is a place inside of an object, or of one that is attached to it?
//   In:  r3 object; r4 (byte) test only what is attached; r5 what counts (64 bits; bit 37: not what is attached); r6 the place; r7 and r8
//        objects that don't count
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8228A8F0, object_tree_contains_place, {
    constexpr uint32_t kNotAttached = 32, kBoneSize = 52;
    const bool onlyAttached = True(ctx.r4.u32);
    const uint64_t wanted = ctx.r5.u64;
    const uint32_t place = ctx.r6.u32, ignored = ctx.r7.u32, alsoIgnored = ctx.r8.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t local = frame.Address(0), model = frame.Address(16), shapes = frame.Address(48);

    // This object, and those that are attached to the same one
    for (uint32_t object = ctx.r3.u32;;)
    {
        const uint32_t data = Data(ctx, object);
        bool isTested = onlyAttached;
        if (!onlyAttached
            && True(Call(ctx, base, collision_search_wants_object, object, ObjectEntry(ctx, object), data, Whole{wanted}, ignored,
                alsoIgnored, kNone)))
        {
            // Is it in the ball around the object?
            ppc::FlushModeOff flushModeOff(ctx);
            const double x = Single(Real(data + 48) - Real(place)), y = Single(Real(data + 52) - Real(place + 4));
            const double z = Single(Real(data + 56) - Real(place + 8)), radius = Real(data + 60);
            const double distance = Single(z * z + Single(y * y + Single(x * x)));
            isTested = !(distance > Single(radius * radius));
        }
        if (isTested)
        {
            if (True(Call(ctx, base, object_get_collision_model_info, model, object)))
            {
                // Each shape of the model has its own space, which moves with one of the bones
                Call(ctx, base, mapped_bytes_set, shapes, Load32(model + 4), Load32(model + 8), Load32(model + 12));
                while (True(Call(ctx, base, model_section_iterator_next, shapes)))
                {
                    const uint32_t bone = Load32(model + 16) + Load8(shapes + 23) * kBoneSize;
                    Call(ctx, base, matrix4x3_inverse_transform_point, bone, place, local);
                    if (Call(ctx, base, bsp3d_find_leaf, Load32(shapes + 24), 0u, local) == kNone)
                        return 1;
                }
            }
            const uint32_t attached = (uint32_t(wanted >> 32) & kNotAttached) == 0 ? Load32(data + 12) : kNone;
            if (attached != kNone && !True(Call(ctx, base, object_or_parent_is_hidden, attached))
                && True(Call(ctx, base, object_tree_contains_place, attached, 0u, Whole{wanted}, place, ignored, alsoIgnored)))
                return 1;
        }
        object = Load32(data + 8);
        if (object == kNone)
            return 0;
    }
})

// Works out where the camera is that follows a character: from its eyes along a curve that depends on how far up or down it looks. A seat
// in a vehicle can have its own curve.
//   In:  r3 the character; r4 where to put the place; r5 where to put the direction
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82295B08, following_camera_get_place, {
    constexpr uint32_t kLowest = 0x82032938;  // -1
    constexpr uint32_t kOwnCamera = 1 | 4 | 16, kSeatSize = 228, kIsCrouched = 1;
    const uint32_t handle = ctx.r3.u32, place = ctx.r4.u32, direction = ctx.r5.u32, unit = Data(ctx, handle), vehicle = Load32(unit + 16);
    uint32_t camera = 0;
    if (vehicle != kNone && IsType(ctx, vehicle, kUnitTypes))
    {
        const uint32_t seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 676);
        const uint32_t seat = seats + uint32_t(Short(unit + 582)) * kSeatSize;
        if ((Load32(seat) & kOwnCamera) != 0)
            camera = seat + 104;
    }
    // No seat with a camera of its own: the character's tag has the usual one
    if (camera == 0)
        camera = TagData(Load32(unit)) + 292;
    GuestFrame frame(ctx, base, 96);
    // Begin at the eyes, and look where the character looks
    const uint32_t offset = frame.Address(0), more = frame.Address(16);
    Call(ctx, base, unit_get_eye_place, handle, place);
    Copy(direction, unit + 424, 12);
    const uint32_t character = Call(ctx, base, object_try_and_get_and_verify_type, handle, kUnitTypes);
    const uint32_t isCrouched = character != 0 ? Load16(character + 372) & kIsCrouched : 0;

    // How far up or down does it look? The angle, from the direction's third number
    double up = Real(kLowest);
    if (const double z = Real(direction + 8); z > up)
        up = z < Real(kOne) ? z : Real(kOne);
    ctx.f1.f64 = up;
    Call(ctx, base, game_asin);
    ctx.f1.f64 = Single(ctx.f1.f64);
    ctx.r5.u64 = isCrouched;
    Call(ctx, base, camera_track_find_angle, camera);
    ctx.r5.u64 = more;
    ctx.r6.u64 = offset;
    ctx.r7.u64 = isCrouched;
    const uint32_t result = Call(ctx, base, camera_track_evaluate, camera);

    // The curve's point is seen from the character: turn it to where the character looks
    ppc::FlushModeOff flushModeOff(ctx);
    double x = Real(direction), y = Real(direction + 4);
    const double length = Single(std::sqrt(Single(y * y + Single(x * x))));
    if (!(std::fabs(length) < Real(kAlmostNothing)))
    {
        const double inverse = Single(Real(kOne) / length);
        x = Single(inverse * x);
        y = Single(inverse * y);
    }
    const double ahead = Real(offset), side = Real(offset + 4);
    const double sideTimesY = Single(side * y), sideTimesX = Single(side * x);
    const double oldX = Real(place), oldY = Real(place + 4);
    StoreFloat(place + 8, Single(Real(place + 8) + Real(offset + 8)));
    StoreFloat(place, Single(Single(ahead * x - sideTimesY) + oldX));
    StoreFloat(place + 4, Single(Single(ahead * y + sideTimesX) + oldY));
    return result;
})

// Works out who gets the points when a character dies: the one who killed it, those who helped, and the driver of the killer's vehicle.
//   In:  r3 all players' points; r4 the character; r5 the player who did the last damage, or NONE; r6 their team; r7 (byte) how; r9 (byte)
//        the dead player's own points don't count; f1 how much damage
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8229B7E8, player_death_give_points, {
    constexpr uint32_t kTeam = 312, kMostHelpers = 5, kMultiplayer = 2, kInfection = 7;
    // In the character: who hurt it {when, +4 how much, +8, +12 player}, and at +988 how (a byte each)
    constexpr uint32_t kDamage = 924, kDamageCount = 4;
    constexpr uint32_t kSecondsAsKiller = 0x820397E4, kSecondsAsHelper = 0x8202A1A4;  // how long ago the damage may be: 6 and 4
    constexpr uint32_t kSmallest = 0x82022024, kPartForHelpers = 0x82022DB8;          // 0.4: this part of the killer's damage makes a helper
    const uint32_t points = ctx.r3.u32, handle = ctx.r4.u32, lastPlayer = ctx.r5.u32, lastTeam = ctx.r6.u32, lastHow = ctx.r7.u32 & 0xFF;
    const bool ownDontCount = True(ctx.r9.u32);
    const double lastDamage = ctx.f1.f64;
    GuestFrame frame(ctx, base, 240);

    uint32_t answer = Call(ctx, base, object_try_and_get_and_verify_type, handle, kUnitTypes);
    const uint32_t dead = answer != 0 ? Load32(answer + 380) : kNone;
    const auto Player = [&](uint32_t player) { return TlsElement(ctx, kPlayers, player, kPlayerSize); };
    const auto Exists = [&](uint32_t player) {
        const uint32_t table = TlsSlot(ctx, kPlayers), index = player & 0xFFFF;
        if (player == kNone || int32_t(index) >= int32_t(Load32(table + 56)))
            return false;
        const int32_t number = Short(Load32(table + 68) + index * Load32(table + 36));
        return number != 0 && number == int32_t(player) >> 16;
    };
    const uint32_t team = dead != kNone ? Load32(Player(dead) + kTeam) : kNone;
    const auto IsEnemy = [&](uint32_t otherTeam) {
        answer = Call(ctx, base, teams_are_enemies, team, otherTeam);
        return True(answer);
    };

    // How old may the damage be?
    const uint32_t time = TlsSlot(ctx, kGameTime), now = Load32(time + 12), character = Data(ctx, handle);
    uint32_t oldestAsHelper;
    uint32_t oldestAsKiller;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        const double ticks = double(Short(time + 4));
        oldestAsHelper = now - ToWhole(Single(ticks * Real(kSecondsAsHelper) + Real(kHalf)));
        oldestAsKiller = now - ToWhole(Single(ticks * Real(kSecondsAsKiller) + Real(kHalf)));
    }

    // Who did the most damage? When an enemy did the last one, only that player counts
    const bool anyEnemy = lastPlayer == kNone || !IsEnemy(lastTeam);
    uint32_t most = kNone;
    uint32_t last = kNone;
    double mostDamage = Real(kSmallest);
    for (uint32_t i = 0; i < kDamageCount; ++i)
    {
        const uint32_t entry = character + kDamage + i * 16, player = Load32(entry + 12);
        if (player == kNone)
            continue;
        if (player == lastPlayer)
            last = i;
        else
        {
            if (!anyEnemy)
                continue;
            answer = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), player);
            if (answer == 0 || !IsEnemy(Load32(answer + kTeam)))
                continue;
        }
        if (Load32(entry) > oldestAsKiller && Real(entry + 4) > mostDamage)
        {
            most = i;
            mostDamage = Real(entry + 4);
        }
    }
    if (most == kNone)
        most = last;

    uint32_t killer = kNone;
    uint32_t what = kNone;
    uint32_t how = lastHow;
    double forHelpers = Real(kZero);
    if (most != kNone)
    {
        const uint32_t entry = character + kDamage + most * 16;
        how = Load8(character + 988 + most);
        if (Exists(Load32(entry + 12)))
        {
            ppc::FlushModeOff flushModeOff(ctx);
            killer = Load32(entry + 12);
            what = Load32(entry + 8);
            forHelpers = Single(Real(entry + 4) * Real(kPartForHelpers));
            how = killer == lastPlayer ? lastHow : 0;
        }
    }
    if (killer == kNone && Exists(lastPlayer))
    {
        ppc::FlushModeOff flushModeOff(ctx);
        killer = lastPlayer;
        how = lastHow;
        forHelpers = Single((lastDamage < Real(kOne) ? Real(kOne) : lastDamage) * Real(kPartForHelpers));
    }

    uint32_t isNoKill = 0;  // 1: the killer isn't an enemy
    uint32_t killerTeam = kNone;
    if (killer != kNone)
    {
        killerTeam = Load32(Player(killer) + kTeam);
        if (IsEnemy(killerTeam) && dead != kNone)
        {
            Call(ctx, base, statistics_add_kill_event, killer, dead, how);
            answer = Call(ctx, base, points_player_has_killed, points, killer, dead, oldestAsHelper, how);
        }
        else
            isNoKill = 1;
    }

    // Who helped?
    uint32_t helpers[kMostHelpers] = {};
    uint32_t helperCount = 0;
    if (forHelpers > Real(kZero) && dead != kNone)
        for (uint32_t i = 0; i < kDamageCount; ++i)
        {
            const uint32_t entry = character + kDamage + i * 16, player = Load32(entry + 12);
            if (!Exists(player) || player == killer || (player != lastPlayer && !(Real(entry + 4) > forHelpers)))
                continue;
            if (IsEnemy(Load32(Player(player) + kTeam)))
                helpers[helperCount++] = player;
        }
    if (killer != kNone && dead != kNone && IsEnemy(Load32(Player(killer) + kTeam)))
    {
        // The driver of the vehicle that the killer sits in helped too
        const uint32_t unit = Load32(Player(killer) + 40);
        uint32_t vehicle = kNone;
        for (uint32_t object = unit; object != kNone; object = Load32(Data(ctx, object) + 16))
            vehicle = object;
        if (vehicle != kNone && IsType(ctx, vehicle, kUnitTypes))
            if (const uint32_t driver = Load32(Data(ctx, vehicle) + 664); driver != kNone && driver != unit)
            {
                const uint32_t player = Load32(Data(ctx, driver) + 380);
                if (player != kNone && IsEnemy(Load32(Player(player) + kTeam)) && helperCount < kMostHelpers)
                    helpers[helperCount++] = player;
            }
    }

    bool isInfection = false;
    uint32_t isFriendsKill = 0;
    if (dead != kNone)
    {
        if (Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer)
            if (const uint32_t rules = EngineOfMatch(ctx); rules != 0 && CallMethod(ctx, base, rules, 0) == kInfection)
            {
                isInfection = true;
                isFriendsKill = True(Call(ctx, base, teams_are_enemies, killerTeam, team)) ? 0 : 1;
            }
        answer = Call(ctx, base, player_was_killed, killer, what, dead, isNoKill, how, killer == lastPlayer ? 1u : 0u);
        if (killer != kNone)
        {
            // Keep who killed whom, for both
            const uint32_t other = Call(ctx, base, statistics_count_kill, killer & 0xFFFF, dead & 0xFFFF, uint32_t(statistics::kAgainstKills));
            answer = Call(ctx, base, statistics_count_kill, dead & 0xFFFF, other, uint32_t(statistics::kAgainstDeaths));
        }
    }

    // Each helper gets points once
    for (uint32_t i = 0; i < helperCount; ++i)
    {
        bool isKnown = false;
        for (uint32_t k = 0; k < i && !isKnown; ++k)
            isKnown = helpers[k] == helpers[i];
        if (isKnown)
            continue;
        answer = Call(ctx, base, points_add_to_player, points, helpers[i], uint32_t(statistics::kAssists), 1u,
            uint32_t(statistics::number::kAssists), 1u);
        Store32(kLeadersNoted, kNone);
        Store32(kLeadersNoted + 128, kNone);
        const uint32_t round = TlsSlot(ctx, tls::kGameEngineGlobals);
        Store32(round, Load32(round) | 1);
        if (const uint32_t rules = EngineOfMatch(ctx); rules != 0)
            answer = CallMethod(ctx, base, rules, 200, helpers[i]);
    }

    if (dead == kNone)
        return answer;
    // And the dead player's own points
    uint32_t dontCount = 0;
    if (!ownDontCount)
        dontCount = isInfection ? isFriendsKill : (True(Call(ctx, base, teams_are_enemies, killerTeam, team)) ? 0u : 1u);
    return Call(ctx, base, points_player_has_died, points, dead, killer, dead == killer ? 1u : 0u, dontCount, how);
})
