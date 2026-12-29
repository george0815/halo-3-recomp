// Physics of objects: which bodies an object has, where they are, what they touch and what happens then. Also which things that lie around
// may be taken away.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

PPC_EXTERN_FUNC(__imp__KeTlsGetValue);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(820A15C0, multiplayer_object_get_owner_player);
H3_GAME_FUNCTION(820C7F60, object_or_parent_is_hidden);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820DC2A8, vehicle_get_flag_2);
H3_GAME_FUNCTION(820DC560, animation_get_wanted_place);
H3_GAME_FUNCTION(820E2EC0, bodies_refresh_filter);
H3_GAME_FUNCTION(820E3468, data_list_remove_by_key);
H3_GAME_FUNCTION(820E3EC8, object_set_active);
H3_GAME_FUNCTION(820E8F68, body_part_set_speed);  // sets the velocity of a part of a physics body
H3_GAME_FUNCTION(820EB078, body_part_push);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820F64D0, material_hit_find_effects);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82103258, placed_thing_get_transform);
H3_GAME_FUNCTION(82103460, resources_make_room);
H3_GAME_FUNCTION(82108278, light_get_marker_matrix);
H3_GAME_FUNCTION(82109290, objects_get_blow);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(82122888, effects_start_three_at_place);
H3_GAME_FUNCTION(82122958, sound_play_three_at_point);
H3_GAME_FUNCTION(821BA838, list_selected_index_get);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821D1F20, map_variant_get_placement_position);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821D2878, map_variant_placement_to_scenario);
H3_GAME_FUNCTION(821D53B8, scenario_get_multiplayer_settings);
H3_GAME_FUNCTION(82250040, multiplayer_mode_object_tag);
H3_GAME_FUNCTION(82250980, physics_body_set_note_1);
H3_GAME_FUNCTION(82250AC0, physics_body_set_note_2);
H3_GAME_FUNCTION(82250FD0, contacts_add);
H3_GAME_FUNCTION(82251388, group_place_body);
H3_GAME_FUNCTION(82252C58, body_pull_to_link);
H3_GAME_FUNCTION(82253C90, keyframe_range_interpolate);
H3_GAME_FUNCTION(82254858, body_update_all_parts);
H3_GAME_FUNCTION(82255318, shape_test_way);
H3_GAME_FUNCTION(822565D0, object_make_bodies);
H3_GAME_FUNCTION(82256920, object_make_body);
H3_GAME_FUNCTION(82257BD0, body_parts_connect);
H3_GAME_FUNCTION(82259FD0, object_regions_by_node);
H3_GAME_FUNCTION(82262298, collision_get_damage);
H3_GAME_FUNCTION(8226D710, object_is_placed_in_forge);
H3_GAME_FUNCTION(82273B60, clean_up_place_is_free);
H3_GAME_FUNCTION(82274110, clean_up_lists_make_empty);
H3_GAME_FUNCTION(82274348, clean_up_add_object);
H3_GAME_FUNCTION(822745B0, map_get_tag_of_index);
H3_GAME_FUNCTION(82274E20, item_is_held);
H3_GAME_FUNCTION(822751C0, players_are_near);
H3_GAME_FUNCTION(82275298, players_near_may_see);
H3_GAME_FUNCTION(822754E0, vehicle_has_rider);
H3_GAME_FUNCTION(82275580, weapon_is_empty_and_free);
H3_GAME_FUNCTION(822DE920, object_collision_setup);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(823322B0, definition_block_element_get);
H3_GAME_FUNCTION(8260A298, havok_memory_allocate);
H3_GAME_FUNCTION(8260A380, havok_memory_free);
H3_GAME_FUNCTION(8260C180, havok_array_reserve);
H3_GAME_FUNCTION(826111E8, havok_quaternion_from_matrix);
H3_GAME_FUNCTION(826125D0, havok_transform_invert);
H3_GAME_FUNCTION(82612650, havok_transform_multiply);
PPC_EXTERN_FUNC(sub_826130C8);
PPC_EXTERN_FUNC(sub_826259B0);
H3_GAME_FUNCTION(8264ACA0, havok_shape_phantom_new);
H3_GAME_FUNCTION(8264BC58, havok_box_phantom_new);
PPC_EXTERN_FUNC(sub_826831A0);
PPC_EXTERN_FUNC(sub_82683270);
PPC_EXTERN_FUNC(sub_82683288);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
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

    using h3::native::CallIndirect;

    constexpr uint32_t kBodyBytes = 72, kPieceBytes = 176;  // a body of an object {+12 its pieces, +16 how many, .., +64 of the physics
                                                            // library}; a piece in the physics model {node, .., +26 what kind}

    // What the physics know about an object: {.., +4 bits, +8 the object, +12 (byte) its main body, .., +32 bodies, +36 how many}
    uint32_t PhysicsOf(uint32_t handle) { return Load32(Load32(kPhysicsBodies) + 68) + (handle & 0xFFFF) * 144; }
    // An object's physics model, by way of its definition and its model
    uint32_t PhysicsModel(uint32_t data) { return TagData(Load32(TagData(Load32(TagData(Load32(data)) + 64)) + 60)); }
    // The number of the main body, or -1 when there is no such body
    uint32_t MainBody(uint32_t physics)
    {
        const int32_t body = Byte(physics + 12);
        return body >= 0 && body < int32_t(Load32(physics + 36)) ? uint32_t(body) : kNone;
    }
    // Memory from the thread's own store, with its size noted in it as the physics library wants
    uint32_t NewPiece(PPCContext& ctx, uint8_t* base, uint32_t bytes)
    {
        constexpr uint32_t kKind = 47;
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        const uint32_t piece = Call(ctx, base, havok_memory_allocate, memory, bytes, kKind);
        Store16(piece + 4, bytes);
        return piece;
    }
    // A matrix of the physics library {right, forward, up, place; four numbers each} as one of the game {scale 1, and three numbers each}
    void TakeMatrix(uint32_t out, uint32_t matrix)
    {
        StoreFloat(out, Real(kOne));
        for (uint32_t row = 0; row < 4; ++row)
            Copy(out + 4 + row * 12, matrix + row * 16, 12);
    }
}

