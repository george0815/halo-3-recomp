// Functions for lights, for parts that break off an object, for things that stick to others, for lunging at somebody, and for machines.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E83C0, vector3d_clamp_length);
H3_GAME_FUNCTION(820F4228, object_is_map_variant_placed);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F5AF0, object_damage_aftermath);
H3_GAME_FUNCTION(820FC838, object_refresh_clusters);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8210AB90, biped_get_collision_pill);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82129C18, object_get_relative_velocities);
H3_GAME_FUNCTION(821C0BE8, physics_model_joint_iterator_first);
H3_GAME_FUNCTION(821C0C58, physics_model_joint_iterator_next);
H3_GAME_FUNCTION(821C0D78, physics_model_joint_get);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(822002E8, zone_set_portal_map_offset);
H3_GAME_FUNCTION(82259FD0, object_regions_by_node);
H3_GAME_FUNCTION(82263810, model_find_region_by_physics_region);
H3_GAME_FUNCTION(822B1610, character_movement_set_way);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231B370, object_attach_to_bone);
H3_GAME_FUNCTION(8231C1B0, object_change_regions);
H3_GAME_FUNCTION(8231C2A0, object_choose_versions_again);
H3_GAME_FUNCTION(82327838, unit_plays_animation_79_or_80);
H3_GAME_FUNCTION(823336A0, light_new);
H3_GAME_FUNCTION(82335498, light_draw_data_add_to_buffer);
H3_GAME_FUNCTION(82335570, light_globals_add_to_buffer);
H3_GAME_FUNCTION(82336398, object_destroy_or_kill);
H3_GAME_FUNCTION(823367C0, object_break_shield);
H3_GAME_FUNCTION(82336950, object_break_completely);
H3_GAME_FUNCTION(82339C80, object_describe_hit);
H3_GAME_FUNCTION(8233C5D0, object_damage_constraint_is_set);
H3_GAME_FUNCTION(8233E470, damage_globals_add_to_buffer);
H3_GAME_FUNCTION(82344320, object_count_stuck_projectiles);
H3_GAME_FUNCTION(8236F0D0, biped_lunge_way_is_free);
H3_GAME_FUNCTION(823AB0A8, projectile_tell_stick);
H3_GAME_FUNCTION(824FA0D8, actor_notice_stuck_projectile);
H3_GAME_FUNCTION(8250CA68, reference_frame_attach_object);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kNoText = 0x820009C0;  // an empty text
    constexpr uint32_t kOneAndHalf = 0x82026484;  // 1.5
    constexpr uint32_t kNobody = 0x82029720;  // a description of who has done something: nobody
    constexpr uint32_t kQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kWidgetBits = 0x8273E31C;  // for each kind of small thing: what it needs
    constexpr uint32_t kWidgetWhere = 0x8273E350;  // for each kind of small thing: its function that tells where it is

    // In an object's data: the next object that hangs on the same one, the first that hangs on this one, bits about its damage, its kind
    constexpr uint32_t kNext = 8, kFirstChild = 12, kDamageBits = 276, kKind = 154;
    constexpr uint32_t kShieldIsBroken = 8, kIsDead = 4, kCannotDie = 0x10000;
    constexpr uint32_t kFixedOnes = 0x1003;  // kinds of objects: characters, vehicles and giants

    bool IsDead(uint32_t data) { return (Load32(data + kDamageBits) & kIsDead) != 0; }
    // Is it of one of these kinds? One bit for each kind
    bool IsOneOf(uint32_t data, uint32_t kinds) { return (ShiftBit(Signed8(Load8(data + kKind))) & kinds) != 0; }
}

// Creates the light that belongs to a marker in a part of the level.
//   In:  r3 part: the part of the level
//        r4 marker: the number of the marker
//   Out: r3 = the light, or kNone
H3_REPLACE_INT(82333CB0, light_new_for_structure_marker, {
    const uint32_t part = ctx.r3.u32, marker = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t level = TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12));
    // 2 bytes for each marker: the number of its light in the list of lights {.., +12 the tag}
    const uint32_t markers = Load32(level + 324), number = SignedShort(Load32(level + 348) + marker * 2);
    if (int32_t(number) < 0 || int32_t(number) >= int32_t(Load32(level + 332)))
        return kNone;
    const uint32_t lightTag = Load32(Load32(level + 336) + number * 16 + 12);
    if (lightTag == kNone)
        return kNone;
    // A marker: {its name, 32 letters, +32 how it is turned, +48 where it is}
    const uint32_t markerAt = markers + marker * 60, axes = frame.Address(0);
    Call(ctx, base, matrix3x3_from_quaternion, axes, markerAt + 32);
    ctx.f1.f64 = Real(kOne);
    const uint32_t light = Call(ctx, base, light_new, lightTag, kNone, kNone, markerAt + 48, axes, axes + 12);
    if (light == kNone)
        return light;
    // Note that it belongs to the level
    const uint32_t entry = TlsElement(ctx, tls::kLights, light, 228);
    Store16(entry + 2, Load16(entry + 2) | 64u);
    return light;
})

// Asks for memory for the third table of the lights, in the block with the game's state.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82335168, light_marks_allocate, {
    constexpr uint32_t kGameStateSetTls44 = 0x82333310;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, kNoSecondName, bytes, tls::kLightClusterFirst, kGameStateSetTls44);
})

// Gives the memory for the third table of the lights back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82335220, light_marks_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kLightClusterFirst + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Asks for memory for the table that tells which lights reach a part of the level.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82335248, cluster_lights_allocate, {
    constexpr uint32_t kGameStateConnectClusterLightReference = 0x82333328;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kClusterLights, kGameStateConnectClusterLightReference);
})

// Gives the memory back for the table of which lights reach a part of the level.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823352E8, cluster_lights_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kClusterLights + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Asks for memory for the table that tells which parts of the level a light reaches.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82335308, light_clusters_allocate, {
    constexpr uint32_t kGameStateConnectLightClusterReference = 0x82333340;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kLightClusters, kGameStateConnectLightClusterReference);
})

// Gives the memory back for the table of which parts of the level a light reaches.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823353B0, light_clusters_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kLightClusters + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Asks for memory for the list of lights, in the block with the game's state.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(823353D8, lights_allocate, {
    constexpr uint32_t kGameStateConnectLights = 0x82333358;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kLights, kGameStateConnectLights);
})

