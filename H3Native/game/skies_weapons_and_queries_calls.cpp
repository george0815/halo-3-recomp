// Larger functions from many places: decals and blood, the sky and the screen's effects, how sounds are shared between areas,
// what the AI follows and aims at, how things are moved without a jolt, and steps of drawing the picture.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/start_status.h"
#include "objects/call_helpers.h"
#include "objects/shared_lock.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/graphics_names.h"
#include "types/string_names.h"
#include "types/network_names.h"
#include "types/variables_ai.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

namespace life_cycle = h3::native::life_cycle;

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820844F0, active_session_find);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085EB8, hull_edge_is_usable);
H3_GAME_FUNCTION(82085FD8, resource_piece_let_go);
H3_GAME_FUNCTION(820878A0, resource_piece_get_address);
H3_GAME_FUNCTION(82087C20, record_flags_predicate);
H3_GAME_FUNCTION(82087C80, resource_piece_get_order);
H3_GAME_FUNCTION(8208B790, network_game_get_number);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(82098258, simulation_is_not_in_step);
H3_GAME_FUNCTION(82098308, simulation_is_active);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A938, unit_get_camera_position);
H3_GAME_FUNCTION(8209AFA8, eyes_lean);
H3_GAME_FUNCTION(8209B148, game_acos);  // acos
H3_GAME_FUNCTION(8209B150, transition_function_evaluate);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(820A00B0, vector3d_angle_between);
H3_GAME_FUNCTION(820A1150, clusters_find_connected);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820AFE20, actor_get_perception_properties);
H3_GAME_FUNCTION(820AFF38, object_aim_state_get);
H3_GAME_FUNCTION(820B2590, actor_update_prop);
H3_GAME_FUNCTION(820B3C10, actor_update_prop_importance);
H3_GAME_FUNCTION(820B50A0, actor_look_request_wins);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820BF268, actor_get_shot_start);
H3_GAME_FUNCTION(820C8040, damage_data_initialize);
H3_GAME_FUNCTION(820CC240, prop_reference_weight_get);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D1C58, actor_damage_or_copy);
H3_GAME_FUNCTION(820D3650, movement_order_initialize);
H3_GAME_FUNCTION(820E0CC8, object_zone_turn_check);
H3_GAME_FUNCTION(820E2C88, object_set_body_velocities);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E32F8, object_restart_physics);
H3_GAME_FUNCTION(820E3730, object_get_render_description);
H3_GAME_FUNCTION(820E3AF0, rooms_connect_thing);
H3_GAME_FUNCTION(820E3C40, object_note_five_numbers);
H3_GAME_FUNCTION(820E3EC8, object_set_active);
H3_GAME_FUNCTION(820E6100, biped_is_in_motion);
H3_GAME_FUNCTION(820E61D0, unit_state_ask_at_32);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820E83C0, vector3d_clamp_length);
H3_GAME_FUNCTION(820E8F68, body_part_set_speed);
H3_GAME_FUNCTION(820EA558, tag_function_evaluate);
H3_GAME_FUNCTION(820EB010, physics_body_part_get_angular_velocity);
H3_GAME_FUNCTION(820EB078, body_part_push);
H3_GAME_FUNCTION(820ED230, object_is_in_boarding_mode);
H3_GAME_FUNCTION(820F0500, direction2d_from_points);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F2778, vehicle_apply_forces);
H3_GAME_FUNCTION(820F9188, sound_distances_get);
H3_GAME_FUNCTION(820F9318, real_inverse_interpolate_clamped);
H3_GAME_FUNCTION(820FC388, object_set_frozen);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8210DF38, object_group_index_get);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(821159A0, body_count_impacts);
H3_GAME_FUNCTION(82120020, prop_reference_release_target);
H3_GAME_FUNCTION(82120098, actor_surroundings_initialize);
H3_GAME_FUNCTION(8212B898, vector3d_is_unit);
H3_GAME_FUNCTION(821389E8, sound_wait_until_free);
H3_GAME_FUNCTION(8213D510, sound_is_spatial);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(82148BC8, rect16_scale);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214CEC0, vertex_buffer_use);
H3_GAME_FUNCTION(8214D060, shader_constants_clear_dirty);
H3_GAME_FUNCTION(8214D118, device_choose_vertex_shader);
H3_GAME_FUNCTION(8214D4B8, device_choose_pixel_shader);
H3_GAME_FUNCTION(8214D770, device_wait_and_set_texture);
H3_GAME_FUNCTION(8214D8E0, shader_set_numbers);
H3_GAME_FUNCTION(8214DAB8, device_end_writing_memory);
H3_GAME_FUNCTION(8214DDE0, shader_constants_set_dirty);
H3_GAME_FUNCTION(8214DE98, device_begin_command_list);
H3_GAME_FUNCTION(82150508, particle_emitter_update_on_chip);
H3_GAME_FUNCTION(82151F10, device_set_view_area_inside);
H3_GAME_FUNCTION(8215A430, view_object_is_own);
H3_GAME_FUNCTION(8215DF78, surface_get_light);
H3_GAME_FUNCTION(8215F9B0, material_read_texture);
H3_GAME_FUNCTION(82161C58, dxt1_block_get_color);
H3_GAME_FUNCTION(82163B78, visible_object_collect);
H3_GAME_FUNCTION(82163DF0, model_parts_add_sorted);
H3_GAME_FUNCTION(821643B8, render_object_add_extra_parts);
H3_GAME_FUNCTION(82165218, clusters_get_values);
H3_GAME_FUNCTION(82165860, structure_cluster_get_sound_environment);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(8216C7D8, sky_light_get_color_and_direction);
H3_GAME_FUNCTION(821717A0, resource_hash_find_slot);
H3_GAME_FUNCTION(821718E0, resources_are_all_loaded);
H3_GAME_FUNCTION(82171968, material_draw_list);
H3_GAME_FUNCTION(82173558, texture_set_known_picture);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(82183D40, device_set_picture_part);
H3_GAME_FUNCTION(82189C10, text_draw_parsed);
H3_GAME_FUNCTION(8218A7B0, text_draw_in_columns);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(821D9370, player_set_facing);
H3_GAME_FUNCTION(821DA3E0, player_place_unit);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821EC898, matrix4x3_from_vector_to_vector);
H3_GAME_FUNCTION(82205B58, real_inverse_interpolate_scaled);
H3_GAME_FUNCTION(822266A8, object_get_group_clusters);
H3_GAME_FUNCTION(82234E78, random_real_in_range);
H3_GAME_FUNCTION(82239CE8, particle_get_matrix);
H3_GAME_FUNCTION(8223AEB0, effect_location_next);
H3_GAME_FUNCTION(8223D168, falloff_get);
H3_GAME_FUNCTION(8223D6F8, record_get_object);
H3_GAME_FUNCTION(8223D820, screen_effect_values_merge);
H3_GAME_FUNCTION(8223D9F8, screen_effect_get_strength);
H3_GAME_FUNCTION(82248478, impact_delete);
H3_GAME_FUNCTION(82255E60, object_make_bodies_out_of_walls);
H3_GAME_FUNCTION(82256388, object_make_bodies_and_sensors);
H3_GAME_FUNCTION(822565D0, object_make_bodies);
H3_GAME_FUNCTION(82257CF8, biped_make_physics_body);
H3_GAME_FUNCTION(82257E80, group_make_one_body);
H3_GAME_FUNCTION(82258270, physics_object_add_ball_around);
H3_GAME_FUNCTION(822906B0, widget_get_text_rect);
H3_GAME_FUNCTION(822B4450, effect_inputs_source_set);
H3_GAME_FUNCTION(822B49B0, effect_event_add_particle_system);
H3_GAME_FUNCTION(822B4EE8, particle_systems_delete);
H3_GAME_FUNCTION(822B4FA8, record_copy_with_rate);
H3_GAME_FUNCTION(822B5090, particle_system_emitters_update);
H3_GAME_FUNCTION(823180B8, object_is_in_rooms);
H3_GAME_FUNCTION(82318200, object_flag_20000_free);
H3_GAME_FUNCTION(82318760, object_deactivate);
H3_GAME_FUNCTION(82318860, object_set_place);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231FBA0, object_update_lights);
H3_GAME_FUNCTION(82323FD8, movement_plan);
H3_GAME_FUNCTION(8232F228, object_get_early_mover_point_velocity);
H3_GAME_FUNCTION(82332FB8, object_note_visible_rooms);
H3_GAME_FUNCTION(82334470, light_is_visible_from_view);
H3_GAME_FUNCTION(82336950, object_break_completely);
H3_GAME_FUNCTION(8235D6A8, attached_thing_do_damage);
H3_GAME_FUNCTION(8235D800, unit_lunge_hits_others);
H3_GAME_FUNCTION(82366898, object_update_still_ticks);
H3_GAME_FUNCTION(82366998, object_get_still_fraction);
H3_GAME_FUNCTION(8236EAB0, biped_update_crouching);
H3_GAME_FUNCTION(8236FE10, tank_get_track_speeds);
H3_GAME_FUNCTION(82394D68, gait_choose);
H3_GAME_FUNCTION(82394F98, vehicle_update_engine);
H3_GAME_FUNCTION(823A2818, network_request_leaving);
H3_GAME_FUNCTION(823CC8B0, session_peers_are_established);
H3_GAME_FUNCTION(8244E008, game_value_for_shader);
H3_GAME_FUNCTION(824571D8, record_table_append);
H3_GAME_FUNCTION(82458438, shader_program_make);
H3_GAME_FUNCTION(8246CB28, session_get_menu_state);
H3_GAME_FUNCTION(8246CBE0, lobby_get_start_status);
H3_GAME_FUNCTION(8246D590, countdown_start_or_shorten);
H3_GAME_FUNCTION(8246DDD8, session_get_active);
H3_GAME_FUNCTION(82482418, online_requests_end_all);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824E43E8, hud_animation_position_get);
H3_GAME_FUNCTION(82514898, actor_consider_diving);
H3_GAME_FUNCTION(82552D78, prop_reference_clear_target);
H3_GAME_FUNCTION(82553C58, actors_make_room);
H3_GAME_FUNCTION(82564B68, actor_prop_raise_awareness);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
PPC_EXTERN_FUNC(sub_825A3D80);

namespace
{
    namespace start_status = h3::native::game::start_status;  // what a lobby does, and why it can't begin
    namespace entry_points = h3::native::entry_points;  // ways of drawing
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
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

    constexpr uint32_t kTwo = 0x820242D8;       // 2.0
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kTiny = 0x8203AA78;  // 0.001: a number so small that it counts as 0
    constexpr uint32_t kPropSize = 60, kBodySize = 144, kTrackingSize = 256;
    constexpr int32_t kNever = 0x7FFFFFFF;

    // Whole numbers with the nearest float
    double Float(int64_t value) { return Single(double(value)); }

    // The numbers with fractions that a function gets: they go into f1, f2 and so on. In the call that follows, the place that
    // each of them would have among the whole numbers stays empty (0u)
    void Fractions(PPCContext& ctx, double f1) { ctx.f1.f64 = f1; }
    void Fractions(PPCContext& ctx, double f1, double f2)
    {
        ctx.f1.f64 = f1;
        ctx.f2.f64 = f2;
    }
    void Fractions(PPCContext& ctx, double f1, double f2, double f3)
    {
        Fractions(ctx, f1, f2);
        ctx.f3.f64 = f3;
    }
    void Fractions(PPCContext& ctx, double f1, double f2, double f3, double f4)
    {
        Fractions(ctx, f1, f2, f3);
        ctx.f4.f64 = f4;
    }

    // The current tick
    uint32_t Now(const PPCContext& ctx) { return Load32(TlsSlot(ctx, kGameTime) + 12); }
    // How many ticks a second has
    int32_t TicksPerSecond(const PPCContext& ctx) { return Short(TlsSlot(ctx, kGameTime) + 4); }
    // How many seconds a tick takes
    double SecondsPerTick(const PPCContext& ctx) { return Real(TlsSlot(ctx, kGameTime) + 8); }

    // The body that the physics moves for an object
    uint32_t Body(uint32_t handle) { return Element(Load32(kPhysicsBodies), handle, kBodySize); }

    // Is a game loaded and running?
    bool GameRuns(uint32_t game)
    {
        return game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    }

    // Keeps a number between two others. What isn't a number (NaN) becomes the lower one, as in the original
    double Between(double value, double low, double high)
    {
        if (!(value > low))
            return low;
        return value < high ? value : high;
    }
}

// Gives the graphics chip one number for each of up to 27 things that a part of a model can show in its own way. Which of
// them this part has is written in the model's data; the others stay as they are.
//   In:  r3 what to draw {.., +4 its model, +8 its material}; r4 the shader's list; r5 the 27 numbers
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82150940, shader_send_part_numbers, {
    constexpr uint32_t kModelSize = 88;  // table of what is drawn now
    constexpr uint32_t kNumbers = 27;
    constexpr uint32_t kAllowed = 0xFE117B02;  // the ones that this function takes care of
    const uint32_t list = ctx.r4.u32, numbers = ctx.r5.u32, what = ctx.r3.u32;
    GuestFrame frame(ctx, base, 464);
    const uint32_t header = frame.Address(0), values = frame.Address(16);  // values: 16 bytes for each number
    // Go from the model to its part, then to the material that this part has
    const uint32_t model = Element(TlsSlot(ctx, tls::kParticleSystems), Load32(what + 4), kModelSize);
    const uint32_t region = Load32(TagData(Load32(model + 12)) + 48) + Load8(model + 16) * 68;
    const uint32_t part = Load32(region + 60) + Load16(model + 10) * 92;
    const uint32_t material = Load32(part + 80) + Load32(what + 8) * 752;
    for (uint32_t i = 0; i < kNumbers; ++i)
        // One bit for each number says if the material has it
        if ((Load32(material + 712) >> i & kAllowed >> i & 1) != 0)
            StoreFloat(values + i * 16, Real(numbers + i * 4));
    // The list's third entry describes where the numbers go; it is copied, because the count is written into it
    const uint32_t entry = Load32(list + 4) + 12;
    Store32(header + 4, Load32(entry + 4));
    Store8(header + 6, kNumbers);
    Store32(header, Load32(entry));
    Store32(header + 8, Load32(entry + 8));
    Call(ctx, base, shader_set_numbers, list, header, values);
    return ctx.r3.u32;
})

// Adds the settings of one sky or weather to a sum, with a weight. That is how the game mixes several of them.
//   In:  r4 the settings {+0 bits: 0 it is used, 2 it has the second part}; r5 the sum; f1 the weight
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821655F0, sky_settings_add, {
    const uint32_t settings = ctx.r4.u32, sum = ctx.r5.u32;
    const double weight = ctx.f1.f64;
    if ((Load16(settings) & 1) == 0)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // Note that there is something in the sum now
    if (weight > Real(kZero))
        Store8(sum, 1);
    // The light's color and direction have to be worked out
    const uint32_t color = frame.Address(0), direction = frame.Address(16);
    Call(ctx, base, sky_light_get_color_and_direction, ctx.r3.u32, settings, color, direction);
    const bool secondPart = (Load16(settings) & 4) != 0;
    const auto Add = [&](uint32_t to, uint32_t from) { StoreFloat(sum + to, Single(Real(from) * weight + Real(sum + to))); };
    for (uint32_t i = 0; i < 3; ++i)
    {
        Add(4 + i * 4, color + i * 4);
        Add(16 + i * 4, direction + i * 4);
    }
    // The other numbers can be added as they are. In the sum they stand in another order: here is where each comes from
    static constexpr uint32_t kFrom[] = {60, 64, 68, 72, 76, 80, 84, 88, 92, 96, 100, 104, 108, 112, 52, 32, 40, 36};
    uint32_t to = 28;
    for (const uint32_t from : kFrom)
    {
        Add(to, settings + from);
        to += 4;
    }
    if (secondPart)
        for (uint32_t i = 0; i < 24; i += 4)
            Add(100 + i, settings + 116 + i);
    return ctx.r3.u32;
})