// Lets an object's sensor (a "phantom" of the physics library) push or slow down everything that is in it.
//   In:  r3 an object's physics {.., +8 the object, .., +132 the sensor}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822528B8, object_sensor_update_touching, {
    constexpr uint32_t kCollector = 0x8204046C, kMostFound = 16;  // the functions of what collects the things found
    const uint32_t physics = ctx.r3.u32, sensor = Load32(physics + 132);
    GuestFrame frame(ctx, base, 448 - 80);
    const uint32_t flag = frame.Address(0), count = frame.Address(4), otherFlags = frame.Address(8), number = frame.Address(12);
    const uint32_t collector = frame.Address(16), list = frame.Address(48);
    Store8(flag, 0);
    Store32(count, 0);
    StoreFloat(number, Real(kZero));
    Store32(collector, kCollector);
    StoreFloat(collector + 4, Real(0x820008C0));  // the largest number: any distance is near enough
    Store32(collector + 8, list);
    Store32(collector + 12, Load32(physics + 8));
    Store32(collector + 16, kMostFound);
    Store32(collector + 20, count);
    uint32_t result = CallMethod(ctx, base, sensor, 52, collector);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(count)); ++i)
    {
        const uint32_t entry = list + i * 16;  // {.., +12 the object}
        const uint32_t data = Data(ctx, Load32(entry + 12));
        // Only those that such sensors work on
        if ((Load32(data + 172) >> 17 & 1) != 0)
            result = Call(ctx, base, body_pull_to_link, Load32(PhysicsOf(Load32(data + 160)) + 8), 1u, entry, 0u, number, flag, otherFlags,
                otherFlags + 1);
    }
    return result;
})

// Starts the effects of one contact between an object and the ground: the first, the lasting or the last one.
//   In:  r3 physics: the object's physics: {.., +4 bits, .., +116 its contacts, 12 bytes each: {(byte) bits, +1 (byte) what happens, +2
//          (byte) with what, .., +8 the effects that run}}
//        r4: which contact
//        f1 strong: how strong
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82253A30, object_contact_start_effects, {
    const uint32_t physics = ctx.r3.u32;
    const double strong = ctx.f1.f64;
    // Not without bodies, and not for a contact that isn't used
    if ((Load32(physics + 4) >> 8 & 1) == 0)
        return physics;
    const uint32_t contact = Load32(physics + 116) + ctx.r4.u32 * 12;
    if ((Load8(contact) & 1) == 0)
        return physics;

    // Look for the entry of the physics model that has the same two numbers
    const uint32_t model = PhysicsModel(Data(ctx, Load32(physics + 8)));
    const int32_t groups = int32_t(Load32(model + 76));
    uint32_t looked = 0, found = 0;
    for (; int32_t(looked) < groups && found == 0; ++looked)
    {
        const uint32_t group = Load32(model + 80) + looked * 28;
        const int32_t count = int32_t(Load32(group + 8));
        for (int32_t i = 0; i < count && found == 0; ++i)
        {
            const uint32_t entry = Load32(group + 12) + uint32_t(i) * 36;
            if (Short(entry) == Byte(contact + 1) && Short(entry + 2) == Byte(contact + 2))
                found = entry;
        }
    }
    // This object has no effects for it
    if (found == 0)
        return looked;

    constexpr int32_t kTouches = 1, kSlides = 2;
    const int32_t what = Byte(contact + 1);
    GuestFrame frame(ctx, base, 128 - 80);
    const auto Start = [&](uint32_t effect, uint32_t running) {
        ctx.f1.f64 = strong;
        return Call(ctx, base, keyframe_range_interpolate, model, Load32(effect), running);
    };
    // A first touch has only one setting: how strong it was
    if (what == kTouches)
    {
        if (Load32(found + 24) == 0)
            return looked;
        const uint32_t effect = Load32(found + 28), running = Load32(Load32(contact + 8) + 12);
        if (Load16(effect + 2) == 0xFFFF || Load32(running + 176) == 0)
            return looked;
        return Start(effect, Load32(running + 176));
    }
    if (what != kSlides || Load32(found + 12) == 0)
        return looked;
    // Three settings: how fast, and two others. The object that runs may lack each of them
    const uint32_t effects = Load32(found + 16), running = Load32(Load32(contact + 8) + 12);
    uint32_t result = looked;
    const auto StartOne = [&](uint32_t which, PPCFunc* get) {
        if (Load16(effects + which * 4 + 2) == 0xFFFF)
            return;
        result = Call(ctx, base, get, running);
        if (result != 0)
            result = Start(effects + which * 4, Call(ctx, base, get, running));
    };
    StartOne(0, sub_826831A0);
    StartOne(1, sub_82683270);
    StartOne(2, sub_82683288);
    return result;
})

// Makes the bodies of an object, and its two sensors: one with a shape of its own, one that is a box.
//   In:  r3 the object's physics {.., +14 (byte) the largest body, .., +132 and +136 the sensors}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82256388, object_make_bodies_and_sensors, {
    constexpr uint32_t kSensors = 904, kShapeBytes = 320, kBoxBytes = 160, kShape = 15;
    const uint32_t physics = ctx.r3.u32, data = Data(ctx, Load32(physics + 8));
    const uint32_t showsAll = Load16(data + 1096) >> 2 & 1, sensors = TagData(Load32(data)) + kSensors;
    GuestFrame frame(ctx, base, 352 - 80);
    uint32_t result = Call(ctx, base, object_make_bodies, physics, showsAll, 0u);
    Store8(physics + 14, result);
    if (MainBody(physics) == kNone)
        return result;
    // Whom the sensor belongs to: the object in the upper half
    const auto Owner = [&]() { return (Load32(physics + 8) + 1) << 16 | kShape; };
    const auto Enter = [&](uint32_t at) {
        Call(ctx, base, physics_body_set_note_1, Load32(physics + at), Load32(data + 160));
        return Call(ctx, base, physics_body_set_note_2, Load32(physics + at), kNone);
    };

    if (Load32(sensors + 84) != 0 && int32_t(Load32(Load32(sensors + 88) + 80)) > 0)
    {
        // A shape that has several parts is used as it is; else the simple one behind it
        const uint32_t settings = Load32(sensors + 88);
        const uint32_t parts = CallMethod(ctx, base, settings + 16, 4);
        const uint32_t shape = int32_t(parts) > 1 ? settings : settings + 112;
        if (shape != 0)
        {
            const uint32_t matrix = frame.Address(96), turned = frame.Address(160);
            Call(ctx, base, light_get_marker_matrix, physics, matrix);
            Call(ctx, base, placed_thing_get_transform, turned, matrix);
            const uint32_t piece = NewPiece(ctx, base, kShapeBytes);
            Store32(physics + 132, Call(ctx, base, havok_shape_phantom_new, piece, shape, turned, Owner()));
            Enter(132);
        }
    }
    // The box: vehicles of one kind have it only when the definition asks for it, all others always
    if (Load32(sensors + 84) == 0 || (Load32(Load32(sensors + 88) + 84) >> 1 & 1) == 0)
    {
        result = Call(ctx, base, vehicle_get_flag_2, Load32(physics + 8));
        if (True(result))
            return result;
    }
    const uint32_t bounds = frame.Address(32), box = frame.Address(64);  // {x, y, z, least and largest each}; {least, largest}
    result = Call(ctx, base, animation_get_wanted_place, sensors, bounds);
    if (!True(result))
        return result;
    for (uint32_t i = 0; i < 3; ++i)
    {
        Copy(box + i * 4, bounds + i * 8, 4);
        Copy(box + 16 + i * 4, bounds + i * 8 + 4, 4);
    }
    StoreFloat(box + 12, Real(kZero));
    StoreFloat(box + 28, Real(kZero));
    const uint32_t piece = NewPiece(ctx, base, kBoxBytes);
    Store32(physics + 136, Call(ctx, base, havok_box_phantom_new, piece, box, Owner()));
    return Enter(136);
})

