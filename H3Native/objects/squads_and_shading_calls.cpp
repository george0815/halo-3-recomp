// Medium-sized functions from many places: squads that notice somebody, AI characters that join a group, cameras, lights, sounds
// that fade, small physics tasks, and constants that are sent to the graphics chip.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/graphics_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_ai.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D590, collision_test_between);
H3_GAME_FUNCTION(8209E7E0, place_is_blocked);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AFAF0, prop_reference_get_visibility_record);
H3_GAME_FUNCTION(820B7EB8, actor_get_destination_radius);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820C1E48, actor_find_way_around);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820CC5B0, creature_find_way_and_tell);
H3_GAME_FUNCTION(820D4C50, ai_handle_get_actor);
H3_GAME_FUNCTION(820D9470, unit_choose_next_weapon);
H3_GAME_FUNCTION(820EA4F8, function_evaluate);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820F58A8, sorted_list_find);
H3_GAME_FUNCTION(820F8B88, sound_get_maximum_distance);
H3_GAME_FUNCTION(820F9298, sound_get_minimum_distance);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82103258, placed_thing_get_transform);
H3_GAME_FUNCTION(8211AB20, squad_actor_iterator_new);
H3_GAME_FUNCTION(8211AB80, squad_actor_iterator_next);
H3_GAME_FUNCTION(82128430, sound_source_get);
H3_GAME_FUNCTION(8212BC50, hud_intro_scale_get);
H3_GAME_FUNCTION(82145ED8, rasterizer_wait_for_fence);
H3_GAME_FUNCTION(82147430, visible_list_next);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(821479C0, device_take_ring_room);
H3_GAME_FUNCTION(82148950, screen_scale_and_offset);
H3_GAME_FUNCTION(82148C88, camera_get_projection);
H3_GAME_FUNCTION(8214BCF0, effect_inputs_update);
H3_GAME_FUNCTION(8214C310, device_set_shader_threads);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214D5B0, device_set_pixel_shader);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82152328, device_set_camera);
H3_GAME_FUNCTION(82153D28, render_state_push);
H3_GAME_FUNCTION(82159F78, draw_list_add_object);
H3_GAME_FUNCTION(8215FEB8, picture_read_point);
H3_GAME_FUNCTION(821638F8, draw_list_add_collected_objects);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(821689E8, device_set_depth_test_enable);
H3_GAME_FUNCTION(82168A20, device_set_stencil_enable);
H3_GAME_FUNCTION(82168A58, device_set_slope_scaled_depth_bias);
H3_GAME_FUNCTION(82168B00, device_set_depth_bias);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168D98, view_clear_colors_and_depth);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216ED90, device_set_hi_stencil_bit_2);
H3_GAME_FUNCTION(8216FA20, device_set_stencil_function);
H3_GAME_FUNCTION(8216FA40, device_set_stencil_reference);
H3_GAME_FUNCTION(8216FA58, device_set_stencil_depth_fail_operation);
H3_GAME_FUNCTION(8216FA80, device_set_stencil_pass_operation);
H3_GAME_FUNCTION(8216FAA0, device_set_stencil_fail_operation);
H3_GAME_FUNCTION(8216FAC8, device_set_stencil_read_mask);
H3_GAME_FUNCTION(8216FAE0, device_set_stencil_write_mask);
H3_GAME_FUNCTION(8216FAF8, device_set_hi_stencil_bit_3);
H3_GAME_FUNCTION(82170020, render_globals_reset);
H3_GAME_FUNCTION(82170880, parts_draw_step);
H3_GAME_FUNCTION(821713F0, part_draw_if_visible);
H3_GAME_FUNCTION(82172E70, render_state_pop);
H3_GAME_FUNCTION(82176110, parts_draw_transparent);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(821798D0, scene_draw_solid);
H3_GAME_FUNCTION(8217A6C0, device_write_registers);
H3_GAME_FUNCTION(8217F810, see_through_things_draw);
H3_GAME_FUNCTION(8217FE30, draw_list_sort);
H3_GAME_FUNCTION(82183938, visibility_question_ask);
H3_GAME_FUNCTION(82185FF0, bitmap_reference_get_image_texture);
H3_GAME_FUNCTION(821929C0, device_begin_pieces_after_last);
H3_GAME_FUNCTION(82192F30, packed_counts_get);
PPC_EXTERN_FUNC(sub_82192F58);  // rasterizer_swap
H3_GAME_FUNCTION(82195780, screen_update_brightness);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(821A35D0, sound_fade_out);
H3_GAME_FUNCTION(821BC038, geometry_add);
H3_GAME_FUNCTION(821DCD40, player_touch_thing);
H3_GAME_FUNCTION(821E5040, critical_section_scope_enter);
H3_GAME_FUNCTION(821F1FA8, font_block_get);
H3_GAME_FUNCTION(821F2C60, font_letter_is_valid);
H3_GAME_FUNCTION(821FA140, sound_group_end);
H3_GAME_FUNCTION(822058B8, camera_get_collision_bits);
H3_GAME_FUNCTION(8221D948, resource_half_delete);
H3_GAME_FUNCTION(8223DCF8, sound_choose_variant);
H3_GAME_FUNCTION(8223DFF8, sound_permutation_get_duration);
H3_GAME_FUNCTION(82242710, object_get_havok_proxy);
H3_GAME_FUNCTION(82250ED0, physics_copy_body);
H3_GAME_FUNCTION(82255000, group_get_bounds);
H3_GAME_FUNCTION(8225A988, object_get_physics_layer);
H3_GAME_FUNCTION(822AE850, resource_half_release);
H3_GAME_FUNCTION(822B7830, beam_property_evaluate);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(8231CB70, object_players_would_notice);
H3_GAME_FUNCTION(8232A728, unit_set_weapon);
H3_GAME_FUNCTION(8234ACB0, weapon_has_ammo);
H3_GAME_FUNCTION(8234B158, weapon_can_be_dual_wielded);
H3_GAME_FUNCTION(823512D0, weapon_battery_is_empty);
H3_GAME_FUNCTION(8235CE28, item_take_in_hand);
H3_GAME_FUNCTION(8235CE88, object_put_on_other);
H3_GAME_FUNCTION(8245BF50, device_end_hidden_test);
H3_GAME_FUNCTION(82469D60, mesh_part_set_shader);
H3_GAME_FUNCTION(824FB860, command_script_new);
H3_GAME_FUNCTION(824FBD30, actor_add_command_script);
H3_GAME_FUNCTION(824FBE40, actor_end_command_script);
H3_GAME_FUNCTION(824FCD58, command_script_ask_orders);
H3_GAME_FUNCTION(825006F0, actor_set_active);
H3_GAME_FUNCTION(82504C30, actor_set_flag_2616_bit_11);
H3_GAME_FUNCTION(825061D8, ai_reference_iterator_new);
H3_GAME_FUNCTION(825063C0, squad_iterator_next_filtered);
H3_GAME_FUNCTION(825157B0, actor_path_direction_update);
H3_GAME_FUNCTION(82515A18, actor_path_check_end);
H3_GAME_FUNCTION(82519920, actor_take_seat);
H3_GAME_FUNCTION(8251ACF0, actor_take_place_at_object);
H3_GAME_FUNCTION(8251AE28, actor_forget_target_slot);
H3_GAME_FUNCTION(8251B658, ground_find_along);
H3_GAME_FUNCTION(82521488, speech_choose_line);
H3_GAME_FUNCTION(82522430, unit_get_importance);
H3_GAME_FUNCTION(8252A068, surface_matrix_get);
H3_GAME_FUNCTION(82539020, behavior_post_postcombat_decide);
H3_GAME_FUNCTION(8254AFF0, squad_place_members);
H3_GAME_FUNCTION(82557F90, clump_compare_strength);
H3_GAME_FUNCTION(82564ED8, actor_say_for_clump);
H3_GAME_FUNCTION(8257B688, matches_get_level);
H3_GAME_FUNCTION(8257B8E0, experience_get_rank);
H3_GAME_FUNCTION(8257BB58, skill_values_to_percent);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A5420, D3D_SetRenderState6bit);
H3_GAME_FUNCTION(825A6730, D3DDevice_SetClipPlane);
H3_GAME_FUNCTION(82649B90, havok_body_set_transform);
PPC_EXTERN_FUNC(sub_825A9928);
PPC_EXTERN_FUNC(sub_825AA6B8);
PPC_EXTERN_FUNC(sub_825AA9D0);

namespace
{
    namespace entry_points = h3::native::entry_points;  // ways of drawing
    namespace shaders = h3::native::shaders;  // the game's own shaders
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    namespace vertex_types = h3::native::vertex_types;  // what is known about each corner
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::ForgetDestination;
    using h3::native::ai::wishes::LookAt;
    using h3::native::ai::wishes::LookAtVector;
    namespace wishes = h3::native::ai::wishes;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    using objects::TruncateToInt32;


    // An entry in the table of everything that has physics
    uint32_t BodyEntry(uint32_t handle) { return Load32(Load32(kPhysicsBodies) + 68) + (handle & 0xFFFF) * 144; }

    // Shifts a whole register to the left as the console does: by 64 or more, nothing is left
    uint64_t ShiftLeft64(uint64_t value, uint32_t by) { return by > 63 ? 0 : value << by; }
}