// An object leaves decals (marks like bullet holes or blood). When too many exist, an old one has to go first: this looks for
// one that has been visible for long enough and removes it.
//   In:  r3 what makes the decals {.., +16 its group of decals, .., +32 its kinds, 72 bytes each}; f1 how old a decal has to
//        be; r5 which kind, or -1
//   Out: r3 = 1 if a new decal can be made now
// (name unconfirmed)
H3_REPLACE_INT(82255B00, decal_make_room, {
    constexpr uint32_t kDecalSize = 180;    // table of all decals {.., +8 the age}
    constexpr uint32_t kGroupSize = 136;    // table of groups {.., +2 how many, +4 their handles}
    constexpr int32_t kMost = 32;                          // in a group, and without one
    const uint32_t maker = ctx.r3.u32, kind = ctx.r5.u32;
    const double age = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Is this kind switched on?
    if (kind != kNone && (Load8(Load32(maker + 32) + kind * 72 + 68) & 1) == 0)
        return 0;
    const uint32_t group = Load32(maker + 16);
    int32_t old = -1;
    if (group != kNone)
    {
        const uint32_t data = TlsElement(ctx, tls::kImpactLists, group, kGroupSize);
        if (Load16(data + 2) == kMost)
        {
            // The group is full: find the last one in it that is old enough
            const int32_t count = int32_t(Call(ctx, base, body_count_impacts, maker));
            for (int32_t i = 0; i < count; ++i)
            {
                if (Real(TlsElement(ctx, tls::kImpacts, Load32(data + 4 + uint32_t(i) * 4), kDecalSize) + 8) > age)
                    old = i;
            }
        }
        // Full, and all of them are too new
        if (Short(TlsElement(ctx, tls::kImpactLists, group, kGroupSize) + 2) >= kMost && old == -1)
            return 0;
    }
    if (old == -1)
    {
        if (Load32(TlsSlot(ctx, tls::kImpacts) + 60) == uint32_t(kMost))
        {
            // There are too many in the whole game: take the last one of those without an owner
            const uint32_t waiting = TlsSlot(ctx, tls::kImpactGlobals);
            int32_t last = int32_t(Load32(waiting));
            if (last != -1)
            {
                const uint32_t decal = Load32(waiting + 4 + uint32_t(last) * 4);
                // Empty entries at the end of the list aren't needed any more
                while (last >= 0 && Load32(waiting + 4 + uint32_t(last) * 4) == kNone)
                    Store32(waiting, uint32_t(--last));
                if (decal != kNone && Real(TlsElement(ctx, tls::kImpacts, decal, kDecalSize) + 8) > age)
                {
                    Call(ctx, base, impact_delete, decal);
                    const uint32_t list = TlsSlot(ctx, tls::kImpactGlobals);
                    const int32_t before = int32_t(Load32(list));
                    Store32(list, before > 0 ? uint32_t(before - 1) : kNone);
                }
            }
        }
    }
    else
        Call(ctx, base, impact_delete, Load32(TlsElement(ctx, tls::kImpactLists, group, kGroupSize) + 4 + uint32_t(old) * 4));
    // Did it help?
    if (int32_t(Load32(TlsSlot(ctx, tls::kImpacts) + 60)) >= kMost)
        return 0;
    const uint32_t groupNow = Load32(maker + 16);
    return groupNow == kNone || Short(TlsElement(ctx, tls::kImpactLists, groupNow, kGroupSize) + 2) < kMost ? 1 : 0;
})

// Moves a camera that hangs behind something as if by a spring: it is pulled to its place, gets slower by itself, and can't be
// further away than allowed. Then it is turned so that it looks where it should.
//   In:  r3 the camera's state {+16 where, +28 how fast, .., +92 its new matrix, +120 where it should look, +132 from where,
//        +144 up}; r4 settings {+64 how loose, +68 how far away, +72 how strong the pull, +76 how much speed stays,
//        +80 the highest speed}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8236D118, camera_spring_update, {
    const uint32_t state = ctx.r3.u32, settings = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t matrix = state + 92, look = state + 120, from = state + 132, up = state + 144;
    // Not loose at all: only remember the matrix
    if (!(Real(settings + 64) > Real(kZero)))
        return Call(ctx, base, memory_copy, up, matrix, 52u);
    const uint32_t place = state + 16, speed = state + 28, offset = frame.Address(0), direction = frame.Address(16);
    // Where the camera would be without a spring
    const double far = Real(settings + 68), pull = Real(settings + 72);
    double goal[3];
    for (uint32_t i = 0; i < 3; ++i)
        goal[i] = Single(Real(look + i * 4) * far + Real(from + i * 4));
    // The further away from there, the harder it is pulled
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(speed + i * 4, Single(Single(goal[i] - Real(place + i * 4)) * pull + Real(speed + i * 4)));
    const double stays = Real(settings + 76);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(speed + i * 4, Single(Real(speed + i * 4) * stays));
    // Not faster than allowed
    Fractions(ctx, Real(settings + 80));
    Call(ctx, base, vector3d_clamp_length, speed);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(place + i * 4, Single(Real(place + i * 4) + Real(speed + i * 4)));
    // From 1 on it is completely loose; below, it is partly at its goal
    const double loose = Real(settings + 64), one = Real(kOne);
    Copy(offset, place, 12);
    for (uint32_t i = 0; i < 3; ++i)
    {
        double at = Real(offset + i * 4);
        if (loose < one)
            at = Single(goal[i] * Single(one - loose) + Single(at * loose));
        StoreFloat(offset + i * 4, Single(at - Real(from + i * 4)));
    }
    // At most twice as far away as it should be
    const double least = Real(kAlmostNothing), distance = Real(settings + 68) > least ? Real(settings + 68) : least;
    Fractions(ctx, Single(distance * Real(kTwo)));
    Call(ctx, base, vector3d_clamp_length, offset);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(place + i * 4, Single(Real(from + i * 4) + Real(offset + i * 4)));
    // The offset is also the direction. If it has none, use the one it should look in
    Call(ctx, base, vector3d_normalize, offset);
    if (!True(Call(ctx, base, vector3d_is_unit, offset)))
        Copy(offset, look, 12);
    // How far that is turned away from where it should look, and turn the matrix by that
    Call(ctx, base, matrix4x3_from_vector_to_vector, direction, offset, look);
    return Call(ctx, base, matrix4x3_multiply, matrix, direction, up);
})

// Something turns or moves to a goal, and must not be too fast to stop there: works out how fast it should be now.
//   In:  f2 how far away the goal is (below 0: in the other direction); f3 how much faster or slower it can become each
//        second; f4 how fast it is; the 11th value (on the stack) is the address for the first result
//   Out: *address = by how much the speed would change by itself; f1 = the change of speed for this tick
// (name unconfirmed)
H3_REPLACE_FLOAT(823772D0, speed_change_to_reach, {
    constexpr uint32_t kSigns = 0x820585D0;      // -1 and 1
    constexpr uint32_t kGuess = 0x82024264;  // 5.0: how a distance becomes a number from 0 to 1
    constexpr uint32_t kPower = 0x82000CE0;      // and the power it is raised to (a double)
    constexpr uint32_t kSmallest = 0x82022024;  // -the largest number: -the largest number: -the largest number: the lowest number there is
    constexpr uint32_t kSlowDown = 0x820587A8;   // how much is lost each tick
    const double away = ctx.f2.f64, speed = ctx.f4.f64, change = ctx.f3.f64;
    const uint32_t loss = Load32(ctx.r1.u32 + 100);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const double zero = Real(kZero), tick = SecondsPerTick(ctx), distance = std::fabs(away);
    // The largest change in one tick, always above 0
    const double signedMost = Single(tick * change), perTick = Single(tick * speed);
    const double most = ppc::Fsel(Real(kSigns + (signedMost < zero ? 0 : 4)), signedMost, -signedMost);
    // 1, -1 or 0, by the direction of a number. No number (NaN) counts as 1
    const auto Sign = [&](double value) { return value == zero ? 0 : value < zero ? -1 : 1; };
    const double rest = Single(ppc::Fnmsub(Float(Sign(away)), zero, away));
    double goal;
    if (signedMost > Real(kTiny))
    {
        // How far it still goes until it stands still, if it starts to brake now
        const double near = Single(distance * Real(kGuess));
        const double ticksToStop = Single(Single(std::fabs(speed) / most) + Real(kOne));
        const double toStop = std::fabs(Single(Single(ticksToStop * perTick) * Real(kHalf)));
        ctx.f1.f64 = ClampToUnit(near);
        ctx.f2.f64 = std::bit_cast<double>(Load64(kPower));
        Call(ctx, base, game_pow);
        const double part = Single(ctx.f1.f64);
        if (toStop < distance)
        {
            // Far enough away: faster, but gently when it is close
            goal = Single(Single(Float(Sign(rest)) * part) * most + speed);
        }
        else
        {
            // Brake: the speed from which it can just stop in this distance
            goal = Single(Single(std::sqrt(Single(Single(most * distance) * Real(kTwo)))) * Float(-Sign(speed)));
        }
        goal = Between(goal, Real(kSmallest), Real(kLargest));
    }
    else
        goal = Between(Single(signedMost + speed), Real(kSmallest), Real(kLargest));  // it can't become faster
    // What it loses by itself, always above 0
    double lost = Single(speed * Real(kSlowDown));
    if (lost < zero)
        lost = -lost;
    StoreFloat(loss, lost);
    // The change that is needed, but not more than possible
    const double needed = Single(goal - speed), least = -most;
    const double atLeast = needed > least ? needed : least;
    if (!(atLeast < most))
        return float(most);
    return float(needed > least ? needed : least);
})

// Each tick of a creature (an infection form): remembers its place, lets it fall asleep when nothing moves, and checks whether
// it is still carried by what it sits on.
//   In:  r3 creature
//   Out: r3 = 1 if it still has something to do
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(820E0A50, creature_update, {
    constexpr uint32_t kSecondsToWait = 0x8203385C;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    if (Load32(data + 160) == kNone)
        return 0;  // nothing that the physics moves
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    bool busy = false;
    if ((Load16(data + 364) & 1) == 0)
    {
        // Start a new record of how it moved, from where it is now
        Call(ctx, base, movement_order_initialize, data + 376);
        Copy(data + 400, data + 96, 12);
        Copy(data + 412, data + 108, 12);
    }
    else
        busy = true;
    // The object at the top: the one that carries all others
    uint32_t top = object;
    if (object != kNone)
    {
        while (Load32(Data(ctx, top) + 16) != kNone)
            top = Load32(Data(ctx, top) + 16);
    }
    if ((Load32(Data(ctx, top) + 172) >> 9 & 1) == 0 && True(Call(ctx, base, object_zone_turn_check, object, 0u)))
        Store32(data + 276, Load32(data + 276) | 64);
    // It should be carried by the thing that it touches
    if ((Load32(data + 276) >> 2 & 1) == 0 && (Load16(data + 364) >> 5 & 1) != 0 && Byte(data + 569) <= 0 &&
        Load32(data + 16) == kNone)
        Call(ctx, base, unit_lunge_hits_others, object);
    if (Load32(data + 16) == kNone)
        Store8(data + 568, 0xFF);
    else
    {
        // It is carried. Every now and then check if that is still right
        const int32_t left = int8_t(Load8(data + 568) - 1);
        Store8(data + 568, uint32_t(left));
        if (left == 0)
        {
            Call(ctx, base, attached_thing_do_damage, object);
            const double ticks = Single(Float(TicksPerSecond(ctx)) * Real(kSecondsToWait) + Real(kHalf));
            Store8(data + 568, ToWhole(ticks));
        }
        busy = true;
    }
    // Ticks until it can be carried again
    if (Byte(data + 569) > 0)
        Store8(data + 569, uint32_t(Byte(data + 569) - 1));
    // Two more waiting times, one after the other. When one is over, something happens
    for (const uint32_t wait : {570u, 572u})
    {
        const int32_t ticks = Short(data + wait);
        if (wait == 570 ? ticks == 0 : ticks <= 0)
            continue;
        const int32_t left = int16_t(ticks - 1);
        Store16(data + wait, uint32_t(left));
        if (left <= 0)
            Call(ctx, base, object_break_completely, object, kNone, kNone, 0u, 0u);
        busy = true;
        break;
    }
    Store16(data + 364, Load16(data + 364) & 0xFFBF);
    return busy ? 1 : 0;
})

// The graphics chip counts from -1 to 1 over the whole screen, and upwards. Works out by what to multiply and what to add, so
// that numbers in the picture's own way (pixels) become that.
//   In:  r3 the picture {+48 its four edges as short numbers, +56 the visible edges, +72, +74 its size, +88, +90 the real
//        size, +116 is there another zoom, +120 how far it is moved, +128 the zoom}; r4 where the four results go
//   Out: r3 = 1; r4 {multiply x.., } as four floats
// (name unconfirmed)
H3_REPLACE_INT(82148950, screen_scale_and_offset, {
    const uint32_t picture = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t whole = frame.Address(0), seen = frame.Address(8), scale = frame.Address(16);
    // The edges can be meant for another size than the real one
    Store64(whole, Load64(picture + 48));
    Store64(seen, Load64(picture + 56));
    StoreFloat(scale, Single(Float(Short(picture + 90)) / Float(Short(picture + 74))));
    StoreFloat(scale + 4, Single(Float(Short(picture + 88)) / Float(Short(picture + 72))));
    Call(ctx, base, rect16_scale, whole, scale);
    Call(ctx, base, rect16_scale, seen, scale);
    // Edges: {top, left, bottom, right}
    const int32_t top = Short(whole), left = Short(whole + 2), bottom = Short(whole + 4), right = Short(whole + 6);
    const double half = Real(kHalf);
    const double middleX = Single(Float(Short(seen + 6) + Short(seen + 2)) * half);
    const double middleY = Single(Float(Short(seen + 4) + Short(seen)) * half);
    const double height = Float(bottom - top), width = Float(right - left);
    // The size of the picture becomes 2 (from -1 to 1), and pixels stay as wide as they are high
    const double perPixelY = Single(Real(kTwo) / height);
    const double perPixelX = Single(Single(height / width) * perPixelY);
    double x0 = Single(Single(Float(left) - middleX) * perPixelX);
    double x1 = Single(Single(Float(right) - middleX) * perPixelX);
    double y0 = Single(Single(middleY - Float(bottom)) * perPixelY);
    double y1 = Single(Single(middleY - Float(top)) * perPixelY);
    if (Load8(picture + 116) != 0)
    {
        // Another zoom: around a middle that can be moved
        const double sizeX = Single(x1 - x0), sizeY = Single(y1 - y0), one = Real(kOne);
        const double atX = Single(Single(Real(picture + 120) + one) * half);
        const double atY = Single(Single(Real(picture + 124) + one) * half);
        const double wide = Single(Real(picture + 128) * sizeX), high = Single(Real(picture + 132) * sizeY);
        const double newX = Single(atX * sizeX + x0), newY = Single(atY * sizeY + y0);
        const double halfX = Single(wide * half), halfY = Single(high * half);
        x0 = Single(newX - halfX);
        x1 = Single(halfX + newX);
        y0 = Single(newY - halfY);
        y1 = Single(halfY + newY);
    }
    StoreFloat(out, x0);
    StoreFloat(out + 4, x1);
    StoreFloat(out + 8, y0);
    StoreFloat(out + 12, y1);
    return 1;
})

// Collects an object for drawing, and then all objects that hang on it. What belongs to the first one (as "only in the
// mirror") is handed down to them.
//   In:  r3 {how many entries were used}; r4 {how many are left}; r5 bits about how to draw; r6 where they are collected;
//        r7 what was handed down; r8 bits {0 only one's own body, 1 nothing handed down, 2 always}; r9 where notes go
//   Out: *r9 bits {0, 1, 2: why something isn't drawn}; r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82163B78, visible_object_collect, {
    constexpr uint32_t kEntries = kRenderObjects + 12296, kMost = kRenderObjects + 12294;  // the list: 88 bytes each
    const uint32_t used = ctx.r3.u32, left = ctx.r4.u32, target = ctx.r6.u32, flags = ctx.r8.u32, notes = ctx.r9.u32;
    uint32_t how = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t entry = kEntries + Load32(used) * 88;  // {.., +72 settings, +76 object, .., +84 bits}
    const uint32_t data = Data(ctx, Load32(entry + 76)), settings = Load32(entry + 72), bits = Load8(entry + 84);
    const bool single = (flags & 1) != 0;
    const auto Note = [&](uint32_t bit) { Store32(notes, Load32(notes) | bit); };
    // The player's own body: not visible from inside of it
    const bool ownBody = single && (flags & 4) == 0 &&
                         (((bits & 8) != 0 && Load8(settings + 572) != 0) || Load8(settings + 571) != 0);
    // How it hides itself: what was handed down, unless it has its own way
    int32_t hidden = int32_t(ctx.r7.u32);
    if (Load8(settings + 570) != 0)
        hidden = Load8(settings + 570);
    if ((bits & 4) != 0 || (flags & 2) != 0)
        hidden = 0;
    bool draw = false;
    if ((bits & 1) != 0)
    {
        if (hidden > 0)
        {
            if (single)
                Note(1);
        }
        else if ((flags & 4) == 0 && Load32(settings + 548) != kNone)
            Note(2);  // something else is drawn in its place
        else
        {
            draw = true;
            if (Load8(settings + 569) != 0)
                how = (how & ~1u) | 128;
        }
        if (ownBody)
        {
            Note(4);
            draw = false;
        }
        // How well it has to look: two bits
        if ((bits & 16) != 0)
            how = (how & ~0x300u) | ((bits & 32) != 0 ? 0x100 : 0x200);
    }
    if (draw)
    {
        Call(ctx, base, model_parts_add_sorted, target, entry, how, single ? 1u : 0u, 0u, flags >> 3 & 1);
        if (Load8(target + 5) != 0)
            Call(ctx, base, render_object_add_extra_parts, target, entry, how);
    }
    uint32_t child = Load32(data + 12);
    Store32(used, Load32(used) + 1);
    Store32(left, Load32(left) - 1);
    // Now everything that hangs on it, one after the other
    while (child != kNone && int32_t(Load32(left)) > 0)
    {
        if (int32_t(Load16(kMost)) > int32_t(Load32(used)))
            Call(ctx, base, visible_object_collect, used, left, how, target, uint32_t(hidden), flags, notes);
        child = Load32(Data(ctx, child) + 8);
    }
    return ctx.r3.u32;
})