// Gives the memory for the list of lights back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82335478, lights_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kLights + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Asks for memory for what is needed to draw the lights, in the block that is shared with the part that draws.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82335498, light_draw_data_add_to_buffer, {
    constexpr uint32_t kGameStateSetNondetLightData = 0x82333370;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kDrawBlock, owner, name, secondName, bytes, tls::kLightData, kGameStateSetNondetLightData);
})

// Asks for memory for what is needed to draw the lights. (The same without a name for the group.)
//   In:  r3 part: gets the number of the part and its owner
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(82335538, light_draw_data_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, light_draw_data_add_to_buffer, part, name, kNoText, size);
})

// Gives the memory for what is needed to draw the lights back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82335550, light_draw_data_free, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t number = Load32(part + 4);
    Store32(tls::kLightData + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, number);
})

// Asks for memory for the facts about all lights, in the block with the game's state.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82335570, light_globals_add_to_buffer, {
    constexpr uint32_t kGameStateSetLightsGlobals = 0x82333380;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kLightGlobals, kGameStateSetLightsGlobals);
})

// Asks for memory for the facts about all lights. (The same without a name for the group.)
//   In:  r3 part: gets the number of the part and its owner
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(82335610, light_globals_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, light_globals_add_to_buffer, part, name, kNoText, size);
})

// Gives the memory for the facts about all lights back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82335628, light_globals_free, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t number = Load32(part + 4);
    Store32(tls::kLightGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, number);
})

// Deletes small things, such as antennas, that belong to no object and lie in parts of the level that are left.
//   In:  r3 oldParts: one bit for each part that is left
//   Out: r3 = a leftover
H3_REPLACE_INT(82335830, widgets_delete_in_parts, {
    const uint32_t oldParts = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kCanBeWithoutObject = 4, kKindSize = 64;
    // Where the thing is: {its object, +4 (byte) the part of the level, +8 the place}. And the search: {the table, .., +4 the handle}
    const uint32_t object = frame.Address(0), partOf = frame.Address(4), place = frame.Address(8), entry = frame.Address(32),
        search = frame.Address(36);
    Store32(search + 8, kNone);
    Store32(search + 4, kNone);
    Store32(search, TlsSlot(ctx, tls::kWidgets));
    while (true)
    {
        const uint32_t widget = Call(ctx, base, data_iterator_next, search);
        Store32(entry, widget);
        if (widget == 0)
            return 0;
        // Most kinds always hang on an object, and go with it
        const uint32_t kind = SignedShort(widget + 2) * kKindSize;
        if ((Load32(kWidgetBits + kind) & kCanBeWithoutObject) == 0)
            continue;
        const uint32_t whereFunction = Load32(kWidgetWhere + kind);
        if (whereFunction == 0)
            continue;
        // Ask it where it is, and to which object it belongs
        CallIndirect(ctx, base, whereFunction, Load32(widget + 4), place, partOf, object);
        if (Load32(object) != kNone || (ShiftBit(Signed8(Load8(partOf))) & oldParts) == 0)
            continue;
        CallIndirect(ctx, base, Load32(kAttachmentEnds + kind), Load32(widget + 4));
        Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kWidgets), Load32(search + 4));
    }
})

// Asks for memory for the list of small things that are attached to objects.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82336208, widgets_allocate, {
    constexpr uint32_t kGameStateConnectWidget = 0x82335648;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kWidgets, kGameStateConnectWidget);
})

// Gives the memory for the list of small things back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823362A8, widgets_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kWidgets + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(part + 4));
})

// Breaks the shield of an object, or makes it whole again.
//   In:  r3 the object
//        r4 isBroken: 1 to break it
//   Out: r3 = a leftover
H3_REPLACE_INT(82336708, object_set_shield_broken, {
    const uint32_t object = ctx.r3.u32, isBroken = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    if (True(isBroken))
    {
        // Nobody has done it, and nothing is known about the hit
        const uint32_t hit = frame.Address(0);
        SetToZero(hit, 60);
        return Call(ctx, base, object_break_shield, object, kNobody, hit);
    }
    const uint32_t data = Data(ctx, object);
    // Make it whole: only if it is broken. Its look changes with it
    if ((Load32(data + kDamageBits) & kShieldIsBroken) == 0)
        return object;
    Store32(data + kDamageBits, Load32(data + kDamageBits) & ~kShieldIsBroken);
    return Call(ctx, base, object_choose_versions_again, object, 0u, 2u, 0u, 1u);
})