// Wakes a squad's characters up, once: notes whether that has worked, and tells the objective of the level that the squad belongs to.
//   In:  r3 the squad
//   Out: r3 1 if somebody is awake (or this was already worked out)
// (name unconfirmed)
H3_REPLACE_INT(8254D740, squad_wake_up, {
    const uint32_t handle = ctx.r3.u32, squad = TlsElement(ctx, tls::kSquads, handle, 176);
    // Bit 0x80: somebody is awake. It stays until something clears it
    if ((Load16(squad + 2) & 0x80) == 0)
    {
        Store16(squad + 2, Load16(squad + 2) | 0x80);
        // Go through its members, and wake those that aren't awake (+9)
        GuestFrame frame(ctx, base, 48);
        const uint32_t search = frame.Address(0);  // +4 is the character that was found
        Call(ctx, base, squad_actor_iterator_new, search, handle, 0u);
        bool awake = false;
        while (const uint32_t actor = Call(ctx, base, squad_actor_iterator_next, search))
            if (Load8(actor + 9) != 0 || True(Call(ctx, base, actor_set_active, Load32(search + 4), 1u)))
                awake = true;
        if (awake)
            Store32(squad + 124, Load32(TlsSlot(ctx, kGameTime) + 12));  // when that was
        else
            Store16(squad + 2, Load16(squad + 2) & ~0x80u);
        // The squad's objective has to look again at who does what
        const int32_t objective = Short(squad + 96);
        if (objective >= 0 && objective < int32_t(Load32(Load32(kScenario) + 1820)))
            Store8(Load32(TlsSlot(ctx, tls::kObjectives) + 68) + uint32_t(objective) * 10 + 8, 1);
    }
    return uint32_t(Load16(squad + 2) >> 7 & 1);
})

// Ends the drawing of a picture: gives the finished picture to the screen, or only waits until the chip has done its work.
//   Out: r3 1
// (name unconfirmed)
H3_REPLACE_INT(82192880, picture_finish, {
    GuestFrame frame(ctx, base, 48);
    // If the chip is counting how much it draws: end that, and read the two numbers
    auto endCounting = [&](uint32_t place) {
        if (Load32(kShaderThreadMode) == 0)
            return;
        Store32(kShaderThreads, 0);
        Store32(kShaderThreads + 4, 0);
        Call(ctx, base, device_set_shader_threads, Load32(kDevice), 0u, 0u, 0u);
        Store32(kShaderThreadMode, 0);
        Call(ctx, base, packed_counts_get, Load32(kDevice), place, kShaderThreads, kShaderThreads + 4);
    };
    // Copy it out of the chip, and show it
    if (Load8(kShadersAreReady) == 0)
    {
        endCounting(frame.Address(4));
        Call(ctx, base, sub_825A9928, Load32(kDevice));
    }
    else
    {
        const uint32_t picture = Load32(Call(ctx, base, drawing_table_find_entry, kDrawTargetTable, 1u) + 4);
        Call(ctx, base, device_begin_pieces_after_last, Load32(kDevice));
        Call(ctx, base, surface_copy_to_memory, surfaces::kDisplay, surfaces::kNone, 0u, 0u, 0u);
        endCounting(frame.Address(0));
        Call(ctx, base, sub_82192F58, Load32(kDevice), picture, 0u);
    }
    // Say that this picture is done
    Store8(kDrawingHasEnded, 1);
    Call(ctx, base, screen_update_brightness);
    return 1;
})

// Tells where a sound comes from and how far it can be heard.
//   In:  r3 what plays it; r4 where to put it: {+0 bits, +3 kind, +4 a number, .., +60 near distance, +64 far distance}
// (name unconfirmed)
H3_REPLACE_INT(821FA7D8, sound_channel_get_place, {
    const uint32_t out = ctx.r4.u32, channel = Load32(Load32(kPendingSounds) + 68) + (ctx.r3.u32 & 0xFFFF) * 20;
    uint32_t result = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t kind = uint32_t(Byte(channel + 3));
    if (kind == 0)
    {
        // It has no place: only how loud it is
        Store8(out + 3, 0);
        StoreFloat(out + 4, Real(channel + 12));
        Store32(out + 8, 0);
        return result;
    }
    // It hangs on an object: another function finds out where that is
    if (kind != 1)
        return Call(ctx, base, sound_source_get, Load32(channel + 12), out);
    // One of the played sounds: copy its place
    const uint32_t sound = Element(Load32(kPlayedSounds), Load32(channel + 12), 192), place = sound + 24;
    if (out == place)
        return result;
    result = Call(ctx, base, memory_copy, out, place, 76u);
    uint32_t bits = Load16(out);
    // Without this bit nobody needs the distances
    if ((bits & 0x100) == 0)
        return result;
    // Bits 4 and 8: it has distances of its own. Otherwise the kind of sound tells them
    if ((Load16(place) & 4) == 0)
        result = Call(ctx, base, sound_get_minimum_distance, Load32(sound + 12));
    else
        ctx.f1.f64 = Real(place + 60);
    StoreFloat(out + 60, ctx.f1.f64);
    bits |= 4;
    Store16(out, bits);
    if ((Load16(place) & 8) == 0)
        result = Call(ctx, base, sound_get_maximum_distance, Load32(sound + 12));
    else
        ctx.f1.f64 = Real(place + 64);
    StoreFloat(out + 64, ctx.f1.f64);
    Store16(out, bits | 0x208);
    return result;
})

// The box around an object, and which kind of thing it is for the physics.
//   In:  r3 the object; r4 where to put the box: {from x, to x, from y, to y, from z, to z}
//   Out: r3 the kind
// (name unconfirmed)
H3_REPLACE_INT(8225AC50, object_get_box, {
    const uint32_t object = ctx.r3.u32, box = ctx.r4.u32, handle = Load32(Data(ctx, object) + 160);
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t hasBox = 0, kind = 3, which = 0;
    bool known = false;
    // Its body in the physics knows both
    if (handle != kNone)
    {
        const uint32_t body = BodyEntry(handle);
        hasBox = Call(ctx, base, group_get_bounds, body, box);
        which = uint32_t(Byte(body + 14));
        if (int32_t(Load32(body + 36)) > 0)
        {
            known = true;
            kind = Load32(Load32(Load32(body + 32) + 64) + 44) & 31;
        }
    }
    // No body, or one without parts: the type of object says which kind it would be
    if (!known)
        kind = Call(ctx, base, object_get_physics_layer, object, which);
    if (True(hasBox))
        return kind;
    // Without a body: a box around its sphere (+32 the middle, +44 the radius)
    const uint32_t data = Data(ctx, object);
    const double radius = Real(data + 44), x = Real(data + 32), y = Real(data + 36), z = Real(data + 40);
    StoreFloat(box + 4, Single(x + radius));
    StoreFloat(box, Single(x - radius));
    StoreFloat(box + 12, Single(y + radius));
    StoreFloat(box + 8, Single(y - radius));
    StoreFloat(box + 16, Single(z - radius));
    StoreFloat(box + 20, Single(z + radius));
    return kind;
})

// Lets an AI character follow a command script: a script of the level that says step by step what it does.
//   In:  r3 the character; r4 which script; r5 the script that asked for this
//   Out: r3 the new entry, or NONE
// (name unconfirmed)
H3_REPLACE_INT(824FBB30, actor_begin_command_script, {
    const uint32_t handle = ctx.r3.u32, script = ctx.r4.u32, above = ctx.r5.u32;
    const uint32_t actor = Actor(ctx, handle), running = Load32(kScriptOwner);
    // The character's own script asks for this, and that can't be ended while it runs: mark all its scripts, and let the new one wait
    if (running != 0 && Call(ctx, base, ai_handle_get_actor, running) == handle)
    {
        for (uint32_t one = Load32(actor + 2688); one != kNone;)
        {
            const uint32_t entry = TlsElement(ctx, tls::kCommandScripts, one, 392);
            one = Load32(entry + 16);
            Store8(entry + 21, 1);
        }
        return Call(ctx, base, actor_add_command_script, handle, script, above);
    }
    const uint32_t made = Call(ctx, base, command_script_new, handle, uint32_t(int32_t(int16_t(script))), above);
    if (made == kNone)
        return made;
    // End all scripts that it followed before
    while (Load32(actor + 2688) != kNone)
        Call(ctx, base, actor_end_command_script, handle, Load32(actor + 2688));
    Store32(actor + 2688, made);
    Store32(actor + 2692, made);
    Call(ctx, base, command_script_ask_orders, handle, 7u, 0x824FCF80u, made);
    // And forget where it wanted to go: the script decides that now
    ForgetDestination(ctx, base, actor);
    return made;
})

// Chooses who of the characters in the same group says something about what has just happened.
//   In:  r3 the list of all lines; r4 what has happened {.., +48 the AI character that has done it}; r5 the rule; r6 to r9 where to put
//        the sound, the line, how well it fits and how important the speaker is
//   Out: r3 = the unit, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82522DC8, speech_choose_from_group, {
    const uint32_t lines = ctx.r3.u32, event = ctx.r4.u32, rule = ctx.r5.u32;
    const uint32_t soundOut = ctx.r6.u32, lineOut = ctx.r7.u32, fitsOut = ctx.r8.u32, importanceOut = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t value = frame.Address(0), sound = frame.Address(4);
    const double zero = Real(kZero);
    double best = zero, bestFits = zero, bestWeight = zero;
    uint32_t bestObject = kNone, bestLine = kNone, bestSound = kNone;
    const uint32_t asking = Load32(event + 48);
    if (asking != 0 && Load32(asking + 108) != kNone)
    {
        // +112 leads from one member to the next
        uint32_t next = Load32(TlsElement(ctx, kActorSquads, Load32(asking + 108), 264) + 32);
        // Go through the others of the same group
        while (next != kNone)
        {
            const uint32_t actor = Actor(ctx, next), object = Load32(actor + 20);
            next = Load32(actor + 112);
            if (object == kNone)
                continue;
            // Has it something to say, and how well does that fit?
            const uint32_t line = Call(ctx, base, speech_choose_line, lines, event, rule, object, sound, value);
            if (int16_t(line) == -1)
                continue;
            const double its = Real(value);
            if (!(its > zero))
                continue;
            Call(ctx, base, unit_get_importance, Load32(actor + 20));
            // How much it matters to the players counts, too
            const double weight = ctx.f1.f64, both = Single(weight * its);
            if (!(both > best))
                continue;
            bestObject = Load32(actor + 20);
            best = both;
            bestSound = Load32(sound);
            bestLine = line;
            bestFits = its;
            bestWeight = weight;
        }
    }
    StoreFloat(fitsOut, bestFits);
    StoreFloat(importanceOut, bestWeight);
    Store32(soundOut, bestSound);
    Store16(lineOut, bestLine);
    return bestObject;
})