// An object changes from one animation to the next. Makes a chain of steps between them, so that no change is sudden, and
// removes what is left of the last chain.
//   In:  r3 the object's animations; r4 what is played {+8, +12 which one, +24 the chain's first step}; f1 how long it takes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82237028, animation_chain_begin, {
    constexpr uint32_t kPieceSize = 64;  // table of animations that are ready {.., +4 its events, +8 next}
    constexpr uint32_t kStepSize = 96;    // table of steps {.., +4 the next one}
    constexpr uint32_t kRandomFor = 0x8203E820, kToWhole = 0x820009C4;
    const uint32_t animations = ctx.r3.u32, played = ctx.r4.u32;
    const double time = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    const uint32_t start = frame.Address(16), place = frame.Address(112);
    // The place where it begins: nothing at all
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(start + i, 0);
    StoreFloat(start + 76, Real(kZero));
    Store32(start + 80, 0x8000);
    Store32(start + 84, Load32(0x828C43B4));
    const uint32_t group = Load32(TagData(Load32(animations + 8)) + 48) + Load8(played + 8) * 68;
    const uint32_t animation = Load32(group + 36) + Load32(played + 12) * 96;
    const int32_t slot = Short(animation + 4);
    const uint32_t kind = Load8(animation + 11);
    if (slot == -1)
        return ctx.r3.u32;
    uint32_t next = Load32(played + 24), last = kNone;
    uint32_t piece = Call(ctx, base, effect_location_next, animations, Load32(animations + uint32_t(slot + 23) * 4), kind);
    while (piece != kNone)
    {
        const uint32_t data = TlsElement(ctx, tls::kEffectLocations, piece, kPieceSize);
        Call(ctx, base, particle_get_matrix, animations, animation, data, place);
        if (next == kNone)
        {
            // The chain is too short: add a step, at a random time
            Fractions(ctx, Real(kZero), Real(kOne));
            Call(ctx, base, random_real_in_range, kRandomFor, 0u, animations);
            const uint32_t random = uint32_t(ppc::Fctidz(Single(ctx.f1.f64 * Real(kToWhole))));
            next = Call(ctx, base, effect_event_add_particle_system, played, place, random);
        }
        if (next != kNone)
        {
            const uint32_t step = TlsElement(ctx, tls::kContrails, next, kStepSize);
            // First what happens during the animation, one after the other, and then where it ends
            for (int32_t event = int32_t(Load32(data + 4)); event != -1;)
            {
                const uint32_t entry = kEffectSteps + uint32_t(event) * 56;
                Fractions(ctx, time);
                Call(ctx, base, record_copy_with_rate, step, 0u, entry + 4);
                Call(ctx, base, effect_inputs_source_set, start, played);
                Fractions(ctx, Real(kZero));
                Call(ctx, base, particle_system_emitters_update, step, 0u, 1u, start);
                event = Short(entry);
            }
            Fractions(ctx, time);
            Call(ctx, base, record_copy_with_rate, step, 0u, place);
            last = next;
            next = Load32(step + 4);
        }
        piece = Call(ctx, base, effect_location_next, animations, Load32(data + 8), kind);
    }
    // Everything after the last step is from before
    if (next == kNone)
        return ctx.r3.u32;
    const uint32_t end = last == kNone ? played + 24 : TlsElement(ctx, tls::kContrails, last, kStepSize) + 4;
    const uint32_t rest = Load32(end);
    Store32(end, kNone);
    if (rest == kNone)
        return kNone;
    return Call(ctx, base, particle_systems_delete, rest);
})

// An object was put somewhere else, or is new: finds out in which part of the map it is now, and tells everybody who has to
// know, so that it is drawn and simulated there.
//   In:  r3 object; r4 = 1 if it can already be found by others; r5 the part of the map {+0 the area, +2}, or 0 to look for it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231A950, object_connect_to_map, {
    constexpr uint32_t kABit = 0x8203385C;  // 0.2: this much higher, it tries again
    constexpr uint32_t kSmallDistance = 0x8203AA78;  // 0.001
    constexpr uint32_t kNowhere = 255;
    const uint32_t object = ctx.r3.u32;
    const bool known = (ctx.r4.u32 & 0xFF) != 0;
    uint32_t location = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 640);
    const uint32_t one = frame.Address(16), found = frame.Address(20), place = frame.Address(32), areas = frame.Address(64);
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    if (location == 0)
    {
        // Look at the object's place. If its middle is somewhere else, that counts
        location = found;
        Call(ctx, base, object_get_center_of_mass, object, place);
        const uint32_t middle = data + 48;  // {the middle, +12 how large it is}
        const double limit = Single(Real(data + 60) - Real(kSmallDistance));
        const double x = Single(Real(middle) - Real(place)), y = Single(Real(middle + 4) - Real(place + 4));
        const double height = Real(place + 8), z = Single(Real(middle + 8) - height);
        const double distance = Single(x * x + Single(z * z + Single(y * y)));
        if (distance > Single(limit * limit))
            Call(ctx, base, cluster_reference_from_point, found, middle);
        else
        {
            Call(ctx, base, cluster_reference_from_point, found, place);
            if (Load8(found) == kNowhere)
            {
                // Perhaps it is a bit inside of the ground
                StoreFloat(place + 8, Single(height + Real(kABit)));
                Call(ctx, base, cluster_reference_from_point, found, place);
            }
        }
    }
    if (Load8(location) == kNowhere)
        Store32(data + 4, Load32(data + 4) | 0x40000);  // outside of the map
    else
    {
        Store16(data + 28, Load16(location));
        Store16(data + 30, Load16(location + 2));
        Store8(entry + 4, Load8(data + 28));
        Store8(entry + 5, Load8(data + 29));
        Store32(data + 4, Load32(data + 4) & ~0x40000u);
    }
    Store8(one, 0);
    // Some can be seen from everywhere; doors and the like only from the areas on both sides
    uint32_t seenFrom = 0;
    if ((Load32(data + 4) >> 21 & 1) != 0)
    {
        Call(ctx, base, memory_fill, areas, kNone, 512u);
        seenFrom = areas;
    }
    // A thing in the sky (+155: where it comes from) can be seen from the rooms of its group
    if (Load8(data + 155) == 4)
        seenFrom = Call(ctx, base, object_get_group_clusters, object, areas);
    Call(ctx, base, object_get_render_description, object, place);
    // There is one list for things that move and one for those that don't
    const uint32_t list = Load32(ctx.r13.u32) + ((Load32(data + 4) >> 9 & 1) != 0 ? 12 : 24);
    Store32(frame.Address(12), one);
    Store32(frame.Address(4), place);
    Fractions(ctx, Real(data + 60));
    Call(ctx, base, rooms_connect_thing, list, object, data + 80, data + 48, place, data + 28, seenFrom, 20u);
    Store32(data + 4, Load32(data + 4) | 256);
    Store8(entry + 2, Load8(entry + 2) | 64);
    if ((Load32(data + 4) >> 9 & 1) != 0)
        Call(ctx, base, known ? object_note_visible_rooms : object_note_five_numbers, object, place);
    Call(ctx, base, object_update_lights, object, 0u, 1u, 0u, 0u);
    // Is that part of the map active now? Then wake the object up, otherwise let it sleep
    if (True(Call(ctx, base, object_is_in_rooms, object, TlsSlot(ctx, kGame) + 64568)))
        Call(ctx, base, object_set_active, object);
    else if (True(Call(ctx, base, object_flag_20000_free, object)))
        Call(ctx, base, object_delete, object);
    else
        Call(ctx, base, object_deactivate, object, 0u);
    return ctx.r3.u32;
})

// A weapon that is aimed far down would go through the body: moves it a bit out of the way. Then the object is put there.
//   In:  r3 object (who holds it); r4 the weapon's place, which is changed; r5 forward; r6 up
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823456F8, held_weapon_move_when_aimed_down, {
    constexpr uint32_t kRightAngle = 0x82000A90;  // 1.5707964: half of pi
    const uint32_t object = ctx.r3.u32, place = ctx.r4.u32, forward = ctx.r5.u32, up = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t data = Data(ctx, object);
    const uint32_t tag = TagData(Load32(data));  // {+836 the angle where it starts, +840 where it is complete, +844 how much}
    const double begin = Real(tag + 836), end = Real(tag + 840), zero = Real(kZero);
    const uint32_t ahead = frame.Address(0), side = frame.Address(8), copy = frame.Address(24);
    // Puts it there. That function changes its directions, so it gets copies
    const auto Finish = [&] {
        Copy(copy, forward, 12);
        Copy(side, up, 12);
        return Call(ctx, base, eyes_lean, object, place, copy, side);
    };
    if (!(begin < end))
        return Finish();
    const double range = Single(end - begin);
    // How far down does it look? 0: straight ahead or up
    const double height = Real(forward + 8);
    double down = zero;
    if (height > Real(kMinusOne))
    {
        if (height < zero)
        {
            ctx.f1.f64 = -height;
            Call(ctx, base, game_acos);
            down = Single(Real(kRightAngle) - Single(ctx.f1.f64));
        }
    }
    else
        down = Real(kRightAngle);
    // Curve 5 makes the change soft at both ends
    ctx.f1.f64 = ClampToUnit(Single(Single(down - Real(tag + 836)) / range));
    Call(ctx, base, transition_function_evaluate, 5u);
    const double part = ctx.f1.f64;
    if (!(part > zero) || (Load8(data + 1096) & 1) == 0)
        return Finish();
    // Two directions along the ground: ahead and to the side
    Call(ctx, base, direction2d_from_points, forward, up, ahead, side);
    const double aheadX = Real(ahead), aheadY = Real(ahead + 4), sideX = Real(side), sideY = Real(side + 4);
    Copy(copy, data + 1204, 12);  // where the weapon should be, seen from the body
    const uint32_t now = Data(ctx, object), body = now + uint32_t(Short(now + 316));
    const double x = Single(Real(place) - Real(body + 40)), y = Single(Real(place + 4) - Real(body + 44));
    const double z = Single(Real(place + 8) - Real(body + 48));
    const double isAhead = Single(aheadX * x + Single(aheadY * y)), isAside = Single(sideX * x + Single(sideY * y));
    // At least this far ahead
    const double least = Real(tag + 856), wanted = Real(copy) > least ? Real(copy) : least;
    const double moveAhead = Single(Single(Real(tag + 844) * Single(wanted - isAhead)) * part);
    const double moveUp = Single(Single(Real(tag + 852) * Single(Real(copy + 8) - z)) * part);
    const double moveAside = Single(Single(Real(tag + 848) * Single(Real(copy + 4) - isAside)) * part);
    StoreFloat(place + 8, Single(Real(place + 8) + moveUp));
    const double newX = Single(Single(sideX * moveAside + Single(aheadX * moveAhead)) + Real(place));
    const double newY = Single(Single(sideY * moveAside + Single(aheadY * moveAhead)) + Real(place + 4));
    StoreFloat(place, newX);
    StoreFloat(place + 4, newY);
    return Finish();
})

// The physics made a body for an object: gives it the way in which this kind of object is moved (a vehicle, a character, a
// thing that floats, ...), and tells the object about it.
//   In:  r3 body
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82250708, body_choose_how_it_moves, {
    constexpr uint32_t kSleeps = 1;                                          // bit in the object's +352
    constexpr uint32_t kMovedByGame = 16, kConnected = 4096, kHasShape = 1;  // bits in the body's +4
    constexpr uint32_t kNoShape = 7;
    enum : uint32_t { kBiped = 1, kVehicle = 2, kWeaponOrEquipment = 4 | 8, kProjectile = 0x20, kScenery = 0x40, kMachine = 0x80, kCrate = 0x400,
        kCreature = 0x800, kGiant = 0x1000 };  // one bit for each type of object
    const uint32_t body = Body(ctx.r3.u32);
    GuestFrame frame(ctx, base, 48);
    const uint32_t entry = ObjectEntry(ctx, Load32(body + 8)), data = Load32(entry + 12), type = ShiftBit(uint32_t(Byte(data + 154)));
    const bool isConnected = (Load8(entry + 2) & 1) != 0;
    const auto Is = [&](uint32_t types) { return (type & types) != 0; };
    // The usual way. how: 1 = it isn't pushed by others; by: 1 = something else moves it
    const auto Usual = [&](uint32_t by, uint32_t how) { Store8(body + 14, Call(ctx, base, object_make_bodies, body, by, how)); };
    const auto IsMovedByGame = [&] { Store32(body + 4, Load32(body + 4) | kMovedByGame); };
    if (Is(kCrate))
    {
        Usual(0, 0);
        const uint32_t bits = Load32(data + 352);
        Store32(data + 352, Byte(body + 14) <= 1 ? bits | kSleeps : bits & ~kSleeps);
    }
    else if (Is(kScenery))
        Call(ctx, base, object_make_bodies_out_of_walls, body);
    else if (Is(kBiped))
        Call(ctx, base, biped_make_physics_body, body);
    else if (Is(kCreature))
    {
        // Its shape depends on what it does now
        const uint32_t settings = TagData(Load32(data)) + 272;
        Call(ctx, base, group_make_one_body, body, settings, data + 440, 21u, 21u, 0u, Load8(data + 442) == 3 ? 1u : 0u, 0u);
    }
    else if (Is(kMachine))
    {
        IsMovedByGame();
        Usual(0, 1);
    }
    else if (Is(kVehicle))
        Call(ctx, base, object_make_bodies_and_sensors, body);
    else if (!Is(kWeaponOrEquipment) && Is(kProjectile))
        Call(ctx, base, physics_object_add_ball_around, body);
    else if (!Is(kWeaponOrEquipment) && Is(kGiant))
    {
        IsMovedByGame();
        Usual(Load32(data + 13756) >> 7 & 1, 1);
    }
    else
        Usual(0, 0);
    // It begins with the speed that the object has
    Call(ctx, base, object_set_body_velocities, Load32(body + 8), data + 120, data + 132, 0u);
    Store32(body + 4, isConnected ? Load32(body + 4) | kConnected : Load32(body + 4) & ~kConnected);
    // Is there at least one part with a real shape?
    for (int32_t i = 0; i < int32_t(Load32(body + 36)); ++i)
    {
        if (Load8(Load32(Load32(body + 32) + 64 + uint32_t(i) * 72) + 168) != kNoShape)
        {
            Store32(body + 4, Load32(body + 4) | kHasShape);
            break;
        }
    }
    return ctx.r3.u32;
})

// Somebody is done with one of the things that several threads share (see shared_item_give_back): takes it out of the list of
// those that wait, and removes what it still had to do.
//   In:  r3 the thing {.., +61 bits: 64 it waits to be free}
//   Out: r3 = 0, or 0x80004004 if it wasn't waiting
// (name unconfirmed)
H3_REPLACE_INT(821381E8, shared_item_cancel, {
    constexpr uint32_t kIsWaiting = 0x40, kNothingToCancel = 0x80004004;
    const uint32_t item = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Only one thread at a time may look at it. The lock counts how often it was taken: the inner ones keep it
    TakeSharedLock(ctx, base);
    if ((Load8(item + 61) & kIsWaiting) == 0)
    {
        GiveSharedLockBack(ctx, base, 0);
        return kNothingToCancel;
    }
    Call(ctx, base, sound_wait_until_free, Load32(kAudioHardware), item);
    const uint32_t lists = Load32(kAudioHardware);
    TakeSharedLock(ctx, base);
    // Take it out of its list: the ones before and after it are linked with each other, and it only with itself
    const uint32_t link = Load32(lists + 76) + item;
    if (Load32(link) != link)
    {
        Store32(Load32(link) + 4, Load32(link + 4));
        Store32(Load32(link + 4), Load32(link));
        Store32(link + 4, link);
        Store32(link, link);
    }
    GiveSharedLockBack(ctx, base, 0);
    TakeSharedLock(ctx, base);
    Store8(item + 61, Load8(item + 61) & ~kIsWaiting);
    GiveSharedLockBack(ctx, base, 0);
    GiveSharedLockBack(ctx, base, 0);
    return 0;
})