// Lets an object not die, however much damage it gets.
//   In:  r3 the object
//        r4 isSo: 1 for not dying, 0 for normal
//   Out: r3 = a leftover
H3_REPLACE_INT(82337638, object_cannot_die, {
    const uint32_t object = ctx.r3.u32, isSo = ctx.r4.u32;
    if (object == kNone)
        return ctx.r3.u32;
    // It is too late for those that are dead
    const uint32_t data = Data(ctx, object);
    if (IsDead(data))
        return ctx.r3.u32;
    const uint32_t bits = Load32(data + kDamageBits);
    Store32(data + kDamageBits, True(isSo) ? bits | kCannotDie : bits & ~kCannotDie);
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(82339FAC, unused_function_82339fac, {
    return ctx.r3.u32;
})

// A part of an object got so much damage that something breaks off: breaks all objects that were created for one of its markers.
//   In:  r3 the object
//        r4 marker: the name of the marker
//   Out: r3 = a leftover
H3_REPLACE_INT(8233A848, object_break_attached_parts, {
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kIsFromModel = 1u << 26, kVariantSize = 56, kPlaceSize = 28;
    const uint32_t object = ctx.r3.u32, marker = ctx.r4.u32;
    const uint32_t data = Data(ctx, object), modelTag = Load32(TagData(Load32(data)) + 64);
    if (modelTag == kNone)
        return object;
    // The version of the model says which objects are made with it: {the marker where it hangs, .., +24 the kind of object}
    const uint32_t version = Load32(TagData(modelTag) + 104) + Signed8(Load8(data + 186)) * kVariantSize, count = Load32(version + 32);
    uint32_t last = object;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t place = Load32(version + 36) + i * kPlaceSize;
        if (Load32(place) != marker || Load32(place + 24) == kNone)
            continue;
        // Which of the objects that hang on it was made for this place?
        for (uint32_t child = Load32(data + kFirstChild), next = 0; child != kNone; child = next)
        {
            const uint32_t childData = Data(ctx, child);
            next = Load32(childData + kNext);
            if ((Load32(childData + 4) & kIsFromModel) == 0 || Signed8(Load8(childData + 215)) != i)
                continue;
            // Things of a changed map stay
            last = Call(ctx, base, object_is_map_variant_placed, child);
            if (!True(last))
                last = Call(ctx, base, object_break_completely, child, 0u, 0u, 0u, 0u);
        }
    }
    return last;
})

// Chooses one of the effects of damage with a name, by chance. Each has a weight: an effect with twice the weight comes twice as often.
//   In:  r3 section: the piece that is damaged: +244 how many effects, +248 the effects (20 bytes each: .., +8 the name, +12 the weight)
//        r4 answer: what is looked for: +4 the name
//        r5 used: one bit for each effect that must not be taken (16 bits)
//        r6 chosenAt: gets the bit of the effect (2 bytes)
//   Out: r3 = as it came
H3_REPLACE_INT(8233B3A8, damage_choose_effect_by_chance, {
    constexpr uint32_t kCount = 244, kEffects = 248, kEffectSize = 20, kName = 8, kWeight = 12;
    const uint32_t section = ctx.r3.u32, answer = ctx.r4.u32, used = ctx.r5.u32 & 0xFFFF, chosenAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    auto effectOf = [&](int32_t number) { return Load32(section + kEffects) + uint32_t(number) * kEffectSize; };
    // Has this effect the right name, and is it still free?
    auto isPossible = [&](int32_t number) {
        return (ShiftBit(uint32_t(number)) & used) == 0 && Load32(effectOf(number) + kName) == Load32(answer + 4);
    };
    const int32_t count = int32_t(Load32(section + kCount));
    // How much weight do all of them have together?
    double all = Real(kZero);
    for (int32_t i = 0; i < count; ++i)
        if (isPossible(i))
            all = Single(all + Real(effectOf(i) + kWeight));

    // Throw the dice, and go on until so much weight is reached
    const double wanted = Single(NextRandomUnit(TlsSlot(ctx, tls::kRandomState)) * all);
    double reached = Real(kZero);
    for (int32_t i = 0; i < count; ++i)
    {
        if (!isPossible(i))
            continue;
        reached = Single(reached + Real(effectOf(i) + kWeight));
        if (reached < wanted)
            continue;
        Store16(chosenAt, Load16(chosenAt) | ShiftBit(uint32_t(i)));
        break;
    }
    return section;
})

// Marks all effects of damage with a name.
//   In:  r3 section: the piece that is damaged: +244 how many effects, +248 the effects (20 bytes each)
//        r4 answer: what is looked for: +4 the name
//        r5 used: one bit for each effect that must not be taken
//        r6 chosenAt: gets the bits of the effects
H3_REPLACE_INT(8233B5C8, damage_choose_all_effects, {
    const uint32_t section = ctx.r3.u32, answer = ctx.r4.u32, used = ctx.r5.u32, chosenAt = ctx.r6.u32;
    constexpr uint32_t kCount = 244, kEffects = 248, kEffectSize = 20, kName = 8;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(section + kCount)); ++i)
    {
        if (Load32(Load32(section + kEffects) + i * kEffectSize + kName) != Load32(answer + 4))
            continue;
        // The right name: take it, if it is still free
        if (const uint32_t bit = ShiftBit(i); (uint16_t(used) & bit) == 0)
            Store16(chosenAt, Load16(chosenAt) | bit);
    }
    return ctx.r3.u32;
})

// Makes an object whole again: it lives, and pieces that were broken get their old look.
//   In:  r3 the object
//   Out: r3 = a leftover
H3_REPLACE_INT(8233C760, object_repair_damage, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kSections = 196, kSectionSize = 68, kBringsLookBack = 0x10, kStateSize = 8;
    // In a network game the host does it
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return object;
    const uint32_t data = Data(ctx, object), definition = Call(ctx, base, object_get_damage_info, object);
    Store32(data + kDamageBits, 0);
    if (definition == 0)
        return 0;
    uint32_t last = definition;
    const uint32_t states = data + SignedShort(data + 328);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + kSections)); ++i)
    {
        const uint32_t section = Load32(definition + kSections + 4) + i * kSectionSize;
        if ((Load32(section + 4) & kBringsLookBack) == 0)
            continue;
        // No damage any more, and the piece of the model that is noted for this case looks new again
        Store16(states + i * kStateSize, 0);
        if (const uint32_t region = SignedShort(section + 64); region != kNone)
            last = Call(ctx, base, object_change_regions, object, region, 0u, 1u);
    }
    return last;
})

// When a character has left a vehicle and nobody else sits in it: the vehicle gets at least a quarter of its health back, so that it can
// be used again. The parts of the character that were about to answer to damage (armor that falls off) begin anew.
//   In:  r3 unit: the character
//        r4 the vehicle
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8233C850, vehicle_repair_when_left, {
    constexpr uint32_t kBits = 276, kIsDead = 0x4, kVehicleBit4000 = 0x4000, kHealth = 248, kBipeds = 1, kPartSize = 8;
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, unit);
    if ((Load32(data + kBits) & kIsDead) != 0)
        return unit;
    // Look at everything that is fixed to the vehicle {.., +16 the object}. All are looked at, as in the original
    const uint32_t walk = frame.Address(0);
    Call(ctx, base, vehicle_passenger_iterator_new, walk, vehicle);
    bool isEmpty = true;
    while (True(Call(ctx, base, object_passenger_iterator_next, walk)))
        if ((ShiftBit(Signed8(Load8(Data(ctx, Load32(walk + 16)) + 154))) & kBipeds) != 0)
            isEmpty = false;
    // Somebody else still sits in it
    if (!isEmpty)
        return ctx.r3.u32;

    const uint32_t vehicleData = Data(ctx, vehicle);
    Store32(vehicleData + kBits, Load32(vehicleData + kBits) & ~kVehicleBit4000);
    if (const double quarter = Real(kQuarter); Real(vehicleData + kHealth) < quarter)
        StoreFloat(vehicleData + kHealth, quarter);
    // The parts {.., +2 (byte) damage, .., +6 (2 bytes) ..}, see object_update_damage (820DD9E0)
    const int32_t count = int32_t(SignedShort(data + 326) >> 3);
    const uint32_t parts = data + SignedShort(data + 328);
    for (int32_t i = 0; i < count; ++i)
        if (const uint32_t part = parts + uint32_t(i) * kPartSize; Load8(part + 2) != 0)
        {
            Store8(part + 2, 0);
            Store16(part + 6, 0);
        }
    return ctx.r3.u32;
})