// Where an actor looks that avoids an enemy with its vehicle: at a place that it chooses itself.
//   In:  r3 actor
//   Out: r3 is a leftover
// (name from the game's own list of behaviors: "vehicle_avoid")
H3_REPLACE_INT(8252BCF8, behavior_vehicle_avoid_act, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    // How sure is it where its target is? 7 and more: it knows
    int32_t sure = 0;
    if (Load32(actor + 1196) != kNone)
    {
        if (const uint32_t tracking = Call(ctx, base, prop_reference_get_visibility_record, Load32(actor + 1196)))
            sure = Short(tracking + 2);
    }
    if (sure >= 7)
        Store8(actor + 1636, 1);
    GuestFrame frame(ctx, base, 80);
    const uint32_t place = frame.Address(0);
    ctx.f1.f64 = Real(0x82026484);
    // Find a place that is worth looking at
    uint32_t foundWayAround = Call(ctx, base, actor_find_way_around, handle, ctx.r4.u32, place);
    if (True(foundWayAround))
    {
        Store8(actor + 1568, 1);
        Copy(actor + 1576, place, 12);
    }
    else if (Short(actor + 2102) < 5)
        Store16(actor + 2102, 5);
    // Turn its head there, unless it does something else with it
    if (Load16(actor + 908) != 3)
        LookAtVector(actor, wishes::kAimsAndTurns, wishes::kDirection, place);
    // If that is in front of it, it can aim there, too
    double front = Single(Real(actor + 948) * Real(place + 8));
    front = Single(Real(actor + 944) * Real(place + 4) + front);
    front = Single(Real(actor + 940) * Real(place) + front);
    if (front > Real(0x82022510))
        return Call(ctx, base, actor_set_flag_2616_bit_11, handle, 1u);
    return foundWayAround;
})

// Updates the way that an AI character follows, and notes when it is nearly there.
//   In:  r3 the character
// (name unconfirmed)
H3_REPLACE_INT(820B7C88, actor_update_way, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    // +1836 it has a way, +1828 what that way needs: 1 = it is ready, 3 = work it out again
    auto isReady = [&] { return Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1; };
    // Look for a new way, if it thinks in this tick and nothing speaks against it
    if (Load8(actor + 60) != 0 && Load8(actor + 1830) == 0 && (isReady() || Load16(actor + 1828) == 3))
        Call(ctx, base, creature_find_way_and_tell, handle, 0u, 0u);
    // Has it come to the end?
    uint32_t result = Call(ctx, base, actor_path_check_end, handle);
    if (!isReady())
    {
        // There is none: it doesn't move
        Store8(actor + 1836, 0);
        Store32(actor + 1720, Load32(actor + 1720) & ~1u);
        return result;
    }
    // Which way to go right now
    result = Call(ctx, base, actor_path_direction_update, handle);
    if (Load8(actor + 1446) == 0)
        return result;
    // How far is it (squared), and is that less than it needs to stop?
    Call(ctx, base, ai_point_distance_squared_to_position, actor + 1856, actor + 856);
    const double far = ctx.f1.f64, more = Real(0x820242D4);
    Call(ctx, base, actor_get_destination_radius, handle);
    const double first = Single(ctx.f1.f64 * more);
    result = Call(ctx, base, actor_get_destination_radius, handle);
    const double second = Single(ctx.f1.f64 * more);
    if (far < Single(first * second))
        Store16(actor + 1448, 3);
    return result;
})

// Sets the number that is written to the stencil (a second picture that marks what is where) with everything that is drawn.
//   In:  r3 a number, of which bits 3 to 7 are used; r4, r5, r6 three marks (0 or not) for bits 6, 5 and 7
// (name unconfirmed)
H3_REPLACE_INT(82170DE8, stencil_set_marks, {
    // The stencil is in use for something else now
    if (Load8(kKeepsStates) != 0)
        return ctx.r3.u32;
    // Put the number together from its parts
    const uint32_t number = (ctx.r3.u32 >> 3 & 31) | (ctx.r4.u32 != 0 ? 0x40 : 0) | (ctx.r5.u32 != 0 ? 0x20 : 0) |
                            (ctx.r6.u32 != 0 ? 0x80 : 0);
    if (Load32(kStencilWay) == 16)
    {
        // Only the number can be new
        if (Load8(kStencilMark) == number)
            return ctx.r3.u32;
        Store8(kStencilMark, number);
    }
    else
    {
        // The stencil was used for something else: set up everything
        Store32(kStencilWay, 16);
        Store8(kStencilMark, number);
        struct Setting
        {
            GuestFunction set;
            uint32_t value;
        };
        const Setting settings[] = {{device_set_stencil_enable, 1}, {device_set_stencil_function, 6}, {device_set_stencil_read_mask, 31},
            {device_set_stencil_write_mask, 224}, {device_set_stencil_pass_operation, 2}, {device_set_stencil_fail_operation, 0},
            {device_set_stencil_depth_fail_operation, 0},  {device_set_hi_stencil_bit_3, 0}, {device_set_hi_stencil_bit_2, 0}};
        for (const Setting& setting : settings)
            Call(ctx, base, setting.set, Load32(kDevice), setting.value);
    }
    return Call(ctx, base, device_set_stencil_reference, Load32(kDevice), number);
})

// Finds or makes the entry of a sound that a script of the level plays (32 of them, 16 bytes each).
//   entry {+0 which sound, +4 since when, +8 what plays it, +12 which recording, +14 it is needed}
//   In:  r3 the sound's tag
//   Out: r3 which entry, or NONE if none is free
// (name unconfirmed)
H3_REPLACE_INT(821FD940, scripted_sound_begin, {
    const uint32_t sound = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    auto entryAt = [&](uint32_t index) { return TlsSlot(ctx, tls::kScriptedSounds) + index * 16; };
    uint32_t found = kNone, free = kNone;
    for (uint32_t i = 0; i < 32; ++i)
    {
        const uint32_t entry = entryAt(i), its = Load32(entry);
        if (its == sound)
        {
            // It has one already. End what still plays, if nobody needs it
            if (Load8(entry + 14) == 0 && Load32(entry + 8) != kNone)
            {
                Call(ctx, base, sound_fade_out, Load32(entry + 8));
                Store32(entry + 8, kNone);
            }
            found = i;
        }
        else if (free == kNone)
        {
            if (its != kNone)
            {
                // Another sound's entry can be taken when that sound is over
                Call(ctx, base, sound_permutation_get_duration, its, entry + 12);
                const uint32_t clock = TlsSlot(ctx, kGameTime);
                const int32_t ticks = TruncateToInt32(Single(Single(double(Short(clock + 4))) * ctx.f1.f64 + Real(kHalf)));
                if (int32_t(uint32_t(ticks) + Load32(entry + 4)) > int32_t(Load32(clock + 12)))
                    continue;
            }
            free = i;
        }
    }
    if (found == kNone)
        found = free;
    if (found == kNone)
        return kNone;
    // Choose a recording, and begin anew
    const uint32_t entry = entryAt(found);
    Call(ctx, base, sound_choose_variant, sound, entry + 12, 0u);
    Store8(entry + 14, 0);
    Store32(entry, sound);
    Store32(entry + 8, kNone);
    Store32(entry + 4, Load32(TlsSlot(ctx, kGameTime) + 12));
    return found;
})

// Moves a player's camera to the near side of a wall that is between it and the player.
//   In:  r3 the player; r4 the camera's position; r5 and r6 what to leave out; r7 the position that it looks from
// (name unconfirmed)
H3_REPLACE_INT(82204AF8, camera_keep_before_wall, {
    const uint32_t position = ctx.r4.u32, leaveOut = ctx.r5.u32, leaveOut2 = ctx.r6.u32, from = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    // What counts as a wall: two words of bits in one register. Bit 1 of the first one doesn't count here
    Call(ctx, base, camera_get_collision_bits, ctx.r3.u32);
    const uint64_t walls = ctx.r3.u64 & ~(uint64_t(2) << 32);
    Store64(frame.Address(0), walls);
    uint32_t isBlocked = Call(ctx, base, place_is_blocked, Whole{walls}, position, leaveOut, leaveOut2, frame.Address(0));
    if (!True(isBlocked))
        return isBlocked;
    // The place where the line from there to the camera meets the wall
    const uint32_t hit = frame.Address(32), way = frame.Address(8);
    Store16(hit + 32, kNone);
    isBlocked = Call(ctx, base, collision_test_between, Whole{walls}, from, position, leaveOut, leaveOut2, hit);
    if (!True(isBlocked))
        return isBlocked;
    const double x = Single(Real(from) - Real(position)), y = Single(Real(from + 4) - Real(position + 4));
    const double z = Single(Real(from + 8) - Real(position + 8));
    // Put the camera there
    Copy(position, hit + 8, 12);
    StoreFloat(way, x);
    StoreFloat(way + 4, y);
    StoreFloat(way + 8, z);
    // Go a little way back from the wall
    if (Single(z * z + Single(x * x + Single(y * y))) > Real(0x82000CF8))
    {
        isBlocked = Call(ctx, base, vector3d_normalize, way);
        if (ctx.f1.f64 != Real(kZero))
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(position + i, Single(Real(way + i) * Real(0x82022838) + Real(position + i)));
    }
    return isBlocked;
})