// Makes the bodies of an object out of the pieces of its physics model, and adds them to its physics.
//   In:  r3 physics: the object's physics
//        r4 all: 1 for all pieces, as they are (1 byte)
//        r5 leavesOut: 1 to leave out pieces that are switched off (1 byte)
//   Out: r3 = the largest number that belongs to a body, or 0
// (name unconfirmed)
H3_REPLACE_INT(822565D0, object_make_bodies, {
    constexpr uint32_t kMachine = 7, kNewBytes = 76, kIsAsMade = 7, kIsOff = 6, kHasBodies = 0x100;
    const uint32_t physics = ctx.r3.u32, object = Load32(physics + 8);
    const bool leavesOut = True(ctx.r5.u32);
    uint32_t all = ctx.r4.u32;
    // Something that hangs on a thing that doesn't move doesn't move either, except for machines
    const uint32_t entry = ObjectEntry(ctx, object);
    uint32_t last = kNone;
    for (uint32_t above = object; above != kNone; above = Load32(Data(ctx, above) + 16))
        last = above;
    if ((Load8(ObjectEntry(ctx, last) + 2) & 1) == 0 && Load8(entry + 3) != kMachine)
        all = 1;

    GuestFrame frame(ctx, base, 22704 - 80);
    const uint32_t count = frame.Address(0), done = frame.Address(16), info = frame.Address(48), kinds = frame.Address(144);
    const uint32_t made = frame.Address(208), nodes = frame.Address(5072);
    if (!True(Call(ctx, base, object_collision_setup, info, object)))
        return 0;
    Call(ctx, base, object_regions_by_node, nodes, Load32(physics + 8), 0u);
    const uint32_t model = Load32(info + 72);
    for (uint32_t i = 0; i < 8; ++i)
        Store32(done + i * 4, 0);

    // How each piece moves
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(model + 88)); ++i)
    {
        const uint32_t piece = Load32(model + 92) + i * kPieceBytes;
        uint32_t kind = True(all) ? kIsAsMade : uint32_t(Short(piece + 26)) + 2;
        if (leavesOut && kind != kIsAsMade)
        {
            const int32_t node = Short(piece);
            if (node == -1 || (Load16(Load32(model + 316) + uint32_t(node) * 12 + 4) & 1) == 0)
                kind = kIsOff;
        }
        Store8(kinds + i, kind);
    }

    // One body for everything when that is possible; else one for each node that no other body has taken yet
    uint32_t bodies = 0, largest = 0;
    Store32(count, 0);
    if (True(Call(ctx, base, object_make_body, physics, info, kNone, count, done, kinds, nodes, made)))
    {
        bodies = 1;
        largest = uint32_t(std::max(int32_t(Load32(count)), 0));
    }
    else
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(Load32(info + 72) + 312)); ++i)
        {
            if ((Load32(done + (i >> 5) * 4) & 1u << (i & 31)) != 0)
                continue;
            Store32(count, 0);
            if (True(Call(ctx, base, object_make_body, physics, info, i, count, done, kinds, nodes, made + bodies * kNewBytes)))
            {
                ++bodies;
                largest = uint32_t(std::max(int32_t(largest), int32_t(Load32(count))));
            }
        }

    if (bodies != 0)
    {
        // Make room for all of them at once, then add them
        if (int32_t(Load32(physics + 40) & 0x3FFFFFFF) < int32_t(bodies))
            Call(ctx, base, havok_array_reserve, physics + 32, bodies, kBodyBytes);
        for (uint32_t i = 0; i < bodies; ++i)
        {
            const uint32_t one = made + i * kNewBytes;
            Call(ctx, base, contacts_add, physics, Load32(one), one + 4, Load32(one + 68), Load8(one + 72), Load8(one + 73),
                Load8(one + 74));
        }
    }
    // Join them, and note that the object has its bodies now
    Call(ctx, base, body_parts_connect, physics, info);
    Store32(physics + 4, Load32(physics + 4) | kHasBodies);
    return largest;
})

// Gives where a piece of a body is: within the body, or as seen from another piece.
//   In:  r3 the object's physics; r4 which body; r5 the node whose piece is wanted; r6 the other piece's number; r7 where to put the matrix
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82259678, body_get_piece_matrix, {
    const uint32_t physics = ctx.r3.u32, out = ctx.r7.u32;
    const int32_t node = ctx.r5.s32, other = ctx.r6.s32;
    const uint32_t body = Load32(physics + 32) + ctx.r4.u32 * kBodyBytes, model = PhysicsModel(Data(ctx, Load32(physics + 8)));
    const int32_t count = int32_t(Load32(body + 16));
    // Which of the body's pieces those two are
    uint32_t first = kNone, second = kNone;
    for (uint32_t i = 0; int32_t(i) < count && (first == kNone || second == kNone); ++i)
    {
        const uint32_t piece = Load32(model + 92) + uint32_t(Byte(Load32(body + 12) + i)) * kPieceBytes;
        if (Short(piece) == node && first == kNone)
            first = i;
        if (Short(piece) == other && second == kNone)
            second = i;
    }

    // The library gives a piece with its matrix at +48
    const uint32_t shape = Load32(Load32(body + 64) + 16) + 16;
    GuestFrame frame(ctx, base, 1280 - 80);
    const uint32_t inverse = frame.Address(64), relative = frame.Address(0);
    const auto Get = [&](uint32_t which, uint32_t room) {
        return CallMethod(ctx, base, shape, 20, which, room);
    };
    if (second == 0 || first == 0)
    {
        // The first piece is the one that all others are measured from
        const uint32_t piece = Get(second == 0 ? first : second, frame.Address(128));
        TakeMatrix(out, piece + 48);
        return piece;
    }
    const uint32_t firstPiece = Get(first, frame.Address(128)), secondPiece = Get(second, frame.Address(640));
    Call(ctx, base, havok_transform_invert, inverse, firstPiece + 48);
    const uint32_t result = Call(ctx, base, havok_transform_multiply, relative, secondPiece + 48, inverse);
    TakeMatrix(out, relative);
    return result;
})