// Finds all pieces of an object that hold together with one of its pieces: that one, those that a joint connects with it, those that a
// joint connects with them, and so on. A joint that is broken doesn't count. (Used when a part of a vehicle is shot off.)
//   In:  r3 the object
//        r4 region: the piece
//        r5 looseAt: gets the pieces that have no body in the physics, one bit for each
//   Out: r3 = one bit for each piece that holds together with it
H3_REPLACE_INT(8233C980, object_get_connected_regions, {
    constexpr uint32_t kRegionSize = 20, kBodySize = 176, kNodeSize = 68, kHasNoBody = 255;
    const uint32_t object = ctx.r3.u32, region = ctx.r4.u32, looseAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 17616);
    uint32_t found = ShiftBit(region);
    Store32(looseAt, 0);

    // An object without a model, or whose model has no physics: only the piece itself
    const uint32_t definition = TagData(Load32(Data(ctx, object)));
    if (Load32(definition + 64) == kNone)
        return found;
    const uint32_t model = TagData(Load32(definition + 64));  // {.., +60 its physics, .., +160 how many pieces, +164 the pieces, ..}
    if (Load32(model + 60) == kNone)
        return found;

    // For each node of the skeleton the bodies that hang on it: {numbers of bodies, 64 bytes, +64 how many}
    Call(ctx, base, object_regions_by_node, frame.Address(16), object, 1u);
    const auto Node = [&](uint32_t node) { return frame.Address(20) + node * kNodeSize; };
    const auto CountOf = [&](uint32_t node) { return int32_t(Load32(Node(node) + 64)); };
    const uint32_t physicsTag = Load32(model + 60), regionCount = Load32(model + 160);
    const uint32_t physics = TagData(physicsTag);
    for (uint32_t i = 0, pieces = Load32(model + 164); int32_t(i) < int32_t(regionCount); ++i)
        if (Load8(pieces + i * kRegionSize + 5) == kHasNoBody)
            Store32(looseAt, Load32(looseAt) | ShiftBit(i));
        else
            Store32(looseAt, Load32(looseAt) & ~ShiftBit(i));

    // To which piece does a body belong? The body knows its place in the physics, and the piece knows it, too
    const auto PieceOf = [&](uint32_t body) {
        const uint32_t place = SignedShort(Load32(physics + 92) + body * kBodySize + 2);
        const uint32_t itsModel = TagData(Load32(definition + 64)), pieces = Load32(itsModel + 164);
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(itsModel + 160)); ++i)
            if (Signed8(Load8(pieces + i * kRegionSize + 5)) == place)
                return i;
        return kNone;
    };
    // Two bodies hold together. If one of their pieces is found already and the other one isn't, that one is found now, too
    const auto Connect = [&](uint32_t firstBody, uint32_t secondBody) {
        if (firstBody == kNone || secondBody == kNone)
            return false;
        const uint32_t first = PieceOf(firstBody), second = PieceOf(secondBody);
        if (first == kNone || second == kNone || ((ShiftBit(first) & found) != 0) == ((ShiftBit(second) & found) != 0))
            return false;
        found |= ShiftBit(first) | ShiftBit(second);
        return true;
    };

    // Goes through all joints, and again from the beginning, until nothing new is found
    const uint32_t walk = frame.Address(0), which = frame.Address(4);  // which: the joint's kind and number, 2 bytes each
    for (bool hasNew = true; hasNew;)
    {
        hasNew = false;
        Store32(walk, TagData(Load32(model + 60)));
        Call(ctx, base, physics_model_joint_iterator_first, walk);
        while (const uint32_t joint = Call(ctx, base, physics_model_joint_get, Load32(walk), which))
        {
            const bool isBroken = True(Call(ctx, base, object_damage_constraint_is_set, object, SignedShort(which),
                SignedShort(which + 2)));
            const uint32_t firstNode = SignedShort(joint + 4), secondNode = SignedShort(joint + 6);
            if (!isBroken && firstNode != kNone && secondNode != kNone)
                // Every body on the one side with every body on the other side
                for (uint32_t i = 0; int32_t(i) < CountOf(firstNode); ++i)
                    for (uint32_t j = 0; int32_t(j) < CountOf(secondNode); ++j)
                        hasNew |= Connect(Signed8(Load8(Node(firstNode) + i)), Signed8(Load8(Node(secondNode) + j)));
            Call(ctx, base, physics_model_joint_iterator_next, walk);
        }
    }
    return found;
})

// Finds the piece of an object that holds all others: the one whose part of the skeleton comes first in the physics model.
//   In:  r3 the object
//   Out: r3 = the piece, or a huge number if there is none
H3_REPLACE_INT(8233CCD8, object_get_main_region, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kNothing = 0x7FFFFFFF, kBodySize = 144, kPartSize = 72, kShapeSize = 176;
    const uint32_t data = Data(ctx, object), body = Load32(data + 160);
    if (body == kNone)
        return kNothing;
    const uint32_t modelTag = Load32(TagData(Load32(data)) + 64);
    if (modelTag == kNone)
        return kNothing;
    // Only for objects that physics moves
    const uint32_t bodyAt = Load32(Load32(kPhysicsBodies) + 68) + uint16_t(body) * kBodySize;
    if ((Load32(bodyAt + 4) & 0x100) == 0)
        return kNothing;
    const uint32_t physicsTag = Load32(TagData(modelTag) + 60);
    if (physicsTag == kNone)
        return kNothing;
    const uint32_t partCount = Load32(bodyAt + 36), physicsModel = TagData(physicsTag);
    uint32_t region = kNothing, lowest = kNothing;
    for (uint32_t i = 0; int32_t(i) < int32_t(partCount); ++i)
    {
        // Each part of the body names its pieces of the physics model: {.., +12 their numbers, a byte each, +16 how many}
        const uint32_t partAt = Load32(bodyAt + 32) + i * kPartSize, count = Load32(partAt + 16);
        if (int32_t(count) <= 0)
            continue;
        const uint32_t numbers = Load32(partAt + 12), pieces = Load32(physicsModel + 92);
        for (uint32_t k = 0; int32_t(k) < int32_t(count); ++k)
        {
            // A piece begins with its bone (2 bytes); the bones are numbered from the root of the skeleton on
            const uint32_t piece = pieces + Signed8(Load8(numbers + k)) * kShapeSize, bone = SignedShort(piece);
            if (int32_t(bone) >= int32_t(lowest))
                continue;
            region = Call(ctx, base, model_find_region_by_physics_region, modelTag, SignedShort(piece + 2));
            lowest = bone;
        }
    }
    return region;
})