// Draws one part of a level's geometry, which may be cut off by up to six planes.
//   In:  r3 what to draw {+4 its model, +12 and +14 which part}; r4 and r6 for the called functions
// (name unconfirmed)
H3_REPLACE_INT(82469E98, level_part_draw, {
    const uint32_t item = ctx.r3.u32, how = ctx.r4.u32;
    const uint32_t tag = TagData(Load32(Load32(item + 4) + 4)), meshes = tag + 100;
    const uint32_t mesh = Load32(meshes + 8) + uint32_t(Load16(item + 14)) * 76;
    // Choose the shader
    Call(ctx, base, mesh_part_set_shader, item, ctx.r6.u32);
    // One bit for each plane that cuts it. The chip has room for six
    if (Load32(Load32(item + 4) + 68) != 0)
    {
        uint32_t used = 0, usedBits = 0;
        for (uint32_t i = 0; i < 32; ++i)
        {
            if ((Load32(Load32(item + 4) + 68) >> i & 1) == 0 || used >= 6)
                continue;
            Call(ctx, base, D3DDevice_SetClipPlane, Load32(kDevice), used, 0x82825DA0 + i * 16);
            usedBits |= 1u << used;
            ++used;
        }
        Call(ctx, base, D3D_SetRenderState6bit, Load32(kDevice), usedBits);
    }
    if (int32_t(Load32(tag + 72)) > 0)
    {
        // A key that is the same only for the same part: which model, which mesh, and the address of all meshes
        const uint32_t part = (uint32_t(Load16(item + 12)) << 16) + uint32_t(Short(item + 14));
        const uint64_t key = (uint64_t(part) << 32) + uint64_t(int64_t(int32_t(meshes)));
        Call(ctx, base, part_draw_if_visible, Whole{key}, meshes, mesh, uint32_t(Load16(item + 12)) * 16 + Load32(mesh + 4), how, 0u,
             Load32(tag + 76));
    }
    // No planes for whatever comes next
    Call(ctx, base, D3D_SetRenderState6bit, Load32(kDevice), 0u);
    Store8(kShaderObjectIsKnown, 0);
    return Call(ctx, base, render_globals_reset);
})

// Looks for everything near a player that it can touch, including what lies on it.
//   In:  r3 the player
// (name unconfirmed)
H3_REPLACE_INT(821DC728, player_touch_near_objects, {
    constexpr uint32_t kRoom = 64;
    const uint32_t player = ctx.r3.u32, unit = Load32(TlsElement(ctx, kPlayers, player, 880) + 40);
    if (unit == kNone)
        return player;
    // Not while it sits in something
    const uint32_t data = Data(ctx, unit);
    if (Load32(data + 16) != kNone)
        return player;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    const uint32_t list = frame.Address(0);
    ctx.f1.f64 = Single(Real(data + 44) + Real(0x82022DB8));  // a bit further than itself
    uint32_t foundNear = Call(ctx, base, objects_find_near, 0u, 5326u, data + 28, data + 32, ctx.r7.u32, list, kRoom);
    // Up to 64 things. The list can grow while we go through it
    int32_t count = int16_t(foundNear);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t object = Load32(list + uint32_t(i) * 4), its = Data(ctx, object);
        const int32_t type = Byte(its + 154);
        if (type == 2 || type == 3)  // a weapon or equipment: take it, or say that one can
            foundNear = Call(ctx, base, player_touch_thing, player, object);
        // Of these types, everything that is attached to it goes into the list, too
        if ((ShiftBit(uint32_t(type)) & 5314) != 0)
            for (uint32_t child = Load32(its + 12); child != kNone && count < int32_t(kRoom); ++count)
            {
                Store32(list + uint32_t(count) * 4, child);
                child = Load32(Data(ctx, child) + 8);
            }
    }
    return foundNear;
})

// Where an actor looks that follows its enemy: where that one is, or where it thinks that it is.
//   In:  r3 actor
// (name from the game's own list of behaviors: "pursuit")
H3_REPLACE_INT(8253C248, behavior_pursuit_act, {
    const uint32_t actor = Actor(ctx, ctx.r3.u32), target = Load32(actor + 1196);
    // What to look at: +1512 how much it matters, +1516 the kind, +1520 the place or direction
    if (target == kNone)
    {
        // Nobody: straight on
        LookAtVector(actor, wishes::kAims, wishes::kDirection, actor + 940);
        return ctx.r3.u32;
    }
    const uint32_t tracking = Load32(TlsElement(ctx, kProps, target, 60) + 20);
    if (tracking == kNone)
        return ctx.r3.u32;
    const uint32_t entry = TlsElement(ctx, kTrackings, tracking, 256);
    if (entry == 0)
        return ctx.r3.u32;
    if (Load16(entry + 192) == 0)
    {
        // It sees it: the kind "my target" is enough
        LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
        return ctx.r3.u32;
    }
    // It lost it: look at the place where it should be
    GuestFrame frame(ctx, base, 32);
    const uint32_t worldPosition = Call(ctx, base, ai_point_get_world_position, entry + 200, frame.Address(0));
    LookAtVector(actor, wishes::kAimsAndTurns, wishes::kPlace, frame.Address(0));
    return worldPosition;
})

// Prepares a camera for drawing: how wide it sees on this screen, and all matrices that the chip needs.
//   In:  r3 the camera's drawing state (+4 a copy of the camera, +468 the matrices, +660 the camera); r4 1 = change +92, too
// (name unconfirmed)
H3_REPLACE_INT(82170730, camera_prepare_drawing, {
    const uint32_t state = ctx.r3.u32, camera = state + 4;
    const bool scaleDepth = (ctx.r4.u32 & 0xFF) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    // Work with a copy, because it is changed here
    Call(ctx, base, memory_copy, camera, Load32(state + 660), 136u);
    // The part of the screen: +48 left, +50 top, +52 right, +54 bottom
    const double nothing = Real(kAlmostNothing);
    const int32_t left = Short(camera + 48);
    const double width = Single(double(Short(camera + 52) - left));
    double scale = Real(0x8273A1A8);
    if (width > nothing)
    {
        const double height = Single(double(Short(camera + 54) - Short(camera + 50)));
        // Much higher than wide: one half of a screen that is divided from top to bottom
        if (Single(height / width) > Real(0x82024B48))
            scale = left > 0 ? Real(0x820226CC) : Real(0x820254D0);
    }
    StoreFloat(camera + 40, Single(Real(camera + 40) * scale));
    // How much is it zoomed? Never divide by 0
    Call(ctx, base, hud_intro_scale_get);
    if (ctx.f1.f64 > nothing)
        Call(ctx, base, hud_intro_scale_get);
    else
        ctx.f1.f64 = nothing;
    StoreFloat(camera + 40, Single(Real(camera + 40) / ctx.f1.f64));
    if (scaleDepth)
        StoreFloat(camera + 92, Single(Real(camera + 92) * Real(0x827C61E0)));
    // The borders of what it sees, then the matrices, then send them to the chip
    GuestFrame frame(ctx, base, 64);
    const uint32_t borders = frame.Address(0), matrices = state + 468;
    Call(ctx, base, screen_scale_and_offset, camera, borders);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, camera_get_projection, camera, borders, matrices);
    return Call(ctx, base, device_set_camera, camera, matrices);
})

// Which of the bodies that lie around should disappear first?
//   In:  r3 which ones count: bit 0 also those that are still new, bit 1 also those that somebody sees, bit 2 only those with
//        bit 0 of their entry; r4 the list {+2 how many, +4 the first}; r5 from when on one counts as new
//   Out: r3 the object, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82363D40, garbage_choose_oldest, {
    const uint32_t which = ctx.r3.u32, list = ctx.r4.u32;
    const int32_t newSince = int32_t(ctx.r5.u32);
    int32_t oldest = 0x7FFFFFFF;
    uint32_t chosen = kNone;
    // Nothing lies around
    if (Load16(list + 2) == 0)
        return kNone;
    // +288 since when it lies there, +296 the next one, +282 bits: 8 = the others are known, 16 = new, 32 = seen
    uint32_t next = 0;
    for (uint32_t object = Load32(list + 4); object != kNone; object = next)
    {
        const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12), bits = data + 282;
        const int32_t since = int32_t(Load32(data + 288));
        // Only one that lies there longer than the best so far can be better
        if (since < oldest)
        {
            // Is it new, and does somebody see it? That takes time to find out, so the answer is kept in its bits
            if ((Load8(bits) & 8) == 0)
            {
                Store8(bits, Load8(bits) | 8);
                Store8(bits, since >= newSince ? Load8(bits) | 16 : Load8(bits) & ~16);
                const bool seen = True(Call(ctx, base, object_players_would_notice, object));
                Store8(bits, seen ? Load8(bits) | 32 : Load8(bits) & ~32);
            }
            // Does the caller want this kind at all?
            const bool leaveOut = ((which & 4) != 0 && (Load8(entry + 2) & 1) == 0) || ((which & 1) == 0 && (Load8(bits) & 16) != 0) ||
                                  ((which & 2) == 0 && (Load8(bits) & 32) != 0);
            if (!leaveOut)
            {
                oldest = since;
                chosen = object;
            }
        }
        next = Load32(data + 296);
    }
    return chosen;
})

// Has an actor look around after a fight, and say after eight seconds how many of its group are left.
//   In:  r3 actor; r4 at which level of its behaviors this one is, 0 to 7
//   Out: r3 is what sub_82539020 answers
// (name from the game's own list of behaviors: "postcombat")
H3_REPLACE_INT(82539698, behavior_postcombat_decide, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    const int32_t slot = int16_t(ctx.r4.u32);
    // This behavior's state {+40 how long already, +42 how long still, +44 it said so, +47 it is over}
    uint32_t memory = 0;
    if (slot >= 0 && slot < 8)
        memory = actor + uint32_t(Short(actor + 628 + uint32_t(slot) * 2)) + 116;
    const uint32_t already = Load16(memory + 40), still = Load16(memory + 42);
    Store16(memory + 40, already + 1);
    Store16(memory + 42, still - 1);
    const uint32_t result = Call(ctx, base, behavior_post_postcombat_decide, handle);
    if (Short(memory + 42) <= 0)
    {
        Store16(memory + 42, 0);
        if (int16_t(Call(ctx, base, actor_find_behavior_depth, handle, behaviors::kGuard)) != -1)
            Store8(memory + 47, 1);
    }
    // After eight seconds, once
    if (Short(memory + 40) < Short(TlsSlot(ctx, kGameTime) + 4) * 8 || Load8(memory + 44) != 0)
        return result;
    const uint32_t clump = Load32(actor + 108);
    if (clump == kNone)
        return result;
    // Which sentence: 0, 1 or 2 others. For more, the original uses a number that it never set
    GuestFrame frame(ctx, base, 64);
    const uint32_t others = uint32_t(int32_t(int16_t(Call(ctx, base, clump_compare_strength, clump))));
    const uint32_t sentence = others == 0 ? 52 : others == 1 ? 50 : others == 2 ? 51 : Load16(frame.Address(0));
    Call(ctx, base, actor_say_for_clump, handle, sentence, kNone, 1u);
    Store8(memory + 44, 1);
    return result;
})