// Moves the bodies of an object that only follow the object to where their nodes are now.
//   In:  r3 object; r4 (byte) not 0 = put them there at once, 0 = let them move there during the next tick
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8225A5E8, object_move_following_bodies, {
    constexpr uint32_t kFollows = 6;  // how a body of the physics library moves
    const uint32_t object = ctx.r3.u32;
    const bool atOnce = True(ctx.r4.u32);
    const uint32_t handle = Load32(Data(ctx, object) + 160);
    if (handle == kNone)
        return object;
    GuestFrame frame(ctx, base, 416 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t info = frame.Address(32);  // {object, .., +8 its matrix, .., +72 the physics model, .., +80 its nodes, 52 bytes each}
    uint32_t result = Call(ctx, base, object_collision_setup, info, object);
    if (!True(result))
        return result;
    const uint32_t physics = PhysicsOf(handle);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(physics + 36)); ++i)
    {
        const uint32_t body = Load32(physics + 32) + i * kBodyBytes;
        if (Load8(Load32(body + 64) + 168) != kFollows || int32_t(Load32(body + 16)) <= 0)
            continue;
        const uint32_t piece = Load32(Load32(info + 72) + 92) + uint32_t(Byte(Load32(body + 12))) * kPieceBytes;
        if (atOnce)
        {
            // It stands still there
            Call(ctx, base, body_part_set_speed, physics, i, kZeroVector);
            Call(ctx, base, body_part_push, physics, i, kZeroVector);
        }
        const int32_t node = Short(piece);
        const uint32_t matrix = node == -1 ? info + 8 : Load32(info + 80) + uint32_t(node) * 52;
        if (atOnce)
        {
            const uint32_t turned = frame.Address(192);
            Call(ctx, base, placed_thing_get_transform, turned, matrix);
            result = Call(ctx, base, group_place_body, physics, i, turned);
        }
        else
        {
            const uint32_t turned = frame.Address(128), place = frame.Address(16), turn = frame.Address(176);
            const double ticks = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));  // per second
            Call(ctx, base, placed_thing_get_transform, turned, matrix);
            Call(ctx, base, havok_quaternion_from_matrix, place, turned);
            ctx.f1.f64 = ticks;
            result = Call(ctx, base, sub_826130C8, turn, place, 0u, Load32(Load32(physics + 32) + i * kBodyBytes + 64));
        }
    }
    return atOnce ? Call(ctx, base, body_update_all_parts, physics) : result;
})
// Wakes up all things in a box that lie still. Things that don't move are "asleep" in the physics library. When something near them
// changes, they have to find out what holds them.
//   In:  r3 filter: which kinds of things (a filter of the physics library)
//        r4 from: the box: {x, y, z, least and largest each}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8225A7D0, physics_wake_objects_in_box, {
    constexpr uint32_t kNotOwn = 0x80000000, kListKind = 21, kMostFound = 2048, kIsBody = 1;
    const uint32_t filter = ctx.r3.u32, from = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16608 - 80);
    const uint32_t touches = frame.Address(0), box = frame.Address(32), list = frame.Address(64);  // {where, how many, bits and room}
    for (uint32_t i = 0; i < 3; ++i)
    {
        Copy(box + i * 4, from + i * 8, 4);
        Copy(box + 16 + i * 4, from + i * 8 + 4, 4);
    }
    StoreFloat(box + 12, Real(kZero));
    StoreFloat(box + 28, Real(kZero));
    Store32(list, frame.Address(76));
    Store32(list + 4, 0);
    Store32(list + 8, kNotOwn | kMostFound);
    // Ask the physics library for everything in the box
    const uint32_t world = Load32(kHavokWorld), search = Load32(world + 84), rules = Load32(world + 108);
    CallMethod(ctx, base, search, 48, box, list);

    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list + 4)); ++i)
    {
        // From what the search knows to the body that it belongs to
        uint32_t found = Load32(Load32(list) + i * 8 + 4);
        found += uint32_t(Byte(found + 5));
        if (Load8(found + 24) != kIsBody)
            continue;
        const uint32_t body = found + uint32_t(Byte(found + 16));
        if (body == 0 || Load8(Call(ctx, base, sub_826259B0, touches, rules, Load32(body + 44), filter)) == 0)
            continue;
        const uint32_t physics = Call(ctx, base, havok_body_get_object, body);
        if (physics != kNone)
            Call(ctx, base, bodies_refresh_filter, PhysicsOf(physics), 1u);
    }
    const uint32_t result = Call(ctx, base, resources_make_room);
    // A list that needed more room than there was here has memory of its own
    const uint32_t room = Load32(list + 8);
    if ((room & kNotOwn) != 0)
        return result;
    const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
    return Call(ctx, base, havok_memory_free, memory, Load32(list), room * 8, kListKind);
})