// Kills an object at once, with the damage that the game keeps for such cases.
//   In:  r3 the object
//   Out: r3 = a leftover
H3_REPLACE_INT(8233D2A8, object_kill_at_once, {
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);
    // The hit {the damage, +4 bits, .., +84 and +92 how hard, .., +128 the material (2 bytes)}, what else is known {.., +8 which part of the
    // body, .., +24, +32 and +40 how much, .., +48 bits, ..}, and the description for all who want to know
    constexpr uint32_t kIsCertain = 4, kKillsAlways = 64;
    const uint32_t what = frame.Address(0), hit = frame.Address(64), description = frame.Address(224);
    const uint32_t data = Data(ctx, object);
    if (IsDead(data))
        return object;
    // The game's general settings name the damage for it
    const uint32_t damageTag = Load32(Load32(Load32(kGameGlobalsTag) + 372) + 20);
    if (damageTag == kNone)
        return object;
    // A body that is falling already must not begin anew
    const bool isFalling = IsOneOf(data, kFixedOnes) && True(Call(ctx, base, unit_plays_animation_79_or_80, object));
    Store16(hit + 128, kNone);
    Call(ctx, base, object_placement_data_initialize, hit, damageTag);
    const double one = Real(kOne);
    StoreFloat(hit + 84, one);
    Store32(hit + 4, Load32(hit + 4) | kIsCertain);
    SetToZero(what, 60);
    StoreFloat(what + 32, one);
    StoreFloat(what + 40, one);
    StoreFloat(what + 24, Real(kLargest));
    Store16(what + 8, kNone);
    Store32(what + 48, Load32(what + 48) | kKillsAlways);
    // Kill it, and do all that follows
    Call(ctx, base, object_destroy_or_kill, object, hit, kNobody, what, 1u, 0u);
    Call(ctx, base, object_describe_hit, object, hit, what, description);
    if (isFalling)
        Store32(description + 76, 0);
    return Call(ctx, base, object_damage_aftermath, object, description);
})

// Asks for memory for the facts about damage, in the block for one level.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8233E470, damage_globals_add_to_buffer, {
    constexpr uint32_t kGameStateSetDamageGlobals = 0x823362C8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kDamageGlobals, kGameStateSetDamageGlobals);
})

// Asks for memory for the facts about damage. (The same without a name for the group.)
//   In:  r3 part: gets the number of the part and its owner
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(8233E510, damage_globals_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, damage_globals_add_to_buffer, part, name, kNoText, size);
})

// Gives the memory for the facts about damage back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8233E528, damage_globals_free, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t number = Load32(part + 4);
    Store32(tls::kDamageGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, number);
})

// Does nothing.
H3_REPLACE_INT(8233E698, unused_function_8233e698, {
    return ctx.r3.u32;
})

// Counts how many projectiles of one kind stick to an object, and to everything that is attached to it except characters.
//   In:  r3 the object
//        r4 projectileTag: the kind of projectile
//        r5 firstAt: gets the first one, or 0 if that is not wanted
//   Out: r3 = how many
H3_REPLACE_INT(82344320, object_count_stuck_projectiles, {
    const uint32_t object = ctx.r3.u32, projectileTag = ctx.r4.u32, firstAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kSticksTo = 192, kProjectileBits = 352, kDoesNotCount = 0x40, kCharacters = 1;
    uint32_t count = 0;
    for (uint32_t child = Load32(Data(ctx, object) + kFirstChild); child != kNone;)
    {
        const uint32_t data = Data(ctx, child);
        if (Load32(data) == projectileTag && Load32(data + kSticksTo) != kNone && (Load32(data + kProjectileBits) & kDoesNotCount) == 0)
        {
            // The caller may want to know one of them
            if (firstAt != 0 && Load32(firstAt) == kNone)
                Store32(firstAt, child);
            ++count;
        }
        // And those that stick to this one
        if (Load32(data + kFirstChild) != kNone && !IsOneOf(data, kCharacters))
            count += Call(ctx, base, object_count_stuck_projectiles, child, projectileTag, firstAt);
        child = Load32(data + kNext);
    }
    return count;
})

// A projectile that sticks to something comes loose: its time begins anew.
//   In:  r3 the projectile
//   Out: r3 = always 1
H3_REPLACE_INT(82344408, projectile_come_loose, {
    const uint32_t projectile = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kFirstTime = 412, kSecondTime = 428, kProjectileBits = 352, kSticks = 8;
    const double one = Real(kOne);
    const uint32_t data = Data(ctx, projectile);
    // Both of its clocks run from 1 again
    StoreFloat(data + kSecondTime, one);
    StoreFloat(data + kFirstTime, one);
    Store32(data + kProjectileBits, Load32(data + kProjectileBits) & ~kSticks);
    Call(ctx, base, objects_detach, projectile);
    return 1;
})

