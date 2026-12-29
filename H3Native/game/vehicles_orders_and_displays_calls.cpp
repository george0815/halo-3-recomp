// Larger functions from many places: sparks, trails and lights, the display inside of the helmet, the pauses of the game, orders
// and squads of the AI, letters on the screen, sound channels, vehicles that steer, and what a hit does to an object.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/variables_ai.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208B790, network_game_get_number);
H3_GAME_FUNCTION(8208B8A0, party_session_find);
H3_GAME_FUNCTION(8208F7E8, wanted_file_step);
H3_GAME_FUNCTION(82093358, level_of_eight_to_five);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209B148, game_acos);  // acos
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A8BF0, ai_iterator_next_marked);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B3C10, actor_update_prop_importance);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B50A0, actor_look_request_wins);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820B7B98, actor_command_script_is_busy);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D80B8, vehicle_is_doing_trick);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E4140, object_get_function_value);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F1138, real_drive_to_target);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F4290, point_get_ground_material);
H3_GAME_FUNCTION(820F76E0, effects_draw);
H3_GAME_FUNCTION(820F7D68, vector3d_perpendicular);
H3_GAME_FUNCTION(820F9610, game_log);  // log
H3_GAME_FUNCTION(820FA068, sound_choose_pitch_range);
H3_GAME_FUNCTION(820FA4F8, sound_permutation_pick_random);
H3_GAME_FUNCTION(820FA7E8, sound_channel_start);
H3_GAME_FUNCTION(820FA848, sound_release_permutation);
H3_GAME_FUNCTION(820FAA18, sound_data_request);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82106F78, effect_location_get_cluster);
H3_GAME_FUNCTION(82107118, impact_array_find);
H3_GAME_FUNCTION(821071C8, objects_collide_fully);
H3_GAME_FUNCTION(821105C0, light_get_shape);
H3_GAME_FUNCTION(82115740, place_get_nearest_camera_distance);
H3_GAME_FUNCTION(82116310, hit_notes_make_effects);
H3_GAME_FUNCTION(82116680, screen_effects_update);
H3_GAME_FUNCTION(821169F0, periodic_function_evaluate);
H3_GAME_FUNCTION(8211A438, game_tan);  // tan
H3_GAME_FUNCTION(82122330, biped_foot_touches_ground);
H3_GAME_FUNCTION(82129A18, sound_is_xma);
H3_GAME_FUNCTION(8212C528, matrix4x3_from_axis_angle);
H3_GAME_FUNCTION(82130598, unit_get_first_other_weapon);
H3_GAME_FUNCTION(82137AA8, recording_use_ended);
H3_GAME_FUNCTION(8213AF18, voice_pass_on_value);
H3_GAME_FUNCTION(8213B140, sound_stop);
H3_GAME_FUNCTION(8213B1A8, sound_end);
H3_GAME_FUNCTION(8213B410, sound_find_similar_channels);
H3_GAME_FUNCTION(8213B968, sound_find_channel_to_steal);
H3_GAME_FUNCTION(82140778, screen_get_split);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(82143BB0, particle_emitter_set_start);
H3_GAME_FUNCTION(82143DF0, effect_property_get);
H3_GAME_FUNCTION(821440C8, particle_make);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214CEC0, vertex_buffer_use);
H3_GAME_FUNCTION(8214D118, device_choose_vertex_shader);
H3_GAME_FUNCTION(8214D4B8, device_choose_pixel_shader);
H3_GAME_FUNCTION(8214E7F0, vertex_shader_set_rows);
H3_GAME_FUNCTION(8214E9B8, draw_shapes);
H3_GAME_FUNCTION(82153D28, render_state_push);
H3_GAME_FUNCTION(82156D30, visible_shape_test_ball);
H3_GAME_FUNCTION(8215A168, object_collect_for_drawing);
H3_GAME_FUNCTION(8215A430, view_object_is_own);
H3_GAME_FUNCTION(8215A4E0, object_prepare_drawing);
H3_GAME_FUNCTION(8215B0E8, object_move_bones_for_drawing);
H3_GAME_FUNCTION(821634D0, see_through_list_add);
H3_GAME_FUNCTION(821638F8, draw_list_add_collected_objects);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167CC8, texture_set_edge_mode);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(8216D1C0, renderer_draws_in_pieces);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216DF18, device_draw_whole_picture);
H3_GAME_FUNCTION(8216EC10, picture_clear);
H3_GAME_FUNCTION(821706B0, draw_entry_clear);
H3_GAME_FUNCTION(82172E70, render_state_pop);
H3_GAME_FUNCTION(82175948, shader_set_known_value);
H3_GAME_FUNCTION(82176110, parts_draw_transparent);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(82179480, device_set_bones);
H3_GAME_FUNCTION(8217BF18, lighting_targets_begin);
H3_GAME_FUNCTION(8217C6B0, projected_light_describe);
H3_GAME_FUNCTION(8217F810, see_through_things_draw);
H3_GAME_FUNCTION(8217F900, surface_is_used);
H3_GAME_FUNCTION(8217FE30, draw_list_sort);
H3_GAME_FUNCTION(82180980, particle_system_draw);
H3_GAME_FUNCTION(821837B0, texture_cache_find);
H3_GAME_FUNCTION(82183938, visibility_question_ask);
H3_GAME_FUNCTION(82185928, texture_choose_surface_or_plain);
H3_GAME_FUNCTION(821859B8, picture_draw_part_on_all);
H3_GAME_FUNCTION(82185FF0, bitmap_reference_get_image_texture);
H3_GAME_FUNCTION(82186C08, vector_curve_evaluate);
H3_GAME_FUNCTION(82186E58, key_curve_evaluate_pair);
H3_GAME_FUNCTION(82187098, key_curve_evaluate);
H3_GAME_FUNCTION(821872A8, point_curve_evaluate);
H3_GAME_FUNCTION(821874C8, color_curve_evaluate);
H3_GAME_FUNCTION(8218F2D8, device_begin_pieces_setting);
H3_GAME_FUNCTION(8218F778, device_update_pieces);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(82196118, device_set_mixing);
H3_GAME_FUNCTION(821A76D8, sound_channel_reset);
H3_GAME_FUNCTION(821A7CB8, sound_codecs_match);
H3_GAME_FUNCTION(821B8B08, game_has_several_players);
H3_GAME_FUNCTION(821B9E60, value_list_append);
H3_GAME_FUNCTION(821D1AB0, map_variant_remove_object);
H3_GAME_FUNCTION(821D6FE8, game_time_set_paused);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821EC898, matrix4x3_from_vector_to_vector);
H3_GAME_FUNCTION(821F16F8, font_cache_find_letter);
H3_GAME_FUNCTION(821F1780, font_letter_keep);
H3_GAME_FUNCTION(821F1CB0, font_file_find_letter);
H3_GAME_FUNCTION(821F9590, sound_record_value_get);
H3_GAME_FUNCTION(821F9618, sound_permutation_played);
H3_GAME_FUNCTION(821F96C8, sound_permutation_get_nondeterministic_value);
H3_GAME_FUNCTION(822012B8, cameras_begin_level);
H3_GAME_FUNCTION(82238D10, effect_step);
H3_GAME_FUNCTION(82239048, effect_update_attached);
H3_GAME_FUNCTION(82239350, effect_hidden_update);
H3_GAME_FUNCTION(8223E4B8, damage_response_start_for_users);
H3_GAME_FUNCTION(82243388, game_safe_to_save);
H3_GAME_FUNCTION(822481A0, impact_begin);
H3_GAME_FUNCTION(82255B00, decal_make_room);
H3_GAME_FUNCTION(822747B0, map_may_hold_one_more);
H3_GAME_FUNCTION(82274938, clean_up_replace_oldest);
H3_GAME_FUNCTION(82274BC8, map_item_get_abandonment_time);
H3_GAME_FUNCTION(82298858, color_interpolate);
H3_GAME_FUNCTION(822B42B0, effect_inputs_refresh);
H3_GAME_FUNCTION(822B4450, effect_inputs_source_set);
H3_GAME_FUNCTION(82313C18, model_bone_make_rows);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(82325BA8, object_react_to_hit);
H3_GAME_FUNCTION(82328908, unit_give_weapon);
H3_GAME_FUNCTION(82334800, light_update_bounding_sphere);
H3_GAME_FUNCTION(8233E1A0, damage_list_apply);
H3_GAME_FUNCTION(8235DE30, object_begin_waiting_time);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823C6A10, user_record_refresh);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(82400C70, user_report_get_state);
H3_GAME_FUNCTION(82449068, distortion_clear);
H3_GAME_FUNCTION(824613F0, decal_delete);
H3_GAME_FUNCTION(82462B20, particle_emitter_set_constants);
H3_GAME_FUNCTION(82462C68, trail_set_shader_numbers_behind);
H3_GAME_FUNCTION(8247AA30, hint_show_checkpoint);
H3_GAME_FUNCTION(8249CEC8, visor_part_prepare);
H3_GAME_FUNCTION(8249ED78, visor_piece_draw);
H3_GAME_FUNCTION(8249F1B8, chud_draw_state_initialize);
H3_GAME_FUNCTION(8249F2B0, chud_place_update_light_and_sounds);
H3_GAME_FUNCTION(8249FBE0, shaking_values_update);
H3_GAME_FUNCTION(824FBDF0, hs_thread_wait_clear);
H3_GAME_FUNCTION(824FBE40, actor_end_command_script);
H3_GAME_FUNCTION(8250CE58, reference_frame_vector_to_local);
H3_GAME_FUNCTION(82510F20, squad_list_remove);
H3_GAME_FUNCTION(82510F88, squad_begin_task);
H3_GAME_FUNCTION(82514898, actor_consider_diving);
H3_GAME_FUNCTION(82516748, actor_get_jump_speed);
H3_GAME_FUNCTION(8255C938, avoidance_push_add);
H3_GAME_FUNCTION(82562D28, object_get_first_marked_entry);
H3_GAME_FUNCTION(82569028, path_is_free);
H3_GAME_FUNCTION(8256A6B8, firing_point_direction_get);
H3_GAME_FUNCTION(82577F38, value_step_toward_target);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A3DF0, D3DDevice_BlockUntilIdle);
H3_GAME_FUNCTION(825A42F8, D3DArrayTexture_GetArraySize);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
PPC_EXTERN_FUNC(sub_825F20D0);
PPC_EXTERN_FUNC(sub_825F2208);
PPC_EXTERN_FUNC(sub_825F2320);

namespace
{
    namespace entry_points = h3::native::entry_points;  // ways of drawing
    namespace shaders = h3::native::shaders;  // the game's own shaders
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    namespace vertex_types = h3::native::vertex_types;  // what is known about each corner
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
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
    constexpr uint32_t kPropSize = 60, kBodySize = 144;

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

    // The current tick
    uint32_t Now(const PPCContext& ctx) { return Load32(TlsSlot(ctx, kGameTime) + 12); }
    // How many ticks a second has
    int32_t TicksPerSecond(const PPCContext& ctx) { return Short(TlsSlot(ctx, kGameTime) + 4); }
    // How many seconds a tick takes
    double SecondsPerTick(const PPCContext& ctx) { return Real(TlsSlot(ctx, kGameTime) + 8); }

    // The body that the physics moves for an object
    uint32_t Body(uint32_t handle) { return Element(Load32(kPhysicsBodies), handle, kBodySize); }

    // Keeps a number between two others. What isn't a number (NaN) becomes the lower one, as in the original
    double Between(double value, double low, double high)
    {
        if (!(value > low))
            return low;
        return value < high ? value : high;
    }
}

// Is this handle still valid? Gives its entry in the table, or 0. The upper half of a handle is a number that changes each time an
// entry is used again, so that an old handle doesn't find somebody else's data.
namespace
{
    uint32_t ValidEntry(uint32_t table, uint32_t handle)
    {
        const uint32_t index = handle & 0xFFFF;
        if (handle == kNone || int32_t(index) >= int32_t(Load32(table + 56)))
            return 0;
        const uint32_t entry = Load32(table + 68) + Load32(table + 36) * index;
        const int32_t salt = Short(entry);
        return salt != 0 && salt == int32_t(handle) >> 16 ? entry : 0;
    }

    // Writes numbers for the small programs on the graphics chip (shaders), four at a time, and notes that they have changed.
    //   first: which place among the device's bytes; changedAt, changedBit: where and which bit says that they are new
    void StoreShaderRow(uint32_t first, uint32_t from, uint32_t changedAt, int changedBit)
    {
        const uint32_t device = Load32(kDevice);
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(device + first + i, Real(from + i));
        Store64(device + changedAt, Load64(device + changedAt) | uint64_t(1) << changedBit);
    }

    using namespace h3::native::cseries::vectors;

}

// Has the graphics chip move the points of one contrail: first sets everything that they share, then sends group after group. Groups that are too old
// are given back.
//   In:  r3 the emitter {.., +4 what it belongs to, +8 its first group, +12 how many particles, +14 bits}; r5 what the numbers of
//        its particles come from; f1 the time since the last picture; on the stack, three more numbers for the shader
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82461A08, contrail_update_on_chip, {
    constexpr uint32_t kScreenNumbers = 0x827BF860;  // where the address of four numbers for the shader is
    constexpr uint32_t kFromPlace = 0x800, kFromSystem = 0x600;  // which inputs come from there
    const uint32_t emitter = ctx.r3.u32, inputs = ctx.r5.u32, fromCaller = ctx.r1.u32 + 28;
    const double time = ctx.f1.f64;
    StoreFloat(fromCaller, time);
    if (Load32(emitter + 8) == kNone)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Two rows of numbers for the shader: the time with what the caller gave, and four that are the same for everything
    const uint32_t system = TlsElement(ctx, tls::kContrailsSecond, Load32(emitter + 4), 76);
    StoreShaderRow(2448, fromCaller, 0, 55);
    StoreShaderRow(2432, Load32(kScreenNumbers), 0, 55);
    // The numbers of the particles depend on the effect, the place and the system. Refresh those that have changed
    const auto Place = [&] { return TlsElement(ctx, tls::kContrails, Load32(system + 20), 96); };
    Call(ctx, base, effect_inputs_source_set, inputs, TlsElement(ctx, tls::kContrailSystems, Load32(Place() + 8), 48));
    if (const uint32_t place = Place(); place != Load32(inputs + 4))
    {
        Store32(inputs + 4, place);
        Store32(inputs + 80, Load32(inputs + 80) & ~kFromPlace);
        Call(ctx, base, effect_inputs_refresh, inputs, kFromPlace);
    }
    if (system != Load32(inputs + 8))
    {
        Store32(inputs + 8, system);
        Store32(inputs + 80, Load32(inputs + 80) & ~kFromSystem);
        Call(ctx, base, effect_inputs_refresh, inputs, kFromSystem);
    }
    Call(ctx, base, particle_emitter_set_constants, emitter, kTrailConstants);
    Call(ctx, base, trail_set_shader_numbers_behind, emitter, kTrailConstants, inputs);
    // Now the groups, each of which knows the next one
    uint32_t group = Load32(emitter + 8);
    const double zero = Real(kZero);
    while (const uint32_t entry = ValidEntry(TlsSlot(ctx, tls::kContrailGpuRows), group))
    {
        const double left = Single(Real(entry + 16) - time);  // how long it still lives
        StoreFloat(entry + 16, left);
        const uint32_t count = Load8(entry + 14);
        uint32_t next;
        if (left < zero)
        {
            // Too old: take it out of the emitter and give it back
            Store16(emitter + 12, Load16(emitter + 12) - count);
            if (group == Load32(emitter + 8))
            {
                Store32(emitter + 8, Load32(entry + 8));
                Store16(emitter + 14, Load16(emitter + 14) & ~1u);
            }
            next = Load32(entry + 8);
            Call(ctx, base, decal_delete, group, 0u);
        }
        else
        {
            if (count != 0)
            {
                Call(ctx, base, draw_shapes, 0u, uint32_t(Load16(entry + 12)) << 4, count);
                if (Load8(kTrailsSendAtOnce) != 0)
                    Call(ctx, base, D3DDevice_BlockUntilIdle, Load32(kDevice));
            }
            next = Load32(entry + 8);
        }
        group = next;
    }
    return group;
})

// Prepares the graphics chip for drawing one part of the display inside of the visor: its two small programs and nine rows of
// numbers.
//   In:  r3 the part {the tags of the two programs, +8 eight rows of numbers, +136 one more}; r4 whether it is drawn in the other
//        way
//   Out: r3 = 1 if there is something to see of it
// (name unconfirmed)
H3_REPLACE_INT(8249CEC8, visor_part_prepare, {
        constexpr uint32_t kOwnNumbers = 6400;   // where its rows are in the device
    const uint32_t part = ctx.r3.u32, isFancy = (ctx.r4.u32 & 0xFF) != 0 ? 1 : 0;  // the kind of its corners
    if (Load32(part + 4) == kNone || Load32(part) == kNone)
        return 0;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, device_choose_vertex_shader, TagData(Load32(part)), isFancy ? vertex_types::kChudFancy : vertex_types::kChudSimple, 0u,
        entry_points::kDefault);
    Call(ctx, base, device_choose_pixel_shader, TagData(Load32(part + 4)), entry_points::kDefault);
    StoreShaderRow(2432, part + 136, 0, 55);
    // The chip gets its numbers in groups of four rows, and each group has its own "changed" bit
    for (uint32_t row = 0; row < 8; ++row)
        StoreShaderRow(kOwnNumbers + row * 16, part + 8 + row * 16, 8, row < 4 ? 57 : 56);
    return Real(part + 132) > Real(kZero) ? 1 : 0;  // the last number is how much can be seen of it
})