// Says in which layer of the physics an object's bodies are. The layers decide who can touch whom.
//   In:  r3 the object
//        r4 size: how many players there are at most, or how large the object's group is: only used for crates and terminals
//   Out: r3 = the layer, 3 to 18
// (name unconfirmed)
H3_REPLACE_INT(8225A988, object_get_physics_layer, {
    constexpr uint32_t kBiped = 1 << 0, kVehicle = 1 << 1, kWeapon = 1 << 2, kEquipment = 1 << 3, kTerminal = 1 << 4, kMachine = 1 << 7;
    constexpr uint32_t kCrate = 1 << 10, kGiant = 1 << 12, kOther = 3;
    const uint32_t object = ctx.r3.u32, entry = ObjectEntry(ctx, object), type = ShiftBit(Load8(entry + 3)), data = Load32(entry + 12);
    const int32_t size = ctx.r4.s32;
    if ((type & (kCrate | kTerminal)) != 0)
    {
        if (size == 0)
            return kOther;
        // Whether the physics model says that it is special
        bool special = false;
        const uint32_t model = Load32(TagData(Load32(data)) + 64), physics = model != kNone ? Load32(TagData(model) + 60) : kNone;
        if (physics != kNone)
            special = (Load32(TagData(physics)) >> 1 & 1) != 0;
        if (size <= 1)
            return special ? 18 : 4;
        return special ? 17 : size < 5 ? 3 : 5;
    }
    // Each kind of object has a layer or two. Which of them counts is written in its tag
    if ((type & kVehicle) != 0)
        return 15 + (Load32(TagData(Load32(data)) + 780) >> 11 & 1);
    if ((type & kBiped) != 0)
    {
        if ((Load32(data + 276) >> 2 & 1) == 0)
            return 11;  // alive
        // What a dead character does now decides whether it is a loose body already
        const uint32_t state = Load32(data + uint32_t(Short(data + 358)));
        const uint32_t functions = state == kNone ? 0 : Load32(kMotorStates + state * 4), ask = Load32(functions + 36);
        GuestFrame frame(ctx, base, 96 - 80);
        const bool isOther = ask != 0 && True(CallIndirect(ctx, base, ask, object, uint32_t(size)));
        return isOther ? 13 : 14;
    }
    if ((type & (kMachine | kGiant)) != 0)
        return 9 + (Load32(data + 172) & 1);
    if ((type & (kWeapon | kEquipment)) == 0)
        return kOther;
    const uint32_t definition = TagData(Load32(data));
    if ((type & kEquipment) != 0 && (Load16(definition + 438) & 2) != 0)
        return 8;
    return 6 | (Load32(definition + 248) >> 3 & 1);
})

// Pushes an object out of the thing that it is stuck in, by trying further and further places.
//   In:  r3 the object
//        r4 from: the object that it comes from (such as the vehicle that somebody leaves), or -1
//   Out: r3 = 1 if there was a free place (1 byte)
// (name unconfirmed)
H3_REPLACE_INT(8225CE40, object_find_free_place, {
    constexpr uint32_t kLeastSize = 0x8200217C;  // 0.075
    constexpr uint32_t kWhat = 6, kPasses = 2, kTries = 4;
    const uint32_t object = ctx.r3.u32, from = ctx.r4.u32;
    GuestFrame frame(ctx, base, 352 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, object);
    Call(ctx, base, object_set_active, object);
    const uint32_t handle = Load32(data + 160);
    if (handle == kNone)
        return 0;
    const uint32_t physics = PhysicsOf(handle), number = MainBody(physics);
    if (number == kNone)
        return 0;
    const double size = Real(data + 44) > Real(kLeastSize) ? Real(data + 44) : Real(kLeastSize);

    // From where the body is to where its middle is
    const uint32_t body = Load32(Load32(physics + 32) + number * kBodyBytes + 64);
    const uint32_t middle = frame.Address(40), way = frame.Address(56), start = frame.Address(72), place = frame.Address(88);
    const uint32_t moved = frame.Address(32), fromPlace = frame.Address(104);
    const double x = Real(body + 224), y = Real(body + 228), z = Real(body + 232);
    StoreFloat(start, x);
    StoreFloat(start + 4, y);
    StoreFloat(start + 8, z);
    Call(ctx, base, body_get_center, physics, number, middle);
    StoreFloat(way, Single(Real(middle) - x));
    StoreFloat(way + 4, Single(Real(middle + 4) - y));
    StoreFloat(way + 8, Single(Real(middle + 8) - z));
    const uint32_t away = from != kNone ? Call(ctx, base, object_get_center_of_mass, from, fromPlace) : 0;

    // First so that it isn't on the other side of what it comes from; then anywhere
    const double none = Real(kZero);
    uint32_t result = 0;
    for (uint32_t pass = 0; pass < kPasses && !True(result); ++pass)
        for (uint32_t i = 1; i <= kTries && !True(result); ++i)
        {
            const double reach = Single(Single(double(i)) * size);
            const uint32_t main = Call(ctx, base, list_selected_index_get, physics);
            Store32(frame.Address(20), pass == 0 ? away : 0);
            Store32(frame.Address(28), pass == 0 ? from : kNone);
            Store8(frame.Address(15), 1);
            ctx.f1.f64 = none;
            ctx.f2.f64 = reach;
            result = Call(ctx, base, shape_test_way, physics, uint32_t(int32_t(int16_t(main))), kWhat, start, way, place, moved);
        }
    // There is room: move the object there
    if (True(result))
        Call(ctx, base, object_move_and_tell, object, place, 0u, 0u, moved, 0u);
    return result;
})

// Finds the body that belongs to the largest node of an object, up to a given one: the body that a piece of the object hangs on.
//   In:  r3 the object
//        r4 most: the node
//   Out: r3 = the body's number, or -1
// (name unconfirmed)
H3_REPLACE_INT(8225DC48, object_find_body_of_node, {
    const uint32_t object = ctx.r3.u32;
    const int32_t most = ctx.r4.s32;
    if (most == -1)
        return kNone;
    const uint32_t data = Data(ctx, object), definition = Load32(data);
    // From the object to its model, and from there to the pieces of its physics
    const uint32_t model = definition != kNone ? Load32(TagData(definition) + 64) : kNone;
    const uint32_t physicsModel = model != kNone ? Load32(TagData(model) + 60) : kNone;
    if (physicsModel == kNone || Load32(data + 160) == kNone)
        return kNone;
    // Take the largest node that isn't above the given one
    const uint32_t pieces = TagData(physicsModel), physics = PhysicsOf(Load32(data + 160));
    const int32_t count = int32_t(Load32(physics + 36));
    int32_t best = -1;
    uint32_t result = kNone;
    // Each body is made of several pieces, and each piece hangs on a node
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t body = Load32(physics + 32) + uint32_t(i) * kBodyBytes;
        for (int32_t j = 0; j < int32_t(Load32(body + 16)); ++j)
        {
            const int32_t node = Short(Load32(pieces + 92) + uint32_t(Byte(Load32(body + 12) + uint32_t(j))) * kPieceBytes);
            if (node != -1 && (best == -1 || (node <= most && node > best)))
            {
                best = node;
                result = uint32_t(i);
            }
        }
    }
    return result;
})