// Lets a projectile stick to an object, or to a wall. Grenades and needles begin to count down now. If enough of one kind stick to the
// same object, they explode together.
//   In:  r3 the projectile
//        r4 target: the object to which it sticks, or kNone
//        r5 bone: the bone of that object, or -1
//        r6 place: where
//        r7 direction: how it is turned
//   Out: r3 = a leftover
H3_REPLACE_INT(82344510, projectile_stick, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum { kGoesOffAlone = 1 << 2, kCombines = 1 << 3 };  // bits of its tag; needles combine: many of them make one big explosion
    enum { kIsStill = 1 << 3, kHasCombined = 1 << 6, kCombinesAtOnce = 1 << 7, kIsOnBoardedVehicle = 1 << 10 };  // bits of its state
    // Clocks of a projectile, from 0 to 1, and how much they go on in each tick: until it explodes, and how long others count that stick
    // there, too. And how much of its flight is over
    constexpr uint32_t kBits = 352, kFuse = 412, kFuseSpeed = 416, kCombineSpeed = 424, kFlown = 428;
    constexpr uint32_t kSettings = 248, kFuseTime = 272, kEnough = 290, kCombineTime = 292, kBoardedFuseTime = 512;  // in its tag
    constexpr uint32_t kBodyHasChanged = 2048, kUnitsAndGiants = 0x1003;
    const uint32_t projectile = ctx.r3.u32, target = ctx.r4.u32, bone = ctx.r5.u32, place = ctx.r6.u32, direction = ctx.r7.u32;
    GuestFrame frame(ctx, base, 176);
    const uint32_t data = Data(ctx, projectile), definition = TagData(Load32(data));
    // It comes off from where it was
    if (Load32(data + 16) != kNone)
        Call(ctx, base, objects_detach, projectile);

    // How many of this kind stick there already? Each of them begins to count down again. If they are enough, all explode together
    if (target != kNone && (Load32(definition + kSettings) & kCombines) != 0)
    {
        uint32_t count = 0;
        for (uint32_t other = Load32(Data(ctx, target) + 12); other != kNone;)
        {
            const uint32_t otherData = Data(ctx, other);
            if (Load32(otherData) == Load32(data) && (Load32(otherData + kBits) & kHasCombined) == 0)
            {
                StoreFloat(otherData + kFlown, Real(kZero));
                StoreFloat(otherData + kFuse, Real(kZero));
                ++count;
            }
            const int32_t enough = Short(definition + kEnough);
            if (enough != 0 && int16_t(count) >= enough)
            {
                Store32(data + kBits, Load32(data + kBits) | kCombinesAtOnce);
                break;
            }
            other = Load32(otherData + 8);
        }
    }

    // It doesn't move any more
    Call(ctx, base, object_move_and_tell, projectile, place, 0u, 0u, direction, 0u);
    Call(ctx, base, object_set_velocities_and_wake, projectile, kZeroVector, kZeroVector);
    Store32(data + kBits, Load32(data + kBits) | kIsStill);
    Call(ctx, base, object_set_fixed_in_physics, projectile, 1u);

    if (target != kNone)
    {
        // Attach it to the bone, or to the object as a whole
        Call(ctx, base, object_attach_to_bone, target, projectile, bone);
        uint32_t matrix;
        if (int16_t(bone) == -1)
            matrix = Call(ctx, base, object_get_world_matrix, target, frame.Address(16));
        else
        {
            const uint32_t targetData = Data(ctx, target);
            matrix = targetData + SignedShort(targetData + 316) + Signed16(bone) * 52;
        }
        // Turn the way that it flew (+360) into the space of the bone: its share along each of the three axes there
        const uint32_t way = data + 360;
        const double x = Real(way), y = Real(way + 4), z = Real(way + 8);
        for (uint32_t axis = 0; axis < 3; ++axis)
        {
            const uint32_t row = matrix + 4 + axis * 12;
            StoreFloat(way + axis * 4, Single(Real(row) * x + Single(Real(row + 8) * z + Single(Real(row + 4) * y))));
        }
        Call(ctx, base, object_changed, projectile, kBodyHasChanged);
        // A character notices it
        if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, target) + 3))) & kUnitsAndGiants) != 0)
            Call(ctx, base, actor_notice_stuck_projectile, target, projectile);
    }

    // How much of a time is over after each tick. Times of less than one tick are left out
    const auto SetSpeed = [&](uint32_t speedAt, double seconds) {
        const double ticks = Single(ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4)) * seconds);
        if (!(ticks < Real(kOne)))
            StoreFloat(speedAt, Single(Real(kOne) / ticks));
    };
    // Until it explodes, and until it is too late for others to join it
    double fuse = Real(kZero);
    if ((Load32(data + kBits) & kIsOnBoardedVehicle) == 0)
    {
        if ((Load32(definition + kSettings) & kGoesOffAlone) != 0)
            fuse = Real(definition + kFuseTime);
    }
    else
        fuse = Real(definition + kBoardedFuseTime);
    SetSpeed(data + kFuseSpeed, fuse);
    SetSpeed(data + kCombineSpeed, Real(definition + kCombineTime));
    return Call(ctx, base, projectile_tell_stick, projectile, target, bone, place, direction);
})

// Forgets everything that a character on two legs has noted for the network game.
//   In:  r3 unit: the character
H3_REPLACE_INT(82345180, biped_network_detach, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    // Two numbers of 16 bits, and what belongs to each of them
    Store16(data + 1098, kNone);
    Store32(data + 1104, kNone);
    Store16(data + 1108, kNone);
    Store16(data + 1110, kNone);
    Store32(data + 1112, kNone);
    Store32(data + 1116, kNone);
    Store32(data + 1120, kNone);
    Store32(data + 1100, kNone);
    return ctx.r3.u32;
})