// Puts an entry into a sorted list, before another one or at its end.
//   list {+68 a number for new entries, +72 the last one, +76 the first one, +112 the table (24 bytes each), +124 its lock}
//   entry {.., +4 what it is, +8 its place in the order, +12 the one before, +16 the one behind, +20 the list's number}
//   In:  r3 the list; r4 where {+0 behind which one, or NONE, +8 its place}; r5 what it is; r6 the entry
// (name unconfirmed)
H3_REPLACE_INT(82101748, sorted_list_insert, {
    const uint32_t list = ctx.r3.u32, where = ctx.r4.u32, what = ctx.r5.u32, handle = ctx.r6.u32;
    if (handle == kNone)
        return list;
    // Only one thread at a time. lock {+0 which one, +4 we have it}
    GuestFrame frame(ctx, base, 48);
    const uint32_t lock = frame.Address(0);
    const uint32_t result = Call(ctx, base, critical_section_scope_enter, lock, Load32(list + 124));
    auto entryOf = [&](uint32_t which) { return Element(Load32(list + 112), which, 24); };
    const uint32_t entry = entryOf(handle), behind = Load32(where);
    // First one direction...
    if (behind == kNone)
    {
        const uint32_t last = Load32(list + 72);
        Store32(entry + 16, kNone);
        Store32(last == kNone ? list + 76 : entryOf(last) + 16, handle);
    }
    else
    {
        const uint32_t before = Load32(entryOf(behind) + 12), link = before == kNone ? list + 76 : entryOf(before) + 16;
        Store32(entry + 16, Load32(link));
        Store32(link, handle);
    }
    // ...then the other
    const uint32_t link = behind == kNone ? list + 72 : entryOf(behind) + 12;
    Store32(entry + 12, Load32(link));
    Store32(link, handle);
    const uint32_t place = Load32(where + 8);
    Store32(entry + 4, what);
    const bool locked = Load8(lock + 4) != 0;
    Store32(entry + 8, place);
    Store32(entry + 20, Load32(list + 68));
    return locked ? Call(ctx, base, lock_release, Load32(lock)) : result;
})

// Lets go of all resources that lie in one block of memory, because the block goes out of the memory.
//   In:  r3 the cache for resources; r4 the block
// (name unconfirmed)
H3_REPLACE_INT(8221D6C0, block_unload_resources, {
    const uint32_t cache = ctx.r3.u32, offset = (ctx.r4.u32 << 3) & 0x7FFF8;
    // For each block: +2 its first place in the list of resources, +4 how many
    auto blockAt = [&] { return Load32(Load32(cache + 292) + 68) + offset; };
    uint32_t result = cache;
    const uint32_t count = Load16(blockAt() + 4);
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t number = Load32(Load32(cache + 288) + (Load16(blockAt() + 2) + i) * 4);
        if (int32_t(number) >= 0)
        {
            // This is the second half. The handle of the first one is packed into it (bit 0 only says which half it is)
            const uint32_t handle = 0x80000000 | (number & 0x7FFFFFFE), table = Load32(cache + 116), index = handle & 0xFFFF;
            // Does it still exist?
            if (handle != kNone && int32_t(index) < int32_t(Load32(table + 56)))
            {
                const int32_t salt = Short(Load32(table + 68) + Load32(table + 36) * index);
                if (salt != 0 && salt == int32_t(handle) >> 16)
                    Call(ctx, base, resource_half_delete, cache, handle);
            }
        }
        // Then the half itself
        result = Call(ctx, base, resource_half_release, cache + 108, number, cache + 208);
        // Its bit in the list of used numbers
        const uint32_t bits = Load32(cache + 144) + ((number & 0xFFFF) >> 5) * 4;
        Store32(bits, Load32(bits) & ~(1u << (number & 31)));
    }
    return result;
})

// Gives an object a stand-in in the physics (a "proxy", made by Havok) at the place where its body is.
//   In:  r3 the object; r4 1 = make a new one, 0 = put back the one it has (such as after loading a saved game)
//   Out: r3 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822420E0, object_make_havok_proxy, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    const bool make = (ctx.r4.u32 & 0xFF) != 0;
    if (Load32(data + 160) == kNone)
        return 0;
    // Which of its rigid bodies is the main one?
    const uint32_t body = BodyEntry(Load32(data + 160));
    const int32_t part = Byte(body + 12);
    if (part < 0 || part >= int32_t(Load32(body + 36)))
        return 0;
    const uint32_t handle = make ? Call(ctx, base, datum_new, TlsSlot(ctx, tls::kPhysicsProxies)) : Call(ctx, base, object_get_havok_proxy, object);
    if (handle == kNone)
        return 0;
    const uint32_t proxy = TlsElement(ctx, tls::kPhysicsProxies, handle, 68);
    // A new one: note where the body is, and since when it is there
    if (make)
    {
        Call(ctx, base, body_part_get_place, body, uint32_t(part), proxy + 8);
        Store32(proxy + 64, Load32(TlsSlot(ctx, kGameTime) + 12));
    }
    // Make it and give it to the physics
    GuestFrame frame(ctx, base, 128);
    Call(ctx, base, placed_thing_get_transform, frame.Address(0), proxy + 8);
    Store32(proxy + 4, 0);
    Store32(proxy + 60, object);
    const uint32_t made = Call(ctx, base, physics_copy_body, body, uint32_t(part));
    Store32(proxy + 4, made);
    Call(ctx, base, havok_body_set_transform, made, frame.Address(0));
    // The object remembers it (bit 0x4000)
    const uint32_t bits = Load32(data + 172) | 0x4000;
    Store32(data + 172, bits);
    Call(ctx, base, geometry_add, Load32(proxy + 4), bits >> 9 & 1);
    return 1;
})

// Puts a weapon into a character's hand: fixes the weapon's grip to the bone of that hand.
//   In:  r3 the weapon; r4 the character; r5 0 = the right hand, else the left one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8232D1D8, weapon_attach_to_hand, {
    const uint32_t gun = ctx.r3.u32, unit = ctx.r4.u32, gunData = Data(ctx, gun);
    auto unitTag = [&] { return TagData(Load32(Data(ctx, unit))); };
    const uint32_t tag = unitTag(), gunTag = TagData(Load32(gunData));
    const uint32_t hand = Load32(tag + (ctx.r5.u32 != 0 ? 464 : 460));
    // The place on the weapon: the one that the character likes best, if the weapon has it; otherwise its usual grip
    uint32_t grip = Load32(tag + 468);
    GuestFrame frame(ctx, base, 208);
    if (grip == kNone || grip == 0 || int16_t(Call(ctx, base, object_markers_get, gun, grip, frame.Address(0), 1u, 1u)) == 0)
        grip = Load32(gunTag + 1016);
    // In state 3, another function does it
    if (Load8(gunData + 353) == 3)
        return Call(ctx, base, object_put_on_other, gun, unit, hand, grip);
    Call(ctx, base, item_take_in_hand, gun);
    Store8(Data(ctx, gun) + 353, 1);
    const uint32_t result = Call(ctx, base, object_attach_to_marker, unit, hand, gun, grip);
    // Some characters' weapons can't be seen
    if ((Load32(unitTag() + 248) >> 5 & 1) != 0)
        return Call(ctx, base, object_set_hidden, gun, 1u);
    return result;
})

// For the level's scripts: makes AI characters appear.
//   In:  r3 which ones: the upper three bits are the kind (1 and 2 = everybody of a squad or group, 4 = one starting place);
//        r4 for the called function
// (name unconfirmed)
H3_REPLACE_INT(8250AFA8, script_place_characters, {
    const uint32_t who = ctx.r3.u32, how = ctx.r4.u32, kind = who >> 29;
    if (who == kNone)
        return who;
    if (kind == 1 || kind == 2)
    {
        GuestFrame frame(ctx, base, 80);
        const uint32_t search = frame.Address(0);  // +24 is the squad that was found
        Call(ctx, base, ai_reference_iterator_new, who, search);
        while (Call(ctx, base, squad_iterator_next_filtered, search) != 0)
            Call(ctx, base, squad_place_members, Load32(search + 24), kNone, kNone, kNone, 0u, 1u, how);
        Store32(TlsSlot(ctx, tls::kAiGlobals) + 1004, who);
        return 0;
    }
    if (kind != 4)
        return who;
    // One starting place: the squad, its cell and the place in it. All three have to exist in the level
    const uint32_t squad = who >> 16 & 0x1FFF, cell = who >> 8 & 0xFF, place = who & 0xFF, level = Load32(kScenario);
    if (int32_t(squad) >= int32_t(Load32(level + 908)))
        return squad;
    const uint32_t squadData = Load32(level + 912) + squad * 64;
    if (int32_t(cell) >= int32_t(Load32(squadData + 48)) ||
        int32_t(place) >= int32_t(Load32(Load32(squadData + 52) + cell * 96 + 84)))
        return squad;
    // Make just this one, and note which squad it was, so that the script can ask for it
    const uint32_t result = Call(ctx, base, squad_place_members, squad, cell, place, 1u, 0u, 1u, how);
    Store32(TlsSlot(ctx, tls::kAiGlobals) + 1004, squad | 0x20000000);
    return result;
})