// Works out where all bones of an object are, as the graphics chip needs them for one of its models, and which of them each region
// (a part of the model that can look different, such as a helmet) uses.
//   In:  r3 the object, or -1; r4 the model's tag; r5 the bones as matrices, 52 bytes each; r6 which look each region has, one byte
//        each (255 = none); r8 whether r5 fits to this model already; r10 where the result goes {how many bones, +2 how many
//        regions, +4 four bytes for each region: how many bones come before, and how many it has; +68 the bones, 48 bytes each}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8215AE48, model_bones_for_drawing, {
    constexpr uint32_t kBoneSize = 48, kUsesOneBone = 4;
    const uint32_t object = ctx.r3.u32, tag = ctx.r4.u32, looks = ctx.r6.u32, out = ctx.r10.u32;
    const bool fits = (ctx.r8.u32 & 0xFF) != 0;
    uint32_t matrices = ctx.r5.u32;
    GuestFrame frame(ctx, base, 12352);
    const uint32_t model = TagData(tag);
    if (!fits && object != kNone)
    {
        // The matrices belong to the object's own model. For another one (first person arms, ..) they have to be made to fit
        const auto IsOwnModel = [&] {
            if (tag == kNone)
                return false;
            const uint32_t description = Load32(TagData(Load32(Data(ctx, object))) + 64);
            if (description == kNone)
                return false;
            const uint32_t own = Load32(TagData(description) + 96);
            return own != kNone && own == tag;
        };
        if (!IsOwnModel())
            matrices = Call(ctx, base, object_move_bones_for_drawing, object, tag, looks, matrices);
    }
    // All bones first. If the model uses only one, they go to a temporary place
    const bool oneBone = (Load16(model + 4) & kUsesOneBone) != 0;
    const uint32_t bones = oneBone ? frame.Address(0) : out + 68;
    Store16(out + 2, Load32(model + 12));
    const uint32_t nodes = Load32(model + 52);
    uint32_t left = matrices;
    for (int32_t i = 0; i < int32_t(Load32(model + 48)); ++i)
    {
        Call(ctx, base, model_bone_make_rows, matrices + uint32_t(i) * 52, nodes + uint32_t(i) * 96 + 40, bones + uint32_t(i) * kBoneSize);
        left = matrices + uint32_t(i + 1) * 52;
    }
    uint32_t count = Load32(model + 48);
    if (oneBone)
    {
        left = Call(ctx, base, memory_copy, out + 68, bones, kBoneSize);
        count = 1;
    }
    Store16(out, count);
    // Then the regions
    for (int32_t region = 0; region < int32_t(Load32(model + 12)); ++region)
    {
        const uint32_t to = out + 4 + uint32_t(region) * 4, look = Load8(looks + uint32_t(region));
        if (look == 255)
        {
            Store16(to, 0);
            Store16(to + 2, 0);
        }
        else if (int32_t(Load32(model + 176)) > 0)
        {
            // The model has a list of bones for each look: copy them behind the others, one after the other
            const uint32_t list = Load32(model + 180) + look * 12, which = Load32(list + 4);  // {how many, which}
            Store16(to, count);
            Store16(to + 2, Load32(list));
            for (int32_t i = 0; i < int32_t(Load32(list)); ++i)
                left = Call(ctx, base, memory_copy, out + 68 + count++ * kBoneSize,
                            bones + uint32_t(Load8(which + uint32_t(i))) * kBoneSize, kBoneSize);
        }
        else
        {
            // It hangs on one bone, or it uses all of them
            const uint32_t bone = Load8(Load32(model + 108) + look * 76 + 45);
            Store16(to, bone != 255 ? bone : 0);
            Store16(to + 2, bone != 255 ? 1 : Load32(model + 48));
        }
    }
    return left;
})

// Goes on with the next part of a sound: picks one of its recordings and starts it on the sound's channel. If all channels are in
// use, the least important sound has to give up its own.
//   In:  r3 {.., +4 the tag with the sound's parts}; r4 {.., +12 the part that it plays now, +13 the next one}; r5 the sound; r6 is
//        handed on
//   Out: r3 = 1 if the sound itself is over
// (name unconfirmed)
H3_REPLACE_INT(821F92F0, sound_play_next_part, {
    constexpr uint32_t kPartOffsets = 0x8203616C;  // where each kind of part is described in an entry of the tag
    constexpr uint32_t kIsOver = 16, kTooManyOfAll = 5, kTooManyOfThis = 6;  // why a sound ends
    const uint32_t source = ctx.r3.u32, state = ctx.r4.u32, sound = ctx.r5.u32, handedOn = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t tag = TagData(Load32(source + 4)), data = Element(Load32(kPlayedSounds), sound, 192), own = data + 100;
    const uint32_t entry = Load32(tag + 44) + uint32_t(Byte(own + 4)) * 144;
    const auto Part = [&](uint32_t at) { return Load32(entry + Load32(kPartOffsets + uint32_t(Byte(at)) * 4) + 12); };
    // Both parts have to be stored in the same way, because the channel stays the same
    const uint32_t next = Part(state + 13);
    if (!True(Call(ctx, base, sound_is_xma, next)) || !True(Call(ctx, base, sound_codecs_match, Part(state + 12), next)))
    {
        Call(ctx, base, sound_stop, sound, kIsOver);
        return 1;
    }
    const uint32_t nextTag = TagData(next), heard = frame.Address(0);
    Store16(data + 4, Load16(data + 4) | 8);
    // Which pitch, which of its recordings, and note that it was played, so that the others have their turn too
    Fractions(ctx, Real(data + 152));
    const uint32_t range = Call(ctx, base, sound_choose_pitch_range, nextTag, 0u, uint32_t(Byte(data + 164)));
    Store32(heard, Call(ctx, base, sound_record_value_get, nextTag, tag, source, uint32_t(Byte(own + 4)), range, 1u));
    const uint32_t chance = Call(ctx, base, sound_permutation_get_nondeterministic_value, nextTag, tag, uint32_t(int16_t(range)));
    const uint32_t recording =
        Call(ctx, base, sound_permutation_pick_random, nextTag, range, uint32_t(int16_t(chance)), heard, handedOn, 0u, 0u);
    Call(ctx, base, sound_permutation_played, nextTag, tag, source, uint32_t(Byte(own + 4)), range, recording, Load32(heard));
    Call(ctx, base, sound_channel_start, sound, next, range, recording, 0u);
    bool over = false;
    if (Load16(data + 176) != 0xFFFF)
    {
        // It has a channel. Are there too many sounds now? {how many like this one, +2 their channels, +34 the limit; +38, +40 and
        // +72 the same for all}
        const uint32_t numbers = frame.Address(16);
        Call(ctx, base, sound_find_similar_channels, numbers, sound);
        uint32_t reason = 0, list = 0, count = 0;
        if (Short(numbers + 38) >= Short(numbers + 72))
        {
            reason = kTooManyOfAll;
            list = numbers + 40;
            count = Load16(numbers + 38);
        }
        else if (Short(numbers) >= Short(numbers + 34))
        {
            reason = kTooManyOfThis;
            list = numbers + 2;
            count = Load16(numbers);
        }
        if (int16_t(count) > 0)
        {
            // Which one is least important? Perhaps it is this one
            const int32_t channel = int16_t(Call(ctx, base, sound_find_channel_to_steal, sound, list, count));
            const uint32_t loser = channel == -1 ? sound : Load32(Load32(kSoundChannels) + uint32_t(channel) * 36);
            if (loser != kNone)
            {
                Call(ctx, base, sound_stop, loser, reason);
                over = loser == sound;
            }
        }
    }
    Store8(state + 12, Load8(state + 13));
    return over ? 1 : 0;
})

// Draws all ripples on the water into the picture "aux_water_interaction_height": how high the water is at each place. Each ripple
// is a small square, and the graphics chip makes all of them itself from its list.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244B7C0, water_ripples_apply, {
    constexpr uint32_t kFourNumbers = 0x8202549C;  // numbers for the shader that never change
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // Set up how the chip draws: always, all colors, into the picture of the heights
    DrawCloser(ctx, base);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    const auto SetDepthOnly = [&](uint32_t on) {
        if (Load32(kBlendWay) != on)
        {
            Store32(kBlendWay, on);
            Call(ctx, base, device_set_mixing, Load32(kDevice), on);
        }
    };
    SetDepthOnly(1);
    Call(ctx, base, depth_target_choose, surfaces::kNone);
    Call(ctx, base, render_target_choose, 0u, surfaces::kAuxWaterInteractionHeight);
    Call(ctx, base, render_target_choose, 1u, surfaces::kNone);
    Fractions(ctx, Real(kOne));
    Call(ctx, base, picture_clear, 15u, 0u);
    Call(ctx, base, vertex_buffer_use, kRippleCorners);
    Call(ctx, base, device_choose_own_shader, shaders::kWaterRipple, vertex_types::kRipple, 0u, entry_points::kAlbedo);
    // Numbers for the shader
    Call(ctx, base, vertex_shader_set_rows, 131u, 1u, Load32(kViewNow) + 4);
    Call(ctx, base, vertex_shader_set_rows, 133u, 1u, kFourNumbers);
    Call(ctx, base, vertex_shader_set_rows, 134u, 1u, kRippleCorners + 8);
    // The shapes of ripples: picture 11 of those that every map has
    const uint32_t picture = frame.Address(4), chosen = frame.Address(8), size = frame.Address(16);
    const uint32_t tag = Load32(Load32(kGameGlobalsTag) + 1272);
    Call(ctx, base, bitmap_reference_get_image_texture, picture, tag != kNone ? TagData(tag) : 0u, 11u);
    const uint32_t texture = Load32(picture);
    Store32(chosen, texture);
    Call(ctx, base, device_choose_texture, 0u, chosen);
    Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
    Call(ctx, base, texture_set_edge_mode, 0u, 2u);
    // The shader has to know how many pictures lie behind each other in this one. Without one the original asks with 0 and sends
    // that answer just the same.
    // It also leaves the whole number behind the one with a fraction
    const uint32_t layers = Call(ctx, base, D3DArrayTexture_GetArraySize, texture != kNone ? texture : 0u);
    Store64(size, layers);
    StoreFloat(size, Float(layers));
    Call(ctx, base, vertex_shader_set_rows, 132u, 1u, size);
    Call(ctx, base, draw_shapes, 6u, 0u, 8192u);  // draw them all
    SetDepthOnly(0);
    Call(ctx, base, surface_copy_to_memory, surfaces::kAuxWaterInteractionHeight, surfaces::kNone, 0u, 0u, 0u);
    return ctx.r3.u32;
})

// Keeps a direction inside of what an object allows: it may only turn a part of itself (a turret, ..) so far to the sides and up
// and down.
//   In:  r3 the object; r4 the direction, which is changed; r5 which of its two pairs of limits
//   Out: r3 = 1 if the direction had to be changed
// (name unconfirmed)
H3_REPLACE_INT(820C17E8, object_limit_direction, {
    const uint32_t object = ctx.r3.u32, direction = ctx.r4.u32;
    const bool second = (ctx.r5.u32 & 0xFF) != 0;
    const uint32_t data = Data(ctx, object), aiming = data + uint32_t(Short(data + 1018));
    // {bits, .., +8 the least and the most to the side, up and down; +24 the same for the other pair}
    if ((Load16(aiming) >> (second ? 7 : 5) & 1) == 0)
        return 0;  // it has no limits
    const uint32_t limits = aiming + (second ? 24 : 8);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t up = frame.Address(0), ahead = frame.Address(16), turned = frame.Address(32), matrix = frame.Address(48);
    Call(ctx, base, object_get_orientation, object, ahead, up);
    if (second)
    {
        // This pair counts from another direction than where the object looks. Make a new "up" that stands on it
        Copy(ahead, data + 424, 12);
        Call(ctx, base, vector3d_normalize, ahead);
        const Vector front = ReadVector(ahead);
        WriteVector(turned, Cross(ReadVector(up), front));
        Call(ctx, base, vector3d_normalize, turned);
        WriteVector(up, Cross(front, ReadVector(turned)));
        Call(ctx, base, vector3d_normalize, up);
        if (ctx.f1.f64 == Real(kZero))
        {
            // It has no length, because both were the same: take any that fits
            Call(ctx, base, vector3d_perpendicular, ahead, up);
            Call(ctx, base, vector3d_normalize, up);
        }
    }
    // As seen from the object: {size, three directions, place}
    Call(ctx, base, matrix4x3_from_forward_and_up, matrix, ahead, up);
    Copy(matrix + 40, kZeroVector, 12);
    Call(ctx, base, vector3d_normalize, matrix + 16);
    const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t row = matrix + 4 + i * 12;
        StoreFloat(turned + i * 4, Single(Real(row) * x + Single(Real(row + 8) * z + Single(Real(row + 4) * y))));
    }
    const uint32_t angles = up;  // {to the side, up and down}; the place is used again
    Call(ctx, base, vector3d_to_angles, angles, turned);
    bool changed = false;
    for (uint32_t i = 0; i < 2; ++i)
    {
        const double angle = Real(angles + i * 4), least = Real(limits + i * 8), most = Real(limits + i * 8 + 4);
        if (angle < least || angle > most)
        {
            StoreFloat(angles + i * 4, angle < least ? least : most);
            changed = true;
        }
    }
    if (!changed)
        return 0;
    // Back to the world's way
    Call(ctx, base, vector3d_from_angles, turned, angles);
    const Vector now = ReadVector(turned);
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t column = matrix + 4 + i * 4;
        StoreFloat(direction + i * 4,
                   Single(Real(column) * now.x + Single(now.z * Real(column + 24) + Single(now.y * Real(column + 12)))));
    }
    return 1;
})

// Lets one emitter of a particle system (smoke behind a rocket, ..) make new particles for the time that has passed: works out how many, and spreads
// them evenly over the way since the last time.
//   In:  r3 the emitter {.., +16 its newest particles, +20 its place, +24 which part of the tag, .., +88 how many are due};
//        r5 what its numbers come from; f1 how much time has passed
//   Out: r3 = how many it has made
// (name unconfirmed)
H3_REPLACE_INT(82143780, particle_emitter_make_particles, {
    constexpr uint32_t kOneExactly = 0x82000C88;
    const uint32_t emitter = ctx.r3.u32, inputs = ctx.r5.u32;
    const double time = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t from = frame.Address(16);
    const uint32_t place = TlsElement(ctx, tls::kParticleLocations, Load32(emitter + 20), 96);
    const uint32_t system = TlsElement(ctx, tls::kParticleSystems, Load32(place + 20), 88);
    // Down through the effect's tag: which event, which part of it, which emitter
    const uint32_t event = Load32(TagData(Load32(system + 12)) + 48) + uint32_t(Load8(system + 16)) * 68;
    const uint32_t part = Load32(event + 60) + uint32_t(Load16(system + 10)) * 92;
    const uint32_t settings = Load32(part + 80) + Load32(emitter + 24) * 752;
    // There are only whole particles. What was left over the last time counts now
    const auto due = emitter + 88;
    Store32(frame.Address(0), 0);
    Fractions(ctx, Real(due), std::bit_cast<double>(Load64(kOneExactly)));
    Call(ctx, base, game_fmod);
    StoreFloat(due, Single(ctx.f1.f64));
    const bool goesOn = (Load16(emitter + 4) >> 2 & 1) != 0;
    Copy(from, emitter + 132, 12);
    Call(ctx, base, particle_emitter_set_start, emitter, settings, system, inputs);
    const double moved = ctx.f1.f64;
    const uint32_t bits = Load16(system + 8);
    if ((bits >> 1 & 1) == 0 || !goesOn)
        Copy(from, emitter + 132, 12);  // it begins here, so there is no way behind it
    const double zero = Real(kZero), one = Real(kOne);
    if ((bits >> 4 & 1) != 0)
    {
        const auto Number = [&](uint32_t which) {
            Call(ctx, base, effect_property_get, settings + which, inputs);
            return ctx.f1.f64;
        };
        // Some at once when it begins, and then so many each second
        if ((Load32(place + 4) >> 4 & 1) == 0)
        {
            const double atOnce = Number(232);
            const double all = Single(atOnce + Real(due));
            StoreFloat(emitter + 80, atOnce);
            StoreFloat(due, all);
        }
        const double eachSecond = Number(296);
        StoreFloat(emitter + 76, eachSecond);
        StoreFloat(due, Single(eachSecond * time + Real(due)));
        // But not more than it may have
        const double most = Number(264);
        StoreFloat(emitter + 84, most);
        if (most > zero)
        {
            const double room = Single(most - Float(Load16(TlsElement(ctx, tls::kParticleGpu, Load32(emitter + 16), 24) + 20)));
            const double now = Real(due);
            StoreFloat(due, now > room ? room : now);
        }
    }
    const double particles = Real(due);
    if (particles < one)
        return 0;
    const double step = Single(one / particles);
    Fractions(ctx, particles);
    Call(ctx, base, game_floor);
    const int32_t count = ppc::Fctiwz(Single(ctx.f1.f64));
    double at = zero;  // 0 is the beginning of the way, 1 its end
    for (int32_t i = 0; i < count; ++i)
    {
        Fractions(ctx, at, time, moved);
        Call(ctx, base, particle_make, emitter, inputs, system, settings, from);
        at = Single(step + at);
    }
    return uint32_t(count);
})

// Fills in how a view looks into the world: how wide it is to the sides and up and down, where the middle of the screen is, and the
// four edges of what can be seen.
//   In:  r3 the view, 112 bytes {four edges, 16 bytes each; +64 and +68 how wide; +72 and +76 the middle; +80 and +84 half the size;
//        +88 and +92 the angles; +96 how far the picture is moved up; +100 to +108 the same as parts}
//   Out: r3 = the view
// (name unconfirmed)
H3_REPLACE_INT(82167268, view_set_shape, {
    constexpr uint32_t kUsualAngle = 0x82000B64, kUsualHeight = 0x82026484;
    constexpr uint32_t kFirstPart = 0x82000D00, kSecondPart = 0x82000D08, kOneExactly = 0x82000C88;
    const uint32_t view = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, memory_fill, view, 0u, 112u);
    const double half = Real(kHalf), one = Real(kOne);
    const auto Exact = [](uint32_t at) { return std::bit_cast<double>(Load64(at)); };
    StoreFloat(view + 88, Real(kUsualAngle));
    StoreFloat(view + 92, Real(kUsualHeight));
    StoreFloat(view + 96, half);
    if (const uint32_t own = Load32(kDisplayNow + 144); own != 0)
    {
        // Another shape is wanted. The zoom goes from the usual numbers (0) to these (1)
        const double zoom = Real(kDisplayNow + 164), rest = Exact(kOneExactly) - zoom;
        StoreFloat(view + 88, Single(rest * Exact(kFirstPart) + Single(Real(own + 4) * zoom)));
        StoreFloat(view + 92, Real(Load32(kDisplayNow + 144) + 8));
        const double height = Single(Real(Load32(kDisplayNow + 144) + 12) * zoom);
        StoreFloat(view + 96, Single(ppc::Fnmsub(rest, Exact(kSecondPart), height)));
    }
    const auto Tangent = [&](double angle) {
        Fractions(ctx, angle);
        Call(ctx, base, game_tan);
        return Single(ctx.f1.f64);
    };
    const double angle = Real(view + 88);
    StoreFloat(view + 64, Tangent(Single(Real(view + 92) * angle)));
    StoreFloat(view + 68, Tangent(Real(view + 88)));
    // From the angles: how far one looks to the side and up, at a distance of 1
    const double wide = Real(view + 64), high = Real(view + 68);
    // The four edges {x, y, z}, each as a direction with the length 1
    WriteVector(view, {-wide, high, one});
    WriteVector(view + 16, {wide, high, one});
    WriteVector(view + 32, {wide, -high, one});
    WriteVector(view + 48, {-wide, -high, one});
    for (uint32_t edge = view; edge < view + 64; edge += 16)
    {
        const Vector v = ReadVector(edge);
        const double length = Single(std::sqrt(Single(v.z * v.z + Single(v.x * v.x + Single(v.y * v.y)))));
        if (std::fabs(length) < Real(kAlmostNothing))
            continue;
        const double by = Single(one / length);
        WriteVector(edge, {Single(v.x * by), Single(v.y * by), Single(v.z * by)});
    }
    const double far = Single(Real(view + 24) + Real(view + 96));
    StoreFloat(view + 104, Single(far / Real(view + 16)));
    StoreFloat(view + 108, Single(far / Real(view + 20)));
    // The picture's place on the screen {top, left, bottom, right}
    const uint32_t screen = Load32(kViewNow);
    const int32_t top = Short(kDisplayNow + 128), left = Short(kDisplayNow + 130);
    StoreFloat(view + 72, Float(left - Short(screen + 54)));
    StoreFloat(view + 76, Float(top - Short(screen + 52)));
    StoreFloat(view + 80, Single(Float(Short(kDisplayNow + 134) - left) * half));
    StoreFloat(view + 84, Single(Float(Short(kDisplayNow + 132) - top) * half));
    // How much one point of the picture is: the angle between the two upper edges
    Call(ctx, base, vector3d_angle_between_any, view, view + 16);
    StoreFloat(view + 100, Single(ctx.f1.f64 / Real(kDisplayNow + 136)));
    return view;
})