// Describes damage by a hit that an object has got from something it touches.
//   In:  r3 object; r4 {(16 bits) which body, (16 bits) which of its contacts}; r5 where to put the damage's record
//   Out: r3 = 1, or 0 when the hit was too weak or the level has no damage for it
// (name unconfirmed)
H3_REPLACE_INT(82260BC8, contact_make_damage, {
    constexpr uint32_t kContactBytes = 68, kEnough = 0x82022DB8;  // 0.4
    constexpr uint32_t kInstanceTable = kStructureTable + 68;
    constexpr uint32_t kOfLevel = 0x20000000, kHasPlace = 0x100, kWhat = 8, kForward = 0x8203AACC;
    const uint32_t object = ctx.r3.u32, packed = ctx.r4.u32, out = ctx.r5.u32, data = Data(ctx, object);
    const uint32_t physics = PhysicsOf(Load32(data + 160)), body = Load32(physics + 32) + uint32_t(int32_t(packed) >> 16) * kBodyBytes;
    // {what it touches, .., +14 (16 bits), .., +24 place, +36 direction, .., +65 and +66 (bytes) pieces, +67 (byte) which part of the
    // level}
    const uint32_t contact = Load32(body) + uint32_t(int32_t(int16_t(packed))) * kContactBytes;
    GuestFrame frame(ctx, base, 192 - 80);
    const uint32_t strong = frame.Address(0);
    Call(ctx, base, objects_get_blow, physics, uint32_t(Byte(contact + 65)), Load32(contact + 20), uint32_t(Byte(contact + 66)), strong,
        frame.Address(24), frame.Address(8));
    if (!(Real(strong) > Real(kEnough)))
        return 0;

    // Which surface that is: one of the level itself, or one of a shape that is used at several places in the level
    const uint32_t touched = Load32(contact), part = uint32_t(Byte(contact + 67)), low = touched & 0xFFFF;
    uint32_t place = kNone, surface = low, entry;
    if ((touched & 0xE0000000) == kOfLevel)
        entry = Load32(Load32(kStructureTable + (TlsSlot(ctx, tls::kThreadIndex) * 64 + part) * 4) + 64);
    else
    {
        place = low;
        surface = touched >> 16 & 0x1FFF;
        const uint32_t structure = TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12));
        const uint32_t shape = uint32_t(Short(Load32(structure + 436) + place * 120 + 52));
        entry = Load32(Load32(kInstanceTable + TlsSlot(ctx, tls::kThreadIndex) * 256 + part * 12) + shape * 184 + 84);
    }
    entry += surface * 12;  // {.., +6 and +8 (16 bits) what it is made of}
    const uint32_t broken = uint32_t(Short(entry + 8)), material = uint32_t(Short(entry + 6));

    // The level says which damage that is
    const uint32_t damage = Load32(Load32(kGameGlobalsTag) + 1320);
    if (damage == kNone)
        return 0;
    Call(ctx, base, object_placement_data_initialize, out, damage);
    Store32(out + 148, uint32_t(Byte(contact + 67)));
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(out + 48 + i, Load32(contact + 24 + i));
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(out + 36 + i, Load32(out + 48 + i));
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(out + 60 + i, Load32(contact + 36 + i));
    Call(ctx, base, vector3d_normalize_with_fallback, out + 60, kForward);
    Store8(out + 136, kWhat);
    Store16(out + 128, Load16(contact + 14));
    Store32(out + 4, Load32(out + 4) | kHasPlace);
    Store16(out + 32, Load16(data + 28));
    Store16(out + 34, Load16(data + 30));
    Store32(out + 152, place);
    Store16(out + 158, material);
    Store16(out + 156, broken);
    Store32(out + 160, surface);
    return 1;
})

// Damages an object that has fallen or has been hit by something, as much as the speed asks for.
//   In:  r3 settings {.., +24 least and +28 largest speed, +32 least and +36 largest damage}; r4 where it was hit; r5 object; f1 how long
//        it was in the air; f2 and f3 speeds, the larger one counts; r7 passed on to the effect; r10 (byte) not 0 = somebody else is to
//        blame; on the stack: that object
//   Out: r3 = 1 if it was damaged
// (name unconfirmed)
H3_REPLACE_INT(82261998, object_damage_by_speed, {
    constexpr uint32_t kLeastTime = 0x8202A1A4, kNoPlace = 0x827832DC, kBackward = 0x8203AAE4;  // 4.0
    constexpr uint32_t kFalls = 0x10000 | 0x4100, kIsSlow = 0x8000, kWhat = 8, kEffectOfDamage = 21;
    const uint32_t settings = ctx.r3.u32, point = ctx.r4.u32, object = ctx.r5.u32, materialIndex = ctx.r7.u32;
    const bool hasOther = True(ctx.r10.u32);
    const uint32_t other = Load32(ctx.r1.u32 + 84), damageTag = Load32(Load32(kGameGlobalsTag) + 1320);
    const double time = ctx.f1.f64, speed = ctx.f3.f64 > ctx.f2.f64 ? ctx.f3.f64 : ctx.f2.f64;
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12), definition = TagData(Load32(data));
    if (Load32(data + 160) == kNone || damageTag == kNone || !(time > Real(kLeastTime)) || !(speed > Real(settings + 24)))
        return 0;
    if (Single(Real(settings + 28) - Real(settings + 24)) < Real(kAlmostNothing))
        return 0;
    // Characters on foot aren't hurt in some states: in one kind of game, while they get in or out, and while they are thrown
    const uint32_t game = TlsSlot(ctx, kGame);
    if ((ShiftBit(Load8(entry + 3)) & 1) != 0 && Load32(data + 16) == kNone)
    {
        constexpr uint32_t kThrown = 11;
        const uint32_t riding = Load8(data + 1218);
        if (Load32(game + 16) == 2 || Load8(data + 1219) != 0 || riding == 4 || riding == 5)
            return 0;
        if (Load32(data + uint32_t(Short(data + 358))) == kThrown || riding == 6)
            return 0;
    }

    GuestFrame frame(ctx, base, 416 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t damage = frame.Address(48), isAboveAt = frame.Address(16), direction = frame.Address(24), found = frame.Address(208);
    Store16(damage + 128, 0xFFFF);
    const double least = Real(settings + 32);
    Call(ctx, base, object_placement_data_initialize, damage, damageTag);
    // As far between the least and the largest damage as the speed is between the two speeds
    const double most = Real(settings + 36), slow = Real(settings + 24);
    const double above = Single(Single(speed - slow) * Single(most - least));
    const double wanted = Single(Single(above / Single(Real(settings + 28) - slow)) + least);
    Store8(damage + 136, kWhat);
    const double strong = wanted > least ? wanted : least;
    StoreFloat(damage + 84, strong < most ? strong : most);
    Copy(damage + 48, point, 12);
    Copy(damage + 36, point, 12);
    if (hasOther)
    {
        Call(ctx, base, unit_get_damage_owner, other, damage + 8);
        Store32(damage + 20, other);
    }
    else
        Call(ctx, base, unit_get_damage_owner, object, damage + 8);

    const uint32_t bits = Load32(damage + 4) | kFalls;
    Store32(damage + 4, bits);
    ctx.f1.f64 = Real(damage + 84);
    Call(ctx, base, collision_get_damage, Load32(damage), object, 0u, isAboveAt);
    StoreFloat(damage + 92, ctx.f1.f64);  // what it is after the object's armor
    Store32(damage + 4, Load8(isAboveAt) != 0 ? bits & ~kIsSlow : bits | kIsSlow);  // is the speed above the limit?
    // In a network game only the host's console does the damage itself
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
        Call(ctx, base, object_cause_damage, damage, object, kNone, kNone, kNone, 0u);

    const uint32_t effect = Load32(definition + 140);
    if (effect == kNone || (Load32(data + 172) >> 7 & 1) == 0)
        return 1;
    // The sound and the sparks of the hit
    Copy(direction, data + 120, 12);
    Call(ctx, base, vector3d_normalize_with_fallback, direction, kBackward);
    const double shown = Real(damage + 84);
    Store32(frame.Address(4), found);
    Call(ctx, base, material_hit_find_effects, 0u, point, effect, uint32_t(Load16(kNoPlace)), materialIndex, 1u, kEffectOfDamage, 2u);
    Call(ctx, base, effects_start_three_at_place, found, point, direction, direction, data + 28, 0u);
    ctx.f1.f64 = shown;
    Call(ctx, base, sound_play_three_at_point, found, point, direction, direction, data + 28, object);
    return 1;
})