// A character jumps forward at another one to hit it.
//   In:  r3 unit: the character
//        r4 target: the other one
//        r5 distance: is noted at 1236
//        r6 isForced: 1 to do it without checking
//   Out: r3 = a leftover
H3_REPLACE_INT(82346220, biped_begin_lunge, {
    constexpr uint32_t kIsLunging = 6, kIsCharacter = 0;  // a way of moving; a kind of object
    constexpr uint32_t kNoTest = 1 << 0, kIsAtPlayer = 1 << 1, kIsOnGround = 1 << 4, kHasBegun = 1 << 8;
    const uint32_t unit = ctx.r3.u32, target = ctx.r4.u32, distance = ctx.r5.u32;
    const bool isForced = True(ctx.r6.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, unit), movement = data + 1216;
    // Not while it does that already, and only at another character
    if (Load8(movement + 2) == kIsLunging || target == kNone || target == unit
        || Load8(ObjectEntry(ctx, target) + 3) != kIsCharacter)
        return 0;
    // Is something in between?
    const uint32_t targetData = Data(ctx, target);
    if (!isForced && !True(Call(ctx, base, biped_lunge_way_is_free, unit, target)))
        return 0;

    // It takes at most a speed of 1.5 along into the jump
    const uint32_t speed = frame.Address(0);
    Call(ctx, base, object_get_relative_velocities, unit, speed, 0u, 0u, 0u);
    ctx.f1.f64 = Real(kOneAndHalf);
    Call(ctx, base, vector3d_clamp_length, speed);

    // The numbers for this way of moving {.., +8 bits, .., +16 whom, +20 how far, +24 where it looks, +36 how fast it was}
    Call(ctx, base, character_movement_set_way, movement, kIsLunging);
    Store32(movement + 16, target);
    Store32(movement + 20, distance);
    Copy(movement + 24, data + 424, 12);
    Copy(movement + 36, speed, 12);
    uint32_t bits = Load32(movement + 8) & ~(kNoTest | kIsAtPlayer | kIsOnGround);
    if (isForced)
        bits |= kNoTest;
    if (Load32(targetData + 380) != kNone)
        bits |= kIsAtPlayer;
    if ((Load32(data + 372) & 1 << 22) == 0)
        bits |= kIsOnGround;  // (I am not sure what the bit at +372 means)
    Store32(movement + 8, bits | kHasBegun);
    return 0;
})

// Gives the shape of a character for hitting others: like its usual shape, but it ends at the height of a marker on the body.
//   In:  r3 unit: the character
//        r4 bottom: gets the lower end (three numbers)
//        r5 heightAt: gets the height
//        r6 widthAt: gets the width
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82347D88, biped_get_melee_pill, {
    const uint32_t unit = ctx.r3.u32, bottom = ctx.r4.u32, heightAt = ctx.r5.u32, widthAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    constexpr uint32_t kMeleeMarker = 158, kHeadMarker = 157, kPlaceOfMarker = 96;  // "autoaim_melee" and "head"
    const uint32_t marker = frame.Address(0), data = Data(ctx, unit);
    Call(ctx, base, biped_get_collision_pill, unit, bottom, heightAt, widthAt);
    // Some have a marker for it. For the others it is the head
    uint32_t count = Call(ctx, base, object_markers_get, unit, kMeleeMarker, marker, 1u, 0u);
    if (int16_t(count) != 1)
        count = Call(ctx, base, object_markers_get, unit, kHeadMarker, marker, 1u, 0u);
    if (int16_t(count) != 1)
        return count;
    // Right below or above the marker
    StoreFloat(bottom, Real(marker + kPlaceOfMarker));
    StoreFloat(bottom + 4, Real(marker + kPlaceOfMarker + 4));
    const double z = Real(marker + kPlaceOfMarker + 8);
    // Those that sit in something keep their height and get another lower end. For the others it is the other way round
    if (Load32(data + 16) != kNone)
        StoreFloat(bottom + 8, Single(z - Real(heightAt)));
    else
        StoreFloat(heightAt, Single(z - Real(bottom + 8)));
    return count;
})

// Gives a machine of the level what the level says about it: its bits, and when the way for computer characters has to be worked out
// anew.
//   In:  r3 the machine
//        r4 placement: its place in the level: +92 the bits, +108 the kind of way
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82348868, machine_place, {
    // How computer characters find ways around it: with discs that they avoid, as ground that they can walk on, as a hole in the
    // ground, or not at all (names as in the level editor, unconfirmed)
    enum Way : uint32_t { kDiscs = 0, kGround = 1, kHole = 2, kNothing = 3 };
    constexpr uint32_t kHasGround = 0x400000, kIsObstacle = 0x800000;
    const uint32_t machine = ctx.r3.u32, placement = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, machine), bits = data + 4;
    // The bits of the placement mean the same as those of the machine, but have other places {of the placement, of the machine}
    constexpr uint32_t kSame[][2] = {{0x01, 1}, {0x20, 2}, {0x02, 4}, {0x10, 8}, {0x04, 16}, {0x08, 32}, {0x40, 128}};
    for (const auto& [inPlacement, inMachine] : kSame)
        if ((Load32(placement + 92) & inPlacement) != 0)
            Store32(data + 552, Load32(data + 552) | inMachine);

    // The placement says 0: as the tag says, or 1 more than the tag would say. Both count the first three the other way round
    Store32(bits, Load32(bits) & ~(kHasGround | kIsObstacle));
    const uint32_t ofPlacement = SignedShort(placement + 108), tag = Load32(data);
    uint32_t setting = ofPlacement - 1;
    if (ofPlacement == 0)
        setting = tag != kNone ? SignedShort(TagData(tag) + 420) : 3;
    const uint32_t way = setting <= 2 ? 2 - setting : uint32_t(kNothing);
    if (way == kGround)
    {
        Store32(bits, Load32(bits) | kHasGround);
        Call(ctx, base, reference_frame_attach_object, machine);
    }
    if (way != kHole)
        Store32(bits, Load32(bits) | kIsObstacle);
    return Call(ctx, base, object_refresh_clusters, machine);
})

// Sets all bits of a machine to 0.
//   In:  r3 the machine
H3_REPLACE_INT(82348A60, machine_clear_bits, {
    const uint32_t machine = ctx.r3.u32;
    Store32(Data(ctx, machine) + 552, 0);
    return ctx.r3.u32;
})

// Prepares a new machine.
//   In:  r3 the machine
//   Out: r3 = always 1
H3_REPLACE_INT(82348A88, machine_new, {
    const uint32_t machine = ctx.r3.u32;
    // The definition's bits: one of them sets two bits of the object
    constexpr uint32_t kDefinitionBits = 402, kSetsBoth = 4;
    const uint32_t data = Data(ctx, machine), definition = TagData(Load32(data));
    const auto SetBit = [&](uint32_t bit) {
        const uint32_t bits = Load32(data + 4);
        Store32(data + 4, (Load16(definition + kDefinitionBits) & kSetsBoth) != 0 ? bits | bit : bits & ~bit);
    };
    SetBit(0x1000);
    SetBit(0x2000);
    // No openings between rooms yet that it can close: {the first one, how many, in which part of the level}
    Store16(data + 562, kNone);
    Store16(data + 564, 0);
    Store16(data + 566, kNone);
    return 1;
})