// Has the graphics chip move all particles (sparks, smoke). It "draws" them without any picture as the target: the shader works out where each
// one is now and writes that into the memory. Sets the chip up for that once, and then does one emitter after the other.
//   In:  f1 how much time has passed; three more numbers on the caller's stack
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82150288, particles_update_on_chip, {
    constexpr uint32_t kShaders = 0x827BE820;  // the two programs
    constexpr uint32_t kDepthSampler = 21;
    constexpr uint32_t kPlaces = 0x8313D960;
    const double time = ctx.f1.f64;
    const uint32_t fromCaller = ctx.r1.u32 + 20;
    StoreFloat(fromCaller, time);
    if (int32_t(Load32(TlsSlot(ctx, tls::kParticleGpu) + 56)) <= 0)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    Call(ctx, base, render_target_choose, 0u, surfaces::kNone);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 0u);
    Call(ctx, base, render_target_choose, 1u, surfaces::kNone);
    Call(ctx, base, render_target_choose, 2u, surfaces::kNone);
    Call(ctx, base, vertex_buffer_use, kParticleCorners);
    if (Load8(kParticlesUseDepth) != 0)
    {
        // The shader looks at how far away everything is (probably so that particles can bounce off what they meet)
        Call(ctx, base, device_set_texture_clamp, kDepthSampler, 1u, 1u, 1u);
        if (Load32(kSamplerSettings + kDepthSampler * 4) != 2)
        {
            Store32(kSamplerSettings + kDepthSampler * 4, 2);
            Call(ctx, base, texture_set_filter_mode, Load32(kDevice), kDepthSampler, 2u, 2u);
        }
        Call(ctx, base, texture_choose_surface, kDepthSampler, surfaces::kShadow1);
    }
    // One of the numbers that the program on the chip works with: the time, and the three from the caller
    const uint32_t device = Load32(kDevice);
    StoreFloat(device + 2256, time);
    // The settings that all emitters share, with nothing in them yet
    const uint32_t settings = frame.Address(16);
    const double zero = Real(kZero);
    StoreFloat(device + 2260, Real(fromCaller + 4));
    for (const uint32_t at : {0u, 16u, 20u, 24u, 28u, 40u, 80u, 84u, 88u, 92u, 96u})
        StoreFloat(settings + at, zero);
    Store32(settings + 108, Load32(kEffectSources));
    StoreFloat(device + 2264, Real(fromCaller + 8));
    for (const uint32_t at : {116u, 120u, 124u, 128u})
        Store32(settings + at, 0);
    StoreFloat(device + 2268, Real(fromCaller + 12));
    Store32(settings + 112, 0x01FE84F1);  // how the depth picture is stored
    Store64(device, Load64(device) | uint64_t(1) << 58);  // these numbers have changed
    // The two programs: one for each point, one for each pixel
    Call(ctx, base, shader_constants_clear_dirty, kShaders + 8);
    Call(ctx, base, device_choose_vertex_shader, TagData(Load32(Load32(kShaders + 4) + 12)), Load32(kShaders + 96), 0u,
        entry_points::kDefault);
    Call(ctx, base, shader_constants_clear_dirty, kShaders + 108);
    Call(ctx, base, device_choose_pixel_shader, TagData(Load32(Load32(kShaders + 104) + 12)), entry_points::kDefault);
    Call(ctx, base, device_wait_and_set_texture, Load32(kDevice), 0u, Load32(kParticleCorners + 4), 0u);
    Call(ctx, base, shader_set_numbers, kShaders + 8, Load32(kShaders + 12), kPlaces);
    // Now each trail
    const uint32_t current = frame.Address(0), search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kParticleGpu));
    for (;;)
    {
        const uint32_t trail = Call(ctx, base, data_iterator_next, search);
        Store32(current, trail);
        if (trail == 0)
            break;
        ctx.f1.f64 = time;
        // The address goes there as 64 bits, like in the original: a part of it ends up in numbers that nobody has set
        Call(ctx, base, particle_emitter_update_on_chip, trail, 0u, Whole{0xFFFFFFFF00000000ull | (kShaders + 8)}, settings);
    }
    // Everything back as it was
    Call(ctx, base, device_end_writing_memory, Load32(kDevice), 0u, Load32(kParticleCorners + 4), 0u);
    Call(ctx, base, shader_constants_set_dirty, kShaders + 8);
    Call(ctx, base, shader_constants_set_dirty, kShaders + 108);
    const uint32_t done = Call(ctx, base, device_begin_command_list, Load32(kDevice));
    Store32(kParticleFence, done);
    return done;
})

// A dead or wounded character leaves blood: on the ground below, and on the wall behind it.
//   In:  r3 object that bleeds; r4 the object whose kind says if that is allowed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82346E00, unit_drip_on_surroundings, {
    constexpr uint32_t kABitLower = 0x82058A18, kDown = 0x82001FC8, kBehind = 0x82022DB8, kReach = 0x82026480;
    constexpr uint32_t kAiMove = names::kAiImpulse;  // the animation of something that the AI does
    const uint32_t object = ctx.r3.u32, other = Data(ctx, ctx.r4.u32), data = Data(ctx, object);
    if ((Load32(TagData(Load32(other)) + 248) >> 6 & 1) == 0 || Load32(data + 364) == kNone)
        return ctx.r3.u32;
    if (Load32(data + uint32_t(Short(data + 336)) + 144) == kAiMove)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    // Only after more than four seconds, and only while there is more than a second left of it
    const int32_t second = TicksPerSecond(ctx), now = int32_t(Now(ctx));
    if (int32_t(uint32_t(now) - Load32(data + 660)) <= second * 4 || int32_t(Load8(other + 1099)) <= second)
        return ctx.r3.u32;
    // At most twice each second
    const uint32_t last = Load32(data + 1160);
    if (last != kNone && !(Single(Float(second) * Real(kHalf) + Float(int32_t(last))) < Float(now)))
        return ctx.r3.u32;
    const uint32_t place = frame.Address(16), line = frame.Address(48), hit = frame.Address(80);
    const double zero = Real(kZero);
    Store32(data + 1160, uint32_t(now));
    Store16(hit + 32, 0xFFFF);  // nothing hit yet
    // First a line down from a bit below its place
    Call(ctx, base, object_get_origin, object, place);
    StoreFloat(place + 8, Single(Real(place + 8) - Real(kABitLower)));
    StoreFloat(line, zero);
    StoreFloat(line + 4, zero);
    StoreFloat(line + 8, Real(kDown));
    if (True(Call(ctx, base, collision_test_vector, Whole{Load64(kLineTestSight)}, 0u, place, line, kNone, kNone, kNone, hit)))
        return ctx.r3.u32;
    // Not on the ground: then where it flies to
    const uint32_t direction = frame.Address(32), from = frame.Address(0), way = frame.Address(64), hit2 = frame.Address(176);
    const double two = Real(kTwo), pull = Single(Real(TlsSlot(ctx, tls::kPhysicsConstants)) * two);
    StoreFloat(direction, Single(Real(other + 120) * two));
    StoreFloat(direction + 4, Single(Real(other + 124) * two));
    StoreFloat(direction + 8, Single(Real(other + 128) * two - pull));
    Call(ctx, base, vector3d_normalize, direction);
    if (!(ctx.f1.f64 > zero))
        return ctx.r3.u32;
    Store16(hit2 + 32, 0xFFFF);
    Call(ctx, base, object_get_origin, object, from);
    // The line begins a bit behind its place
    for (uint32_t i = 0; i < 12; i += 4)
    {
        StoreFloat(way + i, Single(Real(direction + i) * Real(kReach)));
        StoreFloat(from + i, Single(ppc::Fnmsub(Real(direction + i), Real(kBehind), Real(from + i))));
    }
    return Call(ctx, base, collision_test_vector, Whole{Load64(kLineTestSight)}, 0u, from, way, kNone, kNone, kNone, hit2);
})

// Looks after a campaign that was asked for from outside of the lobby (such as going on with the last game, or a join): as soon as this
// console's own lobby is ready, it starts the countdown with 0 seconds, so the mission begins at once. If there is a problem, the player gets
// a message.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247A028, pending_join_update, {
    constexpr uint32_t kInMenu = 3;  // kind of the running game
    GuestFrame frame(ctx, base, 32);
    const uint32_t why = frame.Address(0), detail = frame.Address(4);
    if (Load8(kPendingJoin + 16) != 0)
    {
        // Is the network still busy with an older game?
        bool ready = true;
        if (True(Call(ctx, base, session_is_active)))
        {
            Store32(why, 0);
            ctx.r7.u64 = 0;
            if (True(Call(ctx, base, session_get_active, why)))
                ready = True(Call(ctx, base, session_peers_are_established, Load32(why) + 32));
            else
                ready = false;
        }
        else
            ready = false;
        const bool answered = ready && Call(ctx, base, session_get_menu_state) == 2;
        // It is over when there is no session, or when it is neither waiting (0) nor just answered (2)
        bool over = true;
        if (True(Call(ctx, base, session_is_active)))
        {
            const uint32_t step = Call(ctx, base, session_get_menu_state);
            over = step != 0 && step != 2;
        }
        if (answered)
        {
            const uint32_t startState = Call(ctx, base, lobby_get_start_status, why, detail);
            if (startState == start_status::kIsReady)
                Call(ctx, base, countdown_start_or_shorten, Load32(kPendingJoin + 24), 0u, 0u);
            else if (startState == start_status::kHasProblem && Load32(why) != start_status::kMapIsLoading)
            {
                Call(ctx, base, player_message_show, kPlayerMessages, alerts::kCampaignStartFailedUnknownReason, 0u, 0u, Load32(kPendingJoin + 24),
                    0u, 1u);
                Call(ctx, base, network_request_leaving, 0u);
                Store8(kPendingJoin + 16, 0);
                Call(ctx, base, online_requests_end_all, kMenus);
            }
        }
        if (over)
            Store8(kPendingJoin + 16, 0);
    }
    // As soon as a real game runs, it is forgotten
    const uint32_t game = TlsSlot(ctx, kGame);
    if ((!GameRuns(game) || Load32(game + 16) != kInMenu) && Load8(kPendingJoin + 28) == 0)
        Store8(kPendingJoin + 16, 0);
    // The other half: leave the menu (1), and come back to it (2)
    const uint32_t step = Load32(kPendingJoin + 20);
    if (step == 1)
    {
        if (True(Call(ctx, base, game_in_progress)) && Load32(game + 16) != kInMenu)
            Store32(kPendingJoin + 20, 2);
    }
    else if (step == 2 && True(Call(ctx, base, game_in_progress)) && Load32(game + 16) == kInMenu)
    {
        Store32(kPendingJoin + 20, 0);
        Call(ctx, base, network_request_leaving, 1u);
    }
    return ctx.r3.u32;
})

// Prepares the pictures and numbers that a material gets from the game itself, not from its own data: for example the picture
// that the player sees in a scope, or how much time has passed.
//   In:  r3 the material {.., +44 its tag}; r4 which way to draw it; r5 what is drawn (only those that belong to it);
//        r6 = 1: all numbers
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821722F0, material_set_game_values, {
    constexpr uint32_t kBelongsTo = 0x82025088;  // for each value, 20 bytes: what it belongs to
    const uint32_t kind = ctx.r5.u32;
    const bool all = (ctx.r6.u32 & 0xFF) != 0;
    const uint32_t tag = TagData(Load32(Load32(ctx.r3.u32 + 44) + 12)), way = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Three lists {where the first is: 10 bits, how many: 6 bits} of {+0 where it goes, +2 which value}
    const uint32_t lists = Load32(tag + 52) + (Load16(Load32(tag + 40) + way * 2) & 0x3FF) * 28;
    const uint32_t values = Load32(tag + 64);
    const auto Count = [&](uint32_t list) { return Load16(lists + list) >> 10; };
    const auto Value = [&](uint32_t list, uint32_t i) { return values + ((Load16(lists + list) & 0x3FF) + i) * 4; };
    const auto Belongs = [&](uint32_t value) { return Load32(kBelongsTo + Load8(value + 2) * 20) == kind; };
    // Pictures
    for (uint32_t i = 0; i < uint32_t(Count(14)); ++i)
    {
        const uint32_t value = Value(14, i);
        if (!Belongs(value))
            continue;
        const uint32_t sampler = Load16(value);
        if (Load8(kMustForgetPictures) != 0)
            Store32(kChosenPictures + sampler * 4, kNone);  // so that it is really set again
        Call(ctx, base, texture_set_known_picture, 0u, 0u, uint32_t(Load8(value + 2)), sampler);
    }
    // Numbers, four at a time: written to the device's copy, with one bit for each four of them that says "changed"
    const auto SetNumbers = [&](uint32_t list, uint32_t four, uint32_t firstPlace, uint32_t changed) {
        for (uint32_t i = 0; i < uint32_t(Count(list)); ++i)
        {
            const uint32_t value = Value(list, i);
            if (!all && !Belongs(value))
                continue;
            Call(ctx, base, game_value_for_shader, uint32_t(Load8(value + 2)), four);
            const uint32_t place = Load16(value), device = Load32(kDevice);
            for (uint32_t j = 0; j < 16; j += 4)
                StoreFloat(device + (firstPlace + place) * 16 + j, Real(four + j));
            const uint32_t by = place >> 2 & 127;
            const uint64_t bit = by > 63 ? 0 : uint64_t(1) << 63 >> by;
            Store64(device + changed, Load64(device + changed) | bit);
        }
    };
    SetNumbers(20, frame.Address(0), 376, 8);   // for the program that works on pixels
    SetNumbers(16, frame.Address(16), 120, 0);  // and for the one that works on points
    return ctx.r3.u32;
})

// Tells the graphics chip which part of the picture to draw into.
//   In:  r3 device; r4 {left, top, width, height, nearest, furthest as floats, +24 a number that nobody uses}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82151EF0, device_set_view_part, {
    const uint32_t part = ctx.r4.u32;
    Fractions(ctx, Real(part), Real(part + 4), Real(part + 8), Real(part + 12));
    ctx.f5.f64 = Real(part + 16);
    ctx.f6.f64 = Real(part + 20);
    return Call(ctx, base, device_set_view_area_inside, ctx.r3.u32);
})

// Works out how loud a sound outside is in each area of the map, as heard from where the listener is: shared between the
// areas by how near and how open they are.
//   In:  r3 the area of the listener; r4 the place {+0 x, y, z}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82164F90, area_shares_update, {
    constexpr uint32_t kLeastRange = 0x82032900, kRangeFactor = 0x820242D4, kMost = 100, kShareSize = 164;
    const uint32_t own = ctx.r3.u32, place = ctx.r4.u32;
    // Such sounds are off, or the level has none
    if (Load8(TlsSlot(ctx, tls::kRasterizerGameStates) + 1) == 0)
        return ctx.r3.u32;
    const uint32_t map = Load32(kScenario), tag = Load32(map + 1756);
    if (tag == kNone)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 736);
    const uint32_t scratch = frame.Address(0), areas = frame.Address(16), distances = frame.Address(224);
    const uint32_t settings = TagData(tag), game = TlsSlot(ctx, kGame);  // {+0 bits, +32 three distances, +52 a list}
    const double zero = Real(kZero), one = Real(kOne);
    // An area has two numbers: its share {+156}, and the same without what the listener hears directly {+160}
    const auto ForgetAll = [&] {
        for (int32_t i = 0; i < int32_t(Load32(settings + 52)); ++i)
        {
            const uint32_t area = Load32(settings + 56) + uint32_t(i) * kShareSize;
            StoreFloat(area + 156, zero);
            StoreFloat(area + 160, zero);
        }
    };
    if (Load32(game + 16) == 2 && int32_t(Load32(map + 1272)) <= 1)
    {
        // A small map for several players: only the listener's own area counts
        ForgetAll();
        const uint32_t area = Call(ctx, base, structure_cluster_get_sound_environment, own, scratch);
        if (area == 0)
            return ctx.r3.u32;
        StoreFloat(area + 156, one);
        StoreFloat(area + 160, one);
        return ctx.r3.u32;
    }
    // Which areas are near enough, and how far away is each?
    const double furthest = Real(settings + 32), middle = Real(settings + 36), falls = Real(settings + 40);
    const double range = Single(furthest * Real(kRangeFactor)), least = Real(kLeastRange);
    ctx.f1.f64 = range < least ? least : range;
    int32_t count = int32_t(Call(ctx, base, clusters_find_connected, own, place, 0u, kMost, areas, 0u));
    Call(ctx, base, clusters_get_values, own, place, uint32_t(count), areas, distances);
    // The nearer an area is, the more it counts
    const auto Weight = [&](int32_t i) {
        Fractions(ctx, Real(distances + uint32_t(i) * 4), middle, falls, furthest);
        Call(ctx, base, falloff_get);
        return ctx.f1.f64;
    };
    // All shares together have to be 1, so the sum of all weights comes first
    double sum = zero;
    for (int32_t i = 0; i < count; ++i)
        sum = Single(Weight(i) + sum);
    ForgetAll();
    for (int32_t i = 0; i < count; ++i)
    {
        // Now each area gets its part of the whole
        Store32(scratch, 0);
        const uint32_t which = Load16(areas + uint32_t(i) * 2);
        const uint32_t area = Call(ctx, base, structure_cluster_get_sound_environment, which, scratch);
        if (area == 0)
            continue;
        const double share = Single(Weight(i) / sum);
        StoreFloat(area + 156, Single(Real(area + 156) + share));
        // Bit 0 of the settings: the second number is only for the area where the listener is
        if ((Load16(settings) & 1) == 0)
            StoreFloat(area + 160, Single(Real(area + 160) + share));
        else if (int16_t(which) == int16_t(own))
            StoreFloat(area + 160, one);
    }
    return ctx.r3.u32;
})