// Something has hit a body, or is stuck in it: finds the entry that remembers this contact, or makes a new one, so that its sound
// and effect go on and don't begin again each tick.
//   In:  r3 the object; r4 the contact {.., +4 its entry, .., +12 the ground, +16 the other object, +20 which part of it, +24 the
//        place, +36 the direction, .., +65 and +66 the two materials}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822488C8, body_note_contact, {
    constexpr uint32_t kContactSize = 180;
    constexpr uint32_t kOnlyWithOthers = 8;    // which bit in the body's +4
    constexpr uint32_t kSpeedPart = 0x820224F4;  // 1.1
    const uint32_t object = ctx.r3.u32, contact = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t data = Data(ctx, object), body = Body(Load32(data + 160)), other = Load32(contact + 16);
    const uint32_t otherBody = other != kNone ? Body(other) : 0, otherPart = other != kNone ? Load32(contact + 20) : kNone;
    // What to look for
    const uint32_t ground = frame.Address(0), cluster = frame.Address(2), wanted = frame.Address(16);
    const uint32_t secondMaterial = uint32_t(Byte(contact + 66));
    Call(ctx, base, point_get_ground_material, ground, uint32_t(Load16(contact + 12)), contact + 24);
    const uint32_t firstMaterial = uint32_t(Byte(contact + 65));
    const uint32_t where = Load16(Call(ctx, base, effect_location_get_cluster, cluster, contact));
    Store8(wanted, 0);
    Store8(wanted + 1, 1);
    Store16(wanted + 2, 0);
    Store32(wanted + 4, object);
    Store32(wanted + 8, firstMaterial);
    Store16(wanted + 12, Load16(ground));
    Store32(wanted + 16, otherPart);
    Store32(wanted + 20, secondMaterial);
    Store16(wanted + 24, where);
    Copy(wanted + 28, contact + 24, 24);  // the place and the direction
    Store32(wanted + 52, kNone);
    Store8(wanted + 56, 0);
    Store8(wanted + 57, 0);
    Store16(wanted + 58, 0);
    Store16(wanted + 60, kNone);
    Store16(wanted + 62, kNone);
    // Some bodies don't want an effect of their own at all
    bool quiet = false;
    if ((Load32(body + 4) >> kOnlyWithOthers & 1) != 0)
    {
        const uint32_t model = TagData(Load32(TagData(Load32(data)) + 64));
        quiet = (Load32(TagData(Load32(model + 60))) >> 1 & 1) != 0;
    }
    uint32_t entry = Call(ctx, base, impact_array_find, body, wanted, 1u);
    if (entry == kNone)
    {
        // Does the other one have it already?
        if (otherBody != 0 && Call(ctx, base, impact_array_find, otherBody, wanted, 0u) != kNone)
            return ctx.r3.u32;
        if (quiet || !True(Call(ctx, base, objects_collide_fully, object, otherPart)))
            return ctx.r3.u32;
        // A new one, if it is fast enough and there is room
        const uint32_t now = Body(Load32(data + 160));
        Call(ctx, base, place_get_nearest_camera_distance, wanted + 28);
        Fractions(ctx, Single(ctx.f1.f64 * Real(kSpeedPart)));
        if (!True(Call(ctx, base, decal_make_room, now, 0u, uint32_t(Byte(contact + 65)))))
            return ctx.r3.u32;
        entry = Call(ctx, base, impact_begin, wanted);
        Call(ctx, base, value_list_append, now, entry);
        if (entry == kNone)
            return ctx.r3.u32;
    }
    Store32(contact + 4, entry);
    const uint32_t users = TlsElement(ctx, tls::kImpacts, entry, kContactSize) + 12;
    Store16(users, Load16(users) + 1);
    return ctx.r3.u32;
})

// Works out the shape of a line that waves on the player's display: 32 points, each with the direction at right angles to it, so
// that the line can be drawn with some width.
//   In:  r3 a number that is different for each line; r4 where the points go, 20 bytes each {place x and y, direction x and y, how
//        much can be seen}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82487B68, wavy_line_make_points, {
    constexpr uint32_t kSettings = 0x8273043C;   // pairs of numbers: at the first point, and at the last one; and two speeds
    constexpr uint32_t kEachLine = 0x820588C8, kFirstShift = 0x820588C4, kSecondShift = 0x820588C0;
    constexpr uint32_t kPointPart = 0x82000B9C;  // which part of the line one point is: 1 / 31
    constexpr uint32_t kPower = 0x82000CE0, kNoDirection = 0x8203AAD8;
    constexpr uint32_t kPointSize = 20, kWave = 10;
    constexpr int32_t kPoints = 32;
    const int32_t line = ctx.r3.s32;
    const uint32_t out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const double one = Real(kOne), half = Real(kHalf), zero = Real(kZero);
    // A wave that goes from 0 to 1 and back
    const auto Wave = [&](double at) {
        Fractions(ctx, at);
        Call(ctx, base, periodic_function_evaluate, kWave);
        return ctx.f1.f64;
    };
    const auto Setting = [&](uint32_t which) { return Real(kSettings + which * 4); };
    // A setting at a part of the line
    const auto Along = [&](uint32_t which, double part) {
        const double first = Setting(which);
        return Single(Single(Setting(which + 1) - first) * part + first);
    };
    const double moved = Single(Single(Float(int32_t(Load32(TlsSlot(ctx, tls::kCortanaEffect) + 8))) * Setting(5)) / Float(TicksPerSecond(ctx)));
    const double time = Single(Float(line) * Real(kEachLine) + moved);
    const double height = Single(Single(Wave(Single(time + Real(kFirstShift))) + one) * half);
    const double seen = Single(Single(Wave(Single(time + Real(kSecondShift))) + one) * half);
    for (int32_t i = 0; i < kPoints; ++i)
    {
        const uint32_t point = out + uint32_t(i) * kPointSize;
        const double part = Single(Float(i) * Real(kPointPart));
        const double middle = Single(Single(Single(Setting(1) - Setting(0)) * part) * height + Setting(0));
        Fractions(ctx, part, std::bit_cast<double>(Load64(kPower)));
        Call(ctx, base, game_pow);
        const double fading = Single(ctx.f1.f64), at = Single(Setting(4) * part + time);
        const double up = Single(Wave(Single(at + one)) - half);
        const double y = Single(up * Along(8, part) + middle);
        const double side = Single(Wave(at) - half);
        StoreFloat(point + 4, y);
        StoreFloat(point, Single(side * Along(6, part)));
        StoreFloat(point + 16, Single(Single(Single(Setting(3) - Setting(2)) * fading) * seen + Setting(2)));
    }
    // The direction of the line at each point: from the one before to the one after it
    for (int32_t i = 0; i < kPoints; ++i)
    {
        const uint32_t point = out + uint32_t(i) * kPointSize;
        const uint32_t before = i == 0 ? point : point - kPointSize, after = i == kPoints - 1 ? point : point + kPointSize;
        const double x = Single(Real(before) - Real(after)), y = Single(Real(before + 4) - Real(after + 4));
        const double length = Single(std::sqrt(Single(x * x + Single(y * y))));
        // Points that lie (almost) on each other have no direction: then a fixed one is taken
        const bool none = std::fabs(length) < Real(kAlmostNothing) || length == zero;
        const double by = none ? zero : Single(one / length);
        const double directionX = none ? Real(kNoDirection) : Single(by * x), directionY = none ? Real(kNoDirection + 4) : Single(by * y);
        // At right angles to it
        StoreFloat(point + 8, -directionY);
        StoreFloat(point + 12, directionX);
    }
    return ctx.r3.u32;
})

// Decides each tick whether the game goes back to the last checkpoint, or saves a new one: a request waits until nobody is in
// danger, and is given up when that takes too long.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821195B0, checkpoint_update, {
    constexpr uint32_t kUnits = 4099;
    constexpr uint32_t kAtOnce = 4, kUntilSafe = 2;        // kinds of requests
    constexpr uint32_t kSecondsBetween = 0x820340AC, kLongest = 0x82026480;
    constexpr uint32_t kSavedNow = kMainRequests + 74;
    // {what is wanted, 0 = nothing; +4 ticks until the next look; +8 since when; +12 how often it was safe; +16 the last one}
    const auto State = [&] { return TlsSlot(ctx, tls::kGameSave); };
    const uint32_t network = TlsSlot(ctx, tls::kCinematics), kind = Load32(State());
    // In a game over a network only one kind is possible. Otherwise kinds from 3 on don't wait until it is safe
    bool active, direct;
    if (network != 0 && Load8(network + 5) != 0)
        active = direct = kind == kAtOnce;
    else
    {
        active = int32_t(kind) > 0;
        direct = int32_t(kind) >= 3;
    }
    // Nobody wants anything
    if (!active)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    bool save = false, onlyNetwork = false, giveUp = false;
    // At once: unless a byte of the game (+63521) forbids it, then the request is dropped
    if (direct)
    {
        if (Load8(TlsSlot(ctx, kGame) + 63521) == 0)
        {
            save = true;
            onlyNetwork = kind == kAtOnce;
        }
        else
            giveUp = true;
    }
    else
    {
        if (const int32_t ticks = int32_t(Load32(State() + 4)); ticks > 0)
            Store32(State() + 4, uint32_t(ticks - 1));
        else
        {
            // Is everybody safe now? It has to be so three times one after the other
            const bool safe = True(Call(ctx, base, game_safe_to_save));
            const uint32_t state = State();
            const uint32_t times = safe ? Load32(state + 12) + 1 : 0;
            Store32(state + 12, times);
            save = safe && int32_t(times) >= 3;
            Store32(state + 4, ToWhole(Single(Float(TicksPerSecond(ctx)) * Real(kSecondsBetween) + Real(kHalf))));
        }
        const uint32_t state = State();
        if (!save && Load32(state) != kUntilSafe)
        {
            const double waited = Single(Float(int32_t(Now(ctx) - Load32(state + 8))) * SecondsPerTick(ctx));
            giveUp = !(waited < Real(kLongest));
        }
    }
    if (save)
    {
        Store32(State(), 0);
        if (onlyNetwork)
            Call(ctx, base, cameras_begin_level);
        else
        {
            // The players get their shields back, so that nobody goes on from here with almost nothing left
            const uint32_t player = frame.Address(0), search = frame.Address(4);
            BeginTableSearch(search, TlsSlot(ctx, kPlayers));
            const double full = Real(kOne);
            for (;;)
            {
                const uint32_t entry = Call(ctx, base, data_iterator_next, search);
                Store32(player, entry);
                if (entry == 0)
                    break;
                if (Load32(entry + 40) == kNone)
                    continue;
                const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, Load32(entry + 40), kUnits);
                if (unit != 0 && Real(unit + 248) < full)
                {
                    StoreFloat(unit + 248, full);
                    Store16(unit + 274, 0);
                }
            }
        }
        // Tell the rest of the game to do it at the end of this tick, and note when that was
        Store8(kSavedNow, 1);
        Call(ctx, base, hint_show_checkpoint, 1u);
        Store32(State() + 16, Now(ctx));
    }
    // It took too long: forget the request
    else if (giveUp)
        Store32(State(), 0);
    return ctx.r3.u32;
})

// Moves a part of the player's display as its animation says: how large it is, where it is, how it is turned, and its colors. Each
// of these is a curve over time.
//   In:  r4 the animation {bits, .., +4, +16, +28, +52, +64 and +76 the curves, {how many, the first} each; +88 how long}; r6 where
//        the part is {place, +12 size, .., +32 what the first curve says}; r7 where the numbers for the colors go; f1 the time
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8249C9D8, chud_animation_apply, {
    constexpr uint32_t kFixedSize = 8;   // a bit: the place doesn't depend on the size of the screen
    constexpr uint32_t kWidthPart = 0x82000DE8, kHeightPart = 0x82000B4C;
    const uint32_t animation = ctx.r4.u32, part = ctx.r6.u32, colors = ctx.r7.u32;
    const double time = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t value = frame.Address(0);
    const double length = Float(Load32(animation + 88)), done = ClampToUnit(Single(time / length));
    // The three times that each curve wants, and the curve itself: 0 if it has no points
    const auto Curve = [&](uint32_t which) {
        Fractions(ctx, time, done, length);
        return Load32(animation + which) != 0 ? Load32(animation + which + 4) : 0;
    };
    Call(ctx, base, vector_curve_evaluate, Curve(16), 0u, 0u, 0u, value);
    Copy(part + 32, value, 12);
    Call(ctx, base, key_curve_evaluate_pair, Curve(28), 0u, 0u, 0u, value);
    const double width = Single(Real(value) * Real(part + 12)), height = Single(Real(value + 4) * Real(part + 16));
    StoreFloat(part + 12, width);
    StoreFloat(part + 16, height);
    // How far it moves. That is meant for the usual screen, so it depends on how large the real one is
    Call(ctx, base, vector_curve_evaluate, Curve(4), 0u, 0u, 0u, value);
    double wide = Single(Real(kDisplayWidth) * Real(kWidthPart)), high = Single(Real(kDisplayWidth + 4) * Real(kHeightPart));
    if ((Load16(animation) & kFixedSize) != 0)
        wide = high = Real(kOne);
    double x = Single(Real(value) * wide), y = Single(Real(value + 4) * high);
    const double z = Single((wide > high ? wide : high) * Real(value + 8));
    // It is counted in the part's own size
    if (const double by = Real(part + 12); by > Real(kAlmostNothing))
        x = Single(x / by);
    if (const double by = Real(part + 16); by > Real(kAlmostNothing))
        y = Single(y / by);
    WriteVector(part, {Single(Real(part) + x), Single(Real(part + 4) + y), Single(Real(part + 8) + z)});
    // The rest is for the colors
    Call(ctx, base, key_curve_evaluate, Curve(52), 0u, 0u, 0u, value);
    StoreFloat(colors + 4, Real(value));
    Call(ctx, base, point_curve_evaluate, Curve(64), 0u, 0u, 0u, value);
    StoreFloat(colors, Real(value));
    Call(ctx, base, color_curve_evaluate, Curve(76), 0u, 0u, 0u, value);
    Copy(colors + 8, value, 16);
    return ctx.r3.u32;
})

// Lets all effects (explosions, sparks, smoke, ..) go on for one tick. Damage that they do is collected first and then done all at
// once, so that it doesn't matter in which order the effects are.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82116060, effects_update, {
    constexpr uint32_t kLasting = 440, kEffects = 136;  // the tables
    constexpr uint32_t kListCount = 2980, kListOther = 416;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6096);
    Store32(kEffectDamageList, 0);
    Call(ctx, base, hit_notes_make_effects);
    const double tick = SecondsPerTick(ctx);
    // The next handle in a table, from this place on
    const auto From = [&](uint32_t slot, uint32_t index) {
        const uint32_t table = TlsSlot(ctx, slot), found = Call(ctx, base, data_next_index, table, index & 0xFFFF);
        return found == kNone ? kNone : uint32_t(Load16(Load32(table + 68) + Load32(table + 36) * found)) << 16 | found;
    };
    // First the ones that only wait until their time is over
    const double zero = Real(kZero);
    uint32_t handle = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kEffectSamples), kNone);
    while (handle != kNone)
    {
        const uint32_t entry = TlsElement(ctx, tls::kEffectSamples, handle, 40);
        if (Load32(entry + 4) == kNone)
        {
            const double left = Single(Real(entry + 36) - tick);
            StoreFloat(entry + 36, left);
            if (left < zero)
                Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kEffectSamples), handle);
        }
        handle = From(kLasting, handle + 1);
    }
    // Then the effects. The ones at the front of the table, whose damage has to come first, have a list of their own
    const auto Step = [&] {
        if (!True(Call(ctx, base, effect_update_attached, handle)) && !True(Call(ctx, base, effect_hidden_update, handle)))
        {
            Fractions(ctx, tick);
            Call(ctx, base, effect_step, handle);
        }
        handle = From(kEffects, handle + 1);
    };
    const auto Begin = [&](uint32_t list) {
        Store32(list + kListCount, 0);
        Store32(list + kListOther, 0);
        Store32(kEffectDamageList, list);
    };
    const auto DoDamage = [&](uint32_t list) {
        Store32(kEffectDamageList, 0);
        Call(ctx, base, damage_list_apply, list);
    };
    const uint32_t first = frame.Address(0), rest = frame.Address(3008);
    Begin(first);
    handle = From(kEffects, 0);
    while (handle != kNone && (Load32(TagData(Load32(TlsElement(ctx, tls::kEffects, handle, 156) + 8))) >> 9 & 1) != 0)
        Step();
    DoDamage(first);
    Begin(rest);
    while (handle != kNone)
        Step();
    DoDamage(rest);
    // What effects do to the players' screens
    Fractions(ctx, tick);
    Call(ctx, base, screen_effects_update);
    return ctx.r3.u32;
})