// Takes an object away from a list of the things that belong to something.
//   In:  r3 the list's owner; r4 object
//   Out: r3 = 1 if it was in there
// (name unconfirmed)
H3_REPLACE_INT(82263C78, owner_remove_object, {
    const uint32_t object = ctx.r4.u32, links = TlsSlot(ctx, tls::kObjectListEntries), size = Load32(links + 36);
    const uint32_t owner = TlsElement(ctx, tls::kObjectLists, ctx.r3.u32, 12);  // {.., +6 (16 bits) how many, +8 the first link}
    // Each link: {.., +4 the object, +8 the next link}
    uint32_t link = Load32(owner + 8);
    for (; link != kNone; link = Load32(Element(links, link, size) + 8))
        if (Load32(Element(links, link, size) + 4) == object)
            break;
    if (link == kNone)
        return 0;
    GuestFrame frame(ctx, base, 96 - 80);
    Call(ctx, base, data_list_remove_by_key, links, owner + 8, object);
    Store16(owner + 6, Load16(owner + 6) - 1);
    return 1;
})

// Whether a player is in the game, and is a character of the kind that the level begins with.
//   In:  r3 (16 bits) the player's number
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8226D188, player_has_starting_character, {
    constexpr uint32_t kPlayerBytes = 880;  // a slot
    const uint32_t player = ctx.r3.u32 & 0xFFFF;
    const uint32_t bit = (player & 63) > 31 ? 0 : 1u << (player & 31);
    if ((uint32_t(Short(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748)) & bit) == 0)
        return 0;
    const uint32_t object = Load32(TlsElement(ctx, kPlayers, player, kPlayerBytes) + 40);
    if (object == kNone)
        return 0;
    GuestFrame frame(ctx, base, 96 - 80);
    const uint32_t character = Call(ctx, base, multiplayer_mode_object_tag, 0u);
    return Load32(Data(ctx, object)) == character ? 1 : 0;
})

// Notes for the clean-up that an object lies around in the game, when the game mode is one that cleans up. Only the host's console
// does that in a network game.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822735E8, object_note_for_clean_up, {
    constexpr uint32_t kKinds = 0x40E, kNothing = 0xFFFF;  // vehicles, weapons, equipment and crates
    const uint32_t object = ctx.r3.u32;
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return object;
    const uint32_t state = TlsSlot(ctx, tls::kGameEngineGlobals);
    if (EngineOfMatch(ctx) == 0)
        return object;
    const uint32_t entry = ObjectEntry(ctx, object);
    if ((ShiftBit(Load8(entry + 3)) & kKinds) == 0)
        return object;
    // Only what comes from the map's list of things, and isn't noted yet
    const uint32_t data = Load32(entry + 12);
    if (Load16(data + 340) == kNothing || (Load16(data + uint32_t(Short(data + 340))) >> 3 & 1) != 0)
        return object;
    const uint32_t kind = Load16(data + 24);
    if (kind == kNothing && Load16(data + 22) == kNothing)
        return object;
    return Call(ctx, base, clean_up_add_object, state + 66872, kind, object);
})

// Empties the lists of things that lie around, when a new round begins.
//   In:  r3 lists: {512 records of 16 bytes: how many there are of each kind; 512 of 12 bytes: the things}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82274180, clean_up_lists_clear, {
    constexpr uint32_t kCount = 512, kBegun = 2, kTimeLeft = 10;
    const uint32_t lists = ctx.r3.u32, game = TlsSlot(ctx, kGame);
    GuestFrame frame(ctx, base, 144 - 80);
    // Only the host deletes things. The others get to know it over the network
    if (Load8(game + 20) == simulation::kClient)
        return Call(ctx, base, clean_up_lists_make_empty, lists);
    const uint32_t round = Load32(game + 16) == kBegun ? game + 568 : 0;
    if ((Load8(round + 260) & 4) == 0)
        return lists;
    uint32_t result = lists;
    for (uint32_t i = 0; i < kCount; ++i)
    {
        const uint32_t thing = lists + 8192 + i * 12;  // {object, (16 bits) how long, bits, .., +10 (16 bits) how long at most}
        result = Load32(thing);
        if (result != kNone)
            result = Call(ctx, base, object_delete, result);
        Store32(thing, kNone);
        Store16(thing + 4, 0);
        for (uint32_t byte = 6; byte < 10; ++byte)
            Store8(thing + byte, 0);
        Store16(thing + 10, kTimeLeft);
    }
    for (uint32_t i = 0; i < kCount; ++i)
    {
        const uint32_t kind = lists + i * 16;  // {bits, its number in the map's list, the object, (16 bits) how long}
        Store8(kind, 0);
        Store32(kind + 4, kNone);
        Store32(kind + 8, kNone);
        Store16(kind + 12, 0);
    }
    return result;
})