// A machine is deleted, such as a door: the openings between rooms that it could close are open now, for the picture and for sounds.
//   In:  r3 the machine
//   Out: r3 = a leftover
H3_REPLACE_INT(82348B28, machine_delete, {
    const uint32_t machine = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // In the machine: the first opening, how many, and in which part of the level
    constexpr uint32_t kFirstOpening = 562, kOpenings = 564, kPart = 566;
    const uint32_t data = Data(ctx, machine), first = SignedShort(data + kFirstOpening), count = SignedShort(data + kOpenings);
    if (int32_t(count) <= 0 || int32_t(first) >= int32_t(first + count))
        return machine;
    const uint32_t zoneSet = Load32(kZoneSet), scenario = Load32(kScenario);
    const double zero = Real(kZero), one = Real(kOne);
    uint32_t last = machine;
    for (uint32_t opening = first; int32_t(opening) < int32_t(SignedShort(data + kFirstOpening) + SignedShort(data + kOpenings)); ++opening)
    {
        // Which number has it in the level? This depends on the loaded parts
        const uint32_t part = SignedShort(data + kPart), which = Load32(Load32(scenario + 88) + zoneSet * 36 + 4);
        const uint32_t lists = Load32(Load32(scenario + 64) + which * 44 + 36), number = SignedShort(Load32(lists + part * 24 + 16) + opening * 2);
        // Both are kept in 16 bits: 6 for the part, 10 for the opening. One bit for each opening says that it is open
        const int16_t handle = int16_t((number & 0x3FF) | part << 10);
        const uint32_t portal = uint32_t(int32_t(uint32_t(uint16_t(handle)) << 22) >> 22);
        const uint32_t bits = TlsSlot(ctx, tls::kActivePortals) + uint32_t(handle >> 10) * 64 + uint32_t(int32_t(portal) >> 5) * 4;
        Store32(bits, Load32(bits) | ShiftBit(portal & 31));
        if (const uint32_t partNow = SignedShort(data + kPart); partNow != kNone)
        {
            // Sounds go through completely: 1, from 0 to 1, in 16 bits
            ctx.f1.f64 = zero;
            ctx.f2.f64 = zero;
            ctx.f3.f64 = one;
            const uint32_t loudness = Call(ctx, base, real_quantize, last, 0u, 0u, 16u, 0u, 0u);
            last = Call(ctx, base, zone_set_portal_map_offset, partNow, opening);
            Store16(TlsSlot(ctx, tls::kGameSound) + (last + 28) * 2, loudness);
        }
    }
    return last;
})

// Calls, for each part of which an object is made, the function at 64, if there is one: something about the object was changed.
//   In:  r3 the object
//   Out: r3 = a leftover
H3_REPLACE_INT(82349608, object_parts_call_64, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kParts = 172, kSomethingChanged = 64;
    const uint32_t kind = Load32(kObjectTypes + Signed8(Load8(Data(ctx, object) + kKind)) * 4);
    uint32_t last = object;
    // The list ends with 0
    for (uint32_t i = 0; Load32(kind + kParts + i * 4) != 0; ++i)
        if (const uint32_t function = Load32(Load32(kind + kParts + i * 4) + kSomethingChanged); function != 0)
            last = CallIndirect(ctx, base, function, object);
    return last;
})

// Prepares the kinds of objects at the start of the game. Each kind is made of several parts, like "object", "unit" and "biped". Links all
// parts together, and notes which kinds have which functions.
//   Out: r3 = a leftover
H3_REPLACE_INT(82349058, object_types_initialize, {
    constexpr uint32_t kKindCount = 14, kPartCount = 16, kParts = 172, kNext = 236;
    GuestFrame frame(ctx, base, 64);
    const auto Kind = [&](uint32_t which) { return Load32(kObjectTypes + which * 4); };
    // A kind has all bits that its parts have
    const auto TakeBits = [&](uint32_t kind, uint32_t part) { Store32(kind + 120, Load32(part + 120) | Load32(kind + 120)); };

    // Link the parts of all kinds into one long list, each part only once
    uint32_t linkAt = kObjectTypeParts;
    for (uint32_t which = 0; which < kKindCount; ++which)
    {
        const uint32_t kind = Kind(which);
        Store32(linkAt, kind);
        linkAt = kind + kNext;
        for (uint32_t index = 0; index < kPartCount; ++index)
        {
            const uint32_t part = Load32(kind + kParts + index * 4);
            if (part == 0)
                break;
            TakeBits(kind, part);
            if (Load32(part + kNext) == 0)
            {
                Store32(linkAt, part);
                linkAt = part + kNext;
            }
        }
    }
    Store32(linkAt, 0);

    // Let each part prepare itself
    for (uint32_t part = Load32(kObjectTypeParts); part != 0; part = Load32(part + kNext))
        if (const uint32_t prepare = Load32(part + 28); prepare != 0)
            CallIndirect(ctx, base, prepare);

    // Which kinds have a function at 116, or at 124? It is enough if one of their parts has it
    uint32_t have116 = 0;
    uint32_t have124 = 0;
    for (uint32_t which = 0; which < kKindCount; ++which)
    {
        const uint32_t kind = Kind(which), bit = ShiftBit(which);
        have116 = Load32(kind + 116) != 0 ? have116 | bit : have116 & ~bit;
        have124 = Load32(kind + 124) != 0 ? have124 | bit : have124 & ~bit;
        for (uint32_t index = 0; index < kPartCount; ++index)
        {
            const uint32_t part = Load32(kind + kParts + index * 4);
            if (part == 0)
                continue;
            TakeBits(kind, part);
            if (Load32(part + 116) != 0)
                have116 |= bit;
            if (Load32(part + 124) != 0)
                have124 |= bit;
        }
    }
    Store32(kTypesThatNoteLeaving, have124);
    Store32(kTypesThatAreTold, have116);

    // For each kind: which other kinds have something to do with it?
    for (uint32_t which = 0; which < kKindCount; ++which)
    {
        const uint32_t kind = Kind(which);
        Store32(kind + 240, 0);
        for (uint32_t other = 0; other < kKindCount; ++other)
            if ((Load32(Kind(other) + 120) & ShiftBit(which)) != 0)
                Store32(kind + 240, ShiftBit(other) | Load32(kind + 240));
    }
    return 0;
})