// Updates one sign on the player's display that belongs to a place in the world (such as "defend this"): finds the place on its
// object, lets the sign appear or disappear slowly, and gives it the size that fits to how far away it is.
//   In:  r3 the sign {the object, +4 which point of it, +8 shown, +12 for the size, .., +88 the place, .., +144 the time, +148 how far
//        away, 0 to 1, +152 how visible it should be, +156 how visible it is, +160 and +168 two pairs of moving parts, +176}; r4 the
//        player
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82135490, chud_sign_update, {
    constexpr uint32_t kObserverSize = 968, kMovingPartSize = 28;
    constexpr uint32_t kDown = 0x82000A48, kUp = 0x8203AA44;  // the most that it changes in a tick
    const uint32_t sign = ctx.r3.u32, player = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    for (uint32_t part = sign + 160; part < sign + 168; part += 4)
        for (const uint32_t at : {part, part + 8})
            if (Load32(at) == 0)
                Store32(at, kNone);
    const double zero = Real(kZero), one = Real(kOne);
    // Where is it? {.., +96 the place of the point}
    const uint32_t point = frame.Address(0), object = Load32(sign);
    const auto Find = [&] {
        return Load8(sign + 8) != 0 && object != kNone && Load32(kScenario) != 0 &&
               Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) != 0 &&
               int16_t(Call(ctx, base, object_markers_get, object, Load32(sign + 4), point, 1u, 0u)) != 0;
    };
    if (Find())
    {
        StoreFloat(sign + 152, one);
        Copy(sign + 88, point + 96, 12);
    }
    else
        StoreFloat(sign + 152, zero);
    // It appears and disappears a bit more each tick
    if (const double now = Real(sign + 156), goal = Real(sign + 152); now != goal)
        StoreFloat(sign + 156, Single(now + Between(Single(goal - now), Real(kDown), Real(kUp))));
    if (Real(sign + 156) > zero)
    {
        const uint32_t observer = TlsSlot(ctx, tls::kObservers) + player * kObserverSize;
        const double x = Single(Real(sign + 88) - Real(observer + 272)), y = Single(Real(sign + 92) - Real(observer + 276));
        const double z = Single(Real(sign + 96) - Real(observer + 280));
        const double distance = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
        const double far = Real(Load32(Load32(Load32(kDisplaySettings) + 40) + 8));  // this far away, it is as small as possible
        StoreFloat(sign + 148, ClampToUnit(Single(Single(distance / Real(sign + 12)) / far)));
        Call(ctx, base, chud_place_update_light_and_sounds, sign, player);
        Fractions(ctx, Real(sign + 144));
        Call(ctx, base, shaking_values_update, sign);
        return ctx.r3.u32;
    }
    // Not visible at all: its moving parts can go
    for (uint32_t part = sign + 160; part < sign + 168; part += 4)
        for (const uint32_t at : {part, part + 8})
            if (const uint32_t moving = Load32(at); moving != kNone)
            {
                const uint32_t bits = TlsElement(ctx, tls::kLoopingSounds, moving, kMovingPartSize) + 4;
                Store16(bits, Load16(bits) | 2);
                Store32(at, kNone);
            }
    Store32(sign + 176, 0);
    Store32(sign + 180, 0);
    return ctx.r3.u32;
})

// Works out the colors that an object has now: from the ones that it was given, changed by what its functions say (how damaged it
// is, whether it is switched on, ..).
//   In:  r3 the object {.., +330 how many bytes of colors, +332 where they are: first the given ones, then the ones to show}
//   Out: r3 = 1 if it has such colors
// (name unconfirmed)
H3_REPLACE_INT(8231F2A8, object_update_colors, {
    constexpr uint32_t kHasColors = 1, kColorSize = 12;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), tag = TagData(Load32(data));
    if ((Load32(tag + 28) & kHasColors) == 0)
        return 0;
    const uint32_t given = data + uint32_t(Short(data + 332));
    const int32_t count = int32_t(uint32_t(Short(data + 330)) / kColorSize) / 2;
    if (count <= 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t firstActive = frame.Address(0), secondActive = frame.Address(1);
    const uint32_t between = frame.Address(4), bright = frame.Address(8);
    const double zero = Real(kZero);
    // The value of one of the object's functions. One that isn't active counts as 0
    const auto Value = [&](uint32_t name, uint32_t to, uint32_t active) {
        if (!True(Call(ctx, base, object_get_function_value, object, name, Load32(data), to, active)))
            StoreFloat(to, zero);
        return Real(to);
    };
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t from = given + uint32_t(i) * kColorSize, to = from + uint32_t(count) * kColorSize;
        const auto Settings = [&] { return Load32(tag + 216) + uint32_t(i) * 24; };
        const uint32_t settings = Settings();  // {.., +12 how many steps, +16 the steps, 40 bytes each}
        Copy(to, from, kColorSize);
        // Steps that mix two colors {.., +4 how, +8 one color, +20 the other, +32 a function for how bright, +36 one for how much}
        for (int32_t j = 0; j < int32_t(Load32(settings + 12)); ++j)
        {
            const uint32_t step = Load32(settings + 16) + uint32_t(j) * 40;
            if (Load32(step + 36) == 0)
                continue;
            Fractions(ctx, Value(Load32(step + 36), between, firstActive));
            Call(ctx, base, color_interpolate, to, Load32(step + 4), step + 8, step + 20);
        }
        // and steps that make it darker
        for (int32_t j = 0; j < int32_t(Load32(settings + 12)); ++j)
        {
            const uint32_t step = Load32(settings + 16) + uint32_t(j) * 40;
            if (Load32(step + 32) == 0)
                continue;
            const double by = Value(Load32(step + 32), bright, secondActive);
            for (uint32_t k = 0; k < kColorSize; k += 4)
                StoreFloat(to + k, Single(Real(to + k) * by));
        }
        for (uint32_t k = 0; k < kColorSize; k += 4)
            StoreFloat(to + k, ClampToUnit(Real(to + k)));
    }
    return 1;
})

// An AI character thinks about a vehicle near it: get out of its way when it comes too fast, or get on it when nobody is in it.
//   In:  r3 the character; r4 what it knows about the vehicle
//   Out: r3 = 1 if it has a new plan
// (name unconfirmed)
H3_REPLACE_INT(82562DF0, actor_consider_vehicle, {
    constexpr uint32_t kTen = 0x82022850, kNearEnough = 0x8200091C, kBoardingWeight = 0x82022BC4;
    constexpr uint32_t kPlanSize = 88, kAvoid = 4, kBoard = 3;  // kinds of plans
    const uint32_t handle = ctx.r3.u32, known = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t prop = TlsElement(ctx, kProps, known, kPropSize), actor = Actor(ctx, handle), plan = actor + 1220;
    const uint32_t vehicle = Load32(prop + 16), data = Data(ctx, vehicle), tag = TagData(Load32(data));
    // Is it dangerous? In a vehicle of one's own, only larger ones are
    const uint32_t own = Load32(actor + 904);
    const bool larger = own == kNone || Byte(TagData(Load32(Data(ctx, own))) + 1001) < Byte(tag + 1001);
    // The new plan {what, +2 who, .., +8 the vehicle, +12 its driver, +16 how it knows about it, +20 how much it counts}
    const auto NewPlan = [&](uint32_t kind, uint32_t driver, double weight) {
        Call(ctx, base, memory_fill, plan, 0u, kPlanSize);
        Store16(plan, kind);
        Store16(plan + 2, 0);
        Store32(plan + 8, Load32(prop + 16));
        Store32(plan + 12, driver);
        Store32(plan + 16, known);
        StoreFloat(plan + 20, weight);
    };
    const auto IsMoreImportant = [&](uint32_t kind) {
        Fractions(ctx, Real(prop + 52));  // how far away it is
        return True(Call(ctx, base, actor_look_request_wins, handle, Load32(prop + 16), 0u, kind));
    };
    if (larger)
    {
        const uint32_t speed = frame.Address(0);
        Call(ctx, base, object_get_velocities, vehicle, speed, 0u);
        if ((Load32(tag + 780) >> 10 & 1) == 0)
        {
            const double x = Real(speed), y = Real(speed + 4), z = Real(speed + 8);
            const double fast = Single(x * x + Single(y * y + Single(z * z)));
            if (fast > Real(kOne) && Real(prop + 52) < Single(Real(tag + 4) + Real(kTen)) && IsMoreImportant(kAvoid))
            {
                const uint32_t driver = Load32(data + 664);
                NewPlan(kAvoid, driver, Real(tag + 4));
                if (driver != kNone &&
                    !True(Call(ctx, base, teams_are_enemies, uint32_t(Short(actor + 32)), Load32(Data(ctx, driver) + 376))))
                    Store16(plan + 2, 1);  // a friend drives it
                Call(ctx, base, actor_consider_diving, handle, Load32(prop + 16));
                return 1;
            }
        }
    }
    // Nobody drives it and it is near: is there a place on it?
    if (Load32(data + 664) != kNone || !(Real(prop + 52) < Real(kNearEnough)))
        return 0;
    const uint32_t object = Load32(prop + 16);
    if (!IsMoreImportant(kBoard))
        return 0;
    const uint32_t found = Call(ctx, base, object_get_first_marked_entry, object, 0u);
    if (True(found))
    {
        NewPlan(kBoard, kNone, Real(kBoardingWeight));
        Call(ctx, base, actor_consider_diving, handle, Load32(prop + 16));
    }
    return found;
})

// Turns a camera into what the graphics chip needs: the matrix from the world to the camera, and the one that makes far things
// small.
//   In:  r3 the camera {.., +4 forward, .., +28 up, +40 the place, +52 how near things can be, +56 and +60 how wide it looks}; r4 the
//        part of the screen {top, left, bottom, right}; r5 where it goes {from the camera's way to the world's: +0; from the world's
//        to the camera's: +52; +104 which way the axes go; +120 the second matrix; +184 and +188 points for each unit}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217E848, camera_make_matrices, {
    constexpr uint32_t kMinusTwo = 0x82000D48, kOneExactly = 0x82000C88, kDepth = 0x82000AA8;
    const uint32_t camera = ctx.r3.u32, screen = ctx.r4.u32, out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t ahead = frame.Address(0), side = frame.Address(16), up = frame.Address(32);
    // Three directions at right angles to each other. The camera's own "up" only says about where it is
    const Vector forward = ReadVector(camera + 4);
    Copy(ahead, camera + 4, 12);
    const Vector across = Cross(forward, ReadVector(camera + 28));
    WriteVector(side, across);
    WriteVector(up, Cross(across, forward));
    for (const uint32_t direction : {side, up, ahead})
        Call(ctx, base, vector3d_normalize, direction);
    const uint32_t world = out + 52;  // {size, three directions, place}
    Copy(world + 4, side, 12);
    Copy(world + 16, up, 12);
    Copy(world + 28, ahead, 12);
    // Its place is a bit behind, so that the nearest things that can be seen are where the camera is
    const double back = -Real(camera + 52), one = Real(kOne), two = Real(kTwo), minusOne = Real(kMinusOne);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(world + 40 + i, Single(back * Real(camera + 4 + i) + Real(camera + 40 + i)));
    StoreFloat(world, one);
    Call(ctx, base, matrix4x3_inverse, world, out);
    const int32_t width = Short(screen + 6) - Short(screen + 2), height = Short(screen + 4) - Short(screen);
    StoreFloat(out + 184, Single(Float(width) / Single(Real(camera + 56) * two)));
    StoreFloat(out + 188, Single(Float(height) / Single(Real(camera + 60) * two)));
    // The camera looks along the axis that goes backwards
    StoreFloat(out + 104, minusOne);
    StoreFloat(out + 108, one);
    StoreFloat(out + 112, minusOne);
    StoreFloat(out + 116, one);
    const double depth = Single(Real(camera + 52) * two);
    // The second matrix: four rows of four numbers, most of them 0
    const uint32_t shrink = out + 120;
    Call(ctx, base, memory_fill, shrink, 0u, 64u);
    const auto Exact = [](uint32_t at) { return std::bit_cast<double>(Load64(at)); };
    StoreFloat(shrink, Single(one / Real(camera + 56)));
    StoreFloat(shrink + 48, Single(Exact(kMinusTwo) / double(width)));   // half a point, so that points and pictures fit
    StoreFloat(shrink + 20, Single(one / Real(camera + 60)));
    StoreFloat(shrink + 60, one);
    StoreFloat(shrink + 52, Single(Exact(kOneExactly) / double(height)));
    StoreFloat(shrink + 40, Single(one / depth));
    StoreFloat(shrink + 56, Single(Real(kDepth) / depth));
    return ctx.r3.u32;
})

// Draws everything in a view that is lit by all lights: first what is solid, then what one can look through, then the lamps' own
// light.
//   In:  r3 the view {.., +52 where on the screen, .., +7188 how many bones, +7272 the bones, .., +10676 and +10688 which part of
//        the map}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217FA98, view_draw_lit, {
    // The thread's own lists: two numbers, and room to keep them for each level of drawing in drawing
    constexpr uint32_t kFirst = 0x4000, kSecond = 0x3C004, kLevel = 0x3C00C, kKeptFirst = 0x3C014, kKeptSecond = 0x3C02C;
    constexpr uint32_t kDrawLamp = 0x82467118;
    const uint32_t view = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Shaders for two kinds of drawing, the bones for them, and the lights
    Call(ctx, base, shader_set_known_value, 3u);
    Call(ctx, base, shader_set_known_value, 45u);
    Call(ctx, base, device_set_bones, view + 7272, Load32(view + 7188));
    Call(ctx, base, lighting_targets_begin, Load8(kRenderSettings) != 0 || Load8(kScreenshotIsTaken) != 0 ? 1u : 0u, 1u);
    const double zero = Real(kZero);
    if (Load8(kFadePartsWereAdded) != 0)
    {
        // Another part of the screen than the last time: remember it, and that it is used as a whole
        Store64(kFadeColor + 16, Load64(view + 52));
        Store8(kFadeHasBegun, 1);
        Store8(kFadePartsWereAdded, 0);
        StoreFloat(kFadeColor, zero);
        StoreFloat(kFadeColor + 4, zero);
        StoreFloat(kFadeColor + 8, Real(kOne));
        StoreFloat(kFadeColor + 12, Real(kOne));
    }
    const uint32_t on = frame.Address(0), off = frame.Address(4), device = Load32(kDevice);
    Store8(kDrawsDepthFirst, 0);
    Store32(on, 1);
    Call(ctx, base, device_set_bool_constants, device, 0u, on, 1u);
    // Drawing makes new lists of visible things, so keep the ones that are there
    uint32_t lists = TlsSlot(ctx, tls::kRenderObject);
    const uint32_t shown = Load32(view + 10676), count = Load32(kTransparentThingCount), depth = Load32(kObjectListDepth) + 1;
    Store32(kObjectListDepth, depth);
    const uint32_t first = Load32(lists + kFirst), level = Load32(lists + kLevel) + 1;
    Store32(lists + kLevel, level);
    Store32(lists + kKeptFirst - 4 + level * 4, first);
    Store32(lists + kKeptSecond - 4 + level * 4, Load32(lists + kSecond));
    Store16(kTransparentCounts + depth * 2, count);
    Store16(kTransparentCount, count);
    // Find what is visible now, and draw it
    Call(ctx, base, render_state_push);
    Call(ctx, base, parts_draw_transparent, shown);
    Call(ctx, base, draw_list_add_collected_objects, 1u);
    Call(ctx, base, draw_list_sort);
    Call(ctx, base, see_through_things_draw, 1u);
    Call(ctx, base, render_state_pop);
    // Everything back as it was
    lists = TlsSlot(ctx, tls::kRenderObject);
    const uint32_t depthNow = Load32(kObjectListDepth), kept = Load16(kTransparentCounts + depthNow * 2);
    Store32(kObjectListDepth, depthNow - 1);
    Store16(kTransparentCount, kept);
    Store32(kTransparentThingCount, kept);
    const uint32_t levelNow = Load32(lists + kLevel) - 1;
    Store32(lists + kLevel, levelNow);
    Store32(lists + kFirst, Load32(lists + kKeptFirst + levelNow * 4));
    Store32(lists + kSecond, Load32(lists + kKeptSecond + levelNow * 4));
    // The lamps {how many, 92 bytes each}
    const uint32_t lamps = TlsSlot(ctx, tls::kImplicitGeometry);
    for (int32_t i = 0; i < int32_t(Load32(lamps)); ++i)
    {
        const uint32_t lamp = lamps + 4 + uint32_t(i) * 92;
        Fractions(ctx, zero, zero);
        Call(ctx, base, see_through_list_add, lamp + 64, 0u, 0u, 2u, kDrawLamp, lamp, kNone);
    }
    // Then what the lamps have added
    Call(ctx, base, effects_draw, Load32(view + 10688), 1u);
    Call(ctx, base, draw_list_sort);
    Call(ctx, base, see_through_things_draw, 1u);
    const uint32_t smooth = Call(ctx, base, surface_is_used, 17u);
    const uint32_t deviceNow = Load32(kDevice);
    Store8(kDrawsDepthFirst, smooth);
    Store32(off, (smooth & 0xFF) == 0 ? 1 : 0);
    Call(ctx, base, device_set_bool_constants, deviceNow, 0u, off, 1u);
    return ctx.r3.u32;
})

// Makes a channel ready for the sound that it got: chooses one of the free voices of the sound chip, and a special place for sounds
// that need it. If there is none, the sound ends at once.
//   In:  r3 which channel {its sound, +4 the special place, +8 which kind, .., +12 the voice, +14 the special place's number}
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821A6348, sound_channel_choose_voice, {
    constexpr uint32_t kNeedsPlace = 2;  // a bit in the sound's +6
    constexpr uint32_t kNoVoiceLeft = 7;
    // Lists of voices, one bit each: 1 = free, 1 = it exists as a special place, 1 = something else has it, 1 = that place is taken
    constexpr uint32_t kFree = 0, kPlaces = 68, kInUse = 96, kPlacesTaken = 124, kPlaceCount = 658;
    const uint32_t channel = ctx.r3.u32, voices = Load32(kSoundSystem);
    const uint32_t entry = Load32(kSoundChannels) + uint32_t(int32_t(int16_t(channel)) * 36);
    const auto SoundData = [&] { return Element(Load32(kPlayedSounds), Load32(entry), 192); };
    const uint32_t data = SoundData();
    GuestFrame frame(ctx, base, 48);
    // Is this voice's bit set in one of the lists?
    const auto Word = [&](uint32_t list, int32_t voice) { return voices + list + uint32_t(voice >> 5) * 4; };
    const auto Bit = [](int32_t voice) { return 1u << (voice & 31); };
    const auto IsIn = [&](uint32_t list, int32_t voice) { return (Load32(Word(list, voice)) & Bit(voice)) != 0; };
    const bool needsPlace = (Load16(data + 6) & kNeedsPlace) != 0;
    const auto Choose = [&] {
        if (Load16(entry + 12) != 0xFFFF && (!needsPlace || Load16(entry + 14) != 0xFFFF))
            return true;  // it has everything already
        // Each kind of channel has its own voices: from this one on, up to that one
        const uint32_t kind = uint32_t(Byte(entry + 8));
        const int32_t end = int32_t(Load32(voices + (kind + 12) * 4));
        int32_t voice = int32_t(Load32(voices + (kind + 7) * 4));
        while (voice < end && !(IsIn(kFree, voice) && !IsIn(kInUse, voice)))
            ++voice;
        voice = voice < end ? int16_t(voice) : -1;
        if (voice == -1)
            return false;
        // The special place: the sound has one already, or it takes the one that belongs to the voice
        int32_t place = -1, own = -1;
        if (Load8(data + 170) != 255)
            place = Byte(data + 170);
        else if (needsPlace)
        {
            if (voice >= 0 && voice < Short(voices + kPlaceCount) && IsIn(kPlaces, voice) && !IsIn(kPlacesTaken, voice))
                Store32(Word(kPlacesTaken, voice), Load32(Word(kPlacesTaken, voice)) | Bit(voice));
            place = own = voice;
        }
        if (int16_t(place) == -1 && (needsPlace || Load8(data + 170) != 255))
            return false;
        Store16(entry + 14, uint32_t(place));
        Store16(entry + 12, uint32_t(voice));
        Store32(entry + 4, uint32_t(own));
        Store32(Word(kInUse, voice), Load32(Word(kInUse, voice)) | Bit(voice));
        const int32_t now = Short(entry + 12);
        Store32(Word(kFree, now), Load32(Word(kFree, now)) & ~Bit(now));
        return true;
    };
    if (Choose())
        return 1;
    // No voice: the sound has to end, and gives back what it has
    const uint32_t sound = Load32(entry), its = SoundData();
    if (const uint32_t other = Load16(its + 176); other != 0xFFFF)
    {
        Call(ctx, base, sound_channel_reset, other);
        Store16(its + 176, kNone);
    }
    Call(ctx, base, sound_release_permutation, its);
    Call(ctx, base, sound_end, sound, kNoVoiceLeft);
    Call(ctx, base, sound_channel_reset, channel);
    return 0;
})