// How strongly a controller shakes now: adds up to eight effects that change with time, a shake that a script asks for, and
// one that comes from the player's weapon or vehicle.
//   In:  r3 {eight times: +0 which effects, +4 number, +8 how strong; +96 the time of each; +128 the shake so far}
//   Out: r3 = two 16-bit numbers: the left motor's speed (upper half) and the right one's
// (name unconfirmed)
H3_REPLACE_INT(822172E0, controller_shake_get, {
    constexpr uint32_t kFullSpeed = 0x82000A80;  // 65535.0
    const uint32_t shake = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t motors = frame.Address(8), rest = frame.Address(16);
    // Begin with the shake that is there already
    StoreFloat(motors, Real(shake + 128));
    StoreFloat(motors + 4, Real(shake + 132));
    for (uint32_t i = 0; i < 8; ++i)
    {
        const uint32_t effect = shake + i * 12;
        const uint32_t tag = Load32(effect), number = Load32(effect + 4);
        const double time = Real(shake + 96 + i * 4);
        // This place is free
        if (tag == kNone || number == kNone)
            continue;
        const uint32_t effects = TagData(tag);
        if (int32_t(number) < 0 || int32_t(number) >= int32_t(Load32(effects)))
            continue;
        const uint32_t curves = Load32(effects + 4) + number * 192 + 92;
        for (uint32_t motor = 0; motor < 2; ++motor)
        {
            // One curve for each motor {how long, +4 the curve}. After its end it does nothing
            const uint32_t curve = curves + motor * 24;
            const double length = Real(curve);
            if (!(length > time))
                continue;
            Fractions(ctx, ClampToUnit(Single(time / length)), Real(kOne));
            Call(ctx, base, tag_function_evaluate, curve + 4);
            StoreFloat(motors + motor * 4, Single(ctx.f1.f64 * Real(effect + 8) + Real(motors + motor * 4)));
        }
    }
    double left = Real(motors), right = Real(motors + 4);
    // What a script asks for (in a cutscene, for example)
    const uint32_t script = TlsSlot(ctx, tls::kRumble);
    const double strength = Real(script + 552), zero = Real(kZero);
    if (strength != zero)
    {
        left = Single(Real(script + 544) * strength + left);
        right = Single(Real(script + 548) * strength + right);
    }
    // What the player's weapon or vehicle does. Its tag has curves, too, which run by its own time
    const uint32_t player = TlsSlot(ctx, tls::kCortanaEffect);
    if (Load32(player) != kNone)
    {
        double moreLeft = zero, moreRight = zero;
        const uint32_t settings = TagData(Load32(player));
        if (Load32(settings + 80) != 0 && Load32(settings + 84) != 0 && Load32(Load32(settings + 84) + 36) != 0)
        {
            Call(ctx, base, hud_animation_position_get, Load32(Load32(settings + 84) + 40), Load32(player + 8), motors, rest, rest);
            moreLeft = Real(motors);
            moreRight = Real(motors + 4);
        }
        left = Single(moreLeft + left);
        right = Single(moreRight + right);
    }
    // From 0..1 to what the controller understands, as whole numbers
    const double full = Real(kFullSpeed), half = Real(kHalf);
    Store16(motors, ToWhole(Single(Between(Single(left * full), zero, full) + half)));
    Store16(motors + 2, ToWhole(Single(Between(Single(right * full), zero, full) + half)));
    return Load32(motors);
})

// Puts an object somewhere else at once (a teleport), together with what it carries. An AI character who sits in it or is it
// is told, so that it doesn't try to walk back.
//   In:  r3 object; r4, r6 handed on; r5 the new place; r7 = 1: it lets go of what carries it first
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822BB210, object_teleport, {
    constexpr uint32_t kUnits = 4099, kOnlyCharacters = 0x08000000, kMoved = 0x10000;
    const uint32_t object = ctx.r3.u32, how = ctx.r4.u32, place = ctx.r5.u32, turn = ctx.r6.u32;
    bool letGo = (ctx.r7.u32 & 0xFF) != 0;
    if (object == kNone)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    if (letGo)
    {
        const uint32_t data = Data(ctx, object);
        if (Load32(data + 16) == kNone)
        {
            if ((Load32(data + 4) >> 7 & 1) != 0)
            {
                // It is held by a machine: switch that off
                Call(ctx, base, object_set_frozen, object, 0u);
            }
        }
        else
            Call(ctx, base, objects_detach, object);
    }
    // Whether it was let go or not, this is always done before it is moved
    Call(ctx, base, object_restart_physics, object);
    const uint32_t data = Data(ctx, object);
    if ((Load32(data + 4) >> 7 & 1) != 0 && (Load32(data + 4) & kOnlyCharacters) != 0)
    {
        Call(ctx, base, object_set_frozen, object, 0u);
        Store32(data + 4, Load32(data + 4) & ~kOnlyCharacters);
    }
    const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, object, kUnits);
    if (unit != 0)
    {
        const uint32_t same = Call(ctx, base, object_try_and_get_and_verify_type, object, kUnits);
        const uint32_t actor = same != 0 ? Load32(same + 380) : kNone;
        const uint32_t target = frame.Address(0), matrix = frame.Address(16);  // matrix: {size, three directions, place}
        const uint32_t vehicle = Load32(unit + 16);
        if (vehicle == kNone)
            Copy(target, place, 12);
        else
        {
            // It sits in something: the new place is meant as seen from its seat, so turn it into the world's way
            const uint32_t carrier = Data(ctx, vehicle);
            Call(ctx, base, matrix4x3_inverse, carrier + uint32_t(Short(carrier + 316)) + uint32_t(Byte(unit + 20)) * 52, matrix);
            const double x = Real(place), y = Real(place + 4), z = Real(place + 8);
            for (uint32_t i = 0; i < 12; i += 4)
            {
                StoreFloat(target + i, Single(x * Real(matrix + 4 + i) +
                                              Single(z * Real(matrix + 28 + i) + Single(y * Real(matrix + 16 + i)))));
            }
        }
        for (const uint32_t at : {400u, 412u, 448u})
            Copy(unit + at, place, 12);  // as if it had always been there
        Call(ctx, base, object_changed, object, kMoved);
        if (actor != kNone)
        {
            if (letGo)
                Call(ctx, base, player_place_unit, actor, kNone, 0u, how);
            letGo = false;
            Call(ctx, base, player_set_facing, actor, target);
        }
    }
    return Call(ctx, base, object_move_and_tell, object, letGo ? how : 0u, place, turn, 0u, 0u);
})

// An AI character aims at something large: chooses which point of it (its head, a fuel tank, ...) is best to shoot at. The
// closer a point is to where the character looks, the better, and the last choice counts more.
//   In:  r3 actor; r4 the object that it aims at
//   Out: r3 = 1 if there is such a point: the actor's +1200 holds it
// (name unconfirmed)
H3_REPLACE_INT(820C01A8, actor_choose_aim_point, {
    constexpr uint32_t kLastBonus = 0x82022518, kFromAngle = 0x820008D4;
    constexpr uint32_t kNoPoint = 255;
    const uint32_t handle = ctx.r3.u32, object = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t data = Data(ctx, object), actor = Actor(ctx, handle), objectTag = TagData(Load32(data));
    const uint32_t way = frame.Address(0), eyes = frame.Address(16), marker = frame.Address(32);
    const uint32_t settings = Call(ctx, base, actor_get_current_weapon_properties, handle);
    const double zero = Real(kZero);
    const auto Choose = [&]() -> uint32_t {
        if (Load8(data + 154) == 0)
            return kNone;  // a character has no such points: its head is enough
        Call(ctx, base, object_get_origin, object, way);
        if (settings == 0)
            return kNone;
        // Only when it is close enough
        const double x = Single(Real(way) - Real(actor + 856)), z = Single(Real(way + 8) - Real(actor + 864));
        const double y = Single(Real(way + 4) - Real(actor + 860)), limit = Real(settings + 40);
        if (!(Single(y * y + Single(z * z + Single(x * x))) < Single(limit * limit)))
            return kNone;
        if (Load32(objectTag + 64) == kNone)
            return kNone;
        const uint32_t tag = TagData(Load32(objectTag + 64));  // {.., +148 how many points, +152 32 bytes for each}
        if (int32_t(Load32(tag + 148)) <= 0)
            return kNone;
        Call(ctx, base, actor_get_shot_start, handle, 1u, eyes);
        const double one = Real(kOne), bonus = Real(kLastBonus), fromAngle = Real(kFromAngle);
        double best = zero;
        uint32_t chosen = kNone;
        for (int32_t i = 0; i < int32_t(Load32(tag + 148)); i = int16_t(i + 1))
        {
            const uint32_t point = Load32(tag + 152) + uint32_t(i) * 32;  // {name, .., +8 widest angle, +12 part, +16 weight}
            const uint32_t name = Load32(point);
            const int32_t part = Short(point + 12);
            if (part >= 0)
            {
                // It belongs to a part: that part must exist, and not be broken
                if (part >= int32_t(uint32_t(Short(data + 326)) >> 3))
                    continue;
                if (Load8(data + uint32_t(Short(data + 328)) + uint32_t(part) * 8 + 2) == kNoPoint)
                    continue;
            }
            if (int16_t(Call(ctx, base, object_markers_get, object, name, marker, 1u, 0u)) == 0)
                continue;
            // The direction from the point to the eyes, against the direction to which the point is open
            for (uint32_t j = 0; j < 12; j += 4)
                StoreFloat(way + j, Single(Real(eyes + j) - Real(marker + 96 + j)));
            Call(ctx, base, vector3d_normalize, way);
            if (ctx.f1.f64 == zero)
                continue;
            Call(ctx, base, vector3d_angle_between_any, marker + 60, way);
            const double angle = ctx.f1.f64;
            if (!(angle < Real(point + 8)))
                continue;
            double score = Single(ppc::Fnmsub(angle, fromAngle, one));
            if (name == Load32(actor + 1200))
                score = Single(score + bonus);
            score = Single(Single(Real(point + 16) + one) * score);
            if (score > best)
            {
                best = score;
                chosen = name;
            }
        }
        return chosen;
    };
    const uint32_t chosen = Choose();
    Store32(actor + 1200, chosen == kNone ? 0 : chosen);
    return chosen == kNone ? 0 : 1;
})

// Takes an object along that stands on something that moves (an "early mover", such as a lift or a large vehicle): gives each part of
// its body the speed that the thing under it has there. Then finds out whether it will be carried directly in the next tick too.
//   In:  r3 object {+172 bits: 2 = is on an early mover, 3 = is carried by it directly, 7 = the physics move it; +164 that mover}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820DA3D8, object_follow_early_mover, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), bits = Load32(data + 172);
    // Only for one that the physics move, that is on a mover, and that isn't fastened to another object
    if ((bits >> 7 & 1) == 0 || (bits >> 2 & 1) == 0 || Load32(data + 16) != kNone)
        return ctx.r3.u32;
    // Its mover must be in the list of those of this tick, and it needs a body
    if (Call(ctx, base, object_group_index_get, object) == kNone || Load32(data + 160) == kNone)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t body = Body(Load32(data + 160));
    const uint32_t speed = frame.Address(0), spin = frame.Address(16), moreSpeed = frame.Address(32), moreSpin = frame.Address(48);
    const uint32_t shape = frame.Address(64);
    // Each part of the body for itself, as the outer parts of something that turns move faster
    for (int32_t i = 0; i < int32_t(Load32(body + 36)); ++i)
    {
        const uint32_t part = uint32_t(i);
        Call(ctx, base, body_get_center, body, part, shape);
        // How fast does the mover move at the middle of this part? No answer: it isn't carried there
        if (!True(Call(ctx, base, object_get_early_mover_point_velocity, object, shape, moreSpeed, moreSpin)))
            continue;
        Call(ctx, base, physics_body_part_get_velocity, body, part, speed);
        Call(ctx, base, physics_body_part_get_angular_velocity, body, part, spin);
        // Add that to how fast the part moves (speed) and turns (spin) by itself
        for (uint32_t j = 0; j < 12; j += 4)
            StoreFloat(speed + j, Single(Real(moreSpeed + j) + Real(speed + j)));
        for (uint32_t j = 0; j < 12; j += 4)
            StoreFloat(spin + j, Single(Real(moreSpin + j) + Real(spin + j)));
        Call(ctx, base, body_part_set_speed, body, part, speed);
        Call(ctx, base, body_part_push, body, part, spin);
    }
    // Now look at everything it touches {+4 object, +8 part, +10 which one}. If it touches something that is carried as well, it may
    // lie on that, and isn't carried directly
    const uint32_t bodies = Load32(kPhysicsBodies), touch = frame.Address(0);
    Store16(touch + 8, 0);
    Store32(touch + 4, object);
    Store8(touch, 0);
    Store16(touch + 10, 0xFFFF);
    int32_t direct = 0, all = 0;
    // Go to the first contact. Without any it is in the air, and nothing changes
    Call(ctx, base, object_contact_iterator_next, touch);
    if (!True(Call(ctx, base, object_contact_iterator_is_valid, touch)))
        return ctx.r3.u32;
    const uint32_t mover = Load32(data + 164);
    do
    {
        // What does it touch there? The list is in its body: 72 bytes for each part, 68 for each contact
        const uint32_t its = Element(bodies, Load32(Data(ctx, Load32(touch + 4)) + 160), kBodySize);
        const uint32_t touches = Load32(Load32(its + 32) + uint32_t(Short(touch + 8)) * 72);
        const uint32_t other = Load32(touches + uint32_t(Short(touch + 10)) * 68 + 20);
        if (other == mover || (other != kNone && Load32(Data(ctx, other) + 164) != mover))
            ++direct;
        ++all;
        Call(ctx, base, object_contact_iterator_next, touch);
    } while (True(Call(ctx, base, object_contact_iterator_is_valid, touch)));
    // Everything is the mover itself, or has nothing to do with it: note that it is carried directly
    if (all != 0 && direct == all)
        Store32(data + 172, Load32(data + 172) | 8);
    return ctx.r3.u32;
})

// Starts, ends or stops asking the graphics chip a question, such as "how many pixels of this were visible?"
//   In:  r3 the question {device, +4 its kind, +16 its state, +24 for when it was last used, +28 where the answer goes,
//        +148 which of several answers}; r4 bits {0 stop, 1 begin}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82183AB8, device_question_step, {
    constexpr uint32_t kHowMany = 9, kWhen = 10, kDone = 8;  // kinds
    constexpr uint32_t kBegun = 2, kStopped = 1;             // states
    constexpr uint32_t kNotYet = 0xFFFFFEED;                 // an answer that isn't there yet
    constexpr uint32_t kWrite = 0xC0013D00, kWait = 0xC0043C00, kEvent = 0xC0004600, kWriteAtEvent = 0xC0015A00;
    const uint32_t question = ctx.r3.u32, how = ctx.r4.u32, device = Load32(question);
    GuestFrame frame(ctx, base, 96);
    const uint32_t kind = Load32(question + 4);
    if ((how & 2) != 0)
    {
        // The picture can be drawn in several pieces; then there is an answer for each
        Store32(question + 148, (Load8(device + 10940) & 0x20) != 0 ? Load32(device + 12740) : 1);
        uint32_t result = ctx.r3.u32;
        if (kind == kHowMany)
            result = Call(ctx, base, device_set_picture_part, device, question, 1u);
        else if (kind == kWhen)
        {
            result = CommandPlace(ctx, base, device);
            for (const uint32_t word : {kEvent, 25u})
                Store32(result += 4, word);
            Store32(device + 48, result);
            Store8(device + 10943, Load8(device + 10943) | 128);
        }
        Store8(question + 16, kBegun);
        return result;
    }
    if ((how & 1) == 0)
        return ctx.r3.u32;
    if (kind == kHowMany)
    {
        const uint32_t answer = Load32(question + (Load32(question + 148) + 6) * 4);  // {.., +16 and +20 two numbers}
        if (Load32(question + 24) != 0 && (Load8(question + 20) & 0x80) == 0)
        {
            // The chip may still work on the last answer: the chip itself has to mark it as "not yet", and wait until that
            // was done
            const uint32_t first = ChipPlace(answer + 16) | 2, second = ChipPlace(answer + 20) | 2;
            uint32_t place = CommandPlace(ctx, base, device);
            for (const uint32_t word : {kWrite, first, kNotYet, kWrite, second, kNotYet, kWait, 19u, first, kNotYet, kNone, 256u,
                                        kWait, 19u, second, kNotYet, kNone, 256u})
                Store32(place += 4, word);
            Store32(device + 48, place);
        }
        else
        {
            Store8(question + 20, Load8(question + 20) & 0x7F);
            Store32(answer + 16, kNotYet);
            Store32(answer + 20, kNotYet);
        }
        Call(ctx, base, device_set_picture_part, device, question, 0u);
    }
    else if (kind == kWhen)
    {
        uint32_t place = CommandPlace(ctx, base, device);
        const uint32_t answer = Load32(question + 28);
        const uint32_t where = ((((answer >> 20) + 512) & 0x1000) + (answer & 0x1FFFFFFE)) | 1;
        for (const uint32_t word : {kWriteAtEvent, 26u, where})
            Store32(place += 4, word);
        Store32(device + 48, place);
        Store8(device + 10943, Load8(device + 10943) & 0x7F);
    }
    if (kind != kDone)
        Store8(question + 16, kStopped);
    Store32(question + 24, Load32(device + 10908));
    return ctx.r3.u32;
})