// Works out a player's experience and skill (the levels from 1 to 50) from the numbers that were kept online.
//   In:  r3 the experience and r4 the skill (first byte 0 = not known); r5 where to put the results (+0 and +16: they are valid)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8257B530, skill_values_update, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t result = first;
    ppc::FlushModeOff flushModeOff(ctx);
    // The experience
    if (Load8(first) != 0)
    {
        result = Call(ctx, base, experience_get_rank, Load32(first + 4), Load32(first + 8), Load32(first + 12), out + 4, out + 8, out + 12);
        Store8(out, 1);
    }
    // The skill. The table must be the one that belongs to this playlist
    if (Load8(second) == 0)
        return result;
    const uint32_t table = Load32(kOnlineSettings);
    if (table == 0 || Load16(table + 52) != Load16(second + 2))
        return result;
    // Which level belongs to these two numbers (a value, and how unsure it is)?
    auto findLevel = [&] {
        ctx.f1.f64 = Real(second + 4);
        ctx.f2.f64 = Real(second + 8);
        ctx.r5.u64 = Load32(second + 24);
        return Call(ctx, base, matches_get_level);
    };
    const uint32_t now = findLevel();
    Store32(out + 20, now);
    const int32_t before = int32_t(Load32(second + 12));
    int32_t level = -1;
    if (const uint32_t limits = Load32(kOnlineSettings); limits != 0)
    {
        level = int32_t(findLevel());
        // One level lower than before: only if it is clearly below the limit, so that it doesn't jump to and fro
        if (level == before - 1)
        {
            const double value = Single(-(Real(limits + 480) * Real(second + 8) - Real(second + 4)));
            const double scaled = Single(value * Real(0x820266E8));
            const double low = Real(before == 50 ? limits + 424 : limits + uint32_t(level + 57) * 4);
            const double high = Real(before == 50 ? limits + 420 : limits + uint32_t(before + 57) * 4);
            if (!(scaled < Single(Single(high - low) * ppc::LoadDouble(0x82000CE0) + low)))
                level = before;
        }
        level = level < 1 ? 1 : level > 50 ? 50 : level;
    }
    Store32(out + 24, uint32_t(level));
    // And another number between 0 and 100, changed by a table with a few steps and by the level
    result = Call(ctx, base, skill_values_to_percent, Load32(second + 16), now);
    Store32(out + 28, result);
    Store8(out + 16, 1);
    return result;
})

// A unit lets go of one of its weapons, and takes another one into that hand.
//   In:  r3 the unit; r4 which of its weapons; r5 1 = it disappears instead of falling down; r6 1 = choose another one
// (name unconfirmed)
H3_REPLACE_INT(820D84B0, unit_drop_weapon, {
    const uint32_t unit = ctx.r3.u32, which = ctx.r4.u32, data = Data(ctx, unit);
    const int32_t slot = int16_t(which);
    const uint32_t weapon = Load32(data + 608 + uint32_t(slot) * 4), game = TlsSlot(ctx, kGame);
    const bool chooseAnother = (ctx.r6.u32 & 0xFF) != 0;
    uint32_t disappears = ctx.r5.u32;
    if (weapon == kNone)
        return unit;
    // Always where another console decides (that one makes it fall), with an empty battery, and in multiplayer with no ammunition left
    if (Load8(game + 20) == simulation::kClient || True(Call(ctx, base, weapon_battery_is_empty, weapon)))
        disappears = 1;
    else if (Load32(game + 16) == 2 && !True(Call(ctx, base, weapon_has_ammo, weapon))
        && !True(Call(ctx, base, weapon_can_be_dual_wielded, weapon))) disappears = 1;
    // Take it away
    uint32_t result = Call(ctx, base, unit_set_weapon, unit, which, kNone, disappears);
    // Both hands (+606): which weapon is in it now? +602 the one before
    for (uint32_t hand = 0; hand < 2; ++hand)
    {
        const uint32_t place = data + 606 + hand;
        if (Byte(place) != slot)
            continue;
        if (chooseAnother)
        {
            result = Call(ctx, base, unit_choose_next_weapon, unit, kNone, uint32_t(Byte(data + 602 + hand)), 0u);
            Store8(place, result);
        }
        else
            Store8(place, 0xFF);
    }
    return result;
})

// Moves on the two sound effects that change what a player hears (such as the ringing after an explosion), and ends them when they are
//   over. entry {+0 it is used, +4 what plays it, +8 since when, +12 the tag of the damage, +16 which of its responses}
//   In:  f1 how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821281D0, player_sound_effects_update, {
    uint32_t result = ctx.r3.u32;
    const double passed = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    double loud = 0;
    for (uint32_t i = 0; i < 2; ++i)
    {
        // There is room for two: the first follows a curve of the damage's tag, the second stays equally loud
        const uint32_t entry = TlsSlot(ctx, tls::kSoundPlayerEffects) + i * 20;
        if (Load8(entry) == 0)
            continue;
        bool over = false;
        if (i == 0)
        {
            // How far along is it, and how loud is it there? A curve in the tag tells it
            const uint32_t part = Load32(TagData(Load32(entry + 12)) + 124) + Load32(entry + 16) * 112;
            const double shortest = Real(0x8203AA78), its = Real(part + 88);
            ctx.f1.f64 = Single(Real(entry + 8) / (its > shortest ? its : shortest));
            ctx.f2.f64 = Real(kZero);
            result = Call(ctx, base, function_evaluate, part + 92);
            loud = ctx.f1.f64;
            over = Real(entry + 8) > Real(part + 88);
        }
        else
            loud = Real(entry + 16);  // the second one doesn't change
        // Tell the sound that plays it how loud it is now
        if (const uint32_t channel = Load32(entry + 4); channel != kNone)
            StoreFloat(Load32(Load32(kPendingSounds) + 68) + (channel & 0xFFFF) * 20 + 12, loud);
        // Count the time. When it is over, stop the sound, and free the entry
        StoreFloat(entry + 8, Single(Real(entry + 8) + passed));
        if (!over)
            continue;
        if (Load32(entry + 4) != kNone)
            result = Call(ctx, base, sound_group_end, Load32(entry + 4));
        Store8(entry, 0);
    }
    return result;
})

// Works out the four values of one profile of a light volume (the cone of light of a lamp in fog): how long, how wide, how bright and so
// on.
//   In:  r3 the profile {+12 which part of the tag, +16 its light volume, +24 four values, NONE = not known yet}; r5 the inputs for the
//        curves
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214BDD8, light_volume_profile_get_values, {
    const uint32_t profile = ctx.r3.u32, inputs = ctx.r5.u32;
    uint32_t result = profile;
    ppc::FlushModeOff flushModeOff(ctx);
    if (Load32(inputs + 8) != profile)
    {
        // The inputs still belong to another profile: what depends on that one has to be worked out again
        Store32(inputs + 8, profile);
        Store32(inputs + 52, Load32(inputs + 52) & ~0x30u);
        result = Call(ctx, base, effect_inputs_update, inputs, 48u);
    }
    // From the profile to its profile volume, to the system that this belongs to, to the tag
    const uint32_t volume = TlsElement(ctx, tls::kLightVolumes, Load32(profile + 16), 44), system = TlsElement(ctx, tls::kLightVolumeSystems,
        Load32(volume + 8), 44);
    const uint32_t part = Load32(TagData(Load32(system + 16)) + 4) + Load32(profile + 12) * 380;
    for (uint32_t i = 0; i < 4; ++i)
    {
        // Each value has its own curve in the tag. Bit 0x80: it never changes, so once is enough
        const uint32_t value = profile + 24 + i * 4, curve = part + 76 + i * 32;
        if (Load32(value) != kNone && (Load8(curve + 28) & 0x80) != 0)
            continue;
        result = Call(ctx, base, beam_property_evaluate, curve, inputs);
        StoreFloat(value, ctx.f1.f64);
    }
    return result;
})

// Reads a color from a picture at a place, or gives a middle gray if there is no picture.
//   In:  r3 where to put it (four numbers); r4 the picture's tag; r5 which picture in it; r6 to r9 for the called function
//   Out: r3 as given
// (name unconfirmed)
H3_REPLACE_INT(8215FD00, picture_read_color, {
    const uint32_t out = ctx.r3.u32, tag = ctx.r4.u32, which = ctx.r5.u32;
    const uint32_t a = ctx.r6.u32, b = ctx.r7.u32, c = ctx.r8.u32, d = ctx.r9.u32, tagData = TagData(tag);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t found = frame.Address(0), entryAt = frame.Address(4), color = frame.Address(16);
    // The picture's memory. Bit 16 of the tag: it is loaded piece by piece, so somebody else has to look for it
    uint32_t memory = kNone;
    Store32(found, kNone);
    if ((Load16(tagData + 4) & 16) == 0)
    {
        if (const int32_t index = int16_t(which); tagData != 0 && index >= 0 && index < int32_t(Load32(tagData + 96)))
        {
            if (const uint32_t entry = Load32(tagData + 100) + uint32_t(index) * 48; entry != 0)
            {
                memory = Load32(entry + 40);
                Store32(entryAt, entry);
            }
        }
    }
    else
    {
        Call(ctx, base, bitmap_get_image_texture, tag, which, found, entryAt, 0u);
        memory = Load32(found);
    }
    // Read the color, or take the gray one
    if (memory != 0 && memory != kNone)
        Copy(out, Call(ctx, base, picture_read_point, color, Load32(entryAt), memory, a, b, c, d), 16);
    else
    {
        // (the first number is how solid it is: 1, and then half of each color)
        for (uint32_t i = 4; i < 16; i += 4)
            StoreFloat(out + i, Real(kHalf));
        StoreFloat(out, Real(kOne));
    }
    return out;
})