// An AI character wants to go into a direction: is the way free? If not, tries eight directions around it, and takes the one that is
// most free and still about where it wants to go.
//   In:  r3 the character; r5 where it stands; r6 the direction; r7 where the direction goes that it should take, or 0; r8 where to
//        write 1 if that is another one, or 0
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(820BD0C0, actor_find_free_direction, {
    constexpr uint32_t kFar = 0x8202B210, kNear = 0x82024264;     // how far to look: ahead, and to the other sides
    constexpr uint32_t kEighth = 0x82029244;  // 0.7853982: an eighth of a circle
    constexpr uint32_t kUpwards = 0x8203AAE4;                     // the direction to turn around
    constexpr uint32_t kBlockedPart = 0x8203385C, kLeast = 0x82022514, kAlmostTheSame = 0x82022160;
    const uint32_t handle = ctx.r3.u32, place = ctx.r5.u32, wanted = ctx.r6.u32, to = ctx.r7.u32, otherTo = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    const uint32_t actor = Actor(ctx, handle);
    const uint32_t space = frame.Address(0), ahead = frame.Address(8), tries = frame.Address(32);
    const double zero = Real(kZero);
    const auto IsFree = [&](uint32_t direction, double far) {
        Fractions(ctx, far);
        return True(Call(ctx, base, path_is_free, handle, place, direction, 0u, space));
    };
    bool other = false;
    const auto Find = [&] {
        if (Load32(actor + 904) != kNone || Load8(actor + 825) != 0 || Load8(actor + 896) != 0)
            return false;  // not in a vehicle, ..
        // Along the ground
        Copy(ahead, wanted, 8);
        StoreFloat(ahead + 8, zero);
        Call(ctx, base, vector3d_normalize, ahead);
        if (!(ctx.f1.f64 > zero))
            return false;
        if (IsFree(ahead, Real(kFar)))
        {
            if (to != 0)
                Copy(to, ahead, 12);
            return true;
        }
        const Vector front = ReadVector(ahead);
        // How much a direction is the same as the wanted one: 1 = the same, 0 = to the side
        const auto Same = [&](uint32_t direction) {
            const Vector d = ReadVector(direction);
            return Single(d.x * front.x + Single(d.y * front.y + Single(d.z * front.z)));
        };
        double most = zero;
        int32_t best = -1;
        for (int32_t i = 0; i < 8; ++i)
        {
            const uint32_t direction = tries + uint32_t(i) * 12;
            Copy(direction, ahead, 12);
            const double angle = Single(Float(i) * Real(kEighth));
            Fractions(ctx, angle);
            Call(ctx, base, math_cosine);
            const double first = Single(ctx.f1.f64);
            Fractions(ctx, angle);
            Call(ctx, base, math_sine);
            Fractions(ctx, Single(ctx.f1.f64), first);
            Call(ctx, base, vector3d_rotate_about_axis, direction, kUpwards);
            const double room = IsFree(direction, Real(kNear)) ? Real(kOne) : Single(Real(space) * Real(kBlockedPart));
            const double same = Same(direction), least = Real(kLeast);
            const double good = Single((same > least ? same : least) * room);
            if (good > most)
            {
                most = good;
                best = i;
            }
        }
        // The best one may be almost the one that isn't free. Then there is none
        if (best == -1 || !(Same(tries + uint32_t(best) * 12) < Real(kAlmostTheSame)))
            return false;
        if (to != 0)
            Copy(to, tries + uint32_t(best) * 12, 12);
        other = true;
        return true;
    };
    const bool found = Find();
    if (otherTo != 0)
        Store8(otherTo, other ? 1 : 0);
    return found ? 1 : 0;
})

// Draws the effects that belong on top of everything else (such as sparks on the display), if there are any, and then what goes over
// the whole screen.
//   In:  r3 the view {.., +52 where on the screen, .., +10676 and +10688 which part of the map, +10696 how the screen is divided}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821788B0, view_draw_on_top, {
    constexpr uint32_t kList = 0x827F2E18, kListCount = 0x827F3818;  // what to draw: {handle, +4 which part}
    constexpr uint32_t kDrawScreen = 0x8244CD20;
    const uint32_t view = ctx.r3.u32;
    // Was there something to draw on top? Then the whole screen has to be done, too
    if (Load8(kDisplayHasNoise) == 0)
    {
        if (Load8(kNeedsDepthPicture) == 0)
            return ctx.r3.u32;
    }
    else
    {
        Store8(kNeedsDepthPicture, 1);
        Store8(vars::kDrawnOnTop, 1);
    }
    // (a switch, for tests)
    if (Load8(kRenderSettings) == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 144);
    // This makes a list of visible things of its own, so remember how long the last one is
    const uint32_t depth = Load32(kObjectListDepth) + 1, count = Load16(kTransparentThingCount + 2);
    Store32(kObjectListDepth, depth);
    Store16(kTransparentCounts + depth * 2, count);
    Store16(kTransparentCount, count);
    const uint32_t cluster = Load32(view + 10688);
    Call(ctx, base, rasterizer_set_depth_mode, 1u);
    for (int32_t i = 0; i < int32_t(Load32(kListCount)); ++i)
    {
        const uint32_t entry = kList + uint32_t(i) * 8;
        Call(ctx, base, particle_system_draw, TlsElement(ctx, tls::kParticleSystems, Load32(entry), 88), cluster, uint32_t(Load8(entry + 4)), 2u);
    }
    if (Load8(vars::kDrawnOnTop) != 0)
    {
        // This is drawn with half of the points to each side, but not in directions in which the screen is divided already
        const uint32_t area = frame.Address(8), split = frame.Address(16), unused = frame.Address(0);
        int32_t edges[4];  // top, left, bottom, right
        for (uint32_t i = 0; i < 4; ++i)
            edges[i] = int16_t(Short(view + 52 + i * 2) / 2);
        const uint32_t divided = Load32(view + 10696);
        for (uint32_t i = 0; i < 4; ++i)
        {
            if (divided == 2 || ((divided == 1 || divided == 3) && i % 2 == 0))
                edges[i] = int16_t(edges[i] * 2);
            Store16(area + i * 2, uint32_t(edges[i]));
        }
        Call(ctx, base, shader_set_known_value, 3u);
        Call(ctx, base, screen_get_split, split);
        const bool alone = !True(Call(ctx, base, renderer_draws_in_pieces)) && Load32(split) == 1;
        Call(ctx, base, distortion_clear, area, alone ? 1u : 0u);
        Call(ctx, base, visibility_question_ask, 1u, 6u, 0u, Load32(view + 10676), kDrawScreen);
        Call(ctx, base, texture_cache_find, 1u, 0u, Load32(view + 10676), unused, kOnTopPicture);
        if (const uint32_t texture = Load32(kOnTopPicture); texture != kNone)
            Call(ctx, base, device_begin_pieces_setting, Load32(kDevice), texture);
        Call(ctx, base, surface_copy_to_memory, surfaces::kDistortion, surfaces::kNone, area, uint32_t(edges[1]), uint32_t(edges[0]));
        if (Load32(kOnTopPicture) != kNone)
            Call(ctx, base, device_update_pieces, Load32(kDevice));
    }
    // Back to the list of before
    const uint32_t depthNow = Load32(kObjectListDepth), kept = Load16(kTransparentCounts + depthNow * 2);
    Store32(kObjectListDepth, depthNow - 1);
    Store32(kTransparentThingCount, kept);
    Store16(kTransparentCount, kept);
    return ctx.r3.u32;
})

// Looks each tick whether the game has to stand still or go on: because a player has opened a menu, a controller was pulled out, or
// something of the console itself is on the screen.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D7148, game_time_update_pauses, {
    constexpr uint32_t kControllerSize = 2512, kPauseOfController = 0x8203CC64;
    constexpr uint32_t kIsUpdating = 1, kPauseOfGame = 2, kPauseOfDebug = 7;  // reasons to stand still, one bit each in +2
    const auto Time = [&] { return TlsSlot(ctx, kGameTime); };
    const uint32_t time = Time();
    if (Load8(time) == 0 || (Load16(time + 2) & kIsUpdating) != 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t game = TlsSlot(ctx, kGame);
    Store16(time + 2, Load16(time + 2) | kIsUpdating);
    // May one player alone stop the game? Not if others play too
    bool may = true;
    if (Load32(game + 16) == 1 && True(Call(ctx, base, game_has_several_players)))
    {
        const int32_t how = Byte(game + 20);
        may = how != 2 && how != 4 && int32_t(Call(ctx, base, network_game_get_number)) <= 1;
    }
    if (Load8(kMovieRuns + 1) != 0 && Load8(kMovieRuns) != 0)
        may = false;
    const auto SetPause = [&](uint32_t on, uint32_t reason) { Call(ctx, base, game_time_set_paused, on, reason); };
    const auto IsPaused = [&](uint32_t reason) { return Load8(Time()) != 0 && (Load16(Time() + 2) & ShiftBit(reason)) != 0; };
    if ((Load16(time + 2) >> kPauseOfGame & 1) != 0 && !may)
        SetPause(0, kPauseOfGame);
    // The four controllers {bits: 1 = there, 4 = was pulled out; +2 which player}
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t controller = kConsoleUsers + i * kControllerSize;
        const bool missing = True(Call(ctx, base, user_is_signed_in, controller)) || (Load16(controller) >> 2 & 1) != 0;
        const uint32_t reason = Load32(kPauseOfController + i * 4);
        if (missing && (Load16(controller) & 1) == 0 && may && Load16(controller + 2) != 0xFFFF)
            SetPause(1, reason);
        else if (IsPaused(reason))
            SetPause(0, reason);
    }
    // The console's own menu is in front of the game
    if (Load8(kGuideIsOpen) == 0)
    {
        if (IsPaused(kPauseOfDebug))
            SetPause(0, kPauseOfDebug);
    }
    else if (may && !IsPaused(kPauseOfDebug))
        SetPause(1, kPauseOfDebug);
    Store16(Time() + 2, Load16(Time() + 2) & ~kIsUpdating);
    return ctx.r3.u32;
})

// Makes the headers of two pictures that share one piece of memory: the graphics chip stores pictures in blocks, and a small one can
// lie in the room that another one leaves over. The console's library does the work; which of its three functions depends on the
// kind of picture.
//   In:  r3 and r6 what the two pictures are {width, +2 height, +4 depth, +5 how many smaller copies (levels), +6 0 = flat, 2 = a cube,
//        otherwise with depth; +7 has levels in one block, +8 format}; r4 and r7 where their headers go; r5 and r8 whether to leave
//        out that last thing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82287530, bitmap_make_header_pair, {
    constexpr uint32_t kFlat = 0, kCube = 2;
    constexpr uint32_t kUsage = 4;                      // for the console's library: only for the graphics chip
    constexpr uint32_t kBehind = 0x80000000;            // the levels lie directly behind the picture
    constexpr int32_t kSmall = 64;
    const uint32_t one = ctx.r3.u32, oneHeader = ctx.r4.u32, other = ctx.r6.u32, otherHeader = ctx.r7.u32;
    const bool oneWithout = (ctx.r5.u32 & 0xFF) != 0, otherWithout = (ctx.r8.u32 & 0xFF) != 0;
    GuestFrame frame(ctx, base, 256);
    // Large ones have their levels in a block of their own, if they want it
    const bool large = Short(one) > kSmall || Short(other) > kSmall;
    const bool packed = large && (Load8(one + 7) != 0 || Load8(other + 7) != 0);
    const uint32_t levelsAt = packed ? kBehind : kNone;
    const uint32_t width = uint32_t(Short(one)), height = uint32_t(Short(one + 2)), levels = uint32_t(Byte(one + 5));
    const uint32_t otherWidth = uint32_t(Short(other)), otherHeight = uint32_t(Short(other + 2));
    const uint32_t otherLevels = uint32_t(Byte(other + 5)), format = Load32(one + 8), otherFormat = Load32(other + 8);
    const uint32_t size = frame.Address(132), levelsSize = frame.Address(128);
    // The values from the ninth on go on the stack, one every 8 bytes
    uint32_t next = frame.Address(4);
    const auto Rest = [&](std::initializer_list<uint32_t> values) {
        for (const uint32_t value : values)
        {
            Store32(next, value);
            next += 8;
        }
    };
    const int32_t kind = Byte(one + 6);
    if (kind == int32_t(kFlat))
    {
        Rest({0, 0, oneHeader, otherWidth, otherHeight, otherLevels, kUsage, otherFormat, 0, 0, 0, otherHeader, size, levelsSize});
        Call(ctx, base, sub_825F20D0, 0u, levelsAt, width, height, levels, kUsage, format, 0u);
    }
    else if (kind == int32_t(kCube))
    {
        Rest({oneHeader, otherWidth, otherLevels, kUsage, otherFormat, 0, 0, otherHeader, size, levelsSize});
        Call(ctx, base, sub_825F2208, 0u, levelsAt, width, levels, kUsage, format, 0u, 0u);
    }
    else
    {
        Rest({0, 0, 0, oneHeader, otherWidth, otherHeight, uint32_t(Byte(other + 4)), otherLevels, kUsage, otherFormat, 0, 0, 0,
              otherHeader, size, levelsSize});
        Call(ctx, base, sub_825F2320, 0u, levelsAt, width, height, uint32_t(Byte(one + 4)), levels, kUsage, format);
    }
    // The library doesn't know that the smallest levels share a block: note it in the headers
    const auto NotePacked = [&](uint32_t what, uint32_t header, bool without) {
        if (packed && Load8(what + 7) != 0 && !without)
            Store32(header + 44, (Load32(header + 44) & ~0x3Cu) | 4);
    };
    NotePacked(one, oneHeader, oneWithout);
    NotePacked(other, otherHeader, otherWithout);
    return ctx.r3.u32;
})

// Goes through the orders that an AI character has from the map's script ("go there", "shoot at this", ..), and ends those that are
// over, or that it must not follow any more because something happened.
//   In:  r3 the character {.., +770 how much it knows of enemies, .., +1012 and +1016 how long ago it was hit, .., +2688 the first
//        order, +2692 the one that counts now}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B5DA8, actor_update_orders, {
    constexpr uint32_t kOrderSize = 392, kThreadSize = 1316;
    const uint32_t handle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t actor = Actor(ctx, handle);
    const double zero = Real(kZero);
    // Does something speak against this order? Its script says what: bits at +30, or the same in the order itself
    const auto MustStop = [&](uint32_t order, uint32_t thread) {
        const uint32_t bits = Load8(thread + 30);
        const int32_t alarm = Short(actor + 770);
        const auto Reaches = [&](int32_t limit) { return limit >= 0 && limit < 10 && alarm >= limit; };
        if (alarm >= 2 && ((bits & 2) != 0 || Load8(order + 23) != 0))
            return true;  // it has seen an enemy
        if (((bits & 1) != 0 || Load8(order + 24) != 0) && (Real(actor + 1012) > zero || Real(actor + 1016) > zero))
            return true;  // it was hit
        if ((bits & 4) != 0 && Reaches(Byte(thread + 31)))
            return true;
        if (Load8(order + 25) != 0 && Reaches(Short(order + 26)))
            return true;
        return ((bits & 8) != 0 || Load8(order + 28) != 0) && Load32(actor + 904) == kNone;  // it isn't in a vehicle any more
    };
    const auto IsOver = [&](uint32_t which, uint32_t order) {
        const uint32_t threadHandle = Load32(order + 12);
        if (threadHandle == kNone || Load8(order + 21) != 0)
            return true;
        const uint32_t thread = TlsElement(ctx, tls::kScriptThreads, threadHandle, kThreadSize);
        if (Load32(thread + 8) == kNone || (Load8(thread + 29) & 0x80) != 0)
            return true;  // its script has ended
        if (Load8(actor + 9) == 0)
            return false;
        if (MustStop(order, thread))
        {
            Call(ctx, base, hs_thread_wait_clear, Load32(order + 12));
            return true;
        }
        return Load8(order + 20) == 0 && !True(Call(ctx, base, actor_command_script_is_busy, handle, which, 15u));
    };
    uint32_t which = Load32(actor + 2688);
    Store32(actor + 2692, kNone);
    while (which != kNone)
    {
        const uint32_t order = TlsElement(ctx, tls::kCommandScripts, which, kOrderSize), next = Load32(order + 16);
        if (IsOver(which, order))
            Call(ctx, base, actor_end_command_script, handle, which);
        which = next;
    }
    const uint32_t first = Load32(actor + 2688);
    if (first == kNone)
        return ctx.r3.u32;
    const uint32_t order = TlsElement(ctx, tls::kCommandScripts, first, kOrderSize);
    if (Load8(actor + 9) != 0 && Load8(order + 331) == 0)
    {
        // It must not look for a place to fight from by itself: give up the one that it has
        const uint32_t place = Actor(ctx, handle) + 1196, old = Load32(place);
        Store32(place, kNone);
        if (old != kNone)
            Call(ctx, base, actor_update_prop_importance, handle, old);
    }
    if (Load8(order + 333) == 0 || True(Call(ctx, base, actor_command_script_is_busy, handle, Load32(actor + 2688), 7u)))
        Store32(actor + 2692, Load32(actor + 2688));
    return ctx.r3.u32;
})