// Moves a character in this tick, in the way that was worked out before (sub_820E6C18), whatever it does: walk, fall, lie or hide
// behind cover.
//   In:  r3 object {+1218 what it does}; r4 what the physics say {.., +340 how it should move}; r5 how it moves {bits: 4 and 5 it
//        moves on its own; +12 speed, +84 is there a new place, +88 that place}; r6 where to put more about it, for the animation
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820E8C70, biped_move, {
    const uint32_t object = ctx.r3.u32, control = ctx.r4.u32, known = ctx.r5.u32, more = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t data = Data(ctx, object), how = Load8(data + 1218);
    // For two of the things that it can do, it is put at a certain place at once
    if ((how == 4 || how == 5) && Load8(known + 84) != 0)
        Call(ctx, base, object_move_and_tell, object, known + 88, 0u, 0u, 0u, 0u);
    // Tell the animation how it moves
    Call(ctx, base, biped_update_crouching, object, known, more);
    // One bit of the character says that it moves on its own
    const auto SetOnItsOwn = [&](bool on) {
        Store16(data + 1096, on ? Load16(data + 1096) | 0x4000 : Load16(data + 1096) & 0xBFFF);
    };
    const auto SetSpeed = [&](uint32_t from) { Copy(Data(ctx, object) + 120, from, 12); };
    if ((Load32(data + 172) >> 7 & 1) == 0)
    {
        // The physics doesn't move it: do that here, by the distance for one tick, and let it stand still
        const uint32_t place = frame.Address(16);
        const double tick = SecondsPerTick(ctx);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(known + 12 + i) * tick + Real(data + 84 + i)));
        Store8(frame.Address(7), 0);
        Call(ctx, base, object_set_place, object, place, 0u, 0u, 0u, 0u, 1u, 0u);
        Call(ctx, base, object_family_wake, object);
        SetSpeed(kZeroVector);
        Call(ctx, base, object_set_body_velocities, object, kZeroVector, 0u, 0u);
        SetOnItsOwn(false);
        return ctx.r3.u32;
    }
    // Only if it has a body in the physics, and that one isn't held still (its bit 8). Without a body, its speed stays as it is
    if (Load32(data + 160) != kNone && (Load32(Body(Load32(data + 160)) + 4) >> 8 & 1) == 0)
    {
        // Wake the body up if it stands and should walk now, or if something else asks for that
        bool walks = false;
        if (int16_t(Call(ctx, base, unit_state_ask_at_32, object)) == 0)
        {
            const double x = Real(control + 340), y = Real(control + 344), z = Real(control + 348);
            walks = Single(z * z + Single(x * x + Single(y * y))) > Real(kZero);
        }
        const bool wake = True(Call(ctx, base, biped_is_in_motion, object)) || walks;
        const uint32_t speed = known + 12;
        if (speed != 0)
            SetSpeed(speed);
        Call(ctx, base, object_set_body_velocities, object, speed, 0u, wake ? 1u : 0u);
    }
    // Bit 4 says that bit 5 is known
    if ((Load32(known) & 0x10) != 0)
        SetOnItsOwn((Load32(known) >> 5 & 1) != 0);
    return ctx.r3.u32;
})

// Of what material is a place on an object or on the ground? That decides which sound a step or a shot makes there. Ground
// that is painted with up to four materials gives the one that covers the most there.
//   In:  r3 where the answer goes; r4 which part of the map; r5 its data {.., +64 surfaces, 12 bytes each}; r6 the place;
//        r7 the surface; r8 handed on
//   Out: r3 as before: the material, a short number
// (name unconfirmed)
H3_REPLACE_INT(821067C0, surface_get_material, {
    constexpr uint32_t kUnknown = 0x827832DC;  // a material that isn't a real one
    constexpr uint32_t kTerrain = 0x726D7472;                         // the kind "rmtr"
    const uint32_t out = ctx.r3.u32, part = ctx.r4.u32, place = ctx.r6.u32, surface = ctx.r7.u32, more = ctx.r8.u32;
    const uint32_t entry = Load32(ctx.r5.u32 + 64) + surface * 12;
    Store16(out, Load16(kUnknown));
    const uint32_t number = Load16(entry + 4);
    if (number == 0xFFFF)
        return out;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 464);
    // The surface's shader has a material of its own
    const uint32_t model = TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12));
    const uint32_t shader = Load32(model + 40) + uint32_t(int16_t(number)) * 24;  // {.., +12 its tag, +16 the material}
    const uint32_t tag = Load32(shader + 12);
    Store16(out, Load16(shader + 16));
    if (tag == kNone)
        return out;
    const int32_t kind = Short(Load32(kTagAddresses) + uint32_t(int16_t(tag)) * 8);
    if (Load32(Load32(Load32(kTagTable) + 4) + uint32_t(kind) * 16) != kTerrain)
        return out;
    // Painted ground. Often one material counts for all of it
    const uint32_t terrain = TagData(tag);
    if (Load8(terrain + 88) != 0)
    {
        Store16(out, Load16(terrain + 80));
        return out;
    }
    // Otherwise find the spot in the picture that says how much of each material is there
    const uint32_t shares = frame.Address(32), point = frame.Address(16), hit = frame.Address(48);
    Call(ctx, base, memory_fill, hit, 0u, 344u);
    Store32(frame.Address(4), hit);
    if (!True(Call(ctx, base, surface_get_light, part, kNone, more, surface, place, 1u, 0u, point)))
        return out;
    StoreFloat(shares, Real(hit + 24));
    StoreFloat(shares + 4, Real(hit + 28));
    uint32_t chosen = Load16(kUnknown);
    if (!True(Call(ctx, base, material_read_texture, Load32(terrain + 44), 0u, Whole{Load64(shares)}, 1u, shares)))
        return out;
    // {share, material}: the picture stores the last one first
    static constexpr struct { uint32_t share, material; } kLayers[] = {{4, 80}, {8, 82}, {12, 84}, {0, 86}};
    const uint32_t unknown = Load16(kUnknown), ignored = Load16(kUsualMaterial);
    double most = Real(kZero);
    for (const auto& layer : kLayers)
    {
        const double share = Real(shares + layer.share);
        const uint32_t material = Load16(terrain + layer.material);
        if (share > most && material != unknown && material != ignored)
        {
            most = share;
            chosen = material;
        }
    }
    Store16(out, chosen);
    return out;
})

// Adds up all screen effects that are felt at a place: explosions and the like, which make the picture blurred or dark.
//   In:  r3 the place; r4 the direction in which one looks; r5 where the sum goes (56 bytes); r6 who looks
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216AA78, screen_effects_sum, {
    constexpr uint32_t kEffectSize = 44;  // table {.., +4 tag, +8 age, +12 place}
    constexpr uint32_t kOnlyOwner = 4, kNotOwner = 8;     // who sees an effect
    const uint32_t place = ctx.r3.u32, look = ctx.r4.u32, sum = ctx.r5.u32, who = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const double zero = Real(kZero), one = Real(kOne);
    // Begin with nothing: 0, but the three colors to multiply with are 1
    for (uint32_t i = 0; i < 56; i += 4)
        StoreFloat(sum + i, i >= 32 && i <= 40 ? one : zero);
    // One effect that the map always has
    if (const uint32_t tag = Load32(Load32(kScenario) + 1740); tag != kNone)
        if (const uint32_t effects = TagData(tag); int32_t(Load32(effects)) > 0)
        {
            ctx.f1.f64 = one;
            Call(ctx, base, screen_effect_values_merge, sum, Load32(effects + 4) + 76);
        }
    uint32_t handle = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kScreenEffects), kNone);
    while (handle != kNone)
    {
        const uint32_t effect = TlsElement(ctx, tls::kScreenEffects, handle, kEffectSize);
        // How far away is it, and how far from the middle of the picture?
        const uint32_t way = frame.Address(0);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(way + i, Single(Real(effect + 12 + i) - Real(place + i)));
        const double x = Real(way), y = Real(way + 4), z = Real(way + 8);
        const double distance = Single(std::sqrt(Single(z * z + Single(y * y + Single(x * x)))));
        Call(ctx, base, vector3d_angle_between_any, way, look);
        const double angle = ctx.f1.f64;
        const uint32_t effects = TagData(Load32(effect + 4));  // {how many parts, +4 132 bytes for each}
        for (int32_t i = 0; i < int32_t(Load32(effects)); ++i)
        {
            const uint32_t part = Load32(effects + 4) + uint32_t(i) * 132;  // {.., +4 bits, .., +32 how long, .., +76 what}
            const double length = Real(part + 32), age = Real(effect + 8);
            if (length > zero && age > length)
                continue;  // it is over
            const uint32_t bits = Load32(part + 4);
            if ((bits & (kOnlyOwner | kNotOwner)) != 0)
            {
                // Some are only for the player who caused them, others for everybody else
                const uint32_t owner = Call(ctx, base, record_get_object, effect);
                if (owner == kNone)
                    continue;
                const bool same = True(Call(ctx, base, view_object_is_own, who, owner));
                if (((bits & kOnlyOwner) != 0 && !same) || ((bits & kNotOwner) != 0 && same))
                    continue;
            }
            Fractions(ctx, distance, angle, age);
            Call(ctx, base, screen_effect_get_strength, part);
            if (ctx.f1.f64 > zero)
                Call(ctx, base, screen_effect_values_merge, sum, part + 76);  // f1 is still how strong it is
        }
        // The next one. A handle is its number and a count that changes when the place is used again
        const uint32_t table = TlsSlot(ctx, tls::kScreenEffects);
        const uint32_t next = Call(ctx, base, data_next_index, table, (handle + 1) & 0xFFFF);
        handle = next == kNone ? kNone : uint32_t(Load16(Load32(table + 68) + Load32(table + 36) * next)) << 16 | next;
    }
    return ctx.r3.u32;
})

// Works out where a text goes on the screen: its box and the visible part of it, after it was measured.
//   In:  r3 the text {+4 bits: 4 centered, 8 at the end, 32 measure it first; .., +28, +44 its size; +104 the box,
//        +136 the visible part: four numbers each}; r4 font; r5 what is written
//   Out: r3 = 0 if there is nothing to show
// (name unconfirmed)
H3_REPLACE_INT(8218A520, text_place, {
    const uint32_t text = ctx.r3.u32, font = ctx.r4.u32, letters = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t box = text + 104, visible = text + 136;
    if ((Load32(text + 4) >> 5 & 1) != 0 &&
        !True(Call(ctx, base, text_draw_parsed, text, font, letters, Load32(text + 8))))
        return 0;
    const uint32_t oldBox = frame.Address(0), oldVisible = frame.Address(16), measured = frame.Address(32);
    const double zero = Real(kZero);
    const uint32_t bits = Load32(text + 4), centered = bits >> 2 & 1, atEnd = bits >> 3 & 1;
    const double width = Single(Real(visible + 4) - Real(visible));
    Copy(oldBox, box, 16);
    Copy(oldVisible, visible, 16);
    // Without a visible part, everything is visible
    if (!(width > zero) || !(Single(Real(visible + 12) - Real(visible + 8)) > zero))
        Copy(visible, box, 16);
    // Not larger than allowed
    const double size = Real(text + 44), largest = Real(text + 28);
    StoreFloat(text + 44, size > largest ? largest : size);
    if (centered != 0 || atEnd != 0)
    {
        // Measure it as if it began at the top; the difference is by how much it has to move
        Store32(text + 4, Load32(text + 4) & ~4u);
        Store32(text + 4, Load32(text + 4) & ~8u);
        Call(ctx, base, widget_get_text_rect, text, font, letters, measured, centered, atEnd);
        Store32(text + 4, centered != 0 ? Load32(text + 4) | 4 : Load32(text + 4) & ~4u);
        Store32(text + 4, atEnd != 0 ? Load32(text + 4) | 8 : Load32(text + 4) & ~8u);
        const double move = Single(Real(measured + 8) - Real(box + 8));
        for (const uint32_t at : {box + 8, box + 12, visible + 8, visible + 12})
            StoreFloat(at, Single(Real(at) + move));
    }
    const uint32_t result = Call(ctx, base, text_draw_in_columns, text, font, letters);
    // The boxes were only changed for this one time
    const auto IsReal = [&](uint32_t rectangle) {
        return !(Single(Real(rectangle + 4) - Real(rectangle)) < zero) &&
               !(Single(Real(rectangle + 12) - Real(rectangle + 8)) < zero);
    };
    if (IsReal(oldBox))
        Copy(box, oldBox, 16);
    if (IsReal(oldVisible))
        Copy(visible, oldVisible, 16);
    return result;
})

// How loud a sound is heard at a distance and from a side: some sounds go in one direction, and are quieter behind it.
//   In:  r3 the sound's own settings {bits: 4, 5, 6 it has its own angles and volume, 9 the other way round; +68, +70, +72};
//        r4 its tag; r5 the way from the listener; r6 the direction it goes in; r7 where the part for the side goes
//   Out: f1 = 0 to 1; *r7
// (name unconfirmed)
H3_REPLACE_FLOAT(821A7940, sound_volume_at, {
    constexpr uint32_t kRoundAngle = 0x82024F00;  // 3.1415927: the largest angle
    constexpr uint32_t kTooNear = 0x82058A10;  // 0.000001: so close there is no side
    constexpr uint32_t kFromDecibels = 0x820009BC;  // 0.115129255
    const uint32_t settings = ctx.r3.u32, tag = ctx.r4.u32, way = ctx.r5.u32, forward = ctx.r6.u32, out = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Four distances: {begins to be heard, full volume from here, full volume to here, not heard any more}
    const uint32_t distances = frame.Address(16);
    Call(ctx, base, sound_distances_get, settings, tag, distances);
    const double x = Real(way), y = Real(way + 4), z = Real(way + 8), xx = Single(x * x);
    const double distance = Single(std::sqrt(Single(Single(y * y + Single(z * z)) + xx)));
    if (distance < Real(distances + 4))
    {
        // Very near it can become quieter again
        const double end = Real(distances + 12);
        Fractions(ctx, Single(end - Real(distances + 4)), Single(end - Real(distances)), Single(end - distance));
    }
    else
        Fractions(ctx, Real(distances + 8), Real(distances + 12), distance);
    Call(ctx, base, real_inverse_interpolate_scaled);
    const double byDistance = ctx.f1.f64, one = Real(kOne), zero = Real(kZero);
    double bySide = one;
    if (True(Call(ctx, base, sound_is_spatial, settings, tag)) && !(Single(Single(y * y + Single(z * z)) + xx) < Real(kTooNear)))
    {
        const uint32_t back = distances;  // the way from the sound to the listener
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(back + i, -Real(way + i));
        Call(ctx, base, vector3d_normalize, back);
        if (ctx.f1.f64 > zero)
        {
            Call(ctx, base, vector3d_angle_between, forward, back);
            const double angle = ctx.f1.f64, round = Real(kRoundAngle);
            const uint32_t bits = Load16(settings), classes = Load32(kSoundTags);
            // What the sound doesn't say itself, its class says
            const auto Class = [&] { return Load32(classes + 16) + uint32_t(Short(TagData(tag) + 12)) * 68; };
            const auto OwnAngle = [&](uint32_t at) {
                Fractions(ctx, zero, round);
                Call(ctx, base, real_dequantize, uint32_t(Load16(settings + at)), 0u, 0u, 16u, 0u);
                return ctx.f1.f64;
            };
            const double full = (bits >> 4 & 1) != 0 ? OwnAngle(68) : Real(Class() + 40);
            const double quiet = (bits >> 5 & 1) != 0 ? OwnAngle(70) : Real(Class() + 44);
            Fractions(ctx, full, quiet, angle);
            Call(ctx, base, real_inverse_interpolate_clamped, 0u, 0u, 0u, 1u);
            const double part = ctx.f1.f64;
            const uint32_t least = frame.Address(0);  // the volume behind it, in decibels
            Store32(least, (bits >> 6 & 1) != 0 ? Load32(settings + 72) : Load32(Class() + 48));
            ctx.f1.f64 = Single(Real(least) * Real(kFromDecibels));
            Call(ctx, base, game_exp);
            bySide = Single(Single(Single(ctx.f1.f64) - one) * part + one);
        }
    }
    double volume = Single(byDistance * bySide);
    if ((Load16(settings) >> 9 & 1) != 0)
    {
        volume = Single(one - volume);
        bySide = Single(one - bySide);
    }
    StoreFloat(out, bySide);
    return float(volume);
})