// Takes away the thing of one kind that has been lying around the longest; if there is none, makes a new one with a free note.
//   In:  r3 notes: 512 notes of 16 bytes: {.., +4 number in the map's list, .., +12 (2 bytes) time left: below 0 = lies around for ever}
//        r4: the kind
//        r5 spare: a note to use when none is found, or 0
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82274938, clean_up_replace_oldest, {
    constexpr uint32_t kCount = 512, kNoteBytes = 16;
    const uint32_t notes = ctx.r3.u32, spare = ctx.r5.u32;
    GuestFrame frame(ctx, base, 144 - 80);
    const uint32_t wanted = Call(ctx, base, map_get_tag_of_index, ctx.r4.u32);
    uint32_t result = wanted, note = 0;
    int32_t least = 0;
    // Which one of this kind has the least time left?
    for (uint32_t i = 0; i < kCount; ++i)
    {
        const uint32_t one = notes + i * kNoteBytes, number = Load32(one + 4);
        if (number == kNone || Short(one + 12) >= least)
            continue;
        result = Call(ctx, base, map_get_tag_of_index, uint32_t(int32_t(int16_t(number))));
        if (result == wanted)
        {
            least = Short(one + 12);
            note = one;
        }
    }
    // None of this kind: the given note, or the first free one
    if (note == 0)
        note = spare;
    for (uint32_t i = 0; i < kCount && note == 0; ++i)
        if (Load32(notes + i * kNoteBytes + 4) == kNone)
            note = notes + i * kNoteBytes;
    return note != 0 ? Call(ctx, base, clean_up_place_is_free, note) : result;
})

// Gives how long a thing of the map's list may lie around until it is taken away: the "abandonment time".
//   In:  r3 its number in the map's list
//   Out: r3 = the time in seconds, or 0
// (name unconfirmed)
H3_REPLACE_INT(82274BC8, map_item_get_abandonment_time, {
    constexpr uint32_t kOwnTime = 0x3FF;  // a slot; the bits of an item that has its own time
    const uint32_t item = ctx.r3.u32;
    GuestFrame frame(ctx, base, 208 - 80);
    const uint32_t description = frame.Address(16), first = frame.Address(4), second = frame.Address(0),
        variant = TlsSlot(ctx, tls::kGameEngineGlobals) + 120;
    Call(ctx, base, map_placement_construct, description);
    Call(ctx, base, map_variant_get_object, variant, item, description);
    // The time in the map's palette
    int32_t time = -1;
    if (True(Call(ctx, base, map_variant_placement_to_scenario, variant, item, first, second)))
    {
        const uint32_t entry = Call(ctx, base, scenario_get_multiplayer_settings, Load32(first), Load32(second));
        if (entry != 0)
            time = Short(entry + 12);
    }
    // The time in the definition of the thing itself
    int32_t usual = -1;
    const uint32_t tag = Call(ctx, base, map_get_tag_of_index, uint32_t(int32_t(int16_t(item))));
    if (tag != kNone)
    {
        const uint32_t definition = TagData(tag);
        if (definition != 0 && int32_t(Load32(definition + 236)) > 0)
            usual = Short(Load32(definition + 240) + 8);
    }
    if ((Load16(description) & kOwnTime) != 0)
        return Load8(description + 65);
    if (time > 0)
        return uint32_t(time);
    return uint32_t(std::max(usual, 0));
})

// Whether a thing isn't at its place in the map any more: somebody has taken it, or it was pushed away.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82274E80, object_has_left_its_place, {
    constexpr uint32_t kNear = 0x82033BC0;  // a slot; 0.25: the square of half a unit
    const uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return 0;
    GuestFrame frame(ctx, base, 256 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    // Something hidden, or somebody's weapon, doesn't count
    if (True(Call(ctx, base, multiplayer_object_get_owner_player, object, 0u)) || True(Call(ctx, base, object_is_placed_in_forge, object)))
        return 0;
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    if ((Load32(data + 276) >> 2 & 1) != 0 || True(Call(ctx, base, item_is_held, object))
        || True(Call(ctx, base, weapon_is_empty_and_free, object))) return 1;

    const uint32_t now = frame.Address(16), usual = frame.Address(0), description = frame.Address(32);
    Call(ctx, base, object_get_origin, object, now);
    const uint32_t placed = Call(ctx, base, definition_block_element_get, Load32(kScenario), Load8(entry + 3), uint32_t(Short(data + 22)));
    const int32_t number = Short(data + 24);
    if (number != -1)
    {
        // Its place in the variant of the map
        Call(ctx, base, map_placement_construct, description);
        Call(ctx, base, map_variant_get_placement_position, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, uint32_t(number), usual, 0u, 0u);
    }
    else
        Copy(usual, placed == 0 ? now : placed + 8, 12);  // its place in the level, if it has one
    const double x = Single(Real(usual) - Real(now)), y = Single(Real(usual + 4) - Real(now + 4)), z = Single(Real(usual + 8) - Real(now + 8));
    const double square = Single(y * y + Single(z * z + Single(x * x)));
    return square < Real(kNear) ? 0 : 1;
})

// Whether a thing can be taken away because nobody needs it or sees it.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82275018, object_is_garbage, {
    constexpr uint32_t kFar = 0x820242D4, kLargest = 0x82026480;  // 3.0 and 8.0
    constexpr uint32_t kBiped = 0, kVehicle = 1, kWeapon = 2, kEquipment = 3, kScenery = 6, kCrate = 10;
    const uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return 0;
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    if (Load32(data + 16) != kNone)
        return 0;  // it hangs on something
    GuestFrame frame(ctx, base, 176 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const bool isDead = (Load32(data + 276) >> 2 & 1) != 0, canGo = (Load32(data + 172) >> 9 & 1) != 0;
    const bool isOwned = True(Call(ctx, base, object_or_parent_is_hidden, object));
    // Whether a player is near, or can see it
    ctx.f1.f64 = Real(kFar);
    bool isNear = True(Call(ctx, base, players_are_near, data + 32));
    if (!isNear)
    {
        ctx.f1.f64 = Real(data + 44);
        ctx.f2.f64 = Real(kLargest);
        isNear = True(Call(ctx, base, players_near_may_see, data + 32));
    }
    bool isGarbage = false;
    switch (Load8(ObjectEntry(ctx, object) + 3))
    {
        case kBiped:
            isGarbage = isDead || Load32(data + 380) == kNone;  // nobody plays it
            break;
        case kVehicle:
            isGarbage = canGo && !True(Call(ctx, base, vehicle_has_rider, object)) && !isNear;
            break;
        case kWeapon:
        case kEquipment:
            isGarbage = !isOwned && !isNear;
            break;
        case kScenery:
        case kCrate:
            isGarbage = !isNear;
            break;
    }
    // Hidden things stay
    return isGarbage && !True(Call(ctx, base, multiplayer_object_get_owner_player, object, 0u)) ? 1 : 0;
})