// Draws one picture into another one with a small program that uses two pictures, such as when light is made to glow: once for each
// step.
//   In:  r3 which program; r4 and r5 the two pictures; r6 where to draw; r7 how they are made smooth; r8 what is beyond their edges;
//        f1 to f4 a color; on the stack: which part to draw, or 0 for all
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82185600, screen_combine_pictures, {
    constexpr uint32_t kTargetSize = 80;
    constexpr uint32_t kOneExactly = 0x82000C88, kNumbers = 6032;
    const uint32_t program = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, target = ctx.r6.u32, smooth = ctx.r7.u32;
    const uint32_t edge = ctx.r8.u32, part = Load32(ctx.r1.u32 + 100);
    const double color[] = {ctx.f1.f64, ctx.f2.f64, ctx.f3.f64, ctx.f4.f64};
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const auto SetPicture = [&](uint32_t sampler, uint32_t picture) {
        Call(ctx, base, texture_choose_surface_or_plain, sampler, picture);
        Call(ctx, base, device_set_texture_clamp, sampler, edge, edge, edge);
        const uint32_t filter = kSamplerSettings + sampler * 4;
        // Setting takes time, so only when it is new
        if (Load32(filter) == smooth)
            return;
        Store32(filter, smooth);
        if (smooth <= 7)
            Call(ctx, base, texture_set_filter_mode, Load32(kDevice), sampler, smooth, smooth);
    };
    SetPicture(0, first);
    SetPicture(1, second);
    // Draw into the target, with this program. If it isn't loaded, nothing is drawn
    Call(ctx, base, render_target_choose, 0u, target);
    if (!True(Call(ctx, base, device_choose_own_shader, program, vertex_types::kScreen, 0u, entry_points::kDefault)))
        return ctx.r3.u32;
    const auto Target = [&](uint32_t which) { return Call(ctx, base, drawing_table_find_entry, kDrawTargets + which * kTargetSize,
        which); };
    // The program has to know how large a point of the first picture is, and the color
    const uint32_t point = frame.Address(16), colorAt = frame.Address(32), none = frame.Address(0);
    const double one = std::bit_cast<double>(Load64(kOneExactly));
    const auto Part = [&](uint32_t size) { return Single(one / double(int32_t(size))); };
    StoreFloat(point, Part(Load32(Target(first) + 68)));
    StoreFloat(point + 4, Part(Load32(Target(first) + 72)));
    StoreFloat(point + 8, Real(kZero));
    StoreFloat(point + 12, Real(kZero));
    StoreShaderRow(kNumbers, point, 8, 63);
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat(colorAt + i * 4, color[i]);
    StoreShaderRow(kNumbers + 16, colorAt, 8, 63);
    // Draw a rectangle as large as the target
    const uint32_t height = Load32(Target(target) + 72), width = Load32(Target(target) + 68);
    if (part == 0)
        Call(ctx, base, device_draw_whole_picture, width, height);
    else
        Call(ctx, base, picture_draw_part_on_all, width, height, part);
    // The pictures aren't used any more
    for (uint32_t sampler = 0; sampler < 2; ++sampler)
    {
        Store32(none, kNone);
        Call(ctx, base, device_choose_texture, sampler, none);
    }
    return ctx.r3.u32;
})

// Gives an AI squad another task of the map's plan, or none: takes it out of the list of the old task and puts it into the list of
// the new one.
//   In:  r3 the squad {.., +96 its plan and +98 the task in it, +100 and +102 the ones from the map, .., +168 the next squad in the
//        list, +170 whether they were changed}; r4 the new plan; r5 the task; r6 whether to remember that it was changed
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82511550, squad_set_task, {
    constexpr uint32_t kSquadSize = 176, kPlanEntry = 10;
    const uint32_t squad = ctx.r3.u32, plan = ctx.r4.u32, task = ctx.r5.u32;
    const bool remember = (ctx.r6.u32 & 0xFF) != 0;
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = TlsElement(ctx, tls::kSquads, squad, kSquadSize), number = uint32_t(int32_t(int16_t(squad)));
    const uint32_t oldPlan = Load16(data + 96), oldTask = Load16(data + 98);
    const auto Same = [](uint32_t a, uint32_t b) { return uint16_t(a) == uint16_t(b); };
    const bool other = !(Same(plan, Load16(data + 100)) && Same(task, Load16(data + 102)));  // not the one from the map
    const bool changed = !(Same(plan, oldPlan) && Same(task, oldTask));
    // Note the new plan and task
    Store8(data + 170, remember && other ? 1 : 0);
    Store16(data + 96, plan);
    Store16(data + 98, task);
    // Each plan has two lists {.., +4 squads with a task, +6 those without one, +8 something has changed}
    const auto List = [&](uint32_t which, uint32_t itsTask) {
        return TlsElement(ctx, tls::kObjectives, which, kPlanEntry) + (Same(itsTask, kNone) ? 6 : 4);
    };
    // The squads of a list hang on one another. Take it out of the old one, or put it at the start of the new one
    const auto Remove = [&] { Call(ctx, base, squad_list_remove, List(oldPlan, oldTask), number); };
    const auto Add = [&] {
        const uint32_t list = List(plan, task);
        Store16(TlsElement(ctx, tls::kSquads, squad, kSquadSize) + 168, Load16(list));
        Store16(list, number);
        Store8(TlsElement(ctx, tls::kObjectives, plan, kPlanEntry) + 8, 1);
    };
    if (changed)
    {
        if (Same(plan, oldPlan))
        {
            // The lists only say whether there is a task, not which one
            if (Same(oldTask, kNone) || Same(task, kNone))
            {
                Remove();
                Add();
            }
        }
        else
        {
            if (!Same(oldPlan, kNone))
                Remove();
            if (!Same(plan, kNone))
                Add();
        }
    }
    // It has another task than the map gave it, but that isn't to be remembered
    if (Load8(data + 170) == 0 && other)
        Call(ctx, base, squad_begin_task, squad);
    return 1;
})

// An AI character takes its special weapon for running at enemies (such as a brute's hammer), or puts it away again. If it doesn't
// have one with it, it gets a new one.
//   In:  r3 the character {.., +20 its body, .., +834 the last wish, +836 whether it has it, +837, +840 how many ticks until it may be
//        changed again}; r4 1 = take it; r5 whether that is a wish that lasts
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254F518, actor_switch_berserk_weapon, {
    constexpr uint32_t kWeapons = 608, kWeaponCount = 4, kChosen = 606;  // in the body's data
    constexpr uint32_t kHoldsIt = 32;
    const uint32_t handle = ctx.r3.u32, take = ctx.r4.u32, lasting = ctx.r5.u32;
    const bool takes = (take & 0xFF) != 0;
    const uint32_t actor = Actor(ctx, handle);
    // It is so already
    if ((take & 0xFF) == Load8(actor + 836))
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 480);
    // {.., +88 the weapon's tag, +92 seconds to wait}
    const uint32_t settings = Call(ctx, base, actor_get_charge_properties, handle);
    Store8(actor + 836, take);
    Store16(actor + 840, kNone);
    if ((lasting & 0xFF) != 0)
        Store8(actor + 834, take);
    // Looks for one of the body's weapons, and makes it the one to use next
    const auto Choose = [&](auto isIt) {
        const uint32_t body = Data(ctx, Load32(actor + 20));
        for (uint32_t i = 0; i < kWeaponCount; ++i)
            if (isIt(Load32(body + kWeapons + i * 4)))
            {
                Store8(body + kChosen, i);
                return true;
            }
        return false;
    };
    const auto ChooseWeapon = [&](uint32_t weapon) {
        if (weapon == kNone || !Choose([&](uint32_t one) { return one == weapon; }))
            return false;
        Store8(actor + 837, 0);
        return true;
    };
    const auto Switch = [&] {
        if (settings == 0)
            return false;
        if (takes)
            Store16(actor + 840,
                    ToWhole(Single(Float(TicksPerSecond(ctx)) * Real(settings + 92) + Real(kHalf))));
        if (Load32(actor + 20) == kNone)
            return false;
        if (!takes)
            return ChooseWeapon(Call(ctx, base, unit_get_first_other_weapon, Load32(actor + 20)));  // back to the other one
        const uint32_t tag = Load32(settings + 88);
        if (tag == kNone)
            return false;
        if (Choose([&](uint32_t one) { return one != kNone && Load32(Data(ctx, one)) == tag; }))
            return true;
        // It has none: make one and give it to the body
        const uint32_t description = frame.Address(16);
        Store16(description + 340, 0);
        Store8(description + 347, 0);
        Call(ctx, base, object_description_begin, description, Load32(settings + 88), Load32(actor + 20), 0u);
        const uint32_t weapon = Call(ctx, base, object_new, description);
        if (weapon == kNone)
            return false;
        if (!True(Call(ctx, base, unit_give_weapon, Load32(actor + 20), weapon, 1u)))
        {
            Call(ctx, base, object_delete, weapon);  // no room for it: away with it
            return false;
        }
        return ChooseWeapon(weapon);
    };
    // It didn't work: note that it wants to run at enemies without the weapon, if it may
    if (!Switch())
        Store8(actor + 837, takes && (Load8(actor + 828) != 0 || True(Call(ctx, base, actor_has_weapon_that_shoots, handle))) ? 1 : 0);
    // Tell its body, too, for the way it moves
    if (Load8(actor + 7) == 0)
    {
        const uint32_t bits = Data(ctx, Load32(actor + 20)) + 372;
        Store32(bits, takes ? Load32(bits) | kHoldsIt : Load32(bits) & ~kHoldsIt);
    }
    return ctx.r3.u32;
})

// Finds the picture of a letter in one of the game's fonts. The pictures of the letters that were used last are kept in memory; if it
// isn't there, it is taken from the font, or asked for.
//   In:  r3 who asks; r4 which font; r5 the letter; r6 how to look for it: 2 = it may take a while; r7 to r9 where the results go, or
//        0 {the letter with its font; where it is kept; the picture}
//   Out: r3 = 0 not there, 1 on its way, 2 found
// (name unconfirmed)
H3_REPLACE_INT(821F19F0, font_letter_find, {
    constexpr uint32_t kBox = 9633;           // the letter for "there is no such letter": an empty box
    constexpr uint32_t kFound = 2;
    const uint32_t asks = ctx.r3.u32, font = ctx.r4.u32, letter = ctx.r5.u32, how = ctx.r6.u32;
    const uint32_t letterTo = ctx.r7.u32, whereTo = ctx.r8.u32, pictureTo = ctx.r9.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t size = frame.Address(0), pictureAt = frame.Address(4);
    const uint32_t fonts = Load32(kFonts + 344), number = fonts != 0 && font < 16 ? Load32(fonts + (font + 50) * 4) : kNone;
    Store32(pictureAt, 0);
    if (number == kNone)
        return 0;
    const uint32_t ofFont = number << 16, key = (letter & 0xFFFF) | ofFont;
    uint32_t result = 0, picture = 0, where = kNone;
    const auto InFont = [&](uint32_t which) { return Call(ctx, base, font_file_find_letter, which, how, pictureAt, size); };
    // The kept ones: a list {.., +8 which block, .., +20 when it was used} and blocks {.., +4 the time, .., +12 the picture}
    const auto Entry = [&] {
        const uint32_t lists = Load32(TlsSlot(ctx, tls::kFontCache) + 12);
        return Load32(Load32(lists + 112) + 68) + (where & 0xFFFF) * 24;
    };
    const auto Block = [&] {
        const uint32_t kept = TlsSlot(ctx, tls::kFontCache), by = Load32(Load32(kept + 12) + 60) & 63;
        return (by > 31 ? 0 : Load32(Entry() + 8) << by) + Load32(kept + 16);
    };
    if (Load8(kFonts + 2) == 0)
    {
        where = Call(ctx, base, font_cache_find_letter, key);
        if (where == kNone)
        {
            if ((how >> 1 & 1) != 0)
            {
                result = InFont(key);
                if (result == 0)
                    result = InFont(ofFont | kBox);
                if (result == 0)
                    result = InFont(ofFont);
                if (result == kFound)
                {
                    // Keep a copy
                    const uint32_t from = Load32(pictureAt);
                    where = Call(ctx, base, font_letter_keep, asks, key, from, uint32_t(Load16(from + 2)), Load32(size));
                    if (where == kNone)
                        result = 0;
                    else
                        picture = Block() + 12;
                }
                else if (result == 0)
                    where = Call(ctx, base, font_letter_keep, asks, key, 0u, 0u, 0u);  // remember that there is none
            }
        }
        else
        {
            // It is kept. It has no size as long as it is on its way
            if (Load16(Block() + 14) != 0)
            {
                result = kFound;
                picture = Block() + 12;
            }
        }
        if (where != kNone)
        {
            // It was used just now, so it stays the longest
            Store32(Block() + 4, Load32(TlsSlot(ctx, tls::kFontCache)));
            Store32(Entry() + 20, Load32(Load32(TlsSlot(ctx, tls::kFontCache) + 12) + 68));
        }
    }
    else
    {
        result = InFont(key);
        picture = Load32(pictureAt);
    }
    if (result != kFound)
        return result;
    if (letterTo != 0)
        Store32(letterTo, key);
    if (whereTo != 0)
        Store32(whereTo, where);
    if (pictureTo != 0)
        Store32(pictureTo, picture);
    return result;
})

// Turns a direction towards another one, faster and faster and then slower again, so that it doesn't begin or stop with a jolt.
//   In:  r3 the direction, which is changed; r4 where it should look; r6 how it turns now (an axis; its length is how fast), which is
//        changed too; f1 the time that has passed; f2 how fast it may turn, and f3 how much that may change
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820ED2D8, direction_turn_smoothly, {
    constexpr uint32_t kAlmostAll = 0x82024264;  // 5.0
    const uint32_t direction = ctx.r3.u32, goal = ctx.r4.u32, turning = ctx.r6.u32;
    const double time = ctx.f1.f64, change = ctx.f3.f64;
    double speed = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const double zero = Real(kZero);
    // It is there: look exactly at it, and stand still
    const auto Arrive = [&] {
        Copy(turning, kZeroVector, 12);
        Copy(direction, goal, 12);
        return ctx.r3.u32;
    };
    // No speed is given: it jumps there
    if (!(change > zero) && !(speed > zero))
        return Arrive();
    const Vector from = ReadVector(direction), to = ReadVector(goal);
    // How far is it still? The angle between both, from its cosine
    const double same = Single(from.x * to.x + Single(from.z * to.z + Single(to.y * from.y)));
    Fractions(ctx, Between(same, Real(kMinusOne), Real(kOne)));
    Call(ctx, base, game_acos);
    // Only so fast that it can still stop in time
    const double canStop = Single(Single(Single(ctx.f1.f64) * change) * Real(kTwo));
    if (canStop < Single(speed * speed))
        speed = Single(std::sqrt(canStop));
    // Which way to turn: around the axis at right angles to both
    const uint32_t axis = frame.Address(0);
    WriteVector(axis, Cross(from, to));
    Call(ctx, base, vector3d_normalize, axis);
    const Vector unit = ReadVector(axis), old = ReadVector(turning);
    const Vector wanted = {Single(unit.x * speed), Single(unit.y * speed), Single(unit.z * speed)};
    WriteVector(axis, wanted);
    // How different is that from how it turns now, and how much may that change in this time?
    const double most = Single(time * change);
    const Vector more = {Single(wanted.x - old.x), Single(wanted.y - old.y), Single(wanted.z - old.z)};
    const double much = Single(more.x * more.x + Single(more.z * more.z + Single(more.y * more.y)));
    // Little enough: turn as wanted. If it is nearly there and slow, it has arrived
    if (much < Single(Single(most * most) * Real(kAlmostAll)))
    {
        if (speed < most)
            return Arrive();
        Copy(turning, axis, 12);
    }
    else
    {
        // Too much: go only a part of the way to the wanted speed
        const double by = Single(most / Single(std::sqrt(much)));
        WriteVector(turning, {Single(more.x * by + old.x), Single(more.y * by + old.y), Single(more.z * by + old.z)});
    }
    // Turn it
    Copy(axis, turning, 12);
    Call(ctx, base, vector3d_normalize, axis);
    const double angle = Single(ctx.f1.f64 * time);
    if (angle == zero)
        return ctx.r3.u32;
    Fractions(ctx, angle);
    Call(ctx, base, math_cosine);
    const double first = Single(ctx.f1.f64);
    Fractions(ctx, angle);
    Call(ctx, base, math_sine);
    Fractions(ctx, Single(ctx.f1.f64), first);
    const uint32_t turned = Call(ctx, base, vector3d_rotate_about_axis, direction, axis);
    return Call(ctx, base, vector3d_normalize, turned);
})

// Works out the ball around a light in which it can be seen, so that the game knows which things it shines on.
//   In:  r3 the light {.., +4 its tag, .., +20 the middle, +32 how large, +36 and +48 the same for lights to all sides, +52 the middle
//        again, .., +124 the place, +136 forward, +148 how large another ball is that it has, +152 where, .., +176 up}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82334538, light_update_ball, {
    constexpr uint32_t kLightSize = 228;
    constexpr uint32_t kSigns = 0x820585D0;  // -1 and 1
    const uint32_t handle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t light = TlsElement(ctx, tls::kLights, handle, kLightSize), tag = TagData(Load32(light + 4));
    const uint32_t ahead = frame.Address(0), shape = frame.Address(16);
    const double zero = Real(kZero);
    Call(ctx, base, light_get_shape, handle, shape);
    // Its own middle, or that of the other ball if there is one
    const auto SetMiddle = [&] { Copy(light + 20, Real(light + 148) > zero ? light + 152 : light + 124, 12); };
    if (int16_t(Load32(shape)) == 0)
    {
        // It shines to all sides
        const double one = Real(shape + 4), other = Real(shape + 8), far = one > other ? one : other, more = Real(light + 148);
        StoreFloat(light + 32, more > zero ? Single(more + far) : far);
        SetMiddle();
        StoreFloat(light + 48, Real(light + 32));
        Copy(light + 36, light + 20, 12);
    }
    else
    {
        // It shines in one direction, like a torch: the ball has to reach the farthest corner
        Fractions(ctx, Real(light + 188));
        Call(ctx, base, projected_light_describe, light + 124, light + 136, light + 164, light + 176, 0u, Load32(tag + 108), shape);
        const double far = Real(shape + 20), wide = Single(Single(Real(shape + 76) * far) * Real(kTwo) + Real(shape + 88));
        Copy(ahead, shape + 60, 12);
        Call(ctx, base, vector3d_normalize, ahead);
        const Vector front = ReadVector(ahead), look = ReadVector(shape + 60), side = ReadVector(shape + 28);
        const Vector up = ReadVector(light + 176);
        // To which side does a direction go: 1, or -1 for backwards
        const auto Sign = [&](const Vector& v) {
            const double same = Single(look.x * v.x + Single(v.y * look.y + Single(v.z * look.z)));
            return ppc::Fsel(Real(kSigns + (same < zero ? 0 : 4)), Real(kOne), Real(kMinusOne));
        };
        const double half = Real(kHalf), high = Single(Real(shape + 84) * wide);
        const double toSide = Single(Single(Sign(side) * wide) * half), toUp = Single(Single(Sign(up) * high) * half);
        const auto Corner = [&](double f, double s, double u) {
            return Single(u * toUp + Single(s * toSide + Single(f * far)));
        };
        const Vector corner = {Corner(front.x, side.x, up.x), Corner(front.y, side.y, up.y), Corner(front.z, side.z, up.z)};
        const double length =
            Single(corner.x * corner.x + Single(corner.z * corner.z + Single(corner.y * corner.y)));
        StoreFloat(light + 32, Single(std::sqrt(length)));
        SetMiddle();
    }
    Copy(light + 52, light + 20, 12);
    Call(ctx, base, light_update_bounding_sphere, handle);
    return ctx.r3.u32;
})