// From where does a character see? Its head normally; in a vehicle, the place that its seat gives for that.
//   In:  r3 object (a character); r4 where the place goes
//   Out: r4 three floats; r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8209A6A8, unit_get_eye_place, {
    constexpr uint32_t kHead = names::kHead;  // the name "head"
    constexpr uint32_t kSeatSize = 228;
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    const uint32_t data = Data(ctx, object), vehicle = Load32(data + 16), tag = TagData(Load32(data));
    const uint32_t marker = frame.Address(0);  // {.., +96 the place}
    // Finds a named point of an object. Returns how many of them there are
    const auto Find = [&](uint32_t whose, uint32_t name) {
        return int16_t(Call(ctx, base, object_markers_get, whose, name, marker, 1u, 0u));
    };
    const auto Use = [&] { Copy(out, marker + 96, 12); };
    if (vehicle == kNone)
    {
        // A living character has a camera height that also knows about ducking
        if ((Load32(data + 276) >> 2 & 1) == 0 && Load8(data + 154) == 0)
        {
            Call(ctx, base, unit_get_camera_position, object, 0u, 1u, 0u, 0u, 0u, 0u, out);
            return ctx.r3.u32;
        }
        // Did it just leave a vehicle? Then the seat still counts
        if (const uint32_t last = Load32(data + 668); last != kNone)
            if (const int32_t seat = Short(Data(ctx, last) + 582); seat != -1)
            {
                Find(object, Load32(Load32(tag + 676) + uint32_t(seat) * kSeatSize + 8));
                Use();
                return ctx.r3.u32;
            }
        Find(object, kHead);
        Use();
        return ctx.r3.u32;
    }
    // First the place of what it sits in; the seat can say it better
    Call(ctx, base, object_get_center_of_mass, vehicle, out);
    const int32_t seat = Short(data + 582);
    if (seat == -1)
        return ctx.r3.u32;
    const uint32_t carrier = Load32(data + 16), its = Data(ctx, carrier);
    const uint32_t seatData = Load32(TagData(Load32(its)) + 676) + uint32_t(seat) * kSeatSize;
    ctx.r3.u64 = carrier;  // what is left there if nothing is called after this
    // The seat's own point; a vehicle can also have none
    if (Load8(its + 154) != 1 || Load32(seatData + 108) != 0)
    {
        Find(carrier, Load32(seatData + 108));
        Use();
    }
    if (Load8(data + 154) != 0 || (Load32(seatData) >> 4 & 1) != 0)
        return ctx.r3.u32;
    // While it gets in or out, or is thrown out, its head counts
    bool byHead = True(Call(ctx, base, object_is_in_boarding_mode, object));
    if (!byHead)
    {
        const uint32_t now = Data(ctx, object), animation = Load32(now + uint32_t(Short(now + 336)) + 144);
        byHead = animation == names::kEjection || animation == names::kExit || animation == names::kExitAndDetach || animation == names::kBoard;
    }
    if (byHead && Find(object, kHead) > 0)
        Use();
    return ctx.r3.u32;
})

// An AI character notices something for sure: from now on it knows where the thing is and what it does.
//   In:  r3 actor; r4 what it knows about the thing; r5 = 1: again, even if it knew that before
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8211FD90, actor_know_target_for_sure, {
    constexpr uint32_t kSeen = 3, kTargetSize = 196, kKnowsBits = 128;
    constexpr uint32_t kSecondsToReact = 0x8202AF7C;  // 30.0
    const uint32_t handle = ctx.r3.u32, propHandle = ctx.r4.u32;
    const bool again = (ctx.r5.u32 & 0xFF) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t prop = TlsElement(ctx, kProps, propHandle, kPropSize), actor = Actor(ctx, handle);
    const uint32_t tracking = Load32(prop + 20);
    // Where it is: from what the character itself follows, or else from what all know
    const uint32_t record = tracking != kNone ? TlsElement(ctx, kTrackings, tracking, kTrackingSize) : 0;
    const uint32_t known = tracking != kNone ? record + 4 : TlsElement(ctx, kTargets, Load32(prop + 12), kTargetSize) + 84;
    const uint32_t details = record != 0 ? record + 116 : 0;
    // Did it know that already? From now on it does
    const bool before = Byte(prop + 28) >= int32_t(kSeen);
    // (3 = it knows it for sure)
    Store8(prop + 28, kSeen);
    if (details != 0 && (!before || again))
    {
        // Remember where it was seen, and for how long
        const uint32_t bits = Load16(details), kind = Load16(details + 8);
        Store16(details + 106, 0);
        Store16(details, bits | kKnowsBits);
        Copy(details + 128, known + 4, 12);
        Store16(details + 102, kind);
        Store16(details + 100, uint32_t(Byte(prop + 30) >> 4));
        Call(ctx, base, prop_reference_clear_target, propHandle, 1u);
        const bool nothing = int32_t(Load32(details + 16)) < 0;
        const double ticks = Single(Float(TicksPerSecond(ctx)) * Real(kSecondsToReact) + Real(kHalf));
        const uint32_t bitsNow = Load16(details);
        // Some time passes before it reacts to that. The time counts from now
        Store16(details + 104, ToWhole(ticks));
        const uint32_t now = Now(ctx);
        Store16(details, bitsNow & 0xFFFE);
        Store16(details + 72, 0);
        Store32(details + 124, now);
        // The direction from there to where it really is
        const uint32_t direction = details + 108;
        if (nothing)
            Copy(direction, kZeroVector, 12);
        else
        {
            const uint32_t place = frame.Address(0);
            Call(ctx, base, object_get_origin, Load32(prop + 16), place);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(direction + i, Single(Real(place + i) - Real(known + 4 + i)));
            Call(ctx, base, vector3d_normalize, direction);
        }
    }
    // It isn't new: nobody has to be told
    if (before)
        return ctx.r3.u32;
    // Something new. An enemy (1) is told to the others
    if (Load8(prop + 2) == 1)
    {
        const bool isTarget = Load32(actor + 1196) == propHandle;
        ctx.f1.f64 = Real(kTwo);
        Call(ctx, base, actor_prop_raise_awareness, handle, propHandle, 3u, isTarget ? kNone : 0u);
    }
    // Work out anew what it thinks of this one
    Call(ctx, base, actor_update_prop_importance, handle, propHandle);
    return ctx.r3.u32;
})

// One tick of a tank's engine and its two tracks: chooses the gear, and turns each track as fast as it goes.
//   In:  r3 the tank's state {.., +8 its speed, +17 (byte) in gear, +28 and +32 how far the two tracks have moved, +36 its
//        gun}; r4 the tank; r5 its physics, with 236 bytes for each point that touches the ground
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8236FB80, tank_update_tracks, {
    constexpr uint32_t kPoint = 236;  // bytes for each point that touches the ground, in r5's data
    const uint32_t state = ctx.r3.u32, object = ctx.r4.u32, physics = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t data = Data(ctx, object), settings = Load32(TagData(Load32(data)) + 788);
    const double tick = SecondsPerTick(ctx), one = Real(kOne), zero = Real(kZero), size = Real(data + 684);
    const double x = Single(Real(data + 496) * size), y = Single(Real(data + 500) * size);
    const double speed = Single(std::sqrt(Single(y * y + Single(x * x))));
    const double part = speed < one ? speed : one;
    // Which gear fits to how far the driver pushes the stick? Then let the engine run in it
    ctx.f1.f64 = part;
    const uint32_t gear = Call(ctx, base, gait_choose, state, settings + 44, 0u, 0u, Load32(data + 664) != kNone ? 1u : 0u, 1u);
    ctx.f1.f64 = part;
    Call(ctx, base, vehicle_update_engine, object, state, settings + 44, 0u, gear, 0u);
    // How fast do the two tracks go? The points on the ground belong to them by turns
    const uint32_t second = frame.Address(0), first = frame.Address(4);
    Call(ctx, base, tank_get_track_speeds, state, object, first, second);
    const double firstSpeed = Real(first), secondSpeed = Real(second);
    const auto Points = [&] { return int32_t(Load32(Load32(physics + 4) + 72)); };
    for (int32_t i = 0; i < Points(); ++i)
        StoreFloat(physics + 3044 + uint32_t(i) * kPoint, (i & 1) != 0 ? secondSpeed : firstSpeed);
    // How far a track has moved, for its picture: that begins again after its length
    const auto MoveOn = [&](uint32_t at, double by) {
        double now = Single(by * tick + Real(at));
        const double length = Real(settings + 80);
        if (!(length > Real(kTiny)))
            now = zero;
        else
        {
            if (!(now > zero))
                now = Single(length + now);
            Fractions(ctx, now, length);
            Call(ctx, base, game_fmod);
            now = Single(ctx.f1.f64);
        }
        StoreFloat(at, now);
    };
    MoveOn(state + 28, firstSpeed);
    MoveOn(state + 32, secondSpeed);
    // How much the tank stands still, and then its physics (f1 goes from one call to the next)
    Call(ctx, base, object_get_still_fraction, state + 36, object);
    Call(ctx, base, vehicle_apply_forces, object, physics, 0u, 1u, 0u, 0u, 0u);
    StoreFloat(state + 8, Real(physics + 112));
    // When nothing touches the ground any more, no gear is in
    bool any = false;
    for (int32_t i = 0; i < Points() && !any; ++i)
        any = Load8(physics + 3028 + uint32_t(i) * kPoint) != 0;
    if (!any)
        Store8(state + 17, 0);
    ctx.f1.f64 = speed;
    Call(ctx, base, object_update_still_ticks, state + 36, object, 0u, 0u);
    return ctx.r3.u32;
})

// An AI character can only follow four enemies closely: chooses the most important ones, gives those a record of their own,
// and takes it away from the others.
//   In:  r3 actor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82562880, actor_choose_followed_targets, {
    constexpr uint32_t kTreatments = kKnowledgeKinds + 8;  // 16 bytes for each kind of relation; 2 = an enemy
    constexpr uint32_t kCompare = 0x82562860;              // which of two is more important
    constexpr int32_t kMost = 4;
    const uint32_t handle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2288);
    const uint32_t actor = Actor(ctx, handle), list = frame.Address(128);  // list: {what it knows, how important}
    const double zero = Real(kZero);
    int32_t count = 0;
    for (uint32_t propHandle = Load32(actor + 100); propHandle != kNone;)
    {
        // Go through all that it knows of others: enemies that count go into the list, others lose their record
        const uint32_t prop = TlsElement(ctx, kProps, propHandle, kPropSize), next = Load32(prop + 36);
        Call(ctx, base, prop_reference_weight_get, propHandle);
        const double weight = ctx.f1.f64;
        if (weight > zero && Byte(prop + 28) >= 1 && Load16(kTreatments + uint32_t(Byte(prop + 2)) * 16) == 2)
        {
            Store32(list + uint32_t(count) * 8, propHandle);
            StoreFloat(list + uint32_t(count) * 8 + 4, weight);
            count = int16_t(count + 1);
        }
        else if (Load32(prop + 20) != kNone)
            Call(ctx, base, prop_reference_release_target, handle, propHandle);
        propHandle = next;
    }
    // More than four: sort them, the most important one first
    if (count > kMost)
        Call(ctx, base, crt_sort, list, uint32_t(count), 8u, kCompare);
    bool madeRoom = false;
    for (int32_t i = 0; i < count; i = int16_t(i + 1))
    {
        // First the unimportant ones, from the fifth on, because they give their records back; then the best four
        const int32_t at = count > kMost ? int16_t((i + kMost) % count) : i;
        const uint32_t entry = list + uint32_t(at) * 8, propHandle = Load32(entry);
        const uint32_t prop = TlsElement(ctx, kProps, propHandle, kPropSize);
        const bool followed = Load32(prop + 20) != kNone;
        if (at >= kMost)
        {
            if (followed)
            {
                Call(ctx, base, prop_reference_release_target, handle, propHandle);
                Call(ctx, base, actor_update_prop_importance, handle, propHandle);
            }
            continue;
        }
        // It has a record already, or isn't important enough for one
        if (followed || !(Real(entry + 4) > Real(actor + 104)))
            continue;
        // Where are the enemy and the character's own eyes?
        const uint32_t aim = frame.Address(0), eyes = frame.Address(12), hit = frame.Address(64);
        Call(ctx, base, object_aim_state_get, Load32(prop + 16), aim);
        if (!True(Call(ctx, base, actor_damage_or_copy, handle, eyes, hit)))
            continue;
        uint32_t record = Call(ctx, base, datum_new, TlsSlot(ctx, kTrackings));
        Store32(prop + 20, record);
        if (record == kNone && !madeRoom)
        {
            // None is free: take one from somebody for whom it is less important, but only once
            ctx.f1.f64 = Real(entry + 4);
            if (True(Call(ctx, base, actors_make_room, handle)))
                Store32(prop + 20, Call(ctx, base, datum_new, TlsSlot(ctx, kTrackings)));
            madeRoom = true;
        }
        record = Load32(prop + 20);
        if (record == kNone)
            continue;
        // It has got a record: empty it, and look at the enemy at once
        const uint32_t data = TlsElement(ctx, kTrackings, record, kTrackingSize);
        Call(ctx, base, actor_surroundings_initialize, data + 4);
        Call(ctx, base, damage_data_initialize, data + 116);
        Call(ctx, base, actor_update_prop, handle, propHandle, hit, aim, 1u);
    }
    return ctx.r3.u32;
})

// A resource (a picture, a sound, a model's points: the large parts of a map) is needed, or not needed any more: notes who
// uses it, and gives the address where it lies.
//   In:  r3 the store of resources; r4 = 1 needed, 0 not needed any more; r5 which resource; r6 where "something changed" is
//        noted; r7 {the user's lists: +16 addresses, 8 bytes each, +20 one bit for each resource}
//   Out: *r6 = 1 if something changed; r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82085C20, resource_set_needed, {
    constexpr uint32_t kIsLoaded = 2, kMayMove = 8;          // bits in the resource's +2
    constexpr uint32_t kFound = 1, kWanted = 2, kLoading = 3, kReady = 4;  // its state, +3
    const uint32_t store = ctx.r3.u32, handle = ctx.r5.u32, changed = ctx.r6.u32, user = ctx.r7.u32;
    const bool needed = (ctx.r4.u32 & 0xFF) != 0;
    const uint32_t index = handle & 0xFFFF, bit = 1u << (index & 31), word = (index >> 5) * 4;
    const uint32_t old = handle >> 31, resource = Load32(Load32(store + 8) + 68) + index * 8;
    GuestFrame frame(ctx, base, 80);
    // What the functions below have to know, all in one place
    const uint32_t request = frame.Address(0);
    Store32(request, handle);
    Store8(request + 9, Load8(store + 93));
    Store32(request + 20, Load32(store + 76));
    Store32(request + 12, store + 80);
    Store8(request + 8, old);
    Store32(request + 16, resource);
    Store32(request + 4, 0x80000000 | (~(handle >> 16) << 16 & 0x7FFF0000) | (handle >> 1 & 0x7FFF));
    if (needed)
    {
        // Still on the way? Then ask for it, or see if it has arrived
        if (Load8(resource + 3) == kFound && True(Call(ctx, base, hull_edge_is_usable, store, handle)))
            Store8(resource + 3, kWanted);
        if (const uint32_t state = Load8(resource + 3); state == kWanted || state == kLoading)
            Call(ctx, base, resource_piece_let_go, store, handle);
        if (Load8(resource + 3) < kReady)
            return ctx.r3.u32;
        const uint32_t bits = Load8(resource + 2);
        if (old == 0 && (bits & kIsLoaded) == 0 && (bits & kMayMove) != 0)
            return ctx.r3.u32;  // it is being moved to another place just now
        const bool before = (Load32(Load32(Load32(user) + 20) + word) & bit) != 0;
        if (True(Call(ctx, base, record_flags_predicate, request)))
        {
            // Nobody may throw it away as long as it is used
            const uint32_t used = Load32(store + 52);
            Store32(used + word, Load32(used + word) | bit);
        }
        Call(ctx, base, resource_piece_get_address, request);
        Call(ctx, base, resource_piece_get_order, request);
        const uint64_t address = ctx.r3.u64;
        const uint32_t lists = Load32(user), has = Load32(lists + 20);
        Store32(has + word, Load32(has + word) | bit);
        Store64(Load32(lists + 16) + index * 8, address);
        if (!before)
            Store8(changed, 1);
        return ctx.r3.u32;
    }
    if (!True(Call(ctx, base, record_flags_predicate, request)))
        return ctx.r3.u32;
    const uint32_t lists = Load32(user), used = Load32(store + 52), has = Load32(lists + 20);
    const bool before = (Load32(has + word) & bit) != 0;
    Store32(used + word, Load32(used + word) & ~bit);
    Store32(has + word, Load32(has + word) & ~bit);
    Store64(Load32(lists + 16) + index * 8, ~uint64_t(0));
    if (before)
        Store8(changed, 1);
    return index * 8;  // a leftover: where its address stands
})