// Gets a new piece of memory for commands to the graphics chip.
//   In:  r3 the chip's state; r4 how many words are needed at least
//   Out: r3 the memory, or 0. Then a small reserve is used, so that the game can go on
// (name unconfirmed)
H3_REPLACE_INT(82172D18, command_memory_get, {
    const uint32_t device = ctx.r3.u32, words = ctx.r4.u32, bits = device + 10941;  // bit 32: the reserve is used
    // From where to where to write. The last 160 bytes are for commands that belong together
    auto use = [&](uint32_t from, uint32_t to) {
        Store32(device + 48, from);
        Store32(device + 52, to);
        Store32(device + 56, to - 160);
    };
    auto useReserve = [&] {
        const uint32_t reserve = Load32(device + 16712);
        Store8(bits, Load8(bits) | 32);
        use(reserve, reserve + 4800);
    };
    if ((Load8(bits) & 32) != 0)
    {
        useReserve();
        return 0;
    }
    // How large? At least as asked, but if there is a list that is recorded, take what is usual there
    GuestFrame frame(ctx, base, 48);
    const uint32_t size = frame.Address(0), recorder = Load32(device + 13500);
    uint32_t bytes = words == 0 ? 0 : (words + 14) * 4;
    if (recorder != 0 && Load32(recorder + 172) != 0 && bytes <= Load32(device + 14896))
        bytes = Load32(device + 14896);
    Store32(size, bytes);
    // Get it: from the usual ring, or from where the list is recorded
    uint32_t memory;
    if (recorder == 0)
        memory = Call(ctx, base, device_take_ring_room, device, 2u, size, 32u);
    else if (Load32(recorder + 152) == 0)
        memory = Call(ctx, base, sub_825AA9D0, recorder, 2u, size, 32u);
    else
        memory = Call(ctx, base, sub_825AA6B8, device, 2u, size, 32u);
    if (memory == 0)
        useReserve();
    else
    {
        const uint32_t place = memory - 4;  // commands are written behind the last word
        Store32(device + 14912, memory);
        Store32(device + 14900, 0);
        Store32(device + 14916, 0);
        use(place, place + ((Load32(size) >> 2) - 14) * 4);
    }
    // Something was waiting for new memory
    if ((Load32(device + 22280) & 1) == 0 && Load32(device + 14924) != 0)
    {
        Call(ctx, base, rasterizer_wait_for_fence, device, Load32(device + 14924), 3u, 0u);
        Store32(device + 14924, 0);
    }
    return memory;
})

// Lens flares (the glow around bright lights) are only drawn as strongly as their light can be seen. This draws a small shape at the place
// of each light, so that the graphics chip counts how many of its points aren't hidden. lens_flares_draw uses that number later.
//   In:  r3 for the called function; r4 0 = the first kind of drawing, else the second
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82178C38, lens_flares_draw_tests, {
    const uint32_t view = ctx.r3.u32, way = ctx.r4.u32 == 0 ? 1 : 2;
    Call(ctx, base, device_choose_own_shader, shaders::kWriteDepth, vertex_types::kWorld, 0u, entry_points::kDefault);
    Copy(kLastMaterial, 0x8273A160, 16);
    Call(ctx, base, device_set_pixel_shader, Load32(kDevice), 0u);
    // Don't mix colors, compare depths
    if (Load32(kBlendWay) != 0)
    {
        Store32(kBlendWay, 0);
        Call(ctx, base, device_set_blend_enable, Load32(kDevice), 0u);
    }
    Call(ctx, base, rasterizer_set_depth_mode, 1u);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 6u);
    for (uint32_t i = Call(ctx, base, visible_list_next, kLensFlares, kNone); i != kNone; i = Call(ctx, base, visible_list_next,
        kLensFlares, i))
    {
        const uint32_t entry = kLensFlares + 4 + i * 80;
        // Not those of an older picture, nor those that are always seen in full (bit 1)
        if (Load32(kLensFlares + 21508) != Load32(entry + 44) || (Load16(TagData(Load32(entry)) + 48) & 2) != 0)
            continue;
        // Draw the shape, and let the chip count
        Call(ctx, base, visibility_question_ask, 0u, way, i, view, 0x8245ACE0u);
    }
    return Call(ctx, base, device_end_hidden_test);
})

// Finds a letter in the game's file of fonts (font_package.bin), which is loaded in blocks.
//   In:  r3 the letter and its font; r4 how to load the block; r5 where to put the letter's measures; r6 where to put its picture
//   Out: r3 0 = there is none, 1 = its block isn't loaded yet, 2 = here it is
// (name unconfirmed)
H3_REPLACE_INT(821F1CB0, font_file_find_letter, {
    constexpr uint32_t kCompareBlock = 0x821F2650, kCompareLetter = 0x821F2678;
    const uint32_t name = ctx.r3.u32, how = ctx.r4.u32, headOut = ctx.r5.u32, pictureOut = ctx.r6.u32, file = Load32(kFonts + 344);
    if (Load8(kFonts + 2) != 0 || file == 0)
        return 0;
    // Which block? They are sorted, so it can be found quickly
    const uint32_t which = Call(ctx, base, sorted_list_find, name, file + Load32(file + 272), Load32(file + 276), 8u, kCompareBlock, 0u);
    if (which == kNone)
        return 0;
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(0), 0);
    const uint32_t state = Call(ctx, base, font_block_get, which, how, name, frame.Address(0));
    if (state != 3)
        return state != 0 ? 1 : 0;
    // block {+0 where its list begins, +2 how many, +4 where the letters begin, +6 how long they are}
    const uint32_t block = Load32(frame.Address(0)), list = block + Load16(block);
    const uint32_t index = Call(ctx, base, sorted_list_find, name, list, uint32_t(Load16(block + 2)), 8u, kCompareLetter, 0u);
    if (index == kNone)
        return 0;
    // Everything has to lie inside the block, in case the file is broken
    const uint32_t at = Load16(list + index * 8 + 4), from = Load16(block + 4), end = Load16(block + 6) + from;
    if (at < from || at + 12 > end)
        return 0;
    const uint32_t head = at + block;
    if (!True(Call(ctx, base, font_letter_is_valid, head)) || Load16(head + 2) + at + 12 > end)
        return 0;
    Store32(headOut, head);
    Store32(pictureOut, head + 12);
    return 2;
})

// Chooses in which seat of which vehicle an AI character should sit.
//   In:  r3 the character; r4 the vehicle and r5 the seat, or NONE; f1 how good it is; r7 1 = it has to go there
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8251A178, actor_set_vehicle_seat, {
    const uint32_t handle = ctx.r3.u32, vehicle = ctx.r4.u32, seat = ctx.r5.u32, actor = Actor(ctx, handle);
    const int32_t number = int16_t(seat);
    const bool mustGo = (ctx.r7.u32 & 0xFF) != 0;
    const double good = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const bool isNew = vehicle != Load32(actor + 1364) || number != Short(actor + 1374);
    uint32_t result = handle;
    if (isNew)
    {
        // Leave the old one and take the new one
        result = Call(ctx, base, actor_forget_target_slot, handle);
        Store32(actor + 1364, kNone);
        Store16(actor + 1374, kNone);
        if (number == -1)
            return result;
        ctx.f1.f64 = good;
        result = Call(ctx, base, actor_take_place_at_object, handle, vehicle, uint32_t(number));
    }
    else if (vehicle == kNone || number == -1)
        return result;
    // Bit 4 of +1372: it has to go there
    if (!mustGo)
    {
        Store16(actor + 1372, Load16(actor + 1372) & ~4u);
        return result;
    }
    // For a vehicle, more has to change (such as its squad)
    result = Call(ctx, base, actor_take_seat, handle, vehicle, seat);
    StoreFloat(actor + 1368, Real(kLargest));
    Store16(actor + 1376, 3);
    if (isNew)
        Store16(actor + 1380, 0);
    Store16(actor + 1372, Load16(actor + 1372) | 4);
    return result;
})

// Sends the wind that moves grass and leaves to the graphics chip: a picture with its strength, and two rows of numbers.
//   In:  r3 the grass (+116 its picture), or 0
// (name unconfirmed)
H3_REPLACE_INT(8216F8C0, decorator_wind_send, {
    constexpr uint32_t kSampler = 20, kWind = 0x8281DC34;
    const uint32_t grass = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t picture = frame.Address(0), more = frame.Address(4);
    Store32(picture, kNone);
    if (grass != 0 && Load32(grass + 116) != kNone)
        Call(ctx, base, bitmap_get_image_texture, Load32(grass + 116), 0u, picture, more, 0u);
    else
    {
        // It has none: the level's own one
        const uint32_t tag = Load32(Load32(kGameGlobalsTag) + 1272);
        Store32(picture, Load32(Call(ctx, base, bitmap_reference_get_image_texture, more, tag != kNone ? TagData(tag) : 0u, 10u)));
    }
    // Give the chip the picture
    Call(ctx, base, device_choose_texture, kSampler, picture);
    uint32_t result = Call(ctx, base, device_set_texture_clamp, kSampler, 0u, 0u, 0u);
    // How it is read between its points
    if (Load32(kSamplerSettings + kSampler * 4) != 2)
    {
        Store32(kSamplerSettings + kSampler * 4, 2);
        result = Call(ctx, base, texture_set_filter_mode, Load32(kDevice), kSampler, 2u, 2u);
    }
    // Constants 243 and 244 of the vertex shaders. The bit says that a row has changed
    for (uint32_t row = 0; row < 2; ++row)
    {
        const uint32_t device = Load32(kDevice);
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(device + 5808 + row * 16 + i, Real(kWind + 16 + row * 16 + i));
        Store64(device, Load64(device) | (row == 0 ? 8 : 4));
    }
    return result;
})