// Tells the game's web server when one of the four local players has reached a higher skill (the rank for playing against others), one
// step per tick for each player: wait until they are signed in, watch, and send.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823C6338, players_send_highest_skill, {
    constexpr uint32_t kEntrySize = 2336, kEntryCount = 4;
    constexpr uint32_t kProfileSize = 4056;
    constexpr uint32_t kAddressText = 0x820453A8;                     // "/gameapi/UserUpdatePlayerStats.ashx?.."
    constexpr uint32_t kTimeLimit = 600, kSignedIn = 2, kReady = 3;
    constexpr uint32_t kWaits = 0, kWatches = 1, kSends = 2;          // the steps
    constexpr uint32_t kMemberSize = 312;
    GuestFrame frame(ctx, base, 432);
    const uint32_t sessionAt = frame.Address(0), request = frame.Address(16);
    // {used, +4 which controller, +8 the player's number online, .., +48 how far the sign-in is, .., +520 a request to the server,
    //  .., +2160 how that is going, .., +2328 the step, +2332 the skill}
    const auto Profile = [&](uint32_t entry) { return kUserFilesUsers + Load32(entry + 4) * kProfileSize; };
    const auto IsSignedIn = [&](uint32_t entry) { return Call(ctx, base, user_report_get_state, Load32(entry + 4)) == kSignedIn; };
    const auto Send = [&](uint32_t entry) {
        Store8(request, 0);
        for (const auto& [at, value] : {std::pair{256u, 0u}, {260u, 0u}, {264u, kTimeLimit}, {268u, 0u}})
            Store32(request + at, value);
        const uint32_t skill = Load32(entry + 2332);
        Call(ctx, base, text_print_256, request, kAddressText, Whole{Load64(entry + 8)}, skill);
        Store32(request + 260, 0);
        Store32(request + 256, 2);
        Store32(request + 268, 1);
        Call(ctx, base, wanted_file_set, entry + 520, request);
        Call(ctx, base, wanted_file_step, entry + 520);
        if (Call(ctx, base, level_of_eight_to_five, Load32(entry + 2160)) == 1)
            return false;  // still on its way
        if (!IsSignedIn(entry))
        {
            Store32(entry + 2328, kWaits);
            return false;
        }
        if (const uint32_t profile = Profile(entry); (Load8(profile) & 1) != 0)
            Store32(profile + 4048, Load32(entry + 2332));
        Store32(entry + 2328, kWatches);
        return Load32(entry + 48) == kReady;
    };
    const auto Watch = [&](uint32_t entry) {
        if (Load32(entry + 48) != kReady)
            return;
        // Only in a game for ranks, which is running
        Store32(sessionAt, 0);
        if (!True(Call(ctx, base, party_session_find, sessionAt)))
            return;
        const uint32_t session = Load32(sessionAt), state = Load32(session + 0x679F8);
        if (state < 4 || state >= 10 || Load32(session + 24) != 2)
            return;
        const uint32_t playlist = session + 20232 + 0x61C80;
        if ((Load32(playlist + 40) & 1) == 0)
            return;
        const uint32_t rules = playlist + 44, members = session + 32;
        if (Load8(rules + 3) == 0)
            return;
        // Find this player among those who play, and see whether the skill has risen
        for (uint32_t i = Call(ctx, base, bit_vector16_first_set_4524, members); i != kNone; i = Call(ctx, base, bit_vector16_next_set_4524,
            members, i))
        {
            const uint32_t member = members + i * kMemberSize;
            if (Load32(member + 4540) != Load32(members + 19060) || Load64(member + 4624) != Load64(entry + 8) ||
                Load8(member + 4816) == 0 || Load16(member + 4734) != Load16(rules))
                continue;
            const uint32_t skill = Load32(member + 4820);
            if (int32_t(skill) <= int32_t(Load32(entry + 2332)))
                continue;
            Store32(entry + 2332, skill);
            Call(ctx, base, wanted_file_end, entry + 520);
            Store32(entry + 2328, kSends);
        }
    };
    // One step for each player
    for (uint32_t i = 0; i < kEntryCount; ++i)
    {
        const uint32_t entry = kNetworkSavesUsers + i * kEntrySize;
        if (Load8(entry) == 0)
            continue;
        const uint32_t step = Load32(entry + 2328);
        if (step == kWaits)
        {
            if (!IsSignedIn(entry))
                continue;
            const uint32_t profile = Profile(entry);
            Store32(entry + 2332, (Load8(profile) & 1) != 0 ? Load32(profile + 4048) : 1);
            Store32(entry + 2328, kWatches);
        }
        else if (step == kWatches)
            Watch(entry);
        else if (step == kSends && Send(entry))
            Call(ctx, base, user_record_refresh, i);
    }
    return ctx.r3.u32;
})

// Prepares one of the pieces of a glowing ring, such as in the display inside of the helmet: where it is on the ring, and how bright,
// and draws it.
//   In:  r3 which piece (50 make the full ring); f1 how much is gone (0 to 1); f2 how large; r7 a place for the description
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8249FEC8, visor_ring_piece_draw, {
    constexpr uint32_t kPieceAngle = 0x82058AD0;  // 0.12566371: 1/50 of a full turn
    constexpr uint32_t kForward = 0x8203AACC, kLeft = 0x8203AAD8, kUp = 0x8203AAE4, kSizePart = 0x820271B8;  // 0.45
    constexpr uint32_t kOneExactly = 0x82000C88;
    constexpr uint32_t kRed = 0x82022518, kGreen = 0x82022514, kBlue = 0x820265BC;  // 0.3, 0.6, 0.9
    const uint32_t piece = ctx.r3.u32, out = ctx.r7.u32;
    const double gone = ctx.f1.f64, size = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    const uint32_t left = frame.Address(0), forward = frame.Address(16), place = frame.Address(32), up = frame.Address(48);
    const uint32_t matrix = frame.Address(64), shape = frame.Address(128);
    Copy(forward, kForward, 12);
    Copy(up, kUp, 12);
    Copy(left, kLeft, 12);
    // Where the piece is on the ring
    const double angle = Single(Float(int32_t(piece)) * Real(kPieceAngle)), half = Real(kHalf), zero = Real(kZero);
    Fractions(ctx, angle);
    Call(ctx, base, math_sine);
    const double wide = Single(Single(Real(kDisplayNow + 136) * half) * Single(ctx.f1.f64));
    Fractions(ctx, angle);
    Call(ctx, base, math_cosine);
    const double halfWidth = Single(Real(kDisplayNow + 136) * half), halfHeight = Single(Real(kDisplayNow + 140) * half);
    const double high = Single(halfHeight * Single(ctx.f1.f64)), wide2 = Single(wide * wide);
    const double x = Single(halfWidth + wide), y = Single(halfHeight + high);
    WriteVector(place, {x, y, zero});
    // It is turned towards the middle
    WriteVector(left, {Single(x - halfWidth), Single(y - halfHeight), zero});
    const double far = Single(std::sqrt(Single(high * high + wide2)));
    Call(ctx, base, vector3d_normalize, left);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(left + i, -Real(left + i));
    // The matrix {how large, +4 forward, +16 left, +28 up, +40 the place}
    WriteVector(forward, Cross(ReadVector(left), ReadVector(up)));
    StoreFloat(matrix, Real(kOne));
    Copy(matrix + 4, forward, 12);
    Copy(matrix + 16, left, 12);
    Copy(matrix + 28, up, 12);
    Copy(matrix + 40, place, 12);
    Call(ctx, base, chud_draw_state_initialize, shape, 11u);
    // What the drawing has to know: how large and how bright
    const double large = Single(Single(far * size) * Real(kSizePart));
    const double bright = Single((std::bit_cast<double>(Load64(kOneExactly)) - gone) * -far);
    for (const uint32_t at : {0u, 4u, 8u, 20u, 28u, 32u, 36u, 40u})
        StoreFloat(out + at, zero);
    StoreFloat(out + 12, large);
    StoreFloat(out + 16, large);
    StoreFloat(out + 24, bright);
    Store32(out + 44, kNone);
    Store32(out + 48, 1);
    StoreFloat(shape + 8, zero);
    StoreFloat(shape + 12, Real(kRed));
    StoreFloat(shape + 16, Real(kGreen));
    StoreFloat(shape + 20, Real(kBlue));
    Call(ctx, base, bitmap_get_image_texture, Load32(Load32(kDisplaySettings) + 220), 0u, out + 44, place, 0u);
    Store32(out + 48, 1);
    if (True(Call(ctx, base, visor_part_prepare, shape, 0u)))
        Call(ctx, base, visor_piece_draw, out, matrix, 0u, 0u);
    return ctx.r3.u32;
})

// Which way should somebody go so as not to run into others? Adds up a push away from each player, each big thing that moves, and the
// edge of the own group's place.
//   In:  r3 the group {.., +28 how many others there are, +32 the middle of its place, +44 how large, +48 whether it has one}; r4 its
//        settings {.., +10 bits: 32 = keep away from big things too}; r5 how strong {.., +12 and +16 slowest and fastest, .., +24 how far
//        it looks, +28 how hard it pushes}; r6 the one who goes {.., +11 the team}; r7 where they are; r8 how near the nearest is (0 to
//        1); r9 the way; on the stack: how fast
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8255CA40, flock_member_avoid_others, {
    constexpr uint32_t kFarDefault = 0x820242D4;  // 3
    const uint32_t group = ctx.r3.u32, settings = ctx.r4.u32, strength = ctx.r5.u32, member = ctx.r6.u32, place = ctx.r7.u32;
    const uint32_t nearTo = ctx.r8.u32, way = ctx.r9.u32, speedTo = Load32(ctx.r1.u32 + 84);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t nearest = frame.Address(0), search = frame.Address(16), offset = search;
    const double zero = Real(kZero), one = Real(kOne);
    StoreFloat(nearest, zero);
    Copy(way, kZeroVector, 12);
    // How far it looks: from the settings, or else 3
    const double far = Real(strength + 24) > zero ? Real(strength + 24) : Real(kFarDefault);
    // Adds the push away from one body
    const auto Avoid = [&](uint32_t body) {
        if (body == kNone)
            return;
        Fractions(ctx, far);
        Call(ctx, base, avoidance_push_add, uint32_t(Load8(member + 11)), body, 0u, place, way, nearest);
    };
    // Keep away from all characters of players
    if (Short(group + 28) > 0)
    {
        BeginTableSearch(search + 4, TlsSlot(ctx, tls::kPlayers));
        const auto Next = [&] {
            const uint32_t entry = Call(ctx, base, data_iterator_next, search + 4);
            Store32(search, entry);
            return entry;
        };
        for (uint32_t entry = Next(); entry != 0; entry = Next())
            Avoid(Load32(entry + 40));
    }
    // And from big things that move, if the settings say so
    if ((Load16(settings + 10) & 32) != 0)
    {
        // (While the characters of the game are switched off, no search is begun, but the original looks for the next one all the same: the
        // search among the players is at its end, and so nothing is found)
        if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        {
            Store8(search + 16, 1);
            BeginTableSearch(search + 4, TlsSlot(ctx, tls::kActors));
        }
        while (const uint32_t entry = Call(ctx, base, ai_iterator_next_marked, search))
            Avoid(Load32(entry + 20));
    }
    double near = Real(nearest);
    if (Short(group + 48) > 0)
    {
        // The other way round: it is pushed out of the place, harder the deeper it is inside
        const Vector middle = ReadVector(group + 32), here = ReadVector(place);
        const Vector away = {Single(middle.x - here.x), Single(middle.y - here.y), Single(middle.z - here.z)};
        WriteVector(offset, away);
        Call(ctx, base, vector3d_normalize, offset);
        const double distance = ctx.f1.f64, size = Real(group + 44), reach = Single(size * far);
        double part = zero;
        if (distance < reach)
            part = one;
        else if (const double outer = Single(reach * Real(kTwo)); distance < outer)
            part = Single(Single(outer - distance) / reach);
        if (part > zero)
        {
            const double push = Single(size * part);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(way + i, Single(Real(offset + i) * -push + Real(way + i)));
            if (push > near)
                near = push;
        }
    }
    if (near > zero)
    {
        // As long as the settings say, and as fast as it is near
        Call(ctx, base, vector3d_normalize, way);
        const double length = Single(Real(strength + 28) * near);
        StoreFloat(nearTo, near);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(way + i, Single(Real(way + i) * length));
        const double most = near > one ? one : near, slow = Real(strength + 12);
        StoreFloat(speedTo, Single(Single(Real(strength + 16) - slow) * most + slow));
    }
    return ctx.r3.u32;
})

// From where, and in which direction, does an AI character shoot when it leans out of its cover at a certain place? The map says for
// each such place to which side one can lean.
//   In:  r3 the character; r4 which place; r5, r6 and r7 where the results go, or 0 {the point, +12 where in the level's walkable
//        ground}; {the direction}; {1 = to one side, 2 = to the other, 3 = over the top, -1 = none of them}
//   Out: r3 = 1 if it can
// (name unconfirmed)
H3_REPLACE_INT(8256A748, actor_get_lean_place, {
    constexpr uint32_t kUp = 0x8203AAE4, kToOneSide = 0x8202AAF0, kToOther = 0x8203385C;  // {0, 0, 1}, -0.2, 0.2
    constexpr uint32_t kReach = 0x820271BC;  // 0.35
    constexpr uint32_t kOneSide = 1, kOtherSide = 2, kOver = 4;  // bits of a place
    const uint32_t handle = ctx.r3.u32, which = ctx.r4.u32, pointTo = ctx.r5.u32, directionTo = ctx.r6.u32, sideTo = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t direction = frame.Address(0), point = frame.Address(16), matrix = frame.Address(32), turn = frame.Address(96);
    // {.., +12 where in the walkable ground, +18 bits, .., +24 how high, .., +36 to which side it looks}
    const uint32_t place = Call(ctx, base, firing_position_get, which);
    if (handle == kNone || Load16(place + 18) == 0 || !True(Call(ctx, base, firing_point_direction_get, place, point)))
        return 0;
    // The place's own directions: straight up, and turned as the map says
    Call(ctx, base, matrix4x3_from_vector_to_vector, matrix, kUp, point);
    Fractions(ctx, Real(place + 36));
    Call(ctx, base, math_cosine);
    const double sine = Single(ctx.f1.f64);
    Fractions(ctx, Real(place + 36));
    Call(ctx, base, math_sine);
    Fractions(ctx, Single(ctx.f1.f64), sine);
    Call(ctx, base, matrix4x3_from_axis_angle, turn, kUp);
    Call(ctx, base, matrix4x3_multiply, matrix, turn, matrix);
    // Level, and only if it has a body
    const double zero = Real(kZero);
    Copy(direction, matrix + 4, 12);
    StoreFloat(direction + 8, zero);
    if (Load32(Actor(ctx, handle) + 20) == kNone)
        return 0;
    Call(ctx, base, vector3d_normalize, direction);
    if (!(ctx.f1.f64 > zero))
        return 0;
    const uint32_t ground = Load16(place + 12);
    Call(ctx, base, reference_frame_vector_to_local, ground, direction, direction);
    Fractions(ctx, Real(kReach));
    Call(ctx, base, ai_sector_path_test, place, Load32(place + 24), Load32(kUsualPathSettings), direction, 0u, 0u, matrix);
    const uint32_t bits = Load16(place + 18);
    uint32_t side = kNone;
    if ((bits & kOver) == 0)
    {
        double by = zero;
        if ((bits & kOneSide) == 0)
        {
            if ((bits & kOtherSide) != 0)
            {
                side = 2;
                by = Real(kToOther);
            }
        }
        else
        {
            side = 1;
            by = Real(kToOneSide);
        }
        // Straight to the side is at right angles to the ground's up and to where it looks
        if (!True(Call(ctx, base, reference_frame_vector_to_local, uint32_t(Load16(place + 12)), kUp, point)))
            return 0;
        const Vector aside = Cross(ReadVector(point), ReadVector(direction));
        WriteVector(point, {Single(aside.x * by + Real(matrix + 4)), Single(aside.y * by + Real(matrix + 8)),
                            Single(aside.z * by + Real(matrix + 12))});
    }
    else
    {
        side = 3;
        Copy(point, matrix + 4, 12);
    }
    if (pointTo != 0)
    {
        const uint32_t end = Load16(place + 14), start = Load16(place + 12);
        Copy(pointTo, point, 12);
        Store16(pointTo + 14, end);
        Store16(pointTo + 12, start);
    }
    if (directionTo != 0)
        Copy(directionTo, direction, 12);
    if (sideTo != 0)
        Store8(sideTo, side);
    return 1;
})