// May the game go to the next step now (end a round, load the next map), or does it have to wait for something? For example
// for another player, or for a box on the screen.
//   In:  r3 where the reason goes, or 0
//   Out: r3 = 1 if it has to go on; *r3 = the reason {1 to 5, 0 none}
// (name unconfirmed)
H3_REPLACE_INT(8208B4F8, game_end_should_start, {
    constexpr uint32_t kStepAt = 0x679F8;       // where the map's file says how far it is
    constexpr uint32_t kLifeCycle = life_cycle::kGlobals;  // {the network code runs, .., +8 the state}
    const uint32_t out = ctx.r3.u32, game = TlsSlot(ctx, kGame);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Only in a real game. With several players at one console each of them counts
    bool may = GameRuns(game) && Load32(game + 16) != 3;
    if (Load32(game + 16) == 1 && may)
        may = int32_t(Call(ctx, base, network_game_get_number)) > 1;
    if (!may)
        return 0;
    const uint32_t current = frame.Address(0);
    // Which step is the map at?
    const auto StepIs = [&](uint32_t one, uint32_t other) {
        if (!True(Call(ctx, base, active_session_find, current)))
            return false;
        const uint32_t step = Load32(Load32(current) + kStepAt);
        return step == one || step == other;
    };
    uint32_t reason = 0;
    if (StepIs(8, 10))
        reason = 3;
    else if (StepIs(9, 9))
        reason = 4;
    else if (True(Call(ctx, base, simulation_is_not_in_step)))
        reason = 1;
    else if (Load8(kLifeCycle) != 0 && (Load32(kLifeCycle + life_cycle::kState) == life_cycle::kEndGameWriteStats ||
                                          Load32(kLifeCycle + life_cycle::kState) == life_cycle::kEndMatchWriteStats))
        reason = 2;
    else if (!True(Call(ctx, base, simulation_is_active)))
        reason = 5;
    if (out != 0)
        Store32(out, reason);
    // When it is planned, a second later is the last moment
    int32_t last = kNever;
    if (Load8(game + 63528) == 0)
        Store32(kMenuState + 20, uint32_t(kNever));
    else
    {
        last = int32_t(Load32(kMenuState + 20));
        if (last == kNever)
        {
            const double ticks = Single(Float(TicksPerSecond(ctx)) + Real(kHalf));
            last = int32_t(ToWhole(ticks) + Now(ctx));
            Store32(kMenuState + 20, uint32_t(last));
        }
    }
    return int32_t(Now(ctx)) >= last || reason != 0 ? 1 : 0;
})

// The graphics chip needs a program (shader) that fits exactly to what is drawn and to how the points are stored. Those are
// made when they are needed, and kept: this looks for one, makes it if there is time, and draws with it.
//   In:  r4 a key of 64 bits: what the program is for; r5, r6 handed on; r7 the parts that are drawn (short numbers);
//        r8 how many (1 to 8); r9 all parts, 36 bytes each {.., +12 its shader}
//   Out: r3 = 1 if it was drawn
// (name unconfirmed)
H3_REPLACE_INT(82171508, shader_find_and_draw, {
    constexpr uint32_t kMadeNow = 0x47020, kWaiting = 0xF000, kUsedAgain = 0x47144, kUsers = 0x2F008;  // places in it
    constexpr uint32_t kStateBits = 0x03800000, kIsOld = 0x01000000, kIsMade = 0x01800000;
    const uint64_t key = ctx.r4.u64;
    const uint32_t first = ctx.r5.u32, part = ctx.r6.u32, parts = ctx.r7.u32, count = ctx.r8.u32, all = ctx.r9.u32;
    if (Load8(kSkipsHiddenParts) == 0 || int32_t(count) <= 0 || int32_t(count) > 8)
        return 0;
    GuestFrame frame(ctx, base, 96);
    const uint32_t slot = Call(ctx, base, resource_hash_find_slot, kShaderRecords, Whole{key}, count);
    if (slot == 0)
        return 0;
    const auto Shader = [&] { return Load32(all + uint32_t(Short(parts)) * 36 + 12); };
    // Only a few new ones each time, so that the picture doesn't stop
    const bool mayMake = int32_t(Load32(kShaderRecords + kMadeNow)) < 20 && int32_t(Load32(kShaderRecords + kWaiting)) < 3072;
    const uint32_t tag = TagData(Shader());
    if (const uint32_t program = Load32(slot); program != 0)
    {
        // There was one. If nobody works with it now, it can be made again for the new purpose
        const uint32_t bits = Load32(program + 12);
        if ((bits & kStateBits) == kIsOld &&
            !True(Call(ctx, base, resources_are_all_loaded, kShaderRecords + kUsers + Load16(program + 16) * 8,
                uint32_t(Load16(program + 18)))))
        {
            Store32(program + 12, (bits & ~kStateBits) | kIsMade);
            Store32(kShaderRecords + kUsedAgain, Load32(kShaderRecords + kUsedAgain) + 1);
        }
    }
    else if (mayMake)
        Call(ctx, base, record_table_append, kShaderRecords, slot, Whole{key}, count);
    const uint32_t program = Load32(slot);
    if (program == 0)
        return 0;
    // How far is it? 0: new, 2: ready, 3: the chip still has to be done with it
    const uint32_t state = Load32(program + 12) >> 23 & 7;
    if (state != 2)
    {
        if (state == 3)
        {
            if (Call(ctx, base, sub_825A3D80, Load32(program + 8)) != 0 || !mayMake)
                return 0;
        }
        else if (state != 0)
            return 0;
        if (!True(Call(ctx, base, shader_program_make, kShaderRecords, Load32(slot), tag, Shader(), first, part, parts, count)))
            return 0;
    }
    Call(ctx, base, material_draw_list, kShaderRecords, Load32(slot), Shader(), tag, part, count);
    return 1;
})

// Reads one point of a picture that is stored in blocks of 4 x 4 points (DXT5): color and how opaque it is.
//   In:  r3 the block, 16 bytes; r4 where the point goes: four bytes; r5, r6 which point: 0 to 3 each
//   Out: r4; r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821619C0, picture_block_read_point, {
    const uint32_t block = ctx.r3.u32, out = ctx.r4.u32, column = ctx.r5.u32, row = ctx.r6.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t steps = frame.Address(0), copy = frame.Address(16);
    Copy(copy, block, 16);
    // The first half is about opacity. Its bytes are stored in pairs the other way round
    for (uint32_t i = 0; i < 8; i += 2)
    {
        const uint32_t pair = Load16(copy + i);
        Store16(copy + i, pair << 8 | pair >> 8);
    }
    Call(ctx, base, dxt1_block_get_color, copy + 8, out, column, row, 0u);
    // Two values are given, and the others lie between them, in 7 or 5 equal steps
    const uint32_t a = Load8(copy), b = Load8(copy + 1);
    Store16(steps, a);
    Store16(steps + 2, b);
    if (a > b)
        for (uint32_t i = 1; i <= 6; ++i)
            Store16(steps + 2 + i * 2, (a * (7 - i) + b * i) / 7);
    else
    {
        for (uint32_t i = 1; i <= 4; ++i)
            Store16(steps + 2 + i * 2, (a * (5 - i) + b * i) / 5);
        // The last two are "invisible" and "solid"
        Store16(steps + 12, 0);
        Store16(steps + 14, 255);
    }
    // Each point has three bits that choose one of them: 24 bits for the upper two rows, 24 for the lower two
    const bool upper = int16_t(row) < 2;
    const uint32_t from = copy + (upper ? 2 : 5);
    const uint32_t bits = Load8(from) | uint32_t(Load8(from + 1)) << 8 | uint32_t(Load8(from + 2)) << 16;
    const uint32_t point = uint32_t(int16_t(row) - (upper ? 0 : 2)) * 4 + uint32_t(int16_t(column));
    Store8(out + 3, Load16(steps + (ShiftRight(bits, point * 3) & 7) * 2));
    return a > b ? (a + b * 6) / 7 : 0;  // a leftover, which nobody uses
})

// Something shall move a distance and stand still at its end, as fast as possible: works out for how long it becomes
// faster, moves evenly, and slows down.
//   In:  f1 the distance; f2 how fast it is now; f3 the highest speed, or 0; f4 by how much the speed can change each
//        second; r7 where the plan goes
//   Out: r7 {+0 nothing to do, +4 distance, +8 speed, +12 first change of speed, +16 for how long, +20 seconds of even
//        movement, +24 last change of speed, +28 for how long}; r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82323FD8, movement_plan, {
    constexpr uint32_t kFour = 0x8202A1A4;
    const uint32_t plan = ctx.r7.u32;
    const double distance = ctx.f1.f64, speed = ctx.f2.f64, highest = ctx.f3.f64, change = ctx.f4.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const double tiny = Real(kTiny), zero = Real(kZero), one = Real(kOne), half = Real(kHalf), two = Real(kTwo);
    StoreFloat(plan + 4, distance);
    StoreFloat(plan + 8, speed);
    const bool nothing = std::fabs(distance) < tiny && std::fabs(speed) < tiny;
    Store8(plan, nothing ? 1 : 0);
    if (nothing)
    {
        for (uint32_t at = 12; at <= 28; at += 4)
            StoreFloat(plan + at, zero);
        return ctx.r3.u32;
    }
    // How long it takes to stop from the speed it has now
    const double perChange = Single(one / change), toStop = Single(std::fabs(speed) * perChange);
    const bool forward = speed > zero;
    // Where it would stand if it did that. If that is too far already, plan it the other way round, with all signs changed
    if (Single(Single(Single(toStop * half) * speed) * half + distance) < zero)
    {
        Fractions(ctx, -distance, -speed, highest, change);
        Call(ctx, base, movement_plan, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, plan);
        const double minus = Real(kMinusOne);
        for (const uint32_t at : {4u, 8u, 12u, 24u})
            StoreFloat(plan + at, Single(Real(plan + at) * minus));
        return ctx.r3.u32;
    }
    const double far = Single(Single(speed * half) * toStop + distance);
    if (far < zero)
    {
        // It has to brake a bit harder than usual, all the way
        const double brake = Single(Single(speed * speed) / Single(distance * two));
        StoreFloat(plan + 12, zero);
        StoreFloat(plan + 16, zero);
        StoreFloat(plan + 24, brake);
        StoreFloat(plan + 28, -Single(speed / brake));
        StoreFloat(plan + 20, zero);
        return ctx.r3.u32;
    }
    // How long it can become faster, until it is time to slow down
    double longest;
    if (forward)
        longest = Single(std::sqrt(Single(perChange * far)));
    else
    {
        // The two answers of a quadratic equation: take the smaller one that isn't below 0
        const double minus = -change, b = Single(speed * two), a = Single(minus * two);
        const double inside = Single(b * b - Single(Single(minus * far) * Real(kFour)));
        const double root = Single(std::sqrt(inside));
        const double first = Single(Single(-b - root) / a), second = Single(Single(root - b) / a);
        if (!(first < zero) && (second < zero || first < second))
            longest = first;
        else
            longest = second < zero ? zero : second;
    }
    // No longer than until the highest speed
    double faster = longest;
    if (highest > zero)
    {
        double most = forward ? Single(perChange * highest) : Single(Single(speed + highest) * perChange);
        if (most < zero)
            most = zero;
        if (longest > most)
            faster = most;
    }
    const double slower = Single(faster + toStop);
    StoreFloat(plan + 24, change);
    StoreFloat(plan + 12, -change);
    StoreFloat(plan + 16, forward ? slower : faster);
    StoreFloat(plan + 28, forward ? faster : slower);
    double even = zero;
    if (faster < longest)
    {
        // What is left of the way is done at the highest speed
        const double left = Single(longest - faster), top = Single(-change * Real(plan + 16) + speed);
        const double way = Single(Single(left * top) * two - Single(Single(left * left) * change));
        even = Single(way / top);
    }
    StoreFloat(plan + 20, even);
    return ctx.r3.u32;
})

// Works out the eight corners of the box in which a light shines: the four near the lamp and the four far from it.
//   In:  r3 the light; r4 where the corners go: 8 x three floats, first the near ones
//   Out: r3 = 1 if the light has such a box
// (name unconfirmed)
H3_REPLACE_INT(82334ED0, light_box_get_corners, {
    constexpr uint32_t kLightSize = 228;
    const uint32_t out = ctx.r4.u32, light = TlsElement(ctx, tls::kLights, ctx.r3.u32, kLightSize) + 124;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 384);
    const uint32_t shape = frame.Address(32);  // {.., +20 how far, +28 side, .., +60 direction, +76 opening, +84, +88, +92}
    if (!True(Call(ctx, base, light_is_visible_from_view, ctx.r3.u32, shape)))
        return 0;
    const double length = Real(shape + 20), nearHeight = Real(shape + 88), nearWidth = Real(shape + 92);
    // It becomes wider with the distance
    const double farHeight = Single(Single(Real(shape + 76) * length) * Real(kTwo) + nearHeight);
    const double farWidth = Single(Real(shape + 84) * farHeight);
    const uint32_t direction = frame.Address(0);
    Copy(direction, shape + 60, 12);
    Call(ctx, base, vector3d_normalize, direction);
    const uint32_t nearCorners = frame.Address(208), farCorners = frame.Address(160);
    const double zero = Real(kZero), one = Real(kOne), minusOne = Real(kMinusOne), half = Real(kHalf);
    // In the order that goes around the rectangle: bit 0 is one side or the other, bit 1 below or above
    static constexpr uint32_t kOrder[] = {0, 1, 3, 2};
    for (uint32_t corner = 0; corner < 4; ++corner)
    {
        const double aside = Single(((kOrder[corner] & 1) != 0 ? one : minusOne) * half);
        const double above = Single(((kOrder[corner] & 2) != 0 ? one : minusOne) * half);
        const double nearAside = Single(aside * nearHeight), farAside = Single(aside * farHeight);
        const double nearAbove = Single(above * nearWidth), farAbove = Single(above * farWidth);
        for (uint32_t i = 0; i < 12; i += 4)
        {
            // From the lamp along the direction, then to the side, then up
            const double way = Real(direction + i), place = Real(light + i), side = Real(shape + 28 + i), up = Real(light + 52 + i);
            const double nearMiddle = Single(way * zero + place), farMiddle = Single(way * length + place);
            StoreFloat(nearCorners + corner * 12 + i, Single(nearAbove * up + Single(side * nearAside + nearMiddle)));
            StoreFloat(farCorners + corner * 12 + i, Single(up * farAbove + Single(farAside * side + farMiddle)));
        }
    }
    Call(ctx, base, memory_copy, out, nearCorners, 48u);
    Call(ctx, base, memory_copy, out + 48, farCorners, 48u);
    return 1;
})

// An AI character sees somebody use a machine or a thing (a device). If it cares about that, it will talk about it or go and
// look.
//   In:  r3 actor; r4 the thing; r5 bits about what happened: only with 8 it is of interest
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82514600, actor_consider_device_used, {
    constexpr uint32_t kDevices = 0x20;                // one bit for the type of object
    constexpr uint32_t kSecondsToWait = 0x82022DB8;
    constexpr uint32_t kUnits = 4099, kPlanSize = 88;
    const uint32_t handle = ctx.r3.u32, thing = ctx.r4.u32, what = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t behavior = Call(ctx, base, actor_get_perception_properties, handle);
    const uint32_t bits = behavior != 0 ? Load32(behavior) : 0;  // 2: never, 4: not again and again
    const bool again = (bits & 4) == 0;
    if ((bits & 2) != 0 || thing == kNone || (what & 8) == 0)
        return ctx.r3.u32;
    const uint32_t entry = ObjectEntry(ctx, thing);
    if ((ShiftBit(Load8(entry + 3)) & kDevices) == 0)
        return ctx.r3.u32;
    const uint32_t data = Load32(entry + 12), actor = Actor(ctx, handle);
    const double y = Single(Real(data + 88) - Real(actor + 860)), z = Single(Real(data + 92) - Real(actor + 864));
    const double x = Single(Real(data + 84) - Real(actor + 856));
    const double distance = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
    if ((Load32(TagData(Load32(data)) + 248) >> 14 & 1) != 0)
    {
        // For some things it has to go on for a while first
        if (!again)
            return ctx.r3.u32;
        if (Load32(actor + 1344) == kNone)
            Store32(actor + 1344, Now(ctx));
        const uint32_t now = Now(ctx);
        Store32(actor + 1348, now);
        const int32_t wait = ppc::Fctiwz(Single(Float(TicksPerSecond(ctx)) * Real(kSecondsToWait) + Real(kHalf)));
        if (int32_t(now - Load32(actor + 1344)) <= wait)
            return ctx.r3.u32;
    }
    // Is it more important than what it plans already?
    ctx.f1.f64 = distance;
    if (!True(Call(ctx, base, actor_look_request_wins, handle, thing, 0u, 2u)))
        return ctx.r3.u32;
    // Write the new plan {+0 its kind, +2 about whom, +8 the thing, +12 the other, +16, +20 how much it counts}
    const uint32_t plan = actor + 1220;
    Call(ctx, base, memory_fill, plan, 0u, kPlanSize);
    StoreFloat(plan + 20, Real(kOne));
    Store32(plan + 8, thing);
    Store32(plan + 16, kNone);
    Store16(plan, 2);
    Store16(plan + 2, 0);
    // Who used it?
    uint32_t user = kNone;
    if (const uint32_t last = Load32(data + 196); last != kNone)
    {
        const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, last, kNone);
        if (unit != 0 && (ShiftBit(uint32_t(Byte(unit + 154))) & kUnits) != 0)
        {
            user = last;
            if (Load32(actor + 20) != kNone && user == Load32(actor + 20))
                Store16(plan + 2, 2);  // itself
            else if (!True(Call(ctx, base, teams_are_enemies, uint32_t(Short(actor + 32)), Load32(unit + 376))))
                Store16(plan + 2, 1);  // a friend
        }
    }
    Store32(plan + 12, user);
    Call(ctx, base, actor_consider_diving, handle, thing);
    return ctx.r3.u32;
})