// Draws what can be seen from another place, for example a mirror or the picture for a shadow. While it does so, the lists of
// visible things are kept, because the drawing makes new ones.
//   In:  r3 what to draw: 0 = only depths, 1 = everything solid, 2 = with lights; r4 from where
// (name unconfirmed)
H3_REPLACE_INT(82175FB0, view_draw_nested, {
    // The thread's own lists: three numbers, and room to keep two of them for each level of drawing in drawing
    constexpr uint32_t kFirst = 0x4000, kSecond = 0x3C004, kLevel = 0x3C00C, kKeptFirst = 0x3C014, kKeptSecond = 0x3C02C;
    const uint32_t kind = ctx.r3.u32, from = ctx.r4.u32;
    uint32_t lists = TlsSlot(ctx, tls::kRenderObject);
    const uint32_t count = Load32(kTransparentThingCount), depth = Load32(kObjectListDepth) + 1;
    Store32(kObjectListDepth, depth);
    const uint32_t level = Load32(lists + kLevel) + 1;
    Store32(lists + kLevel, level);
    // Note how long the lists are now, so that they can be cut back to that
    Store32(lists + kKeptFirst - 4 + level * 4, Load32(lists + kFirst));
    Store32(lists + kKeptSecond - 4 + level * 4, Load32(lists + kSecond));
    Store16(kTransparentCounts + depth * 2, count);
    Store16(kTransparentCount, count);
    // Find out what can be seen, and draw it
    Call(ctx, base, render_state_push);
    Call(ctx, base, parts_draw_transparent, from);
    Call(ctx, base, draw_list_add_collected_objects, kind == 2 ? 1u : 0u);
    switch (kind)
    {
    case 0:
        Call(ctx, base, parts_draw_step, 1u);
        break;
    case 1:
        Call(ctx, base, scene_draw_solid, 1u);
        break;
    case 2:
        Call(ctx, base, draw_list_sort);
        Call(ctx, base, see_through_things_draw, 1u);
        break;
    }
    const uint32_t result = Call(ctx, base, render_state_pop);
    // Everything back as it was
    const uint32_t depthNow = Load32(kObjectListDepth);
    lists = TlsSlot(ctx, tls::kRenderObject);
    Store32(kObjectListDepth, depthNow - 1);
    const uint32_t kept = Load16(kTransparentCounts + depthNow * 2);
    Store16(kTransparentCount, kept);
    Store32(kTransparentThingCount, kept);
    const uint32_t levelNow = Load32(lists + kLevel) - 1;
    Store32(lists + kLevel, levelNow);
    Store32(lists + kFirst, Load32(lists + kKeptFirst + levelNow * 4));
    Store32(lists + kSecond, Load32(lists + kKeptSecond + levelNow * 4));
    return result;
})

// Puts an object that only one player sees (such as the own weapon) into the list of what is drawn.
//   In:  r3 the object; r4 for the called function; r5 1 = bit 0 of its entry; r6 1 = bit 1, and it is drawn at full strength
//   Out: r3 its entry in the list, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8217D318, visible_add_own_object, {
    const uint32_t object = ctx.r3.u32, how = ctx.r4.u32, first = ctx.r5.u32, second = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // The color and four more values go on the stack, because the registers are full
    const uint32_t color = frame.Address(32), middle = frame.Address(40);
    Store32(frame.Address(28), kNone);
    Store8(color, 255);
    Store8(color + 1, 255);
    Store8(color + 3, 255);
    Store8(color + 2, (second & 0xFF) != 0 ? 255 : 0);
    Store8(frame.Address(23), 0);
    Store8(frame.Address(15), 0);
    Store32(frame.Address(4), Load32(color));
    const uint32_t data = Data(ctx, object);
    ctx.f1.f64 = Real(data + 44);
    Copy(middle, data + 32, 12);
    // A page of marks for each thread: a new number means that nothing is marked
    auto page = [&] { return kObjectSearches + (TlsSlot(ctx, tls::kThreadIndex) - 1) * 16392; };
    Store8(page(), 1);
    const uint32_t number = Load32(page() + 4) + 1;
    Store32(page() + 4, number);
    // Put it on the list, without a test whether it can be seen
    const uint32_t result = Call(ctx, base, draw_list_add_object, object, middle, number, how, first, second, 1u);
    if (result != kNone)
    {
        // Bits 4 and 8 always, and the two that were asked for
        const uint32_t entry = kRenderEntries + result * 16;
        uint32_t bits = Load16(entry);
        Store16(entry + 2, kNone);
        bits = (bits | 12) & ~3u;
        bits |= ((first & 0xFF) != 0 ? 1 : 0) | ((second & 0xFF) != 0 ? 2 : 0);
        Store16(entry, bits);
    }
    Store8(page(), 0);
    return result;
})

// Empties a part of the picture "distortion", in which hot air and explosions say by how much they bend what is behind them.
//   In:  r3 the part {top, left, bottom, right}; r4 1 = compare with the depths of the scene, 0 = without depths
// (name unconfirmed)
H3_REPLACE_INT(82449068, distortion_clear, {
    const uint32_t part = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    if ((ctx.r4.u32 & 0xFF) == 0)
    {
        Call(ctx, base, depth_target_choose, surfaces::kNone);
        // Move it a little towards the camera, by an amount that depends on how depths are stored
        const uint32_t storedOtherWay = Load8(kDepthIsReversed);
        const double amount = Real(kDepthBias), scale = storedOtherWay != 0 ? Real(0x82032938) : Real(kOne);
        if (Load32(kDepthWay) != 2 || storedOtherWay != Load8(kDepthWasReversed))
        {
            Store8(kDepthWasReversed, storedOtherWay);
            Store32(kDepthWay, 2);
            Call(ctx, base, device_set_depth_test_enable, Load32(kDevice), 0u);
            // Both functions want the float's bits in a whole number's register
            const uint32_t bits = frame.Address(0);
            StoreFloat(bits, Single(amount * scale));
            StoreFloat(bits + 4, Single(amount * scale));
            Call(ctx, base, device_set_slope_scaled_depth_bias, Load32(kDevice), Load32(bits));
            Call(ctx, base, device_set_depth_bias, Load32(kDevice), Load32(bits + 4));
        }
    }
    else
        Call(ctx, base, depth_target_choose, surfaces::kDepthStencilMultisample);
    // Only one picture to draw into
    Call(ctx, base, render_target_choose, 0u, surfaces::kDistortion);
    for (uint32_t i = 1; i < 4; ++i)
        Call(ctx, base, render_target_choose, i, surfaces::kNone);
    // The middle of the values is "nothing is bent". Then the rectangle
    const uint32_t color = frame.Address(16);
    StoreFloat(color, Real(0x82022BA0));
    StoreFloat(color + 4, Real(0x82022BA0));
    StoreFloat(color + 8, Real(kZero));
    StoreFloat(color + 12, Real(kZero));
    ctx.f1.f64 = Real(kZero);
    // Fill it, and tell the chip about the rectangle
    Call(ctx, base, view_clear_colors_and_depth, 1u, color, ctx.r5.u32, 0u);
    ctx.f2.f64 = Real(kOne);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, render_set_view_part, part);
    return Call(ctx, base, device_set_rectangle, part);
})

// Where would an AI character stand and look if it used a place, and how well could it shoot from there?
//   In:  r3 the character, or NONE for just the place; r4 how; r6 the place; r7 for the called function; r8 where to put the
//        eyes' position, or 0; r9 where to put the direction, or 0; on the stack where to put how good it is, or 0
//   Out: r3 1 if it can stand there
// (name unconfirmed)
H3_REPLACE_INT(8252A1E8, actor_test_place, {
    const uint32_t handle = ctx.r3.u32, how = ctx.r4.u32, place = ctx.r6.u32, more = ctx.r7.u32;
    const uint32_t eyesOut = ctx.r8.u32, directionOut = ctx.r9.u32, goodOut = Load32(ctx.r1.u32 + 84);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    uint32_t eyes = place, room = frame.Address(160);
    if (handle != kNone)
    {
        // Where will its eyes be? The unit knows, with all its parts
        if (!True(Call(ctx, base, surface_matrix_get, Load32(Actor(ctx, handle) + 20), how, 84u, place, more, frame.Address(0))))
            return 0;
        eyes = frame.Address(40);
        room = frame.Address(64);
    }
    if (eyesOut != 0)
        Copy(eyesOut, eyes, 12);
    if (directionOut == 0 && goodOut == 0)
        return 1;
    // What is there in front of it?
    Store16(room + 32, kNone);
    ctx.f1.f64 = Real(kHalf);
    const uint32_t good = Call(ctx, base, ground_find_along, eyes, 0x8203AAE4u, directionOut, room);
    if (goodOut != 0)
        Store32(goodOut, good);
    return 1;
})

// Sends all texture settings that have changed to the graphics chip. Settings that lie side by side go into one command.
//   In:  r3 the chip's state (+48 where the next command goes, +52 and +56 where the room ends); r4 one bit for each texture that
//        has changed, from the highest bit on
// (name unconfirmed)
H3_REPLACE_INT(8214FCC8, device_send_texture_settings, {
    constexpr uint32_t kWords = 6;  // a texture's settings
    const uint32_t device = ctx.r3.u32;
    uint64_t changed = ctx.r4.u64;
    uint32_t result = device, place = Load32(device + 48), settings = device + 1148, chipRegister = 0x4800;
    bool byCall;
    do
    {
        // Go to the next one that has changed, and count how many follow directly
        const uint32_t skip = uint32_t(std::countl_zero(changed));
        changed = ShiftLeft64(changed, skip);
        chipRegister += skip * kWords;
        settings += skip * kWords * 4;
        const uint32_t run = uint32_t(std::countl_zero(~changed)), words = run * kWords;
        byCall = place + (words + 5) * 4 >= Load32(device + 52);
        if (byCall)
        {
            // Not enough room: this function gets more
            place = result = Call(ctx, base, device_write_registers, device, place, chipRegister, settings, words, kWords);
            settings += words * 4;
            changed = ShiftLeft64(changed, run);
        }
        else
        {
            // An empty command, if needed, so that the settings begin at a multiple of 8
            Store32(place + 4, 0x80000000);
            place += place & 7;
            // How many words, and where in the chip they go
            place += 4;
            Store32(place, (words - 1) << 16 | chipRegister);
            for (uint32_t i = 0; i < run; ++i)
            {
                for (uint32_t k = 4; k < 28; k += 8)
                    Store64(place + k, Load64(settings + k));
                settings += kWords * 4;
                place += kWords * 4;
                changed <<= 1;
            }
        }
        chipRegister += words;
    } while (changed != 0);
    // At the end a command that makes the chip read them again
    if (byCall)
    {
        Store32(device + 48, place);
        if (place > Load32(device + 56))
            place = result = Call(ctx, base, device_begin_command_part, device);
        Store32(place + 4, 0x25000);
        for (uint32_t i = 8; i < 20; i += 4)
            Store32(place + i, 0);
        Store32(device + 48, place + 16);
    }
    else
    {
        Store32(device + 48, place + 16);
        for (uint32_t i = 4; i < 20; i += 8)
        {
            Store32(place + i, 0x25000);
            Store32(place + i + 4, 0);
        }
    }
    return result;
})