// Collects an object, and everything that is fastened to it, for drawing. Each gets an entry in the list of what this frame draws.
//   In:  r3 the object; r4 for the last step; f1 and f2 how far away it may be; r7 counts the objects; r8 whether to test if it is
//        within certain spaces; r9 whether this player may be left out, r10 which player
//   Out: r3 = the entry's number, or -1
// (name unconfirmed)
H3_REPLACE_INT(8215A168, object_collect_for_drawing, {
    constexpr uint32_t kEntrySize = 88;
    constexpr uint32_t kFarthest = 2, kOwnLight = 4, kNoShadow = 8, kInside = 1;  // bits of an entry
    const uint32_t handle = ctx.r3.u32, how = ctx.r4.u32, counter = ctx.r7.u32, testsSpaces = ctx.r8.u32;
    const uint32_t mayLeaveOut = ctx.r9.u32, player = ctx.r10.u32;
    const double near = ctx.f1.f64, far = ctx.f2.f64;
    GuestFrame frame(ctx, base, 160);
    if ((mayLeaveOut & 0xFF) != 0 && True(Call(ctx, base, view_object_is_own, player, handle)))
        return kNone;
    const uint32_t number = Load16(kRenderObjects + 12294);
    if (number >= Load16(kRenderObjects + 12292))
        return kNone;  // the list is full
    Store16(kRenderObjects + 12294, number + 1);
    const uint32_t entry = kRenderObjects + 12296 + number * kEntrySize, object = Data(ctx, handle);
    // What its model says
    uint32_t bits = 0;
    if (const uint32_t model = Load32(TagData(Load32(object)) + 64); model != kNone)
        bits = Load32(TagData(model) + 232);
    bool inside = true;
    if ((testsSpaces & 0xFF) != 0)
        if (const uint32_t spaces = Load32(kViewNotesPlace); Short(spaces) > 0)
        {
            const uint32_t middle = frame.Address(0);
            const double size = Real(object + 44);
            Copy(middle, object + 32, 12);
            Fractions(ctx, size);
            inside = Call(ctx, base, visible_shape_test_ball, spaces + 160, middle) != 0;
        }
    Call(ctx, base, draw_entry_clear, entry);
    Store32(entry + 76, handle);
    const auto SetBit = [&](uint32_t bit, bool on) {
        const uint32_t before = Load8(entry + 84);
        Store8(entry + 84, on ? before | bit : before & ~bit);
    };
    SetBit(kInside, inside);
    SetBit(kFarthest, Load32(object + 232) != kNone);
    SetBit(kOwnLight, (bits >> 1 & 1) != 0);
    SetBit(kNoShadow, (bits >> 2 & 1) != 0);
    Fractions(ctx, near, far);
    if (True(Call(ctx, base, object_prepare_drawing, handle, 0u, 0u, how, entry)))
        Store16(counter, Load16(counter) + 1);
    else
        Store16(kRenderObjects + 12294, Load16(kRenderObjects + 12294) - 1);  // it isn't drawn: take it out again
    // Those that are fastened to it: the first one, and from there each next one
    for (uint32_t child = Load32(object + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
    {
        Fractions(ctx, near, far);
        Call(ctx, base, object_collect_for_drawing, child, how, 0u, 0u, counter, testsSpaces, mayLeaveOut, player);
    }
    return number;
})

// Moves one of the sound channels on: lets go of pieces that have been played, takes the next one, and counts how far the sound is.
//   In:  r3 which channel {the sound, .., +9 it stands still, .., +12 which voice, +16 how far, .., +24 and +26 which part of now and
//        next, +28 and +32 the piece of now and next}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A7410, sound_channel_advance, {
    constexpr uint32_t kChannelSize = 36;
    constexpr uint32_t kVoiceSize = 32;
    constexpr uint32_t kRates = 0x82039274;    // how many points per second, for each kind: 22050, 44100, 32000
    constexpr uint32_t kFullRate = 0x82000D20;  // 44100
    constexpr uint32_t kFromNatural = 0x82000D50, kToNatural = 0x820391DC;  // 1 / ln 2 and ln 2
    const uint32_t channel = Load32(kSoundChannels) + uint32_t(int32_t(int16_t(ctx.r3.u32))) * kChannelSize;
    const uint32_t voice = uint32_t(Short(channel + 12)) * kVoiceSize;
    if (Load16(channel + 12) == 0xFFFF || Load8(channel + 9) != 0 || Load32(channel + 28) == 0)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const auto PartOf = [&](uint32_t piece, uint32_t part) {
        const uint32_t index = Load32(piece + 8) + uint32_t(int32_t(int16_t(part)));
        return index * 20 + Load32(Load32(kSoundTags) + 152);
    };
    // How many pieces the voice still has to play
    int32_t waiting = Short(kSoundPlaces + voice) >> 12;
    if (Load32(channel + 32) != 0 && waiting < 5)
    {
        // The piece of now is done: go on with the next one
        Call(ctx, base, recording_use_ended, PartOf(Load32(channel + 28), Load16(channel + 24)));
        const uint32_t piece = Load32(channel + 28);
        const int32_t part = Short(channel + 24);
        const bool more = piece != 0 && part < int32_t(Load16(piece + 12)) - 1;
        if (!more || int16_t(part + 1) == -1)
            StoreFloat(channel + 16, Real(kZero));  // that was its last part, so the time starts again
        const uint32_t next = Load32(channel + 32), nextPart = Load16(channel + 26);
        Store32(channel + 32, 0);
        Store16(channel + 26, kNone);
        Store32(channel + 28, next);
        Store16(channel + 24, nextPart);
        if ((Call(ctx, base, sound_data_request, kNone, PartOf(next, nextPart), 0u) >> 1 & 1) == 0)
            waiting = 0;  // it isn't in memory
    }
    if (Load32(channel + 28) != 0 && waiting < 4)
    {
        Call(ctx, base, recording_use_ended, PartOf(Load32(channel + 28), Load16(channel + 24)));
        Store32(channel + 28, 0);
        Store16(channel + 24, kNone);
    }
    const uint32_t voiceNow = uint32_t(Short(channel + 12)) * kVoiceSize;
    if (Short(kSoundPlaces + voiceNow) >> 12 <= 0)
        return ctx.r3.u32;
    // How fast is it played, compared to how it was recorded? The voice has it as a power of 2
    const uint32_t pitchAt = frame.Address(0), kinds = Load32(Load32(kSoundTags) + 4);
    const uint32_t sound = Load32(Load32(Load32(kPlayedSounds) + 68) + (Load32(channel) & 0xFFFF) * 192 + 12);
    const int32_t kind = Byte(kinds + uint32_t(Short(TagData(sound) + 4)) * 3);
    Call(ctx, base, voice_pass_on_value, Load32(kSoundVoiceNumbers + voiceNow), pitchAt);
    const double rate = double(Load32(kRates + uint32_t(kind) * 4));
    Fractions(ctx, std::bit_cast<double>(Load64(kFullRate)) / rate);
    Call(ctx, base, game_log);
    const double recorded = Single(ctx.f1.f64 * std::bit_cast<double>(Load64(kFromNatural)));
    Fractions(ctx, Single(Single(Real(pitchAt) - recorded) * Real(kToNatural)));
    Call(ctx, base, game_exp);
    StoreFloat(channel + 16, Single(Real(Load32(kSoundSystem) + 608) * Single(ctx.f1.f64) + Real(channel + 16)));
    return ctx.r3.u32;
})

// In a multiplayer game, takes away a thing (a weapon or vehicle) that players have left lying around, once its "abandonment time"
// is over. A new one can appear at its usual place then. That happens at once while there are fewer of its kind than the map's
// least number, and not at all while there are as many as its largest number.
//   In:  r3 the note about the thing {bits, +4 its number in the map's list, +8 the object, +12 how many ticks are left;
//        32767 = not begun, -32768 = for ever}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82273898, abandoned_object_update, {
    constexpr uint32_t kNames = 0x10538, kEntries = kNames + 8192, kEntryCount = 512, kEntrySize = 12;
    constexpr uint32_t kNotBegun = 0x7FFF, kForEver = 0x8000;
    const uint32_t note = ctx.r3.u32, listNumber = Load32(note + 4), object = Load32(note + 8);
    ctx.r3.u64 = listNumber;  // what the original leaves if it calls nobody
    if (listNumber == kNone)
        return listNumber;
    GuestFrame frame(ctx, base, 80);
    // Find it in the list of what the map puts there {the object, .., +6 whether somebody has moved it}
    uint32_t entry = 0;
    if (object != kNone)
        for (uint32_t i = 0; i < kEntryCount && entry == 0; ++i)
            if (const uint32_t at = TlsSlot(ctx, tls::kGameEngineGlobals) + kEntries + i * kEntrySize; Load32(at) == object)
                entry = at;
    // Has somebody moved it, is it hidden (somebody carries it, for example), and does it lie still?
    const bool moved = entry != 0 && Load8(entry + 6) != 0;
    const bool hidden = entry != 0 && (Load32(Data(ctx, Load32(entry)) + 276) >> 2 & 1) != 0;
    const bool rests = entry != 0 && (Load32(Data(ctx, Load32(entry)) + 172) >> 9 & 1) != 0;
    // Does time run for it? Yes if it has begun already, if it was moved and lies still, or if it is hidden, as its bits allow
    const uint32_t bits = Load8(note), left = Load16(note + 12);
    const bool counts = entry == 0 || left != kNotBegun || (moved && rests && (bits >> 2 & 1) != 0) ||
                        (hidden && (bits >> 3 & 1) != 0);
    const uint32_t atOnce = frame.Address(0);
    Store8(atOnce, 0);
    if (counts)
    {
        if (left == kNotBegun)
        {
            // Begin to count: for how long does it stay? 0 = don't
            const uint32_t ticks = Call(ctx, base, map_item_get_abandonment_time, listNumber);
            Store16(note + 12, ticks);
            if ((ticks & 0xFFFF) == 0)
            {
                Store8(note, 0);
                Store16(note + 12, 0);
                Store32(note + 4, kNone);
                Store32(note + 8, kNone);
            }
            if (const uint32_t now = Load32(note + 4); now != kNone)
                Call(ctx, base, map_variant_remove_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, now, 1u);
        }
        else
            // One tick less. "For ever" stays as it is
            Store16(note + 12, left == kForEver ? left : left - 1);
    }
    const uint32_t now = Load32(note + 4);
    // (its note was cleared just now)
    if (now == kNone)
        return ctx.r3.u32;
    const auto Index = [](uint32_t handle) { return uint32_t(int32_t(int16_t(handle))); };
    // May it go? That depends on how many of its kind there are. atOnce = there are too few, so don't wait
    bool allowed = false;
    if (entry == 0 || moved || hidden)
        allowed = True(Call(ctx, base, map_may_hold_one_more, TlsSlot(ctx, tls::kGameEngineGlobals) + kNames, Index(now), atOnce));
    // Take it away, and clear the note
    if (allowed && (Short(note + 12) <= 0 || Load8(atOnce) != 0))
        Call(ctx, base, clean_up_replace_oldest, TlsSlot(ctx, tls::kGameEngineGlobals) + kNames, Index(Load32(note + 4)), note);
    return ctx.r3.u32;
})

// Works out what a hit does to an object: gathers everything about it into one description, and gives that to the function for this
// kind of object.
//   In:  r3 the object; r4 the hit {its tag, +4 bits, +8 and +48 places, +60 and +72 directions, +84 how hard times +92 how much,
//        ..}; r5 what else is known {.., +8 which part of the body, +16 which material, .., +48 bits, ..}; r6 where the description goes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82339C80, object_describe_hit, {
    constexpr uint32_t kBodiesAndVehicles = 0x1003, kOtherThings = 0x800;  // types, one bit each
    constexpr uint32_t kKills = 1024;
    const uint32_t handle = ctx.r3.u32, hit = ctx.r4.u32, more = ctx.r5.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const double zero = Real(kZero);
    const uint32_t tag = Load32(hit), bits = Load32(hit + 4), moreBits = Load32(more + 48), object = Data(ctx, handle);
    const double first = Real(more + 40), second = Real(more + 32);
    // Copy what is known already: how much damage, how hard it pushes, where it hit, which part of the body and which material
    Store32(out + 4, 0);
    StoreFloat(out + 48, Single(Real(hit + 92) * Real(hit + 84)));
    StoreFloat(out + 52, Real(hit + 88));
    StoreFloat(out + 72, Real(hit + 96));
    StoreFloat(out + 64, first);
    StoreFloat(out + 68, second);
    Copy(out + 36, hit + 48, 12);
    Copy(out + 12, hit + 8, 12);
    Store32(out + 56, uint32_t(Short(more + 8)));
    Store16(out + 60, Load32(more + 16));
    Store32(out + 76, 0);
    Store32(out + 80, Load32(more + 52));
    Store32(out + 8, tag);
    // Neither of the two numbers is given: then a third one counts instead of the first
    if (first == zero && second == zero && Real(more + 36) > zero)
        StoreFloat(out + 64, Real(more + 36));
    // From where it comes: for an explosion that is another direction than for a shot
    Copy(out + 24, (bits & 1) != 0 && (bits & 0x100) == 0 ? hit + 72 : hit + 60, 12);
    // Hits that always kill: the hit says so itself, or its tag is of kind 3
    Store8(out, Load8(hit + 136));
    if (Load8(hit + 105) != 0 || (tag != kNone && Load16(TagData(tag) + 16) == 3))
        Store32(out + 4, kKills);
    // The same facts have other bits in the description
    const auto Note = [&](bool is, uint32_t bit) {
        if (is)
            Store32(out + 4, Load32(out + 4) | bit);
    };
    Note((moreBits & 1) != 0, 1);
    Note((moreBits & 4) != 0, 512);
    Note((moreBits & 8) != 0, 2);
    Note((bits & 0x80) != 0, 2048);
    Note((bits & 1) != 0, 4);
    Note((moreBits & 0x10) != 0, 16);
    Note((bits & 0x10) != 0, 32);
    Note((moreBits & 0x40) != 0, 64);
    Note((bits & 0x2000) != 0, 256);
    Note((moreBits & 0x100) != 0, 128);
    // (the last one is not a bit of the hit, but a number above zero)
    Note(Real(more + 24) > zero, 8);
    // Now the kind of object decides: characters and vehicles, or other things
    const uint32_t type = ShiftBit(uint32_t(Byte(object + 154)));
    if ((type & kBodiesAndVehicles) == 0)
    {
        if ((type & kOtherThings) != 0)
            Call(ctx, base, object_begin_waiting_time, handle, moreBits, hit, out);
    }
    else
        Call(ctx, base, object_react_to_hit, handle, moreBits, hit, out);
    return ctx.r3.u32;
})

// A body jumps: gives it at least the speed upwards that its tag asks for, with the sound, the animation and what else belongs to it.
//   In:  r3 the body
//   Out: r3 = 1 if it did, 0 if it is in the air already or can't
// (name unconfirmed)
H3_REPLACE_INT(82384E48, biped_jump, {
    constexpr uint32_t kEffectPlace = 0x82029720;
    constexpr uint32_t kFrom = 76, kTo = 77;        // two states of the animation: getting ready to jump
    const uint32_t handle = ctx.r3.u32, body = Data(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t movement = body + uint32_t(Short(body + 358)), animation = body + uint32_t(Short(body + 336));
    if (Load16(movement + 32) == 1 || Load8(body + 1218) == 6)
        return 0;
    const uint32_t velocity = frame.Address(48), wanted = frame.Address(16), own = frame.Address(32), ground = frame.Address(64);
    const double one = Real(kOne);
    double speed = Real(TagData(Load32(body)) + 792);
    Call(ctx, base, object_get_center_of_mass, handle, velocity);  // the middle of the body
    // it stands on something that moves
    const bool moves = True(Call(ctx, base, object_early_mover_transform_point, handle, velocity, ground, own, 0u, 1u));
    if (Load32(body + 380) != kNone)
        speed = Single(Single(ppc::Fnmsub(Real(Load32(Load32(kGameGlobalsTag) + 348) + 56), Real(body + 912), one)) * speed);  // it is dazed
    Call(ctx, base, object_get_velocities, handle, velocity, 0u);
    const Vector below = ReadVector(ground), up = ReadVector(body + 108);
    Copy(wanted, velocity, 12);
    Copy(own, velocity, 12);
    // How fast does it go up already, compared to what it stands on?
    Vector now = ReadVector(own);
    if (moves)
        now = {Single(now.x - below.x), Single(now.y - below.y), Single(now.z - below.z)};
    const double rises = Single(up.x * now.x + Single(up.z * now.z + Single(up.y * now.y)));
    if (rises < speed)
    {
        const double by = Single(speed - rises);
        WriteVector(wanted, {Single(up.x * by + Real(velocity)), Single(up.y * by + Real(wanted + 4)),
                             Single(up.z * by + Real(wanted + 8))});
    }
    uint32_t result = 1;
    if (const uint32_t actor = Load32(body + 364); actor != kNone)
    {
        // An AI character decides itself where to jump to, and how fast
        const uint32_t state = Load32(animation + 144);
        Fractions(ctx, speed);
        result = Call(ctx, base, actor_get_jump_speed, actor, handle, state == kFrom || state == kTo ? 1u : 0u, 0u, wanted);
        if (True(result) && moves)
            WriteVector(wanted, {Single(Real(wanted) + below.x), Single(Real(wanted + 4) + below.y),
                                 Single(Real(wanted + 8) + below.z)});
    }
    if (!True(result))
        return result;
    const uint32_t falling = Load32(Load32(kGameGlobalsTag) + 372);
    Fractions(ctx, one);
    Call(ctx, base, biped_foot_touches_ground, handle, 4u, 2u);
    Store8(movement + 30, 0);
    Call(ctx, base, object_set_velocities_and_wake, handle, wanted, 0u);
    if (const uint32_t effect = Load32(falling + 36); effect != kNone)
    {
        const Vector look = ReadVector(body + 424);
        WriteVector(ground, {-look.x, -look.y, -look.z});
        Store8(frame.Address(7), 0);
        Fractions(ctx, one, one);
        Call(ctx, base, damage_response_start_for_users, handle, kNone, effect, kEffectPlace, ground, 0u, 0u, 0u);
    }
    return result;
})

// Works out how far a vehicle's wheel (or a rider's body) has to be turned so that it goes where the driver wants, and moves the
// controls there.
//   In:  r3 the vehicle; r4 where it should go; r5 where it looks; f1 and f2 how far the two sticks are pushed; r8 how the wheel turns
//        {the largest angle, +4 the curve}, or 0; r9 how fast {.., +8}, or 0; r10 the first stick {forwards, +4 backwards}, or 0; on
//        the stack: the second one, or 0; whether the wheel turns the other way; where the wheel and the two sticks are kept
//   Out: f1 = the angle
// (name unconfirmed)
H3_REPLACE_FLOAT(820F0E68, vehicle_steer_towards, {
    constexpr uint32_t kLargestAngle = 0x82024F00, kSmallestAngle = 0x82000C20, kSigns = 0x820585D0;  // half a turn; -1 and 1
    constexpr uint32_t kStandsStill = 8;  // in +1096
    const uint32_t handle = ctx.r3.u32, goal = ctx.r4.u32, look = ctx.r5.u32, wheel = ctx.r8.u32, speed = ctx.r9.u32;
    const uint32_t stick = ctx.r10.u32, stack = ctx.r1.u32;
    const double push = ctx.f1.f64, otherPush = ctx.f2.f64;
    const uint32_t otherStick = Load32(stack + 84), wheelAt = Load32(stack + 108), stickAt = Load32(stack + 116);
    const uint32_t otherStickAt = Load32(stack + 124);
    const bool otherWay = Load8(stack + 95) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const double zero = Real(kZero), one = Real(kOne), time = SecondsPerTick(ctx);
    const uint32_t vehicle = Data(ctx, handle);
    // It stands still until its engine runs
    const bool still = (Load16(vehicle + 1096) & kStandsStill) != 0 && !True(Call(ctx, base, vehicle_is_doing_trick, handle)) &&
                       !(Call(ctx, base, unit_get_boost, handle), ctx.f1.f64 > zero);
    const uint32_t bits = Load16(vehicle + 1096);
    Store16(vehicle + 1096, (Load32(vehicle + 392) >> 1 & 1) != 0 ? bits | kStandsStill : bits & ~kStandsStill);
    // The angle between where it looks and where it should go, as seen from above the vehicle
    const Vector to = ReadVector(goal), from = ReadVector(look), up = ReadVector(vehicle + 400), side = Cross(from, to);
    const auto Along = [](const Vector& a, const Vector& b) {
        return Single(a.x * b.x + Single(a.z * b.z + Single(a.y * b.y)));
    };
    Fractions(ctx, Along(up, side), Along(up, to));
    Call(ctx, base, game_atan2);
    double angle = Single(ctx.f1.f64);
    const auto Push = [&](uint32_t settings, double pushed, uint32_t kept) {
        if (settings == 0)
            return;
        const double to = still ? zero : Single(Real(settings + (pushed < zero ? 4 : 0)) * pushed);
        Fractions(ctx, to, one, time);
        Call(ctx, base, real_drive_to_target, kept, settings);
    };
    Push(stick, push, stickAt);
    Push(otherStick, otherPush, otherStickAt);
    if (wheel != 0)
    {
        // A curve: small angles count less (or more) than large ones
        const double most = Real(kLargestAngle), least = Real(kSmallestAngle);
        angle = Between(angle, least, most);
        Fractions(ctx, std::fabs(Single(angle / Real(wheel))), Real(wheel + 4));
        Call(ctx, base, game_pow);
        const double sign = ppc::Fsel(Real(kSigns + (angle < zero ? 0 : 4)), one, Real(kMinusOne));
        angle = Between(Single(Single(sign * Single(ctx.f1.f64)) * Real(wheel)), least, most);
    }
    if (speed != 0)
    {
        Fractions(ctx, otherWay ? -angle : angle, Real(speed + 8), time);
        Call(ctx, base, value_step_toward_target, wheelAt, speed);
    }
    return angle;
})
