// Larger functions from many places: captions, the numbers for beams, lights and effects, the things that players fight for,
// how pictures and menus are laid out, and how characters of the AI notice players.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "objects/call_helpers.h"
#include "objects/shared_lock.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/motor_names.h"
#include "types/mixing_boards.h"
#include "types/speech_names.h"
#include "types/variables_ai.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace motor_states = h3::native::motor_states;
namespace mixing_boards = h3::native::mixing_boards;

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82087398, texture_compute_sizes);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209BC18, bsp3d_find_leaf);
H3_GAME_FUNCTION(8209C4F0, hashed_lookup_first);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209EFA0, unit_control_flags_pack);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B5978, actor_can_use_seat);
H3_GAME_FUNCTION(820B5A38, vehicle_seat_is_taken);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820BEFB0, actor_get_current_grenade_properties);
H3_GAME_FUNCTION(820C1188, target_find_way_place);
H3_GAME_FUNCTION(820C3EC0, actor_get_grenade_delay);
H3_GAME_FUNCTION(820C4370, tick_part_of_second);
H3_GAME_FUNCTION(820C4510, actor_squad_task_recently_started);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C7F60, object_or_parent_is_hidden);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820CDF30, path_step_describe);
H3_GAME_FUNCTION(820D2588, actor_get_search_properties);
H3_GAME_FUNCTION(820D3218, flocks_scare_from);
H3_GAME_FUNCTION(820D7278, smooth_number_update);
H3_GAME_FUNCTION(820D9170, unit_choose_seat_side);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);
H3_GAME_FUNCTION(820DF668, physics_any_body_is_active);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E4140, object_get_function_value);
H3_GAME_FUNCTION(820E5028, face_animation_update);
H3_GAME_FUNCTION(820EB010, physics_body_part_get_angular_velocity);
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(820F3F40, players_find_incoming_projectile);
H3_GAME_FUNCTION(820F6A10, impact_make_effect_places);
H3_GAME_FUNCTION(820F6D30, effect_new_data_initialize);
H3_GAME_FUNCTION(820F6DD8, effect_make);
H3_GAME_FUNCTION(820F7AD8, effects_contain_a_player);
H3_GAME_FUNCTION(820F7D68, vector3d_perpendicular);
H3_GAME_FUNCTION(820F8140, effect_mark_stopping);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820FB6E8, clump_notice_object);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCAA0, object_recycling_candidate_set);
H3_GAME_FUNCTION(820FCC10, object_delete_simulation_entity);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FD3B0, object_attach_at_marker);
H3_GAME_FUNCTION(820FE390, animation_state_advance);
H3_GAME_FUNCTION(82106E50, geometry_remove);
H3_GAME_FUNCTION(82108278, light_get_marker_matrix);
H3_GAME_FUNCTION(82108628, object_update_touches);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(821159A0, body_count_impacts);
H3_GAME_FUNCTION(8211AC08, actor_choose_position_or_keep);
H3_GAME_FUNCTION(8211E268, biped_get_target_zone);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(82120098, actor_surroundings_initialize);
H3_GAME_FUNCTION(821213A0, object_play_overlay);
H3_GAME_FUNCTION(82121790, object_play_aiming);
H3_GAME_FUNCTION(82121AF8, vehicle_mixing_board_choose_animations);
H3_GAME_FUNCTION(82122D10, structure_bsp_get_resources);
H3_GAME_FUNCTION(82122D90, structure_summary_get);
H3_GAME_FUNCTION(8212B648, camera_observer_valid);
H3_GAME_FUNCTION(8212B7D0, vectors_are_perpendicular_units);
H3_GAME_FUNCTION(82142B98, effect_parameters_set_real_source);
H3_GAME_FUNCTION(82143438, effect_parameters_set_byte_source);
H3_GAME_FUNCTION(821461C0, effect_event_add_part);
H3_GAME_FUNCTION(82148518, screen_get_sure_area);
H3_GAME_FUNCTION(82149590, object_get_light);
H3_GAME_FUNCTION(8214AAA0, particle_chain_delete);
H3_GAME_FUNCTION(8214CEC0, vertex_buffer_use);
H3_GAME_FUNCTION(8214D8E0, shader_set_numbers);
H3_GAME_FUNCTION(8214E9B8, draw_shapes);
H3_GAME_FUNCTION(82150820, particle_emitter_give_numbers);
H3_GAME_FUNCTION(82150940, shader_send_part_numbers);
H3_GAME_FUNCTION(82150BB0, particle_emitter_give_forces);
H3_GAME_FUNCTION(82153D28, render_state_push);
H3_GAME_FUNCTION(821570A8, render_get_projected_size);
H3_GAME_FUNCTION(8215C040, linked_datum_list_next);
H3_GAME_FUNCTION(8215D3A0, light_find_on_line);
H3_GAME_FUNCTION(821634D0, see_through_list_add);
H3_GAME_FUNCTION(82163DF0, model_parts_add_sorted);
H3_GAME_FUNCTION(821643B8, render_object_add_extra_parts);
H3_GAME_FUNCTION(8216CA48, shader_set_atmosphere);
H3_GAME_FUNCTION(82170020, render_globals_reset);
H3_GAME_FUNCTION(82170F30, device_set_viewport_planes);
H3_GAME_FUNCTION(82171020, shader_set_bones);
H3_GAME_FUNCTION(821711D0, models_set_object);
H3_GAME_FUNCTION(821713F0, part_draw_if_visible);
H3_GAME_FUNCTION(82172E70, render_state_pop);
H3_GAME_FUNCTION(821744F0, device_get_transposed_matrix);
H3_GAME_FUNCTION(82174830, material_choose);
H3_GAME_FUNCTION(8217C0F8, visible_add_flat_object);
H3_GAME_FUNCTION(8217D6F8, shadow_draw);
H3_GAME_FUNCTION(821896F8, video_size_is_expected);
H3_GAME_FUNCTION(821898A0, scissor_set_rectangle);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(821899C0, text_set_font);
H3_GAME_FUNCTION(8218B400, text_draw_all);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(82191788, text_get_line_height);
H3_GAME_FUNCTION(82191810, render_set_color);
H3_GAME_FUNCTION(82192118, render_object_list_constructor);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821B9F00, water_find_at);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821D9DF8, players_find_flagged_unit);
H3_GAME_FUNCTION(821D9EC8, player_find_in_air);
H3_GAME_FUNCTION(821DEE60, players_scan_flags);
H3_GAME_FUNCTION(821F6CA8, direction_randomize);
H3_GAME_FUNCTION(821F6EA0, direction_random_within);
H3_GAME_FUNCTION(821FAE50, sound_class_is_valid);
H3_GAME_FUNCTION(821FB1F0, sound_gain_set);
H3_GAME_FUNCTION(82205AF8, vector3d_is_finite);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(8220A338, rules_object_was_touched);
H3_GAME_FUNCTION(8220C6A8, object_is_below_level);
H3_GAME_FUNCTION(8221A048, game_difficulty_get_real_value);
H3_GAME_FUNCTION(822232F0, teams_are_allied_now);
H3_GAME_FUNCTION(82232C40, contrail_try_and_get);
H3_GAME_FUNCTION(82233C90, vector_pair_set_with_axes);
H3_GAME_FUNCTION(822345B0, effect_stop);
H3_GAME_FUNCTION(82234688, effect_begin_playing);
H3_GAME_FUNCTION(822349B8, effect_delete);
H3_GAME_FUNCTION(82234E78, random_real_in_range);
H3_GAME_FUNCTION(82235F80, effect_get_location_matrix);
H3_GAME_FUNCTION(82238408, effect_send_begin_and_places);
H3_GAME_FUNCTION(82238618, effect_send_end);
H3_GAME_FUNCTION(82238ED8, object_location_pick_active_cluster);
H3_GAME_FUNCTION(82239CE8, particle_get_matrix);
H3_GAME_FUNCTION(8223AEB0, effect_location_next);
H3_GAME_FUNCTION(8223DCF8, sound_choose_variant);
H3_GAME_FUNCTION(8223FF48, cinematic_shot_prepare_sounds);
H3_GAME_FUNCTION(8223FFE8, cinematic_get_bars);
H3_GAME_FUNCTION(82241478, cinematic_visit_shots);
H3_GAME_FUNCTION(82244BB8, statistics_add);
H3_GAME_FUNCTION(82245250, statistics_note_player_place);
H3_GAME_FUNCTION(82248478, impact_delete);
H3_GAME_FUNCTION(822494B0, impact_lose_contact);
H3_GAME_FUNCTION(82250B60, physics_list_delete);
H3_GAME_FUNCTION(82252C58, body_pull_to_link);
H3_GAME_FUNCTION(82277B90, game_mode_thing_was_taken);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82278020, game_engine_teams_are_enemies);
H3_GAME_FUNCTION(8228A790, structure_instance_contains);
H3_GAME_FUNCTION(8228A8F0, object_tree_contains_place);
H3_GAME_FUNCTION(822902F8, color_argb_set_clamped);
H3_GAME_FUNCTION(822B6638, light_volume_free);
H3_GAME_FUNCTION(822B8600, light_probes_sample);
H3_GAME_FUNCTION(822E8A28, oddball_add_carrying_points);
H3_GAME_FUNCTION(822E8B40, engine_object_is_away);
H3_GAME_FUNCTION(822E90A0, engine_ball_return);
H3_GAME_FUNCTION(82318860, object_set_place);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318C60, object_set_velocities);
H3_GAME_FUNCTION(8231B138, object_axes_orthonormalize);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(82320230, object_set_display_part);
H3_GAME_FUNCTION(82327610, units_find_playing_animation);
H3_GAME_FUNCTION(82327AB0, unit_find_driver_seat);
H3_GAME_FUNCTION(8233F130, projectile_move);
H3_GAME_FUNCTION(823479C0, biped_plan_melee);
H3_GAME_FUNCTION(82347E50, melee_can_reach_target);
H3_GAME_FUNCTION(82347F68, weapon_is_energy_blade);
H3_GAME_FUNCTION(8234ACB0, weapon_has_ammo);
H3_GAME_FUNCTION(82352F98, unit_speak);
H3_GAME_FUNCTION(82354410, players_are_near_moving_vehicle);
H3_GAME_FUNCTION(82354668, players_find_nearby_vehicle);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8235C388, item_find_with_count_354);
H3_GAME_FUNCTION(8235CC78, weapon_update_owner_flags);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823AA190, game_mode_objects_attach);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(82449D80, particle_box_set);
H3_GAME_FUNCTION(8244A030, water_set_camera_constants);
H3_GAME_FUNCTION(8245DB78, shadow_draw_with_shader);
H3_GAME_FUNCTION(824654C0, third_render_state_get_vertex_shader_constants);
H3_GAME_FUNCTION(82465540, shader_parameters_pick_2);
H3_GAME_FUNCTION(82466098, beam_set_shader_numbers_behind);
H3_GAME_FUNCTION(82466398, shader_send_function_values);
H3_GAME_FUNCTION(82468F00, render_object_append);
H3_GAME_FUNCTION(82468FD0, model_parts_add);
H3_GAME_FUNCTION(82469228, object_is_watched);
H3_GAME_FUNCTION(82469290, render_objects_append);
H3_GAME_FUNCTION(82471268, captions_drop_oldest);
H3_GAME_FUNCTION(82488AB0, interface_get_scale);
H3_GAME_FUNCTION(824FAAC8, fighting_character_find);
H3_GAME_FUNCTION(824FAD58, user_record_find);
H3_GAME_FUNCTION(824FB688, object_recent_entry_position);
H3_GAME_FUNCTION(825015F0, actor_get_jump_down_speed);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(8250CE58, reference_frame_vector_to_local);
H3_GAME_FUNCTION(8251A6D8, vehicle_seat_score_for_actor);
H3_GAME_FUNCTION(8251A838, actor_seat_score_get);
H3_GAME_FUNCTION(8251AEF8, vehicle_seat_get_next_user);
H3_GAME_FUNCTION(8251B4B8, object_count_variables);
H3_GAME_FUNCTION(8251B9D8, clusters_in_earshot_get);
H3_GAME_FUNCTION(82520748, speech_begun);
H3_GAME_FUNCTION(82520D98, speech_ended);
H3_GAME_FUNCTION(82523068, vocalization_timers_get_for_team);
H3_GAME_FUNCTION(82523CE8, vocalization_unlink);
H3_GAME_FUNCTION(82523D68, vocalization_delete);
H3_GAME_FUNCTION(82554200, target_update_watchers);
H3_GAME_FUNCTION(825627D0, point_get_cluster_ahead);
H3_GAME_FUNCTION(8256FF70, actor_try_throwing_grenade);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A31F0, D3D_SetShaderConstantB);
H3_GAME_FUNCTION(825A3DF0, D3DDevice_BlockUntilIdle);
PPC_EXTERN_FUNC(sub_825A43D0);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A4EA8, D3D_GetRenderState3bit);
H3_GAME_FUNCTION(8260A380, havok_memory_free);
PPC_EXTERN_FUNC(sub_8263B628);
PPC_EXTERN_FUNC(sub_8263B670);
H3_GAME_FUNCTION(8263D638, havok_world_remove_phantom);
PPC_EXTERN_FUNC(sub_82643B98);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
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

    constexpr uint32_t kTwo = 0x820242D8;       // 2.0
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kPropSize = 60, kBodySize = 144, kTrackingSize = 256;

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

    uint32_t ValidEntry(uint32_t table, uint32_t handle)
    {
        const uint32_t index = handle & 0xFFFF;
        if (handle == kNone || int32_t(index) >= int32_t(Load32(table + 56)))
            return 0;
        const uint32_t entry = Load32(table + 68) + Load32(table + 36) * index;
        const int32_t salt = Short(entry);
        return salt != 0 && salt == int32_t(handle) >> 16 ? entry : 0;
    }

    // Keeps a number between two others, also when the lower one is above the higher one: then it is the higher one
    double Limit(double value, double low, double high)
    {
        const double atLeast = value > low ? value : low;
        return atLeast < high ? atLeast : high;
    }

    // Makes a direction one long, unless it has no useful length
    void MakeUnit(uint32_t at)
    {
        const Vector v = ReadVector(at);
        const double length = Single(std::sqrt(Single(v.z * v.z + Single(v.x * v.x + Single(v.y * v.y)))));
        if (std::fabs(length) < Real(kAlmostNothing))
            return;
        const double by = Single(Real(kOne) / length);
        WriteVector(at, {Single(v.x * by), Single(v.y * by), Single(v.z * by)});
    }

    // A shot that bounces off: its way mirrored at a surface with this normal
    Vector Mirrored(const Vector& way, const Vector& normal)
    {
        const double sum = Single(way.x * normal.x + Single(way.y * normal.y + Single(way.z * normal.z)));
        const double twice = Single(sum * Real(kTwo));
        return {Single(ppc::Fnmsub(normal.x, twice, way.x)), Single(ppc::Fnmsub(normal.y, twice, way.y)),
                Single(ppc::Fnmsub(normal.z, twice, way.z))};
    }
}

// Gives the shaders all numbers that one band of a beam needs when it is drawn into the picture of what is behind it, too.
//   In:  r3 the band {.., +4 its beam}; r4 the shader; r5 the band's own numbers; r6 how many points it has
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82466098, beam_set_shader_numbers_behind, {
    constexpr uint32_t kBeamSize = 52, kEffectSize = 48, kTagSize = 44, kToRadians = 0x82024FD4;
    constexpr uint32_t kOwnNumbers = 12;
    const uint32_t band = ctx.r3.u32, shader = ctx.r4.u32, own = ctx.r5.u32;
    const int32_t points = ctx.r6.s32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 464);
    const uint32_t rows = frame.Address(16);  // each row has room for four numbers; often only the first is used
    // From the band to its beam, to the effect that made the beam, to the tag that says how such a beam looks
    const uint32_t beam = TlsElement(ctx, tls::kBeamsSecond, Load32(band + 4), kBeamSize);
    const uint32_t effect = TlsElement(ctx, tls::kBeams, Load32(beam + 16), kEffectSize);
    const uint32_t tag = Load32(TlsElement(ctx, tls::kBeamSystems, Load32(effect + 8), kTagSize) + 16);
    const uint32_t definition = Load32(TagData(tag) + 4) + Load32(beam + 12) * 520;
    // Writes one number into a row
    const auto Put = [&](uint32_t row, double value, uint32_t which = 0) { StoreFloat(rows + row * 16 + which * 4, value); };
    const double one = Real(kOne), length = Real(beam + 28), toRadians = Real(kToRadians);
    // How the beam is made up, then its length and how finely it is cut
    Put(0, Float(Load8(definition + 70)));
    Put(1, Float(Load8(definition + 71)));
    Put(2, Float(Load16(definition + 68)));
    Put(3, Real(beam + 32));
    Put(4, Float(points));
    Put(5, Single(one / Single(Real(beam + 36) * length)));
    Put(6, length);
    Put(7, Single(length / Real(beam + 24)));
    // How its picture is laid along the band, and the clock that lets it slide
    Copy(rows + 128, definition + 72, 8);
    Copy(rows + 144, definition + 80, 8);
    Put(10, Single(Float(int32_t(Now(ctx))) * SecondsPerTick(ctx)));
    // Where the effect is and what color it has
    Copy(rows + 176, effect + 20, 12);
    Copy(rows + 192, effect + 32, 12);
    // Where the beam fades: at a distance and at an angle. The tag has degrees, the shader wants radians
    Put(13, Single(one / Real(definition + 88)));
    Put(13, Real(definition + 92), 1);
    Put(13, Single(one / Single(Real(definition + 96) * toRadians)), 2);
    Put(13, Single(Real(definition + 100) * toRadians), 3);
    Put(14, Real(kZero));
    // The band's own numbers, but only those that the tag says change
    Call(ctx, base, memory_fill, rows + 15 * 16, 0u, 176u);
    for (uint32_t i = 0; i < kOwnNumbers; ++i)
        if ((Load32(definition + 476) >> i & 1) != 0)
            Put(14 + i, Real(own + 12 + i * 4));
    // Hand all rows to the shader
    Call(ctx, base, shader_set_numbers, shader, Load32(shader + 4) + 12, rows);
    return ctx.r3.u32;
})

// Repairs a camera whose numbers can't be right: pulls each of them back into its range. If that isn't enough, starts it anew.
//   In:  r3 the camera {.., +4 where it is and how it moves, .., +36 how far away, +40 how wide it sees, +44 ahead, +56 up, +68 its speed}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8212B340, camera_observer_repair, {
    constexpr uint32_t kLowest = 0x82035D8C, kHighest = 0x82035D90, kAhead = 0x8203AACC, kUp = 0x8203AAE4;
    constexpr uint32_t kNarrowest = 0x82761458, kWidest = 0x8276145C, kUsualWidth = 0x82761454, kFarthest = 0x82761478;
    constexpr uint32_t kCameraSize = 236;
    const uint32_t camera = ctx.r3.u32;
    const uint32_t ahead = camera + 44, up = camera + 56, speed = camera + 68;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const auto IsValid = [&] { return True(Call(ctx, base, camera_observer_valid, camera)); };
    // Nothing to repair, as nearly always
    if (IsValid())
        return ctx.r3.u32;
    // "Ahead" and "up" must be one long and at a right angle. If not: look along the map's x axis
    if (!True(Call(ctx, base, vectors_are_perpendicular_units, ahead, up)))
    {
        Copy(ahead, kAhead, 12);
        Copy(up, kUp, 12);
    }
    // The place and the offsets: pull each into the size of the world
    for (uint32_t at = 4; at <= 24; at += 4)
        StoreFloat(camera + at, Between(Real(camera + at), Real(kLowest), Real(kHighest)));
    // A speed that isn't a number becomes none
    if (!True(Call(ctx, base, vector3d_is_finite, speed)))
        Copy(speed, kZeroVector, 12);
    // How wide it sees, and how far it is from what it follows
    StoreFloat(camera + 40, Between(Real(camera + 40), Real(kNarrowest), Real(kWidest)));
    StoreFloat(camera + 36, Between(Real(camera + 36), Real(kZero), Real(kFarthest)));
    // Did that help?
    if (IsValid())
        return ctx.r3.u32;
    // No: throw everything away and start with a usual camera
    Call(ctx, base, memory_fill, camera, 0u, kCameraSize);
    Copy(ahead, kAhead, 12);
    Copy(up, kUp, 12);
    StoreFloat(camera + 40, Real(kUsualWidth));
    return ctx.r3.u32;
})

// Writes the captions of a film (what is said) at the bottom of the screen, one under the other. Each is there for a few seconds, then
// fades.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82191480, captions_draw, {
    // {bit 0: whether there are any, +4 which letters, +8 how they are put in the line, +12 five lines of 12 bytes {bits, +2 how high, ..,
    // +8 since when}}
    constexpr uint32_t kLines = 5, kLineSize = 12;
    constexpr uint32_t kText = 0x8319AEA0, kTest = 0x8204DD38, kStays = 3500;  // thousandths of a second
    constexpr uint32_t kFadesPerTime = 0x82058AB4, kGreen = 0x82058AB8, kRed = 0x82058ABC, kWide = 0x82022510, kHigh = 0x8203385C;
    constexpr uint32_t kHolderDone = 0x820010B0;
    if ((Load32(kCaptions) & 1) == 0)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2288);
    const uint32_t area = frame.Address(32);  // {top, left, bottom, right}
    const uint32_t holder = frame.Address(56), color = frame.Address(64), shadow = frame.Address(80), writer = frame.Address(96);
    const double one = Real(kOne), half = Real(kHalf);
    const uint32_t clock = Load32(kMenuTime);
    // Get a writer of text ready, with a light blue for the letters and black for their shadow
    Call(ctx, base, render_object_list_constructor, writer);
    Call(ctx, base, font_lock_holder_create, holder);
    StoreFloat(color + 4, Real(kRed));
    StoreFloat(color + 8, Real(kGreen));
    StoreFloat(color + 12, one);
    for (uint32_t at = 4; at < 16; at += 4)
        StoreFloat(shadow + at, Real(kZero));
    // Which letters, how they are put in the line, and that long lines are broken
    Call(ctx, base, text_set_font, writer, Load32(kCaptions + 4));
    Store32(writer + 20, Load32(kCaptions + 8));
    Store32(writer + 4, Load32(writer + 4) | 1);
    const int32_t lineHeight = int16_t(Call(ctx, base, text_get_line_height, writer));
    // The part of the screen that every television shows
    const auto SetArea = [&](uint32_t top, uint32_t left, uint32_t bottom, uint32_t right) {
        Store16(area, top);
        Store16(area + 2, left);
        Store16(area + 4, bottom);
        Store16(area + 6, right);
    };
    // It depends on the kind of picture that the television gets
    if (Load32(Call(ctx, base, video_mode_get) + 12) != 0)
        Call(ctx, base, screen_get_sure_area, area);
    else if (Load32(Call(ctx, base, video_mode_get) + 16) != 0)
        SetArea(24, 32, 456, 608);
    else
        SetArea(36, 48, 444, 592);
    // Of that, the middle in width and the lowest part in height
    const int32_t top = Short(area), left = Short(area + 2), bottom = Short(area + 4), right = Short(area + 6);
    const int32_t width = ppc::Fctiwz(Single(Float(right - left) * Real(kWide) + half));
    const int32_t height = ppc::Fctiwz(Single(Float(bottom - top) * Real(kHigh) + half));
    const int32_t margin = int32_t(uint32_t(right) - uint32_t(width) - uint32_t(left)) >> 1;
    Store16(area + 2, uint32_t(left + margin));
    Store16(area + 6, uint32_t(right - margin));
    uint32_t place = uint32_t(bottom) - uint32_t(height);
    Store16(area, place);
    // Now the lines, from the top one down
    bool full = false;
    for (uint32_t i = 0; i < kLines; ++i)
    {
        const uint32_t line = kCaptions + 12 + i * kLineSize;
        // Not in use
        if ((Load16(line) & 1) == 0)
            continue;
        if (full)
        {
            Call(ctx, base, captions_drop_oldest);  // no more room: drop the oldest one
            break;
        }
        // Get the text itself
        Call(ctx, base, wide_text_print, kText, 128u, kTest, Load32(line + 8));
        // Fully seen for three and a half seconds, then less and less
        const uint32_t age = clock - Load32(line + 8);
        const double solid = age > kStays ? Single(ppc::Fnmsub(Float(age - kStays), Real(kFadesPerTime), one)) : one;
        StoreFloat(color, solid);
        StoreFloat(shadow, solid);
        Call(ctx, base, color_argb_set_clamped, writer, color, 1u);
        Call(ctx, base, render_set_color, writer, shadow);
        // Once a caption has a place it stays there
        if (Short(line + 2) > 0)
            Store16(area, Load16(line + 2));
        else
            Store16(line + 2, place);
        // Write it
        Call(ctx, base, scissor_set_rectangle, writer, area);
        Call(ctx, base, text_draw_all, writer, holder, kText);
        // The writer knows where it stopped: the next line goes two points below that, if there is room
        const uint32_t next = (ToWhole(Real(writer + 156)) & 0xFFFF) + 2;
        if (int16_t(next) + lineHeight < bottom)
        {
            place = next;
            Store16(area, place);
        }
        else
            full = true;
    }
    // Done: give back what the text needed
    Store32(holder, kHolderDone);
    Call(ctx, base, font_lock_release, holder + 4);
    return ctx.r3.u32;
})

// Moves the lights that belong to one part of an effect to where the effect is now. Makes new ones where they are missing, and gives back
// those that are left over.
//   In:  r3 the lights {.., +4 the effect, +8 and +12 which part of its tag, .., +20 the first light, .., +27 bits, +32 and +36 how strong}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214B810, effect_lights_update_places, {
    constexpr uint32_t kLightSize = 44;
    constexpr uint32_t kWhy = 0x8203E864, kTwoTo32 = 0x820009C4, kEverybody = 255;
    const uint32_t lights = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t number = frame.Address(0), matrix = frame.Address(16);
    const uint32_t effect = ValidEntry(TlsSlot(ctx, tls::kEffects), Load32(lights + 4));
    if (effect == 0)
    {
        Store32(lights + 4, kNone);  // the effect is gone
        return ctx.r3.u32;
    }
    // Is it seen by the player for whom it is?
    const uint32_t switches = TlsSlot(ctx, tls::kCinematics);
    // Effects that belong to no player are skipped while no cut scene runs
    if (Load8(effect + 32) == kEverybody && (switches == 0 || Load8(switches + 5) == 0))
        return ctx.r3.u32;
    if (const uint32_t linked = Load32(effect + 68); linked != kNone && Call(ctx, base, contrail_try_and_get, linked) == 0)
        return ctx.r3.u32;  // what it belongs to is gone; an effect that belongs to nothing goes on
    // Find the part of the tag that these lights were made from
    const uint32_t group = Load32(TagData(Load32(effect + 8)) + 48) + Load8(lights + 8) * 68;
    const uint32_t definition = Load32(group + 36) + Load32(lights + 12) * 96, which = Load8(definition + 11);
    // How strong the lights are follows the effect
    StoreFloat(lights + 32, Real(effect + 76));
    Store8(lights + 27, uint32_t(Byte(effect + 66) | Byte(effect + 65)));
    StoreFloat(lights + 36, Real(effect + 80));
    // At which of the effect's places are the lights? -1: at none
    const int32_t list = Short(definition + 4);
    if (list == -1)
        return ctx.r3.u32;
    const auto Light = [&](uint32_t light) { return TlsElement(ctx, tls::kLightVolumes, light, kLightSize); };
    // Go through the places and through the lights side by side: the first light for the first place, and so on
    uint32_t light = Load32(lights + 20), last = kNone;
    uint32_t place = Call(ctx, base, effect_location_next, effect, Load32(effect + uint32_t(list + 23) * 4), which);
    while (place != kNone)
    {
        const uint32_t entry = TlsElement(ctx, tls::kEffectLocations, place, 64);
        // Where this place is now
        Call(ctx, base, particle_get_matrix, effect, definition, entry, matrix);
        // No light left for it: make one, with a number by chance for its flicker
        if (light == kNone)
        {
            Fractions(ctx, Real(kZero), Real(kOne));
            Call(ctx, base, random_real_in_range, kWhy, 0u, effect);
            Store32(number, uint32_t(ppc::Fctidz(Single(ctx.f1.f64 * Real(kTwoTo32)))));
            light = Call(ctx, base, effect_event_add_part, lights, matrix, Load32(number));
        }
        // Move it there: its place and the way it shines
        if (light != kNone)
        {
            const uint32_t data = Light(light);
            const uint32_t next = Load32(data + 4);
            Copy(data + 20, matrix + 40, 12);
            Copy(data + 32, matrix + 4, 12);
            last = light;
            light = next;
        }
        place = Call(ctx, base, effect_location_next, effect, Load32(entry + 8), which);
    }
    if (light == kNone)
        return ctx.r3.u32;
    // Cut off those that are left over
    const uint32_t from = last != kNone ? Light(last) + 4 : lights + 20, rest = Load32(from);
    Store32(from, kNone);
    if (rest != kNone)
        Call(ctx, base, light_volume_free, rest);
    return ctx.r3.u32;
})

// Looks after an effect that is attached to an object: starts what waits, works out how strong it is, and ends it when the object is gone,
// hidden, or has switched it off.
//   In:  r3 the effect
//   Out: r3 = whether the effect has ended
// (name unconfirmed)
H3_REPLACE_INT(82239048, effect_update_attached, {
    constexpr uint32_t kEffectSize = 156;
    // Bits of an effect at +4, and of its tag
    constexpr uint32_t kWaits = 0x20, kIsNew = 0x800;
    const uint32_t handle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t first = frame.Address(0), second = frame.Address(1);
    uint32_t effect = TlsElement(ctx, tls::kEffects, handle, kEffectSize);
    const uint32_t tag = TagData(Load32(effect + 8));
    const auto TagBit = [&](uint32_t bit) { return (Load32(tag) >> bit & 1) != 0; };
    const auto Bit = [&](uint32_t bit) { return (Load32(effect + 4) >> bit & 1) != 0; };
    const auto MarkStopping = [&] {
        Call(ctx, base, effect_mark_stopping, handle, 1u);
        effect = 0;
    };
    // The work itself; it stops early in many cases, so it is a function of its own
    const auto Update = [&] {
        // It has waited for the next tick: now it starts
        if (Bit(5) && Bit(11))
        {
            Call(ctx, base, effect_send_begin_and_places, handle);
            if (Load32(effect + 124) != kNone && !TagBit(7))
                Call(ctx, base, effect_send_end, handle);
            Store32(effect + 4, Load32(effect + 4) & ~kWaits);
        }
        Store32(effect + 4, Load32(effect + 4) & ~kIsNew);
        // Still waiting, or it belongs to no object
        if (Bit(5) || Load32(effect + 48) == kNone)
            return;
        // Is its object still there?
        if (Call(ctx, base, object_try_and_get_and_verify_type, Load32(effect + 48), kNone) == 0)
        {
            Call(ctx, base, effect_delete, handle, 0u);  // the object is gone
            effect = 0;
        }
        // Follow the object. The original does this also when it has just ended the effect
        Call(ctx, base, object_location_pick_active_cluster, effect);
        // The rest is only for effects that run until something ends them
        if (!Bit(0) && !Bit(9))
            return;
        // Is the object seen? For one that is carried, its carrier counts
        const uint32_t object = Load32(effect + 48);
        uint32_t top = kNone;
        for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
            top = next;
        bool isOn = false;
        // Seen, and not hidden
        if ((Load8(ObjectEntry(ctx, top) + 2) & 1) != 0 && !True(Call(ctx, base, object_or_parent_is_hidden, object)))
        {
            // Two numbers of the object say how strong the effect is
            Store8(first, 1);
            Store8(second, 1);
            const uint32_t strength = Load32(effect + 24);
            isOn = strength == 0 || True(Call(ctx, base, object_get_function_value, object, strength, Load32(effect + 8), effect + 76,
                first));
            // The second number, for how large it is
            if (const uint32_t other = Load32(effect + 28); other != 0)
                Call(ctx, base, object_get_function_value, Load32(effect + 48), other, Load32(effect + 8), effect + 80, second);
            // Some effects end for good when one of the numbers switches off
            if (TagBit(9) && (Load8(first) == 0 || Load8(second) == 0))
                MarkStopping();
        }
        // Not seen: no strength at all
        else
        {
            StoreFloat(effect + 76, Real(kZero));
            StoreFloat(effect + 80, Real(kZero));
        }
        // Switched off: end it for good, or let it pause, as the tag says
        if (!isOn)
        {
            if (TagBit(0))
                MarkStopping();
            else if (!Bit(1))
                Call(ctx, base, effect_stop, handle, 0u);
        }
        else if (const uint32_t bits = Load32(effect + 4); (bits >> 1 & 1) != 0)
        {
            // It had stopped, and goes on now, unless it can't
            if ((bits >> 3 & 1) != 0)
                MarkStopping();
            else
                Call(ctx, base, effect_begin_playing, handle);
        }
    };
    Update();
    // The effect was set to 0 above wherever it ended
    return effect == 0 ? 1u : 0u;
})

// Finds out which light falls on an effect, so that its smoke or dust has the right color: that of the object that it belongs to, that of
// the ground below, or that of the place itself.
//   In:  r3 the effect {.., +8 its tag, .., +124 what is kept about its light}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8223B938, effect_update_light, {
    constexpr uint32_t kSourceSize = 40, kResultSize = 508;
    constexpr uint32_t kNumbers = 0x820334A8, kHowNew = kNumbers + 584, kAbove = kNumbers + 948, kDown = 0x8203AB18;
    constexpr uint32_t kIsKnown = 1, kStays = 2;  // bits of a result
    const uint32_t effect = ctx.r3.u32, index = Load32(effect + 124);
    if (index == kNone)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t from = frame.Address(0), way = frame.Address(16), matrix = frame.Address(32);
    // What to look at (source), and where the light found is kept (result)
    const uint32_t tag = TagData(Load32(effect + 8)), source = TlsElement(ctx, tls::kEffectSamples, index, kSourceSize);
    const uint32_t result = TlsSlot(ctx, tls::kEffectLightprobes) + (index & 0xFFFF) * kResultSize, light = result + 4;
    const auto SetBit = [&](uint32_t bit) { Store8(result, Load8(result) | bit); };
    // Looks along a line for something, and takes the light that is there
    const auto FindLight = [&](uint32_t direction) {
        uint32_t found = Call(ctx, base, light_find_on_line, from, direction, 1u, kNone, Load32(tag) >> 10 & 1, 1u, light);
        if (found != 0)
            found = Call(ctx, base, light_probes_sample, from, light);
        SetBit(kIsKnown);
        return found == 0;
    };
    const uint32_t object = Load32(source + 8);
    const bool exists = object != kNone && Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) != 0;
    // The light of a thing that doesn't move doesn't change: it is found once and then stays
    bool done = (Load8(result) & kStays) != 0 && !exists;
    // First choice: the light that the object already has
    if (!done && exists && (Load32(tag) >> 7 & 1) == 0)
    {
        Fractions(ctx, Real(kHowNew));
        if (const uint32_t its = Call(ctx, base, object_get_light, object); its != 0)
        {
            SetBit(kIsKnown);
            Call(ctx, base, memory_copy, light, its + 12, 504u);
            done = true;
        }
    }
    // Second choice: the light on the surface where the effect is, such as the wall that a shot hit
    // Last choice: the light on the ground below it
    if (!done)
    {
        const Vector normal = ReadVector(source + 24), place = ReadVector(source + 12);
        const double tiny = Real(kAlmostNothing), above = Real(kNumbers);
        if (!(std::fabs(normal.x) < tiny) || !(std::fabs(normal.y) < tiny) || !(std::fabs(normal.z) < tiny))
        {
            // It is on a surface: start a bit above that, and look back
            WriteVector(way, {-normal.x, -normal.y, -normal.z});
            WriteVector(from, {Single(normal.x * above + place.x), Single(normal.y * above + place.y), Single(normal.z * above + place.z)});
            done = FindLight(way);
        }
    }
    if (!done)
        if (const uint32_t now = Call(ctx, base, effect_get_location_matrix, effect, matrix); now != 0)
        {
            const Vector place = ReadVector(now + 40);
            WriteVector(from, {place.x, place.y, Single(place.z + Real(kAbove))});
            done = FindLight(kDown);
        }
    // Found: it needn't be looked for again
    if (done)
        SetBit(kStays);
    return ctx.r3.u32;
})

// Oddball: looks after one of the balls that the players fight for: how long it has been lying around, who has it, counts how long they carry it,
// and tells everybody where it is.
//   In:  r3 which one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822E9370, engine_objective_update, {
    // Places in the state of the game's kind that belong to each of them
    constexpr uint32_t kSeen = 57740, kWaited = 57820, kHolder = 57832, kSince = 57864, kSoon = 57852, kCount = 57857;
    constexpr uint32_t kPlayerSize = 880, kSay = 23;
    constexpr uint32_t kSeenChanged = 64, kWaitChanged = 256, kHolderChanged = 512;  // what has to be sent to the other machines
    const uint32_t which = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t event = frame.Address(0);
    const auto State = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    const auto Notify = [&](uint32_t what) { Call(ctx, base, engine_state_note_change, what); };
    const auto SetWaited = [&](uint32_t ticks) {
        Store16(State() + kWaited + which * 2, ticks);
        Notify(kWaitChanged);
    };
    // {the object, .., +12 the player who carries it, ..}
    const uint32_t record = Call(ctx, base, engine_record_find, uint32_t(int32_t(int16_t(which))));
    uint32_t holder = kNone;
    // Is the thing in the world at all?
    if (record != 0 && Load32(record) != kNone)
    {
        holder = Load32(record + 12);
        const uint32_t object = Data(ctx, Load32(record));
        // It is, so the count for "missing" starts again
        Store32(State() + kSeen + which * 4, 0);
        Notify(kSeenChanged);
        if (holder == kNone && True(Call(ctx, base, engine_object_is_away, which)))
        {
            // It lies where it doesn't belong. After some time it goes back
            const int32_t limit = TicksPerSecond(ctx) * Short(Load32(kOddballRules) + 446);
            const int32_t waited = Short(State() + kWaited + which * 2) + 1;
            SetWaited(uint32_t(std::min(waited, limit)));
            if (Short(State() + kWaited + which * 2) >= limit && Load32(object + 16) == kNone && (Load32(object + 4) >> 8 & 1) != 0 &&
                True(Call(ctx, base, engine_ball_return, which)))
            {
                // Long enough, it lies still and nobody has touched it: tell everybody that it goes back
                match_news::Send(ctx, base, event, { .kind = match_news::kOddball, .which = match_news::oddball::kIsBack });
            }
        }
        else
            SetWaited(0);
        // Remember when someone last had it. If nobody has it and it left the map, take care of that, too
        if (holder != kNone)
            Store32(State() + kSince + which * 4, Now(ctx));
        else if (True(Call(ctx, base, object_is_below_level, Load32(record))))
            Call(ctx, base, object_delete, Load32(record));
    }
    // Has it another holder than before? Then note that, and start its clocks anew
    if (Load32(State() + kHolder + which * 4) != holder)
    {
        Store32(State() + kHolder + which * 4, holder);
        Store8(State() + which + kCount, 0);
        // Start the next second, and count how many there were
        Store8(State() + which + kSoon, Load16(TlsSlot(ctx, kGameTime) + 4));
        Notify(kHolderChanged);
    }
    // Once a second
    const uint32_t left = Load8(State() + which + kSoon) - 1;
    Store8(State() + which + kSoon, left);
    if (int8_t(left) > 0)
        return ctx.r3.u32;
    Store8(State() + which + kSoon, Load16(TlsSlot(ctx, kGameTime) + 4));
    Store8(State() + which + kCount, uint32_t((Byte(State() + which + kCount) + 1) % 120));
    Notify(kHolderChanged);
    if (holder != kNone)
    {
        // Points for the one who has it, and tell the others
        Call(ctx, base, statistics_note_player_place, holder, 3u, uint32_t(Short(record + 4)));
        const uint32_t player = holder & 0xFFFF;
        const uint32_t team = True(Call(ctx, base, engine_has_teams)) ? Load32(TlsElement(ctx, kPlayers, player, kPlayerSize) + 312)
            : kNone;
        Call(ctx, base, statistics_add, player, team, kSay, 1u);
    }
    // In some games the holder is also shown to everybody
    if (True(Call(ctx, base, engine_round_counts)))
        Call(ctx, base, oddball_add_carrying_points, holder);
    return ctx.r3.u32;
})

// Fills in the description of a picture for the graphics chip: its size, in which format its points are, and how it lies in the memory.
//   In:  r3 what it is for (3 a flat picture, 17 one with depth, 18 the six sides of a cube, 19 several pictures, 20 a line); r4 wide, r5
//        high, r6 deep; r7 how many smaller copies, 0 for all; r8 bits; r9 the format; r10 whether the copies are packed (2 = if there are
//        any); on the stack: how wide the border is, two numbers for the place, where the description goes, and where its two sizes go
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82087088, texture_make_header, {
    constexpr uint32_t kFlat = 3, kDeep = 17, kCube = 18, kSeveral = 19, kLine = 20;
    const uint32_t type = ctx.r3.u32, wide = ctx.r4.u32, high = ctx.r5.u32, usage = ctx.r8.u32, format = ctx.r9.u32;
    uint32_t deep = ctx.r6.u32, copies = ctx.r7.u32, packed = ctx.r10.u32;
    const auto OnStack = [stack = ctx.r1.u32](uint32_t which) { return Load32(stack + 84 + which * 8); };
    const uint32_t border = OnStack(0), pitch = OnStack(1), tail = OnStack(2), header = OnStack(3);
    const uint32_t sizeTo = OnStack(4), copiesSizeTo = OnStack(5);
    GuestFrame frame(ctx, base, 176);
    // Three places for the answers of the function that works out the sizes
    const uint32_t row = frame.Address(48), size = frame.Address(52), copiesSize = frame.Address(56);
    uint32_t shape = 0;
    // The graphics chip has its own numbers for the shapes: 0 a line, 1 flat, 2 with depth, 3 a cube
    switch (type)
    {
    case kFlat:
    case kSeveral:
        shape = 1;
        break;
    case kDeep:
        shape = 2;
        break;
    case kCube:
        shape = 3;
        break;
    case kLine:
        packed = 0;
        break;
    default:
        shape = Load32(copiesSize);  // the original uses what is there
    }
    // "All smaller copies": as many as the size allows
    if (copies == 0)
        copies = Call(ctx, base, sub_825A43D0, wide, high, type == kDeep ? deep : 1u, border);
    // Small copies can share one piece of memory; that only makes sense when there are any
    if (packed == 2)
        packed = copies > 1;
    // How many bytes it needs. The function takes six more values on the stack
    Store32(frame.Address(4), border);
    Store32(frame.Address(12), pitch);
    Store32(frame.Address(20), tail);
    Store32(frame.Address(28), row);
    Store32(frame.Address(36), size);
    Store32(frame.Address(44), copiesSize);
    Call(ctx, base, texture_compute_sizes, wide, high, deep, copies, format & 63, shape, format >> 8 & 1, packed);
    // Puts a value into some of the bits of a word
    const auto Mix = [](uint32_t word, uint32_t value, uint32_t mask) { return (word & ~mask) | (value & mask); };
    // The first words say what this is (a picture) and how it may be used, and that nobody uses it yet
    Store32(header, 0x00100003 | ((usage & 4) != 0 ? 0x00200000 : 0) | ((usage & 0x200) != 0 ? 0x00400000 : 0));
    Store32(header + 20, 0xFFFF0000);
    Store32(header + 24, 0xFFFF0000);
    Store32(header + 4, 1);
    Store32(header + 8, 0);
    const uint32_t shapeWord = Mix(Load32(header + 48), shape << 9, 0x600);
    Store32(header + 48, shapeWord);
    // The size, without the border and less one
    const uint32_t edges = border * 2 + 1, w = wide - edges, h = high - edges;
    // Each shape has its own way to put the sizes into one word
    if (shape == 0)
        Store32(header + 36, Mix(Load32(header + 36), w, 0x00FFFFFF));
    else if (shape == 1 || shape == 3)
        Store32(header + 36, (w & 0x1FFF) | (h << 13 & 0x03FFE000) | (deep - 1) << 26);
    else if (shape == 2)
        Store32(header + 36, (w & 0x7FF) | (h << 11 & 0x003FF800) | (deep - edges) << 22);
    // The format is one word whose bits have to go to different places
    const auto Format = [&](uint32_t by) { return uint32_t(int32_t(format) >> by); };
    // How the numbers of a point are read (with or without a sign), and in which order its colors are
    const uint32_t signs = Mix(Format(13), Format(15) << 2, 0xC) & 0xF;
    const uint32_t signsAndMore = Mix(Mix(Format(11), signs << 2, ~3u) << 2, Format(9), 3);
    const uint32_t first = Mix(Mix(Load32(header + 28), Mix(Load32(row), Format(8) << 14, 0xFFFFC000) << 17, 0xFFC00000), 0, 0x3FF);
    const uint32_t borderBits = Mix((Format(27) & 7) | border << 21, pitch << 3, 0x1F8);
    const uint32_t colors = Mix(Mix(Mix(borderBits << 3, Format(24), 7) << 3, Format(21), 7) << 3, Format(18), 7);
    const uint32_t kinds = Mix(Format(6), type == kSeveral ? 0x10 : 0, 0x10) << 6;
    // Write the words. Bits that belong to something else stay as they were
    Store32(header + 48, Mix(shapeWord, packed << 11, 0x800));
    Store32(header + 28, first | signsAndMore << 2 | 2);
    Store32(header + 40, Mix(colors << 1, Format(17), 1) | (Load32(header + 40) & 0x7FF80000));
    Store32(header + 32, Mix((Load32(header + 32) & ~0x3Fu) | (format & 63), kinds, 0x4C0));
    Store32(header + 44, Mix(Load32(header + 44), (copies - 1) << 6, 0x3C0));
    // Tell the caller how large the picture and its smaller copies are
    Store32(sizeTo, Load32(size));
    Store32(copiesSizeTo, Load32(copiesSize));
    return signsAndMore << 2;
})

// Reads how an element of a menu is to be shown from its tag: which text, which letters, and in which rectangle of the screen. What the
// tag leaves open stays as it was.
//   In:  r3 for which kind of screen; r4 the tag's data; r5 where it goes; r6 how far the rectangle is moved, or 0; r7 whether an
//        empty rectangle counts as "not given"
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82489BF8, widget_read_layout, {
    constexpr uint32_t kReplacesAll = 2, kFixedScreen = 8;
    constexpr int32_t kLetterKinds = 10;
    const uint32_t screen = ctx.r3.u32, from = ctx.r4.u32, to = ctx.r5.u32, offset = ctx.r6.u32;
    const bool emptyIsNone = (ctx.r7.u32 & 0xFF) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t scale = frame.Address(0), area = frame.Address(48);
    const uint32_t which = Call(ctx, base, video_size_is_expected);
    // The tag's settings are added to those that are there, or take their place when the tag asks for that
    const uint32_t bits = Load32(from);
    Store32(to, (bits & kReplacesAll) != 0 ? bits : Load32(to) | bits);
    // Text, letters and side: only what the tag names; the rest stays
    if (const uint32_t text = Load32(from + 4); text != 0 && text != kNone)
        Store32(to + 4, text);
    if (const int32_t letters = Short(from + 8); letters > 0 && letters < kLetterKinds)
        Store32(to + 8, uint32_t(letters));
    if (const int32_t side = Short(from + 10); side != 0)
        Store32(to + 12, uint32_t(side));
    // A rectangle {top, left, bottom, right}. There can be one for each kind of screen; otherwise the first one is made larger
    const uint32_t own = from + 12 + which * 8;
    double left, right, top, bottom;
    const auto Read = [&](uint32_t rectangle) {
        left = Float(Short(rectangle + 2));
        right = Float(Short(rectangle + 6));
        top = Float(Short(rectangle));
        bottom = Float(Short(rectangle + 4));
    };
    // Is there a rectangle for this kind of screen?
    if (Load32(own) != 0 || Load32(own + 4) != 0)
        Read(own);
    else
    {
        // No: take the first one, times how much larger this screen is
        Call(ctx, base, interface_get_scale, which);
        Store64(scale, ctx.r3.u64);  // two numbers in one register
        const double wide = Real(scale), high = Real(scale + 4);
        Read(from + 12);
        left = Single(wide * left);
        right = Single(wide * right);
        top = Single(high * top);
        bottom = Single(high * bottom);
    }
    const auto StoreArea = [&] {
        StoreFloat(area, left);
        StoreFloat(area + 4, right);
        StoreFloat(area + 8, top);
        StoreFloat(area + 12, bottom);
    };
    StoreArea();
    const bool empty = Load32(area) == 0 && Load32(area + 4) == 0 && Load32(area + 8) == 0 && Load32(area + 12) == 0;
    // Move the rectangle, unless the screen is of the kind where everything has a fixed place
    if (!emptyIsNone || !empty)
    {
        if (screen != kFixedScreen && offset != 0)
        {
            const double x = Real(offset), y = Real(offset + 8);
            left = Single(x + left);
            right = Single(x + right);
            top = Single(y + top);
            bottom = Single(y + bottom);
            StoreArea();
        }
        // It is kept twice: where it is now, and where it is without any movement
        Copy(to + 16, area, 16);
        Copy(to + 32, area, 16);
        ctx.r3.u64 = Load32(area + 4);
    }
    // The color, if there is one
    if (const uint32_t color = Load32(from + 40); color != kNone && color != 0)
        Store32(to + 48, color);
    return ctx.r3.u32;
})

// A friendly character of the AI that stands around without anything to do looks at a player who aims at it, and moves out of the way.
//   In:  r3 the character {.., +1404 whether it is aimed at, +1406 until when it remembers that}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B8C70, actor_notice_aiming_friend, {
    constexpr uint32_t kTargetSize = 196, kRemembers = 0x82026484;
    constexpr int32_t kFighting = 5;
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t zeros = frame.Address(0), aim = frame.Address(16), eyes = frame.Address(32);
    // Is it an enemy of the players?
    const auto IsEnemy = [&] {
        const uint32_t mode = Load32(TlsSlot(ctx, kGame) + 16);
        const int32_t team = Short(actor + 32);
        // In multiplayer games there is a function for it
        if (mode == 2)
            return True(Call(ctx, base, game_engine_teams_are_enemies, uint32_t(team), 1u));
        // In the campaign: the players' own team is no enemy, and one without a team counts as one
        if (team == 1)
            return false;
        if (team == -1 || mode != 1 || uint32_t(team) > 15)
            return true;
        const uint32_t bit = uint32_t(team) * 16 + 1;  // a table of who likes whom
        return (Load32(TlsSlot(ctx, tls::kAllegiances) + ((bit >> 5) + 89) * 4) & 1u << (bit & 31)) == 0;
    };
    // Has it nothing better to do? On the ground (so alive, and not in a vehicle), in no scene, and not given an order
    const auto IsFree = [&] {
        ctx.r3.u64 = IsEnemy() ? 1 : 0;
        if (ctx.r3.u32 != 0 || Load32(actor + 20) == kNone)
            return false;
        const uint32_t body = Data(ctx, Load32(actor + 20));
        return Load32(body + uint32_t(Short(body + 358))) == motor_states::kGround && Load32(actor + 904) == kNone && Load8(actor + 1630) == 0 &&
               Load8(actor + 834) == 0 && Load32(actor + 2688) == kNone;
    };
    // No: forget everything about being aimed at
    if (!IsFree())
    {
        Store16(actor + 1408, 0);
        Store16(actor + 1406, 0);
        Store8(actor + 1405, 0);
        Store8(actor + 1404, 0);
        return ctx.r3.u32;
    }
    bool noticed = false;
    // Look at everyone that it knows of
    if (Short(actor + 770) > kFighting)
        for (uint32_t next = Load32(actor + 100); next != kNone;)
        {
            const uint32_t prop = TlsElement(ctx, kProps, next, kPropSize), target = TlsElement(ctx, kTargets, Load32(prop + 12), kTargetSize);
            next = Load32(prop + 36);
            const uint32_t known = Call(ctx, base, prop_reference_position, prop);
            // Only players that are friends, that it knows about at first hand, and that aren't in a vehicle
            if (Load8(target + 43) != 0 || Load8(target + 45) == 0 || Load32(known + 68) != kNone || Load8(known + 100) != 0)
                continue;
            // A player on foot
            const uint32_t object = Load32(target + 8), body = Data(ctx, object), player = Load32(body + 380);
            if (player == kNone || Load32(body + 16) != kNone || Call(ctx, base, user_record_find, player) == 0 ||
                !True(Call(ctx, base, object_recent_entry_position, object, aim)))
                continue;
            // From the player's eyes along the aim: does that line hit this character?
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(zeros + i, Real(kZero));
            Call(ctx, base, unit_get_eye_place, object, eyes);
            if (int16_t(Call(ctx, base, biped_get_target_zone, eyes, aim, actor + 856, Load32(actor + 20), zeros, 0u)) >= 1)
            {
                noticed = true;
                Store8(actor + 1404, 1);
            }
        }
    // Remember it for a while, also when the player looks away
    if (noticed)
        Store16(actor + 1406, ToWhole(Single(Float(TicksPerSecond(ctx)) * Real(kRemembers) + Real(kHalf))));
    else if (const int32_t left = Short(actor + 1406); left > 0)
        Store16(actor + 1406, uint32_t(left - 1));
    else
    {
        Store8(actor + 1405, 0);
        Store8(actor + 1404, 0);
    }
    return ctx.r3.u32;
})

// Updates the zones of force that belong to an object (such as the beam of a gravity lift): lets each act on what is in it, and works out
// how strong the zones look and sound, which comes and goes little by little. Things that have left a zone are taken off the list.
//   In:  r3 the object's physics body {.., +4 bits, +8 the object, .., +128 the things in its zones}; r4 whether the zones are switched on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F08C0, object_update_phantoms, {
    constexpr uint32_t kHasZones = 0x4200, kIsOn = 0x20000, kContactSize = 12, kFull = 0x82000A2C;
    const uint32_t body = ctx.r3.u32, isOn = ctx.r4.u32;
    // Most objects have no such zones
    if ((Load32(body + 4) & kHasZones) == 0)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t acts = frame.Address(0), otherMoves = acts + 1, isOver = acts + 2, strength = frame.Address(4);
    const uint32_t object = Data(ctx, Load32(body + 8));
    Store8(acts, 0);
    // Bit 9: the object rests. As long as it does and nothing in the zone moves, the strength stays as it is
    bool changes = (Load32(object + 172) >> 9 & 1) == 0;
    double strongest = Real(kZero);
    const uint32_t list = Load32(body + 128);  // {the things, how many, ..}
    if (list != 0 && (isOn & 0xFF) != 0)
        for (int32_t i = 0; i < int32_t(Load32(Load32(body + 128) + 4)); ++i)
        {
            // Let the zone push or pull this thing. That also says how strongly
            const uint32_t contact = Load32(Load32(body + 128)) + uint32_t(i) * kContactSize;
            StoreFloat(strength, Real(kZero));
            const uint32_t stays =
                Call(ctx, base, body_pull_to_link, Load32(body + 8), isOn, contact, 0u, strength, acts, isOver, otherMoves);
            changes = Load8(otherMoves) != 0 || changes;
            // The strongest one counts
            if (!(strongest > Real(strength)))
                strongest = Real(strength);
            if (True(stays) || Load8(isOver) == 0)
                continue;
            // It is over: the last one takes its place, and is looked at next
            const uint32_t contacts = Load32(body + 128), left = Load32(contacts + 4) - 1;
            const uint32_t first = Load32(contacts);
            Store32(contacts + 4, left);
            Copy(first + uint32_t(i) * kContactSize, first + left * kContactSize, kContactSize);
            --i;
        }
    if (list != 0)
        ctx.r3.u64 = Load32(body + 128);
    // Nothing left in the zones: give the list back
    if (const uint32_t contacts = Load32(body + 128); contacts != 0 && Load32(contacts + 4) == 0)
    {
        Call(ctx, base, physics_list_delete, contacts);
        Store32(body + 128, 0);
    }
    // Half a second's ticks: that much it changes per tick
    const double half = Real(kHalf);
    const int32_t step = ppc::Fctiwz(Single(Single(Float(TicksPerSecond(ctx)) * half) + half));
    int32_t power = Load8(object + 178), force = Load8(object + 179);
    // Two numbers from 0 to 255 that the object's looks and sounds use: is anything pushed, and how strongly
    if (Load8(acts) != 0)
    {
        const int32_t wanted = ppc::Fctiwz(Single(Between(strongest, Real(kZero), Real(kOne)) * Real(kFull)));
        if (wanted != force)
            force = std::min(wanted > force ? force + step : force - step, wanted);
        power += step;
    }
    else
    {
        power -= step;
        force -= step;
    }
    const uint32_t contacts = Load32(body + 128);
    if (changes || contacts == 0 || Load32(contacts + 4) == 0)
    {
        Store8(object + 178, uint32_t(std::clamp(power, 0, 255)));
        Store8(object + 179, uint32_t(std::clamp(force, 0, 255)));
    }
    // Also note whether the zones are on
    const uint32_t bits = Load32(object + 172);
    Store32(object + 172, (isOn & 0xFF) != 0 ? bits | kIsOn : bits & ~kIsOn);
    return ctx.r3.u32;
})

// Draws the objects that glow or have a shadow of their own, each with the shader that its tag asks for. When there are too many, only
// nearer ones are drawn from the next picture on; when there are few, more of them.
//   In:  r3 the view; r4 an object to leave out
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217F180, view_draw_extra_objects, {
    constexpr uint32_t kOtherCount = 0x827E88CA;
    constexpr uint32_t kObjects = kRenderObjects + 12372, kObjectSize = 88, kEntrySize = 16;
    constexpr uint32_t kMore = 0x82730E58, kMuchMore = 0x820224F4, kLess = 0x82028BEC, kLessAdd = 0x82058C00;
    constexpr uint32_t kPerByte = 0x82039294, kHasOwnShader = 3;
    const uint32_t view = ctx.r3.u32, leftOut = ctx.r4.u32;
    // Switched off in the settings
    if (int32_t(Load32(kGraphicsChoices + 48)) <= 0)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    int32_t drawn = 0;
    // There are two lists; which one is used now?
    const uint32_t count = Load32(kRenderListLevel) == 0 ? Load16(kRenderObjects + 2) : Load16(kOtherCount);
    for (uint32_t i = 0; i < count; ++i)
    {
        // {bits, .., +4 which object, +8 whether it is seen, .., +12 how clearly}
        const uint32_t entry = kRenderObjects + 4 + i * kEntrySize;
        if ((Load16(entry) & 2) == 0 || Load16(entry + 8) == 0)
            continue;
        const uint32_t object = Load32(kObjects + Load32(entry + 4) * kObjectSize), data = Data(ctx, object);
        // Leave out hidden ones, the one that the caller named, those carried by others, and those that have faded out
        const bool hidden = True(Call(ctx, base, object_or_parent_is_hidden, object));
        if (hidden || object == leftOut || Load32(data + 16) != kNone || Load8(entry + 12) == 0)
            continue;
        // How large it is on the screen
        double size = Real(kZero);
        // How many points of the screen it covers, as a part of the screen's size
        if (const uint32_t camera = Load32(kViewNow); camera != 0)
        {
            Fractions(ctx, Single(Real(data + 144) * Real(data + 44)));
            Call(ctx, base, render_get_projected_size, camera + 468, data + 32);
            const double points = Float(ppc::Fctiwz(ctx.f1.f64));
            size = Single(Single(points * Real(kGraphicsChoices + 52)) / Float(int32_t(Load32(kScreenWidth + 16))));
        }
        // Draw it: with the shader that its tag names, or in the usual way
        Call(ctx, base, render_state_push);
        Call(ctx, base, visible_add_flat_object, view, object);
        const uint32_t tag = Load32(Data(ctx, object)), definition = tag != kNone ? TagData(tag) : 0;
        const double clearly = Single(Float(Load8(entry + 12)) * Real(kPerByte));
        if (definition != 0 && Load16(definition + 24) == kHasOwnShader && Load32(definition + 64) != kNone)
        {
            const uint32_t shader = Load32(definition + 64);
            Fractions(ctx, clearly, size);
            Call(ctx, base, shadow_draw_with_shader, view, 0u, 0u, object, shader);
        }
        else
        {
            Fractions(ctx, clearly, size);
            Call(ctx, base, shadow_draw, view);
        }
        Call(ctx, base, render_state_pop);
        ++drawn;
    }
    // In a cut scene the distance stays as it is
    const uint32_t switches = TlsSlot(ctx, tls::kCinematics);
    if (switches != 0 && Load8(switches + 5) != 0)
        return ctx.r3.u32;
    // How far away they are still drawn
    const int32_t wanted = int32_t(Load32(kGraphicsChoices + 48));
    double distance = Real(kShadowDistanceScale);
    if (drawn > wanted * 2)
        distance = Single(distance * Real(kMuchMore));
    else if (drawn > wanted)
        distance = Single(distance * Real(kMore));
    else if (drawn < wanted - 1)
        distance = Single(distance * Real(kLess) + Real(kLessAdd));
    // Never less than one unit
    StoreFloat(kShadowDistanceScale, distance > Real(kOne) ? distance : Real(kOne));
    return ctx.r3.u32;
})

// Starts and ends the weather of a map (rain, dust): each kind that a player can see from where they are has one effect.
//   In:  r3 is not used; r4 for each piece of the map 256 bits: which of its rooms are seen; r5 whether the weather is wanted
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8223D268, weather_clusters_changed, {
    constexpr uint32_t kPieceSize = 108;
    constexpr uint32_t kRoomSize = 220, kKindSize = 164;
    const uint32_t seen = ctx.r4.u32, map = Load32(kScenario);
    // Only when it is wanted, with one player on this machine, and on a map that has weather
    if ((ctx.r5.u32 & 0xFF) != 1 || map == 0 || Load16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180) != 1 || Load32(map + 1756) == kNone)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 352);
    // used: one bit for each kind of weather that is seen now
    const uint32_t used = frame.Address(16), effect = frame.Address(32), axes = frame.Address(144);
    const uint32_t kinds = TagData(Load32(map + 1756)), loaded = Load32(kActiveParts);
    for (uint32_t at = 0; at < 16; at += 4)
        Store32(used + at, 0);
    // The effect of each kind that runs now, or -1
    const auto Handle = [&](uint32_t kind) { return TlsSlot(ctx, tls::kRasterizerGameStates) + (kind + 2) * 4; };
    // Go through all rooms of the pieces of the map that are loaded
    for (uint32_t piece = 0; int32_t(piece) < int32_t(Load32(map + 20)); ++piece)
    {
        if ((ShiftBit(piece) & loaded) == 0)
            continue;
        const uint32_t data = TagData(Load32(Load32(map + 24) + piece * kPieceSize + 12));
        for (int32_t room = 0; room < int32_t(Load32(data + 180)); room = int16_t(room + 1))
        {
            // Is this room seen, and does it have weather?
            if ((Load32(seen + uint32_t((room >> 5) + int32_t(piece * 8)) * 4) & 1u << (room & 31)) == 0)
                continue;
            const int32_t which = int8_t(Load8(Load32(data + 184) + uint32_t(room) * kRoomSize + 25));
            if (which == -1)
                continue;
            const uint32_t choice = Load32(data + 136) + uint32_t(which) * 8, kind = Load16(choice + 4);
            if (int32_t(kind) >= int32_t(Load32(kinds + 52)))
                continue;
            const uint32_t tag = Load32(Load32(kinds + 56) + kind * kKindSize + 152), word = used + (kind >> 5) * 4;
            Store32(word, Load32(word) | 1u << (kind & 31));
            if (tag == kNone)
                continue;
            // Seen for the first time: start the effect
            if (Load32(Handle(kind)) == kNone)
            {
                Store32(effect, 0);
                Call(ctx, base, effect_new_data_initialize, effect);
                Store32(effect, 26);
                Store32(effect + 4, tag);
                Store32(effect + 44, 2);
                Store32(effect + 40, axes);
                Call(ctx, base, vector_pair_set_with_axes, kZeroVector, axes);
                const uint32_t made = Call(ctx, base, effect_make, effect);
                Store32(Handle(Load16(choice + 4)), made);
            }
            // The effect is where the player is
            const uint32_t handle = Load32(Handle(Load16(choice + 4)));
            if (handle == kNone)
                continue;
            if (const uint32_t entry = ValidEntry(TlsSlot(ctx, tls::kEffects), handle); entry != 0)
            {
                Store16(entry + 34, 0);
                Store16(entry + 32, (piece & 0xFF) << 8 | (uint32_t(room) & 0xFF));
            }
        }
    }
    // What isn't seen any more ends
    for (uint32_t kind = 0; int32_t(kind) < int32_t(Load32(kinds + 52)); ++kind)
    {
        if ((Load32(used + (kind >> 5) * 4) & 1u << (kind & 31)) != 0)
            continue;
        ctx.r3.u64 = Load32(Handle(kind));
        if (ctx.r3.u32 == kNone)
            continue;
        Call(ctx, base, effect_delete, Load32(Handle(kind)), 1u);
        Store32(Handle(kind), kNone);
    }
    return ctx.r3.u32;
})

// Has the graphics chip move the particles of one emitter (sparks, smoke): gives the shader what it needs to know, then works row by row.
// Rows whose time is over are thrown away.
//   In:  r3 the particles {.., +4 the part of the effect, .., +12, +16 the first row, +20 how many particles}; f1 how much time has gone
//        by; r5 the view; r6 the shader
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82150508, particle_emitter_update_on_chip, {
    constexpr uint32_t kColor = 0x827BF860, kPerRow = 16;
    const uint32_t emitter = ctx.r3.u32, view = ctx.r5.u32, shader = ctx.r6.u32;
    const double time = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t isLit = frame.Address(0), isSoft = frame.Address(4);
    const uint32_t kind = TlsElement(ctx, tls::kParticleEmitters, Load32(emitter + 12), 144);
    if (Load32(emitter + 16) == kNone || (Load16(kind + 4) >> 3 & 1) == 0)
        return ctx.r3.u32;
    // From the particles to the part of the tag that says how they look
    const uint32_t part = TlsElement(ctx, tls::kParticleSystems, Load32(emitter + 4), 88);
    const uint32_t group = Load32(TagData(Load32(part + 12)) + 48) + Load8(part + 16) * 68;
    const uint32_t definition = Load32(group + 60) + Load16(part + 10) * 92;
    const bool hasPlace = Load32(part + 20) != kNone;
    // Two switches of the shader
    Store32(isLit, (Load16(part + 8) >> 7 & 1) != 0 && hasPlace);
    Call(ctx, base, D3D_SetShaderConstantB, Load32(kDevice), 20u, isLit, 1u);
    // Lit ones need the light of the place where they are
    if (Load32(isLit) != 0)
    {
        Fractions(ctx, Real(definition + 52), Real(definition + 64));
        Call(ctx, base, particle_box_set);
    }
    Store32(isSoft, (Load8(part + 8) & 1) != 0 && (Load16(definition + 34) >> 13 & 1) != 0 && hasPlace);
    Call(ctx, base, D3D_SetShaderConstantB, Load32(kDevice), 21u, isSoft, 1u);
    // Soft ones fade where they touch something, so the shader needs the picture of how far away everything is
    if (Load32(isSoft) != 0)
        Call(ctx, base, water_set_camera_constants);
    // The numbers that it needs
    Call(ctx, base, effect_parameters_set_real_source, shader, part);
    Call(ctx, base, effect_parameters_set_byte_source, shader, TlsElement(ctx, tls::kParticleLocations, Load32(kind + 20), 96));
    Call(ctx, base, particle_emitter_give_numbers, emitter, view);
    Call(ctx, base, shader_send_part_numbers, emitter, view, shader);
    Call(ctx, base, particle_emitter_give_forces, emitter, view, shader);
    // How bright everything is
    StoreShaderRow(2272, Load32(kColor), 0, 58);
    // Then row by row; a row has up to 16 particles
    uint32_t row = Load32(emitter + 16);
    while (row != kNone)
    {
        // {.., +8 the next one, +12 which place, +14 how many particles, +16 how long it is still there}
        const uint32_t entry = ValidEntry(TlsSlot(ctx, tls::kParticleGpuRows), row);
        if (entry == 0)
            break;
        const double left = Real(entry + 16);
        const uint32_t particles = Load8(entry + 14);
        // Its time is over: take it out of the list, and give it back
        if (left < Real(kZero))
        {
            Store16(emitter + 20, Load16(emitter + 20) - particles);
            if (row == Load32(emitter + 16))
                Store32(emitter + 16, Load32(entry + 8));
            const uint32_t next = Load32(entry + 8);
            Call(ctx, base, particle_chain_delete, row, 0u);
            row = next;
            continue;
        }
        const uint32_t place = Load16(entry + 12);
        StoreFloat(entry + 16, Single(left - time));
        // Draw it. The particles of a row are at its end, therefore the subtraction
        Call(ctx, base, draw_shapes, 0u, (place + 1) * kPerRow - particles, particles);
        if (Load8(kParticlesSendAtOnce) != 0)
            Call(ctx, base, D3DDevice_BlockUntilIdle, Load32(kDevice));
        row = Load32(entry + 8);
    }
    return row;
})

// Takes over from the physics where an object is, and notes whether it has come to rest.
//   In:  r3 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231D1C8, object_update_from_physics, {
    constexpr uint32_t kHasBody = 7, kRests = 9;                // bits of an object at +172
    constexpr uint32_t kRestingTypes = 7391, kPartSize = 72;    // which types of objects can rest
    constexpr uint32_t kFixed = 6, kMovedByGame = 7;            // how a body is moved
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 208);
    const uint32_t turn = frame.Address(16), speed = frame.Address(32), matrix = frame.Address(48);
    bool rests = true;
    // Moves the object to where its body is
    const auto TakeOver = [&](uint32_t body, bool moves) {
        const int32_t parts = int32_t(Load32(body + 36));
        if (parts <= 0)
            return;
        // The body's main part, or -1
        const auto MainPart = [&] {
            const int32_t main = Byte(body + 12);
            return main < 0 || main >= int32_t(Load32(body + 36)) ? -1 : main;
        };
        const auto Part = [&](int32_t which) { return Load32(body + 32) + uint32_t(which) * kPartSize; };
        // Without a speed the object doesn't move on by itself
        const auto Stop = [&] { Call(ctx, base, object_set_velocities, object, kZeroVector, kZeroVector, 0u); };
        // A body that isn't in the physics at the moment has nothing to say
        if ((Load32(body + 4) >> 5 & 1) != 0)
            return Stop();
        const int32_t main = MainPart();
        if (main == -1)
            return Stop();
        // Nor has one that can't move, or one that the game itself moves
        if (const uint32_t how = Load8(Load32(Part(main) + 64) + 168); how == kFixed || how == kMovedByGame)
            return Stop();
        const uint32_t type = Load8(ObjectEntry(ctx, object) + 3);
        Call(ctx, base, light_get_marker_matrix, body, matrix);
        // Some keep the direction that they have, if one of their parts can't turn
        uint32_t ahead = matrix + 4, up = matrix + 28;
        bool keepsDirection = false;
        if ((ShiftBit(type) & 0x801) != 0)
            for (int32_t i = 0; i < int32_t(Load32(body + 36)); ++i)
                keepsDirection |= (Load8(Part(i) + 68) >> 1 & 1) != 0;
        if (keepsDirection)
            ahead = up = 0;
        else
            Call(ctx, base, object_axes_orthonormalize, object, ahead, up);
        // Put the object there
        Store8(frame.Address(7), 1);
        Call(ctx, base, object_set_place, object, matrix + 40, ahead, up, 0u, 0u, 0u, 0u);
        if (!moves)
            return Stop();
        // Then give it the body's speed, and how fast it turns if it can
        const int32_t moving = MainPart();
        Call(ctx, base, physics_body_part_get_velocity, body, uint32_t(moving), speed);
        uint32_t turning = 0;
        if ((Load8(Part(moving) + 68) & 2) == 0)
        {
            Call(ctx, base, physics_body_part_get_angular_velocity, body, uint32_t(moving), turn);
            turning = turn;
        }
        Call(ctx, base, object_set_velocities, object, speed, turning, 0u);
    };
    // Bit 7: it has a body of its own
    if ((Load32(data + 172) >> kHasBody & 1) != 0)
    {
        const uint32_t body = Body(Load32(data + 160));
        const bool moves = True(Call(ctx, base, physics_any_body_is_active, body));
        // Once more after it has come to rest, so that it has the final place
        if (moves || (Load32(data + 172) >> kRests & 1) != 0)
        {
            if (moves)
                Store32(body + 4, Load32(body + 4) & ~0x800u);
            TakeOver(body, moves);
        }
        rests = !moves;
        if (moves)
            Call(ctx, base, object_update_touches, object, Load32(data + 160));
    }
    else if (const uint32_t carrier = Load32(data + 16); carrier != kNone)
        rests = (Load32(Data(ctx, carrier) + 172) >> kRests & 1) != 0;  // it rests when its carrier does
    // Note the result, for the types of objects that can rest
    if ((ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kRestingTypes) != 0)
    {
        const uint32_t bits = Load32(data + 172);
        Store32(data + 172, rests ? bits | 1u << kRests : bits & ~(1u << kRests));
    }
    return ctx.r3.u32;
})

// How much a character of the AI would like to get into one seat of a vehicle: nearer seats are better, and one that another character
// already wants more is left to that one.
//   In:  r3 the character; r4 the vehicle; r5 the seat; r6 whether the height counts in the distance; r7 where the answer goes, or 0:
//        {vehicle, +4 seat, +8 where one gets in, +20 which way that is, +32 and +36 how good it is, +40 is very near, +41 looks at it,
//        +42 is near}
//   Out: r3 = 1 when the seat is a good choice
// (name unconfirmed)
H3_REPLACE_INT(8251A9D8, actor_consider_vehicle_seat, {
    constexpr uint32_t kActorSize = 2700, kLooksAt = 0x82022514, kVeryNear = 0x82022DB8, kNear = 0x820224F4;
    const uint32_t handle = ctx.r3.u32, vehicle = ctx.r4.u32, seat = ctx.r5.u32, to = ctx.r7.u32;
    const bool withHeight = (ctx.r6.u32 & 0xFF) != 0;
    const uint32_t actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t way = frame.Address(0), entrance = frame.Address(16), inside = frame.Address(32);
    const auto Team = [&] { return uint32_t(Short(actor + 32)); };
    // May it use that seat, and is there a way to get in?
    if (!True(Call(ctx, base, actor_can_use_seat, handle, vehicle, seat, Team())))
        return 0;
    if (Call(ctx, base, unit_choose_seat_side, Load32(actor + 20), vehicle, seat, inside, entrance) == kNone)
        return 0;
    // The seat can belong to a gun on a vehicle: ask about the whole vehicle
    const uint32_t whole = Call(ctx, base, object_or_carrying_vehicle, vehicle);
    const uint32_t driver = Call(ctx, base, unit_find_driver_seat, whole);
    const bool isFriendly = True(Call(ctx, base, vehicle_seat_is_taken, kNone, whole, driver, Team()));
    // Do others of the same side want this vehicle, too? The character itself doesn't count
    const int32_t others = int16_t(Call(ctx, base, object_count_variables, whole, Team()));
    const uint32_t isWanted = others > (Short(actor + 1374) != -1 ? 1 : 0);
    // How good is this kind of seat in general?
    Call(ctx, base, vehicle_seat_score_for_actor, vehicle, seat, uint32_t(isWanted != 0 || isFriendly), isWanted, 0u);
    const double seatScore = ctx.f1.f64;
    // How far is it from the character to where it gets in?
    const Vector place = ReadVector(entrance);
    double squared;
    if (withHeight)
    {
        const double y = Single(place.y - Real(actor + 860)), z = Single(place.z - Real(actor + 864)), x = Single(place.x - Real(actor + 856));
        squared = Single(x * x + Single(z * z + Single(y * y)));
    }
    else
    {
        const double x = Single(place.x - Real(actor + 856)), y = Single(place.y - Real(actor + 860));
        squared = Single(y * y + Single(x * x));
    }
    const double distance = Single(std::sqrt(squared));
    // How good is it with that way?
    Fractions(ctx, distance);
    Call(ctx, base, actor_seat_score_get, handle, vehicle, seat, 0u, 0u);
    const double wayScore = ctx.f1.f64;
    // The one who already goes there
    const uint32_t other = Call(ctx, base, vehicle_seat_get_next_user, vehicle, uint32_t(int32_t(int16_t(seat))), Team());
    if (other != kNone && other != handle && wayScore < Single(Real(TlsElement(ctx, kActors, other, kActorSize) + 1368) - seatScore))
        return 0;
    // The caller only wanted to know whether
    if (to == 0)
        return 1;
    // In which direction does it get in? Without a clear one: where it looks now
    StoreFloat(way, Single(Real(inside) - place.x));
    StoreFloat(way + 4, Single(Real(inside + 4) - place.y));
    StoreFloat(way + 8, Real(kZero));
    Call(ctx, base, vector2d_normalize, way);
    if (ctx.f1.f64 == Real(kZero))
        Copy(way, actor + 940, 12);
    // Does it look that way already? 1 = exactly, -1 = the other way
    const double looks = Single(Real(actor + 944) * Real(way + 4) + Single(Real(way) * Real(actor + 940)));
    Store8(to + 41, looks > Real(kLooksAt));
    Store8(to + 40, distance < Real(kVeryNear));
    Store8(to + 42, distance < Real(kNear) && looks > Real(kZero));
    StoreFloat(to + 32, seatScore);
    StoreFloat(to + 36, Single(seatScore + wayScore));
    // The rest of the answer
    Copy(to + 20, way, 12);
    Copy(to + 8, entrance, 12);
    Store16(to + 4, seat);
    Store32(to, vehicle);
    return 1;
})

// Draws the many equal small things of a model (such as grass or debris), each at its own place.
//   In:  r3 what is drawn {.., +4 the model, .., +12 and +14 numbers for the shader}; r4 in which way (8: as shadows); r5 one bit for
//        each: is it seen
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821741D0, model_draw_instances, {
    constexpr uint32_t kAsShadow = 8, kDepthOnly = 5;
    constexpr uint32_t kInstanceSize = 60, kGroupSize = 76, kMaterialSize = 36, kGlass = 5;
    constexpr uint32_t kMirrored = 6, kUsual = 2;  // which side of the triangles is left out
    const uint32_t what = ctx.r3.u32, seen = ctx.r5.u32;
    uint32_t how = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    const uint32_t isDrawn = frame.Address(0), rows = frame.Address(16), matrix = frame.Address(64), parent = frame.Address(128);
    const uint32_t model = TagData(Load32(Load32(what + 4) + 4));
    // Has the model such things at all?
    if (const uint32_t which = Load32(model + 28); which != kNone)
    {
        const uint32_t geometry = model + 100, group = Load32(geometry + 8) + which * kGroupSize;
        if (how == kAsShadow)
            how = kDepthOnly;
        // Tell the shader how its points are packed, and which light there is
        Call(ctx, base, device_set_viewport_planes, Load32(geometry + 20));
        // The first piece of the map that is loaded
        const uint32_t pieces = Load32(kActiveParts), object = Load32(Load32(what + 4) + 72);
        Call(ctx, base, models_set_object, uint32_t(31 - std::countl_zero(pieces & (0 - pieces))), object);
        const int32_t count = std::min(int32_t(Load32(group + 12)), int32_t(Load32(model + 32)));
        for (int32_t i = 0; i < count; ++i)
        {
            if ((Load32(seen + uint32_t(i >> 5) * 4) & 1u << (i & 31)) == 0)
                continue;
            // Its place, and the few triangles that it is made of
            const uint32_t instance = Load32(model + 36) + uint32_t(i) * kInstanceSize;
            const uint32_t mesh = Load32(group + 4) + Load16(Load32(group + 16) + uint32_t(i) * 8 + 4) * 16;
            // Where it is: its own place, seen from the bone to which it belongs
            const uint32_t place = Load32(Load32(what + 4) + 8);
            const uint32_t bones = place != kNone && (place & 0x80000000) == 0 ? (place & 0x0FFFFFFF) + kRenderHeapMemory : 0;
            Call(ctx, base, device_get_transposed_matrix, bones, Load32(instance + 4), parent);
            Call(ctx, base, matrix4x3_multiply, parent, instance + 8, matrix);
            // The shader wants it in rows, with the size in it
            const double scale = Real(matrix);
            for (uint32_t row = 0; row < 3; ++row)
            {
                for (uint32_t column = 0; column < 3; ++column)
                    StoreFloat(rows + row * 16 + column * 4, Single(Real(matrix + 4 + column * 12 + row * 4) * scale));
                StoreFloat(rows + row * 16 + 12, Real(matrix + 40 + row * 4));
            }
            Call(ctx, base, shader_set_bones, rows, 1u);
            // The drawing function takes a list of bits again. This time only one is set
            const int32_t bit = i - Short(mesh + 8);
            Store32(isDrawn + 4, 0);
            Store32(isDrawn, 0);
            Store32(isDrawn + uint32_t(bit >> 5) * 4, Load32(isDrawn + uint32_t(bit >> 5) * 4) | 1u << (bit & 31));
            // A negative size turns it inside out; then the other side of the triangles must be left out
            const bool mirrored = scale < Real(kZero);
            if (mirrored)
                Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), kMirrored);
            // Draw it, if it has a material. Glass is drawn elsewhere
            if (int32_t(Load32(model + 72)) > 0)
            {
                const uint32_t materials = Load32(model + 76);
                const int32_t material = Short(mesh);
                if (Load8(mesh + 12) != kGlass && material != -1 && Load32(materials + uint32_t(material) * kMaterialSize + 12) != kNone)
                {
                    // Three numbers in one register
                    const int64_t numbers = int64_t(Short(what + 12)) * 65536 + Short(what + 14);
                    const uint64_t key = (uint64_t(numbers) << 32) + uint64_t(int64_t(int32_t(geometry)));
                    Call(ctx, base, part_draw_if_visible, Whole{key}, geometry, group, mesh, how, isDrawn, materials);
                }
            }
            if (mirrored)
                Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), kUsual);
        }
    }
    // Put the settings for drawing back
    Store8(kShaderObjectIsKnown, 0);
    Call(ctx, base, render_globals_reset);
    return ctx.r3.u32;
})

// Takes a body out of the physics: its joints, its parts, what it carries, and what makes sounds and sparks where it touches something.
//   In:  r3 the body {.., +4 bits, .., +32 its parts, +36 how many, .., +116 its joints, +120 how many, .., +128 what it carries, +132,
//        +136}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82251BE0, body_remove_from_world, {
    constexpr uint32_t kPartSize = 72, kJointSize = 12, kShapeSize = 68, kImpactArraySize = 136;
    constexpr uint32_t kImpactSize = 180, kFixed = 6, kMovedByGame = 7;
    const uint32_t body = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    // First the joints. When the whole physics ends, they go with it
    for (int32_t i = 0; i < int32_t(Load32(body + 120)); ++i)
        if (Load8(kWorldHasEnds) == 0)
            Call(ctx, base, sub_82643B98, frame.Address(0), Load32(kHavokWorld), Load32(Load32(body + 116) + uint32_t(i) * kJointSize + 8));
    // Then the parts
    for (int32_t i = 0; i < int32_t(Load32(body + 36)); ++i)
    {
        const uint32_t part = Load32(Load32(body + 32) + uint32_t(i) * kPartSize + 64);
        const bool byGame = Load8(part + 168) == kMovedByGame;
        // Nobody is told about it any more
        if (!byGame)
            Call(ctx, base, sub_8263B628, part, Load32(kPhysicsListener));
        if ((Load32(body + 4) & 1) != 0 && !byGame && Load8(part + 168) != kFixed)
        {
            const uint32_t listener = Load32(kPhysicsListener);
            Call(ctx, base, sub_8263B670, part, listener != 0 ? listener + 4 : 0u);
        }
        Call(ctx, base, geometry_remove, part);
    }
    // Things that lie on it must notice that it is gone, or they would hang in the air
    if (const uint32_t carried = Load32(body + 128); carried != 0)
    {
        for (int32_t i = int32_t(Load32(carried + 4)) - 1; i >= 0; --i)
        {
            const uint32_t object = Load32(Load32(Load32(body + 128)) + uint32_t(i) * 12 + 4);
            if (object == kNone)
                continue;
            const uint32_t entry = ValidEntry(TlsSlot(ctx, tls::kObjects), object);
            if (entry != 0 && ShiftBit(Load8(entry + 3)) != 0 && Load32(entry + 12) != 0)
                Call(ctx, base, object_set_fixed_in_physics, object, 0u);
        }
        Store32(Load32(body + 128) + 4, 0);
    }
    // Its impacts: end their sounds and effects
    while (Call(ctx, base, body_count_impacts, body) != 0)
    {
        const uint32_t impact = Load32(TlsElement(ctx, tls::kImpactLists, Load32(body + 16), kImpactArraySize) + 4);
        const uint32_t entry = TlsElement(ctx, tls::kImpacts, impact, kImpactSize);
        if (Load32(entry + 4) == 3 && Load16(entry + 12) == 1)
            Call(ctx, base, impact_lose_contact, entry, impact, 0u);
        Call(ctx, base, impact_delete, impact);
    }
    // Give back the memory of the shapes that were made for it
    if ((Load32(body + 4) & 1) != 0)
        for (int32_t i = 0; i < int32_t(Load32(body + 36)); ++i)
        {
            // A list {address, how many, how many fit; the highest bit of that says that the memory isn't its own}
            const uint32_t shapes = Load32(body + 32) + uint32_t(i) * kPartSize, room = Load32(shapes + 8);
            if ((room & 0x80000000) == 0)
            {
                const uint32_t pool = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
                Call(ctx, base, havok_memory_free, pool, Load32(shapes), (room & 0x3FFFFFFF) * kShapeSize, 21u);
            }
            const uint32_t bits = Load32(shapes + 8);
            Store32(shapes, 0);
            Store32(shapes + 4, 0);
            Store32(shapes + 8, (bits & 0x40000000) | 0x80000000);
        }
    // Its two phantoms: shapes without a body, which only notice what they touch
    for (uint32_t at = 132; at <= 136; at += 4)
        if (const uint32_t action = Load32(body + at); action != 0)
            Call(ctx, base, havok_world_remove_phantom, Load32(kHavokWorld), action);
    // Bit 3: it is in the physics
    Store32(body + 4, Load32(body + 4) & ~8u);
    return ctx.r3.u32;
})

// A character of the AI considers throwing a grenade at an enemy who drives a vehicle or comes near: whether it may, how likely it is, and
// where to.
//   In:  r3 the character
//   Out: r3 = -1 always
// (name from the game's own list of behaviors: "anti_vehicle_grenade")
H3_REPLACE_INT(825327E8, impulse_anti_vehicle_grenade, {
    constexpr uint32_t kFighters = 4099, kChanceByDifficulty = 23, kAhead = 0x82026484;
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t place = frame.Address(0);
    // The work itself; it stops at the first thing that speaks against it
    const auto Consider = [&] {
        const uint32_t enemy = Load32(actor + 1196);
        if (enemy == kNone || True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
            return;
        const uint32_t prop = TlsElement(ctx, kProps, enemy, kPropSize), known = Call(ctx, base, prop_reference_position, prop);
        // What the enemy holds in the hands
        const uint32_t object = Load32(prop + 16);
        uint32_t weapon = kNone;
        if ((ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kFighters) != 0)
        {
            const uint32_t data = Data(ctx, object);
            if (const int32_t slot = Byte(data + 602); slot != -1)
                weapon = Load32(data + uint32_t(slot + 152) * 4);
        }
        // Only when it sees or hears the enemy right now
        const int32_t sees = Byte(prop + 28);
        if (sees < 1 || sees > 2)
            return;
        // Only at one in a vehicle, or one whose weapon asks for it
        if (Load32(known + 68) == kNone &&
            (weapon == kNone || (Load32(TagData(Load32(Data(ctx, weapon))) + 428) >> 13 & 1) == 0))
            return;
        // Has it any grenades, and does it know how to throw them?
        const uint32_t grenade = Call(ctx, base, actor_get_current_grenade_properties, handle);
        if (grenade == 0 || Load16(grenade + 6) == 0xFFFF)
            return;
        // Has enough time gone by since the last one?
        if (const uint32_t last = Load32(actor + 2500); last != kNone)
        {
            const double since = Single(Float(int32_t(Now(ctx) - last)) * SecondsPerTick(ctx));
            Call(ctx, base, actor_get_grenade_delay, handle);
            if (since < ctx.f1.f64)
                return;
        }
        const auto InCampaign = [&] { return Load32(TlsSlot(ctx, kGame) + 16) == 1; };
        // How likely it is: the chance from its tag, times that of the difficulty, for one tick
        Call(ctx, base, game_difficulty_get_real_value, kChanceByDifficulty, InCampaign() ? uint32_t(Short(TlsSlot(ctx, kGame) + 332))
            : 1u);
        const double difficulty = ctx.f1.f64;
        Fractions(ctx, Real(grenade + 48));
        Call(ctx, base, tick_part_of_second);
        double chance = Single(ctx.f1.f64 * difficulty);
        if (InCampaign() && (Load32(TlsSlot(ctx, kGame) + 340) >> 3 & 1) != 0)
            chance = Real(kOne);  // a skull that the player found: they throw all the time
        // Roll the dice
        const bool wants = NextRandomUnit(TlsSlot(ctx, kRandomSeed)) < chance;
        if (!True(Call(ctx, base, actor_squad_task_recently_started, handle, uint32_t(wants))))
            return;
        // It does it: turn to that enemy
        Call(ctx, base, target_find_way_place, handle, Load32(actor + 1196));
        // Aim at where the enemy will be in a moment
        Call(ctx, base, reference_frame_vector_to_local, Load16(known + 88), known + 28, place);
        const Vector speed = ReadVector(place);
        const double ahead = Real(kAhead);
        Copy(place, known + 76, 16);
        const Vector now = ReadVector(place);
        WriteVector(place, {Single(speed.x * ahead + now.x), Single(speed.y * ahead + now.y), Single(speed.z * ahead + now.z)});
        Call(ctx, base, actor_try_throwing_grenade, handle, place, Load32(actor + 1196), 0u);
    };
    Consider();
    return kNone;
})

// Prepares the seven directions that an effect at a hit can ask for: along the surface's normal, the way of the shot and the way back, how
// it would bounce off, down, up, and the ground below.
//   In:  r3 the place; r4 the way of the shot; r5 the surface's normal; r6 where they go: 7 times {the place, +12 the direction, +24 its
//        name}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F6A10, impact_make_effect_places, {
    constexpr uint32_t kDown = 0x8203AB18, kUp = 0x8203AAE4;
    constexpr uint32_t kNames[7] = {173, 487, 490, 179, 180, 187, 168};
    const uint32_t place = ctx.r3.u32, shot = ctx.r4.u32, normal = ctx.r5.u32, to = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // The answer when it looks for the ground
    const uint32_t ground = frame.Address(0);  // {how far below, the direction there, .., +60 which surface}
    const auto Direction = [&](uint32_t which) { return to + which * 28 + 12; };
    Store16(ground + 60, kNone);
    // All seven are at the same place at first; they differ in their direction and name
    for (uint32_t i = 0; i < 7; ++i)
    {
        Copy(to + i * 28, place, 12);
        Store32(to + i * 28 + 24, kNames[i]);
    }
    // Along the normal, along the shot, and back where it came from
    Copy(Direction(0), normal, 12);
    Copy(Direction(1), shot, 12);
    const Vector back = ReadVector(shot);
    const double minusOne = Real(kMinusOne);
    WriteVector(Direction(2), {Single(back.x * minusOne), Single(back.y * minusOne), Single(back.z * minusOne)});
    // The way of the shot mirrored at the surface, made one long
    const Vector n = ReadVector(Direction(0)), s = ReadVector(Direction(1));
    const double along = Single(Single(s.y * n.y + Single(n.x * s.x + Single(s.z * n.z))) * Real(kTwo));
    WriteVector(Direction(3), {Single(ppc::Fnmsub(n.x, along, s.x)), Single(ppc::Fnmsub(n.y, along, s.y)), Single(ppc::Fnmsub(n.z, along, s.z))});
    const Vector m = ReadVector(Direction(3));
    const double length = Single(std::sqrt(Single(m.z * m.z + Single(m.x * m.x + Single(m.y * m.y)))));
    // Can't be done when it has no length at all
    if (!(std::fabs(length) < Real(kAlmostNothing)))
    {
        const double by = Single(Real(kOne) / length);
        WriteVector(Direction(3), {Single(m.x * by), Single(m.y * by), Single(m.z * by)});
    }
    Copy(Direction(0), normal, 12);
    // Down and up
    Copy(Direction(4), kDown, 12);
    Copy(Direction(5), kUp, 12);
    const double zero = Real(kZero);
    Fractions(ctx, zero);
    // The last one is on the ground below, with the ground's own direction. No ground: up
    if (True(Call(ctx, base, water_find_at, 1u, place, 0u, ground)))
    {
        const double below = Real(ground), side = Single(below * zero);
        const Vector p = ReadVector(place);
        WriteVector(to + 168, {Single(side + p.x), Single(p.y + side), Single(p.z + below)});
        Copy(Direction(6), ground + 4, 12);
    }
    else
        Copy(Direction(6), kUp, 12);
    return ctx.r3.u32;
})

// Is this a good moment to save the game? Not while someone fights, falls, drives fast, or while anything dangerous flies around.
//   In:  nothing
//   Out: r3 = 1 when it is
// (name unconfirmed)
H3_REPLACE_INT(82243388, game_safe_to_save, {
    constexpr uint32_t kIsBusy = 63521, kWait = 0x82022850;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t flags = frame.Address(0);
    // {.., +16 since when it waits, +20 who is in the way}
    const uint32_t saving = TlsSlot(ctx, tls::kGameSave), blocker = saving + 20;
    Store32(blocker, kNone);
    // Has the last attempt been long enough ago?
    if (const uint32_t since = Load32(saving + 16); since != kNone)
    {
        const int32_t wait = ppc::Fctiwz(Single(Float(TicksPerSecond(ctx)) * Real(kWait) + Real(kHalf)));
        if (int32_t(Now(ctx)) <= int32_t(uint32_t(wait) + since))
            return 0;
    }
    // Have two sides just become friends or enemies?
    const uint32_t teams = TlsSlot(ctx, tls::kAllegiances);
    const int32_t count = Short(teams);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t pair = teams + 4 + uint32_t(i) * 20;
        const uint32_t one = uint32_t(Short(pair)), two = uint32_t(Short(pair + 2));
        if (True(Call(ctx, base, teams_are_allied_now, one, two)) || True(Call(ctx, base, teams_are_allied_now, two, one)))
            return 0;
    }
    // Ask one after the other: characters that fight, shots that fly at a player, items, units that do certain things... Each says who is
    // in the way
    if (True(Call(ctx, base, fighting_character_find, blocker)) || True(Call(ctx, base, players_find_incoming_projectile, blocker)) ||
        True(Call(ctx, base, item_find_with_count_354, blocker)) || True(Call(ctx, base, effects_contain_a_player)) ||
        True(Call(ctx, base, units_find_playing_animation, blocker)) || True(Call(ctx, base, player_find_in_air, blocker)) ||
        True(Call(ctx, base, players_find_flagged_unit, blocker)))
        return 0;
    // Are players still on their way into the game?
    Call(ctx, base, players_scan_flags, flags, flags + 1);
    if (Load8(flags) != 0 || Load8(TlsSlot(ctx, kGame) + kIsBusy) != 0)
        return 0;
    // Is a player close to a vehicle that moves, or to one that somebody could still get into?
    if (True(Call(ctx, base, players_are_near_moving_vehicle, blocker)) || True(Call(ctx, base, players_find_nearby_vehicle, blocker)))
        return 0;
    // And a switch of the players that also changes from how far away things are drawn
    return Load8(TlsSlot(ctx, tls::kPlayersGlobals) + 216) == 0 ? 1u : 0u;
})

// Makes the effects of a jet that blows against the ground (dust under a flying vehicle): from each of its nozzles it looks for the
// ground, and makes the effect stronger the nearer that is.
//   In:  r3 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82372498, object_make_jet_ground_effects, {
    constexpr uint32_t kMost = 16, kMarkerSize = 112, kDown = 0x8203AB18, kUnknown = 0x8203ACB4;
    constexpr uint32_t kWhy = 0x82043850, kSpread = 0x82022BBC;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), tag = TagData(Load32(data));
    // Its tag has no such effect
    if (Load32(tag + 1064) == kNone)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The engine is off
    if (!(Real(data + 684) > Real(kZero)))
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 2496);
    const uint32_t way = frame.Address(0), randomWay = frame.Address(16), middle = frame.Address(32), reach = frame.Address(48);
    const uint32_t still = frame.Address(64), effect = frame.Address(80), hit = frame.Address(192), places = frame.Address(288);
    const uint32_t markers = frame.Address(512);
    // Where are its nozzles?
    const int32_t count = int16_t(Call(ctx, base, object_markers_get, object, names::kHoverThrusters, markers, kMost, 0u));
    Call(ctx, base, unit_get_boost, object);
    const double power = ctx.f1.f64, one = Real(kOne), zero = Real(kZero), half = Real(kHalf);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t marker = markers + uint32_t(i) * kMarkerSize, place = marker + 96;
        // A line from the nozzle, a little to one side by chance
        Store16(hit + 32, kNone);
        Fractions(ctx, zero, Real(kSpread));
        Call(ctx, base, direction_randomize, kSeedForEffects, 0u, kWhy, 621u, marker + 60, 0u, 0u, randomWay);
        Copy(reach, randomWay, 12);
        if (!True(Call(ctx, base, collision_test_vector, Whole{Load64(kLineTestSolid)}, 0u, place, reach, object, kNone, kNone, hit)))
            continue;
        // How strong: how much the nozzle points down, how near the ground is, and how fast the engine runs
        const double strong = Single(Single(-Real(marker + 68) * Single(one - Real(hit + 4))) * Real(data + 684));
        if (!(strong > zero))
            continue;
        const double strength = strong < one ? strong : one;
        // The effect is halfway between the nozzle and the ground
        const Vector from = ReadVector(place), ground = ReadVector(hit + 8);
        for (uint32_t at = 0; at < 12; at += 4)
            Store32(still + at, 0);
        WriteVector(middle, {Single(Single(from.x + ground.x) * half), Single(Single(from.y + ground.y) * half),
                             Single(Single(from.z + ground.z) * half)});
        // The usual places for the effect of a hit: here the jet is the shot
        Copy(way, randomWay, 12);
        Call(ctx, base, vector3d_normalize_with_fallback, way, kDown);
        Call(ctx, base, impact_make_effect_places, hit + 8, way, hit + 36, places);
        // One more place, after the seven usual ones
        const uint32_t extra = places + 7 * 28;
        const Vector bounced = Mirrored(ReadVector(way), ReadVector(hit + 36));
        Store32(extra + 24, names::kMidpoint);
        Copy(extra, middle, 12);
        WriteVector(extra + 12, bounced);
        // Describe the effect and make it
        const uint32_t what = Load32(tag + 1064);
        Store32(effect, 0);
        Call(ctx, base, effect_new_data_initialize, effect);
        Store32(effect + 4, what);
        Store32(effect + 44, 8);
        Store32(effect + 108, 0);
        Store32(effect, 4);
        Store32(effect + 40, places);
        // In which part of the map
        Copy(effect + 100, data + 28, 4);
        StoreFloat(effect + 76, strength);
        StoreFloat(effect + 80, power);
        Store32(effect + 60, 0);
        Store32(effect + 36, 0);
        Store32(effect + 88, still);
        Store32(effect + 84, kUnknown);
        Call(ctx, base, effect_make, effect);
    }
    return ctx.r3.u32;
})

// Gives the shaders all numbers that a trail (contrail) needs when it is drawn.
namespace
{
    //   trail: {.., +4 which one, .., +12 how many points}; own: its own numbers; which: which of the shader's lists of numbers
    void SetTrailShaderNumbers(PPCContext& ctx, uint8_t* base, uint32_t which)
    {
        constexpr uint32_t kTrailSize = 76, kEffectSize = 96, kTagSize = 48;
        constexpr uint32_t kToRadians = 0x82024FD4, kOwnNumbers = 16, kCanChange = 0xFEC0;
        const uint32_t part = ctx.r3.u32, shader = ctx.r4.u32, own = ctx.r5.u32;
        ppc::FlushModeOff flushModeOff(ctx);
        GuestFrame frame(ctx, base, 464);
        const uint32_t rows = frame.Address(16);  // each row has room for four numbers; often only the first is used
        const uint32_t trail = TlsElement(ctx, tls::kContrailsSecond, Load32(part + 4), kTrailSize);
        const uint32_t effect = TlsElement(ctx, tls::kContrails, Load32(trail + 20), kEffectSize);
        const uint32_t tag = Load32(TlsElement(ctx, tls::kContrailSystems, Load32(effect + 8), kTagSize) + 16);
        const uint32_t definition = Load32(TagData(tag) + 4) + Load32(trail + 16) * 620;
        const auto Put = [&](uint32_t row, double value, uint32_t column = 0) { StoreFloat(rows + row * 16 + column * 4, value); };
        const double one = Real(kOne), toRadians = Real(kToRadians);
        Put(0, Float(Load8(definition + 302)));
        Put(1, Float(Load8(definition + 303)));
        Put(2, Float(Load16(definition + 300)));
        Put(3, Float(Load16(part + 12)));
        Copy(rows + 64, definition + 368, 8);
        Copy(rows + 80, definition + 376, 8);
        Copy(rows + 96, trail + 68, 8);
        Put(7, Single(Float(int32_t(Now(ctx))) * SecondsPerTick(ctx)));
        Copy(rows + 128, effect + 84, 12);
        Put(9, Single(one / Real(definition + 4)));
        Put(9, Real(definition + 8), 1);
        Put(9, Single(one / Single(Real(definition + 12) * toRadians)), 2);
        Put(9, Single(Real(definition + 16) * toRadians), 3);
        Put(10, Real(kZero));
        // The trail's own numbers, but only those that the tag says change
        Call(ctx, base, memory_fill, rows + 11 * 16, 0u, 240u);
        for (uint32_t i = 0; i < kOwnNumbers; ++i)
            if ((Load32(definition + 580) & kCanChange & 1u << i) != 0)
                Put(10 + i, Real(own + 16 + i * 4));
        Call(ctx, base, shader_set_numbers, shader, Load32(shader + 4) + which * 12, rows);
    }
}

//   In:  r3 the part of a trail; r4 the shader; r5 the trail's own numbers
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82462F90, trail_set_shader_numbers, {
    SetTrailShaderNumbers(ctx, base, 0);
    return ctx.r3.u32;
})

// The same for the picture of what is behind the trail.
//   In:  r3 the part of a trail; r4 the shader; r5 the trail's own numbers
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82462C68, trail_set_shader_numbers_behind, {
    SetTrailShaderNumbers(ctx, base, 1);
    return ctx.r3.u32;
})

// Is there something at a place of the map: a wall, a piece of scenery, or an object? Used to find free places.
//   In:  r3 what counts (64 bits; upper half: bit 1 walls, bit 3 scenery; lower half: bit 0 objects, bits 1.. which types of them); r4 the
//        place; r5 and r6 two objects that don't count; r7 where the reason goes (1 outside of the map, 3 scenery, 4 an object), or 0
//   Out: r3 = 1 when there is something
// (name unconfirmed)
H3_REPLACE_INT(8209E7E0, place_is_blocked, {
    constexpr uint32_t kPieces = 16, kPieceSize = 108, kRoomSize = 220, kInstanceSize = 76, kFind = 12;
    constexpr uint32_t kWalls = 2, kScenery = 8, kObjects = 1;
    const Whole what{ctx.r3.u64};
    const uint32_t place = ctx.r4.u32, first = ctx.r5.u32, alsoIgnored = ctx.r6.u32, reasonTo = ctx.r7.u32;
    const uint32_t still = uint32_t(ctx.r3.u64 >> 32), moving = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t room = frame.Address(0), found = frame.Address(4), piece = frame.Address(16);
    uint32_t reason = 0;
    const auto IsBlocked = [&] {
        // In which piece of the map is it?
        const uint32_t loaded = Load32(kActiveParts);
        uint32_t which = 0, leaf = kNone;
        // Ask each piece that is loaded. "None" of them means outside of the map, or inside a wall
        for (; which < kPieces; ++which)
        {
            if ((loaded & 1u << which) == 0)
                continue;
            leaf = Call(ctx, base, bsp3d_find_leaf, Call(ctx, base, structure_bsp_get_resources, which), 0u, place);
            if (leaf != kNone)
                break;
            reason = 1;
        }
        if (leaf == kNone)
            return reason != 0;
        // Nothing more to look for
        if ((still & (kWalls | kScenery)) == 0 && (moving & kObjects) == 0)
            return false;
        // In which room of the piece?
        Store8(room, which);
        const uint32_t tag = TagData(Load32(Load32(Load32(kScenario) + 24) + which * kPieceSize + 12));
        const uint32_t cluster = Load8(Load32(tag + 52) + leaf);
        Store8(room + 1, cluster);
        Call(ctx, base, structure_summary_get, which, piece);
        // The scenery of that room: rocks, crates and the like that belong to the map
        if ((still & kScenery) != 0)
        {
            const uint32_t map = Load32(piece + 4);
            const uint32_t own = Load32(map + 184) + cluster * kRoomSize;
            const uint32_t instances = Load32(map + 744) + uint32_t(Short(own + 156)) * kInstanceSize;
            for (int32_t i = 0; i < int32_t(Load32(instances + 52)); ++i)
            {
                const uint32_t list = Load32(instances + 56) + uint32_t(i) * 16;
                for (int32_t j = 0; j < int32_t(Load32(list + 4)); ++j)
                    if (True(Call(ctx, base, structure_instance_contains, piece, uint32_t(Load16(Load32(list + 8) + uint32_t(j) * 2)),
                        still, place)))
                    {
                        reason = 3;
                        return true;
                    }
            }
        }
        if ((moving & kObjects) == 0)
            return false;
        Store32(found, 0);  // nothing found yet
        // Then the objects in that room
        const uint32_t kinds = Call(ctx, base, unit_control_flags_pack, what) & 0xFFFF, types = moving >> 1 & 0x3FFF;
        uint32_t object = Call(ctx, base, hashed_lookup_first, Load32(ctx.r13.u32) + kFind, room, uint32_t(Load16(room)), 20u, found);
        while (object != kNone)
        {
            // {type, .., +2 bits, +4 where, +16 how large}
            const uint32_t entry = Load32(found);
            if ((ShiftBit(uint32_t(Byte(entry))) & types) != 0 && (Load16(entry + 2) & kinds) == 0)
            {
                // Is the place within the object's size at all? Only then look exactly
                const double z = Single(Real(entry + 12) - Real(place + 8)), x = Single(Real(entry + 4) - Real(place));
                const double y = Single(Real(entry + 8) - Real(place + 4)), size = Real(entry + 16);
                const double squared = Single(y * y + Single(x * x + Single(z * z)));
                if (!(squared > Single(size * size)) && object != first && object != alsoIgnored &&
                    True(Call(ctx, base, object_tree_contains_place, object, 1u, what, place, first, alsoIgnored)))
                {
                    reason = 4;
                    return true;
                }
            }
            object = Call(ctx, base, linked_datum_list_next, room, found);
        }
        return false;
    };
    const bool blocked = IsBlocked();
    if (reasonTo != 0)
        Store32(reasonTo, reason);
    return blocked ? 1u : 0u;
})

// A character of the AI chooses what to do about its target: works out from where it could shoot at it, and notes that.
//   In:  r3 the character; r4 where the answer goes {.., +36 nothing found, +37 found, +40 how far away at most}
//   Out: r3 = 1 when it has a target
// (name from the game's own list of behaviors: "uncover")
H3_REPLACE_INT(820D2C68, behavior_uncover_decide, {
    constexpr uint32_t kUp = 0x8203AAE4, kNobody = 0x8272D274, kSearches = 0x8272D604;
    constexpr uint32_t kQuestionSize = 5924;
    const uint32_t handle = ctx.r3.u32, answer = ctx.r4.u32, actor = Actor(ctx, handle);
    // No target
    if (Load32(actor + 1196) == kNone)
        return 0;
    // It has one, but can't move now
    if (Load8(actor + 60) == 0)
        return 1;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6192);
    const uint32_t isKept = frame.Address(0), buffer = frame.Address(8), score = frame.Address(16), choice = frame.Address(32);
    const uint32_t question = frame.Address(176);
    // What it knows about the target
    const uint32_t prop = TlsElement(ctx, kProps, Load32(actor + 1196), kPropSize);
    const uint32_t tracking = Load32(prop + 20) != kNone ? TlsElement(ctx, kTrackings, Load32(prop + 20), kTrackingSize) : 0;
    const uint32_t known = tracking != 0 ? tracking + 116 : 0;
    // Fill in the question: which of all places suits this best?
    Call(ctx, base, memory_fill, question, 0u, kQuestionSize);
    Store8(question + 2269, 1);
    Store16(question, 3);
    double distance;
    if (known != 0 && Load16(known + 76) == 1)
    {
        // Where it last knew the target to be
        const uint32_t place = known + 84;
        Call(ctx, base, ai_point_get_world_position, place, question + 36);
        const uint32_t surface =
            Load16(known + 96) != 0xFFFF ? Call(ctx, base, point_get_cluster_ahead, question + 36, kUp) : uint32_t(Load16(known + 78));
        Store8(question + 32, 1);
        Copy(question + 48, place, 16);
        Store16(question + 68, surface);
        Store32(question + 64, Load32(known + 80));
        Call(ctx, base, ai_point_distance_squared_to_position, place, actor + 856);
        distance = Single(std::sqrt(ctx.f1.f64));
    }
    else
    {
        Store8(question + 83, 0);
        distance = Real(prop + 52);
    }
    // Between which distances
    if (const uint32_t limits = Call(ctx, base, actor_get_search_properties, handle); limits != 0)
    {
        const double nearest = Real(limits + 16);
        Store32(question + 1924, ToWhole(nearest > distance ? distance : nearest));  // the smaller one
        Store32(question + 1928, ToWhole(Real(limits + 20)));
    }
    else
    {
        Store32(question + 1924, 0);
        Store32(question + 1928, 100);
    }
    const double most = Real(answer + 40);
    // What matters: to see the target, to be near enough, and not to be in the way
    Store8(question + 70, 1);
    Store8(question + 80, 1);
    Store8(question + 92, 1);
    StoreFloat(question + 72, Real(kTwo));
    StoreFloat(question + 76, Float(int32_t(Load32(question + 1924))));
    if (most != Real(kZero))
        StoreFloat(question + 28, most);
    // Not the place where it is already
    if (Load8(actor + 1836) != 0 && Load16(actor + 1828) != 2 && Load32(actor + 1488) != Load32(kNobody))
    {
        Store8(question + 1932, 1);
        Store32(question + 1934, Load32(actor + 1488));
    }
    // Ask. That needs a lot of memory, which is shared, so it has to be given back
    const uint32_t memory = Call(ctx, base, shared_buffer_take);
    Store32(buffer, memory);
    const uint32_t place = Call(ctx, base, actor_choose_position_or_keep, handle, question, choice, score, memory, isKept);
    // Found a good one: go there, if a way leads to it
    if (place != Load32(kNobody) && Short(choice + 8) <= 1)
    {
        const uint32_t kept = Load8(isKept) != 0 ? memory : 0;
        if (Call(ctx, base, actor_set_firing_position, handle, place, choice, Load32(score), kept, 1u) != Load32(kNobody))
        {
            Store8(answer + 37, 1);
            Store16(actor + 1726, Load16(actor + 1726) | 4);
            Store32(actor + 1720, Load32(actor + 1720) & ~0x10000000u);
            Call(ctx, base, shared_buffer_release, buffer);
            return 1;
        }
    }
    // Nothing found
    Store8(answer + 36, 1);
    Store32(Load32(kSearches) + 8, Load32(kBehaviorRound));
    Call(ctx, base, shared_buffer_release, buffer);
    return 1;
})

// Moves everything on an object's mixing board on by one tick: how much each animation counts, the ones that play on top of the
// main one, the way it aims and looks, and its face. (See types/mixing_boards.h.)
//   In:  r3 the animation state {.., +116 which board, .., +176 the board's data}; r4 is not used; r5 the object
//   Out: r3 = 1 when anything changed
// (name unconfirmed)
H3_REPLACE_INT(820D6F50, mixing_board_update, {
    constexpr uint32_t kBoards = mixing_boards::kBoards, kStep = 0x820EBB20, kPerTick = 0x8273C0B0;
    const uint32_t state = ctx.r3.u32, object = ctx.r5.u32, which = Load32(state + 116);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // There are three boards: for bipeds, vehicles and giants
    if (which > 2)
        return 0;
    const uint32_t board = kBoards + which * mixing_boards::kBoardSize;
    uint32_t changed = 0;
    // It has five kinds of entries: where each kind begins, and how many there are. (The values don't change by themselves)
    const auto List = [&](uint32_t at) { return Load32(board + at) + state + 176; };
    const auto Count = [&](uint32_t at) { return int32_t(Load32(board + at + 4)); };
    const auto IsUsed = [](uint32_t channel) {
        return Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 0x8000;
    };
    // Weights that are on their way to a new goal
    const int32_t weights = Count(20);
    for (int32_t i = 0; i < weights; ++i)
        changed |= Call(ctx, base, smooth_number_update, List(20) + uint32_t(i) * 12) & 0xFF;
    // Animations on top of the main one, such as throwing a grenade while it runs
    const int32_t overlays = Count(28);
    for (int32_t i = 0; i < overlays; ++i)
        if (const uint32_t channel = List(28) + uint32_t(i) * 52; IsUsed(channel))
            changed |= Call(ctx, base, animation_state_advance, channel, state, kStep, object) & 0xFF;
    // A third of the rest of the way each time, until it is there
    const double tiny = Real(kAlmostNothing), perTick = Real(kPerTick);
    const auto Slide = [&](uint32_t from, uint32_t to) {
        const double goal = Real(to), now = Real(from), rest = Single(goal - now);
        if (std::fabs(rest) < tiny)
        {
            StoreFloat(from, goal);
            return;
        }
        StoreFloat(from, Single(rest * perTick + now));
        changed |= 1;
    };
    // Where it aims and looks: to the side (+20) and up (+24), and where to (+28, +32)
    const int32_t aims = Count(44);
    for (int32_t i = 0; i < aims; ++i)
        if (const uint32_t channel = List(44) + uint32_t(i) * 52; IsUsed(channel))
        {
            Slide(channel + 20, channel + 28);
            Slide(channel + 24, channel + 32);
        }
    // The face: blinking and speaking
    const int32_t faces = Count(52);
    for (int32_t i = 0; i < faces; ++i)
        if (const uint32_t channel = List(52) + uint32_t(i) * 92; IsUsed(channel))
            Call(ctx, base, face_animation_update, channel);
    return changed;
})

// Breaks an object into copies of itself that fly apart: each gets its own way by chance.
//   In:  r3 the object; r4 whether r5 is the seed for the chance; r5 the seed; r6 where goes whether it did; r7 where the seed goes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823400D8, projectile_split, {
    constexpr uint32_t kWhy = 0x82042D30, kWhere = 0x82042D4C, kDataSize = 504, kPhysicsSize = 152, kIsCopy = 0x80000;
    const uint32_t object = ctx.r3.u32, seed = ctx.r5.u32, didTo = ctx.r6.u32, seedTo = ctx.r7.u32;
    const bool hasSeed = (ctx.r4.u32 & 0xFF) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 752);
    const uint32_t speed = frame.Address(48), ownSeed = frame.Address(60), way = frame.Address(64), ahead = frame.Address(80);
    const uint32_t up = frame.Address(96), saved = frame.Address(112);
    Store8(didTo, 0);
    const uint32_t data = Data(ctx, object), tag = TagData(Load32(data));
    // Its tag doesn't want it to be launched like this
    if ((Load32(tag + 248) >> 5 & 1) == 0)
        return ctx.r3.u32;
    // Sends the object off with the speed that it has
    const auto Launch = [&] {
        Copy(speed, data + 120, 12);
        Call(ctx, base, projectile_move, object, speed);
    };
    // It doesn't split: one is enough
    if (Load32(tag + 660) == 0)
    {
        Launch();
        return ctx.r3.u32;
    }
    const uint32_t split = Load32(tag + 664);  // {how many rows, how many in each, +4 and +8 how far apart}
    // Remember everything about it, since each copy starts from the same state
    Call(ctx, base, memory_copy, saved, data, kDataSize);
    Copy(way, data + 120, 12);
    Call(ctx, base, vector3d_normalize, way);
    const double fast = ctx.f1.f64;
    if (!(fast > Real(kAlmostNothing)))
        return ctx.r3.u32;
    // All ways come from one seed. Other machines get only the seed, and find the same ways
    const uint32_t chance = NextRandom(TlsSlot(ctx, kRandomSeed)) >> 16, used = hasSeed ? seed : chance;
    // Tell the caller about the seed
    const int32_t total = Short(split) * Short(split + 2);
    Store16(seedTo, used);
    Store8(didTo, 1);
    Store32(ownSeed, used & 0xFFFF);
    int32_t made = 0;
    for (int32_t row = 0; row < Short(split); ++row)
        for (int32_t i = 0; i < Short(split + 2); ++i)
        {
            // Which way does this copy go?
            Store32(frame.Address(36), ahead);
            Store32(frame.Address(4), uint32_t(Short(split)));
            Fractions(ctx, Real(kZero), Real(split + 8), Real(split + 4));
            Call(ctx, base, direction_random_within, ownSeed, kWhere, kWhy, 1196u, way, uint32_t(i), uint32_t(Short(split + 2)),
                uint32_t(row));
            MakeUnit(Call(ctx, base, vector3d_perpendicular, ahead, up));
            // The object itself goes back to where it was, then is sent off this way
            Call(ctx, base, memory_copy, data + 352, saved + 352, kPhysicsSize);
            if (Load32(data + 16) != kNone)
                Call(ctx, base, objects_detach, object);
            Call(ctx, base, object_move_and_tell, object, saved + 84, ahead, up, saved + 28, 0u);
            Call(ctx, base, object_set_fixed_in_physics, object, 0u);
            // As fast as before, but in the new direction
            for (uint32_t at = 0; at < 12; at += 4)
                StoreFloat(data + 120 + at, Single(Real(data + 96 + at) * fast));
            // All but the last are copies; the last one is the object itself
            if (made != total - 1)
                Store32(data + 352, Load32(data + 352) | kIsCopy);
            Launch();
            ++made;
        }
    return ctx.r3.u32;
})

// Someone picks an item up, or it is dropped again.
//   In:  r3 the item; r4 who picks it up, or -1 when it is dropped
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8235C440, item_set_owner, {
    constexpr uint32_t kLongStays = 0x82029738, kStays = 0x8202AF7C;
    constexpr uint32_t kIsHeld = 1, kWasUsed = 2, kIsNew = 4, kStaysShort = 16;  // bits of an item at +352
    constexpr uint32_t kWeapon = 2, kWeapons = 4;
    const uint32_t item = ctx.r3.u32, owner = ctx.r4.u32, data = Data(ctx, item);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t info = frame.Address(16);
    const auto Type = [&] { return Load8(ObjectEntry(ctx, item) + 3); };
    // One of the things that players fight for in some kinds of games?
    const auto IsObjective = [&] { return (ShiftBit(Type()) & kWeapons) != 0 && (Load16(data + 372) >> 6 & 1) != 0; };
    // Picked up
    if (owner != kNone)
    {
        // It mustn't lie there as a thing for all to see any more
        if ((Load32(data + 4) >> 29 & 1) != 0)
            Call(ctx, base, object_set_display_part, item, 0u);
        // Note who has it, now and last
        Store8(data + 352, Load8(data + 352) | kIsHeld);
        Store8(data + 353, 1);
        Store32(data + 364, owner);
        Store32(data + 368, owner);
        Call(ctx, base, object_set_hidden, item, 0u);
        // It doesn't vanish any more
        const uint32_t left = Call(ctx, base, object_recycling_candidate_set, item, 0u, kNone);
        Store8(data + 352, Load8(data + 352) & ~kIsNew);
        Store32(data + 28, kNone);
        Call(ctx, base, object_delete_simulation_entity, left);
        // The rules of the game want to know who has the flag
        if (IsObjective())
            Call(ctx, base, game_mode_thing_was_taken, item, owner);
        Call(ctx, base, weapon_update_owner_flags, item);
        return ctx.r3.u32;
    }
    // Dropped
    const uint32_t before = Load32(data + 364);
    const auto Ticks = [&](uint32_t seconds) {
        return ToWhole(Single(Float(TicksPerSecond(ctx)) * Real(seconds) + Real(kHalf)));
    };
    // After how long it vanishes
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
    {
        const uint32_t bits = Load8(data + 352);
        const bool staysLong =
            (bits & kWasUsed) != 0 && Type() == kWeapon && True(Call(ctx, base, weapon_has_ammo, item)) && (bits & kStaysShort) == 0;
        Call(ctx, base, object_recycling_candidate_set, item, 1u, Ticks(staysLong ? kLongStays : kStays));
    }
    else if (Load16(data + 22) == 0xFFFF)
        Call(ctx, base, object_recycling_candidate_set, item, 1u, Ticks(kStays));
    // Note when, and that nobody has it
    Store32(Data(ctx, item) + 360, Now(ctx));
    Store8(data + 352, Load8(data + 352) & ~kWasUsed);
    Store8(data + 353, 0);
    Store32(data + 364, kNone);
    // Did it come from a place on the map where such items appear? Then it may belong to that no more
    if (Load16(data + 22) == 0xFFFF && Load16(data + 24) != 0xFFFF)
    {
        Call(ctx, base, map_placement_construct, info);
        Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, uint32_t(Short(data + 24)), info);
        if ((Load16(info) >> 3 & 1) != 0)
            Store16(data + 24, kNone);
    }
    Call(ctx, base, game_mode_objects_attach, item);
    // And the rules of the game want to know that, too
    if (IsObjective())
    {
        if (EngineOfMatch(ctx) != 0)
            Call(ctx, base, rules_object_was_touched, item, before);
    }
    Call(ctx, base, weapon_update_owner_flags, item);
    return ctx.r3.u32;
})

// Where does a way along the edge between two pieces of the ground cross a plane? Gives the nearest points on both sides.
//   In:  r3 the ground {.., +52 its points}; r4 the edge {.., +4 and +6 its two points, .., +12 bits}; r5 the plane {.., +12 which piece};
//        r6 which place in the ground; f1 how far to stay away from the ends; r8 and r10 where the points go; r9 where r6 goes, or 0; on
//        the stack: where the other place goes, or 0
//   Out: r3 = 1 when there is one
// (name unconfirmed)
H3_REPLACE_INT(825291E0, path_edge_find_crossing, {
    constexpr uint32_t kHasOnePoint = 2;
    const uint32_t ground = ctx.r3.u32, edge = ctx.r4.u32, plane = ctx.r5.u32, place = ctx.r6.u32;
    const uint32_t to = ctx.r8.u32, placeTo = ctx.r9.u32, otherTo = ctx.r10.u32, otherPlaceTo = Load32(ctx.r1.u32 + 84);
    const double margin = ctx.f1.f64;
    if (plane == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t piece = frame.Address(0), otherPlace = frame.Address(4), way = frame.Address(8), otherWay = frame.Address(24);
    const uint32_t otherStart = frame.Address(40), otherEnd = frame.Address(56);
    // Which edge lies on the other side, and to which piece of the ground does it belong?
    if (!True(Call(ctx, base, path_step_describe, place >> 16, edge + 4, plane, otherStart, otherEnd, otherPlace, piece)))
        return 0;
    // Points are kept as three numbers each
    const auto Point = [&](uint32_t which) { return Load32(ground + 52) + which * 12; };
    const uint32_t start = Point(Load16(edge + 6)), bits = Load32(edge + 12);
    const uint32_t otherPiece = Load16(piece), other = Load32(otherPlace), otherSector = Load16(otherPlace);
    // Writes both points and what belongs to them
    const auto Finish = [&](const Vector& a, const Vector& b) {
        WriteVector(to, a);
        Store16(to + 14, place >> 16);
        Store16(to + 12, Load16(plane + 12));
        WriteVector(otherTo, b);
        Store16(otherTo + 12, otherPiece);
        Store16(otherTo + 14, otherSector);
        if (placeTo != 0)
            Store32(placeTo, place);
        if (otherPlaceTo != 0)
            Store32(otherPlaceTo, other);
        return 1u;
    };
    const Vector v = ReadVector(start), o = ReadVector(otherStart);
    // The edge is only a point: there is nothing to choose
    if ((bits & kHasOnePoint) != 0)
        return Finish(v, o);
    const Vector end = ReadVector(Point(Load16(edge + 4)));
    // How long is the edge, and which way does it go? The same for the other side
    WriteVector(way, {Single(end.x - v.x), Single(end.y - v.y), Single(end.z - v.z)});
    Call(ctx, base, vector3d_normalize, way);
    const double length = ctx.f1.f64;
    if (!(length > Real(kZero)))
        return Finish(v, o);
    const Vector far = ReadVector(otherEnd);
    WriteVector(otherWay, {Single(far.x - o.x), Single(far.y - o.y), Single(far.z - o.z)});
    Call(ctx, base, vector3d_normalize, otherWay);
    const double otherLength = ctx.f1.f64;
    if (!(otherLength > Real(kZero)))
        return Finish(v, o);
    // How far along the edge, from 0 to 1
    const Vector d = ReadVector(way), n = ReadVector(plane), e = ReadVector(otherWay);
    const double by = Single(Real(kOne) / length);
    // Where the plane cuts it: the plane's distance along the edge, less where the edge begins
    const double goal = Single(n.x * d.x + Single(n.z * d.z + Single(n.y * d.y)));
    const double from = Single(v.x * d.x + Single(v.z * d.z + Single(v.y * d.y)));
    double part = Single(Single(goal - from) * by);
    if (length > Single(margin * Real(kTwo)))
    {
        const double low = Single(by * margin);
        part = Limit(part, low, Single(Real(kOne) - low));
    }
    else
        part = Real(kHalf);  // too short to stay away from both ends
    // The same part of the way on both sides
    const double along = Single(part * length), otherAlong = Single(part * otherLength);
    return Finish({Single(d.x * along + v.x), Single(d.y * along + v.y), Single(d.z * along + v.z)},
                  {Single(otherAlong * e.x + o.x), Single(e.y * otherAlong + o.y), Single(e.z * otherAlong + o.z)});
})

// Turns the way in which a unit aims by what its animation does to its arms, so that the shot goes where the weapon points.
//   In:  r3 the unit; r4 the direction, which is changed
//   Out: r3 = 1 when it was
// (name unconfirmed)
H3_REPLACE_INT(820E68E8, unit_turn_aim_with_animation, {
    constexpr uint32_t kDual = 6, kPi = 0x827614E0, kTwoPi = 0x827614DC, kMostPerSecond = 0x82058B70;
    constexpr uint32_t kLeft = 0x82058B6C, kRight = 0x82058690, kDownMost = 0x82058B68, kUpMost = 0x82000A44;
    const uint32_t unit = ctx.r3.u32, direction = ctx.r4.u32, data = Data(ctx, unit);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    const uint32_t side = frame.Address(0), now = frame.Address(16), wanted = frame.Address(96);
    const uint32_t animation = Load32(data + 1232);
    // Only in one state of the unit, and only with an animation
    if (Load8(data + 1218) != kDual || animation == kNone)
        return 0;
    const int32_t slot = Byte(data + 602);
    const uint32_t weapon = Call(ctx, base, weapon_is_energy_blade, slot != -1 ? Load32(data + uint32_t(slot + 152) * 4) : kNone);
    // {.., +16 to the side, +20 up, +24 and +28 how much more}
    // Where do the arms point in the animation that is wanted, and where in the one that plays now?
    Call(ctx, base, biped_plan_melee, unit, animation, data + 1240, wanted);
    if (!True(Call(ctx, base, melee_can_reach_target, wanted, weapon, 1u)))
        return 0;
    Call(ctx, base, biped_plan_melee, unit, animation, data + 424, now);
    if (!True(Call(ctx, base, melee_can_reach_target, now, weapon, 1u)))
        return 0;
    // It can only turn so far in one tick
    const double most = Single(SecondsPerTick(ctx) * ppc::LoadDouble(kMostPerSecond));
    // The axis for up and down, at a right angle to the direction
    Call(ctx, base, vector3d_up_perpendicular, direction, side);
    // Turns: the cosine and the sine of an angle
    double cosine, sine;
    const auto SetAngle = [&](double angle) {
        Fractions(ctx, angle);
        Call(ctx, base, math_cosine);
        cosine = Single(ctx.f1.f64);
        Fractions(ctx, angle);
        Call(ctx, base, math_sine);
        sine = Single(ctx.f1.f64);
    };
    // To the side: the angle that is missing, between half a turn left and right
    double turned = Single(Real(now + 16) - Real(wanted + 16));
    const double pi = Real(kPi), twoPi = Real(kTwoPi);
    if (!(turned < pi))
        turned = Single(turned - twoPi);
    if (!(turned > -pi))
        turned = Single(turned + twoPi);
    const double yaw = Limit(Real(now + 24), Single(Real(kLeft) - turned), Single(Real(kRight) - turned));
    SetAngle(Limit(yaw, -most, most));
    const double lifted = Single(Real(now + 20) - Real(wanted + 20));
    const Vector s = ReadVector(side), d = ReadVector(direction);
    // Turn the direction around that axis
    const Vector across = {Single(d.z * s.y - Single(d.y * s.z)), Single(d.x * s.z - Single(d.z * s.x)), Single(d.y * s.x - Single(d.x * s.y))};
    WriteVector(direction, {Single(d.x * cosine + Single(across.x * sine)), Single(d.y * cosine + Single(across.y * sine)),
                            Single(d.z * cosine + Single(across.z * sine))});
    // Then up
    const double pitch = Limit(Real(now + 28), Single(Real(kDownMost) - lifted), Single(Real(kUpMost) - lifted));
    SetAngle(Limit(pitch, -most, most));
    const Vector t = ReadVector(direction);
    WriteVector(direction, {Single(s.x * sine + Single(cosine * t.x)), Single(sine * s.y + Single(t.y * cosine)),
                            Single(s.z * sine + Single(t.z * cosine))});
    return 1;
})

// Counts for how long the player's vehicle or body hangs over nothing, and says so to the player after some time.
//   In:  r3 the unit
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82386188, biped_update_falling_warning, {
    constexpr uint32_t kLifted = 0x82058A18, kFarDown = 0x820586E4, kFalling = 183;
    constexpr uint32_t kRepeats = 0x82024264, kJumpSpeed = 0x82026484, kMostTicks = 254;
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), body = data + uint32_t(Short(data + 358));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t speed = frame.Address(0), from = frame.Address(16), way = frame.Address(48), feet = frame.Address(64);
    const uint32_t ground = frame.Address(32), hit = frame.Address(80);
    // A pause after something else (such as a jump), counted down
    if (const uint32_t left = Load8(data + 1714); left != 0)
        Store8(data + 1714, left - 1);
    const double half = Real(kHalf), zero = Real(kZero);
    // Can it fall at all? Not in a seat, not already dead, and played by someone
    const auto IsFree = [&] {
        return (Load16(data + 1096) >> 2 & 1) == 0 && Load8(data + 1218) == 1 && Load8(data + 1714) == 0 &&
               (Load32(data + 372) >> 9 & 1) == 0 && (Load32(TagData(Load32(data)) + 784) >> 2 & 1) == 0 && Load32(data + 364) != kNone &&
               Load32(data + uint32_t(Short(data + 336)) + 144) != kFalling;
    };
    const auto IsFalling = [&] {
        // Only when it has had no ground under its feet for half a second
        if (!IsFree() || Byte(body + 11) <= ppc::Fctiwz(Single(Float(TicksPerSecond(ctx)) * half + half)))
            return false;
        // Is there ground below?
        Store16(hit + 32, kNone);
        Call(ctx, base, object_get_origin, unit, from);
        // Look a long way down
        StoreFloat(from + 8, Single(Real(from + 8) - Real(kLifted)));
        WriteVector(way, {zero, zero, Real(kFarDown)});
        if (!True(Call(ctx, base, collision_test_vector, Whole{Load64(kLineTestSight)}, 0u, from, way, kNone, kNone, kNone, hit)))
            return true;
        // There is some. Will it survive the landing?
        Copy(ground, hit + 8, 12);
        Call(ctx, base, object_get_origin, unit, feet);
        Call(ctx, base, object_get_velocities, unit, speed, 0u);
        const double up = Real(speed + 8);
        if (up > zero)
            return false;
        // How fast it will be when it gets there
        Call(ctx, base, actor_get_jump_down_speed, Load32(data + 364));
        const double drop = Single(Real(feet + 8) - Real(ground + 8)), safe = Single(ctx.f1.f64 * Real(kJumpSpeed));
        const double pull = Single(Real(TlsSlot(ctx, tls::kPhysicsConstants)) * drop);
        return !(Single(pull * Real(kTwo) + Single(up * up)) < Single(safe * safe));
    };
    // For how many ticks now? 0 as soon as it doesn't fall
    const uint32_t ticks = IsFalling() ? std::min(uint32_t(Load8(body + 10)) + 1, kMostTicks) : 0;
    Store8(body + 10, ticks);
    const double second = Float(TicksPerSecond(ctx));
    // Less than a second isn't worth a cry
    if (int32_t(ticks) < ppc::Fctiwz(Single(second + half)))
        return ctx.r3.u32;
    // Has it cried just now?
    const uint32_t last = Load32(data + 1160);
    if (last != kNone && !(Single(second * Real(kRepeats) + Float(int32_t(last))) < Float(int32_t(Now(ctx)))))
        return ctx.r3.u32;
    // Let it cry
    Store32(data + 1160, Now(ctx));
    Call(ctx, base, unit_speak, unit, h3::native::cries::kFall, kNone, 13u, 0u, 0u);
    return ctx.r3.u32;
})

// Cuts a picture that covers a part of the screen into a grid of smaller ones, each with its four corners and the place of each in the
// picture.
//   In:  r3 four numbers to keep; r4 the part of the screen {left, right, top, bottom}; r5 the part of the picture, in the same order;
//        r6 where it goes {.., +52, +68 copies of r3 and r5, +84 how many, +88 the corners: 4 times 4 numbers each}; f1, f2 how fine the
//        grid is; r9 whether the last ones reach over the edge
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8249D7A8, screen_make_grid, {
    constexpr uint32_t kPerPoint = 0x82022838, kMostWide = 0x8202B100, kMostHigh = 0x82026480, kOver = 0x82022850, kQuadSize = 64;
    constexpr int32_t kMost = 96;
    const uint32_t keep = ctx.r3.u32, area = ctx.r4.u32, picture = ctx.r5.u32, to = ctx.r6.u32;
    const bool reachesOver = (ctx.r9.u32 & 0xFF) != 0;
    const double fineX = ctx.f1.f64, fineY = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // Nothing yet; and keep what the drawing needs later
    Store32(to + 84, 0);
    Copy(to + 52, keep, 16);
    Copy(to + 68, picture, 16);
    // How many pieces in one direction: more for a larger picture, within limits
    const auto Pieces = [&](uint32_t at, double fine, uint32_t most) {
        const int32_t size = ppc::Fctiwz(Single(Real(at + 4) - Real(at)));
        return ppc::Fctiwz(Limit(Single(Single(Float(size) * fine) * Real(kPerPoint)), Real(kOne), Real(most)));
    };
    const int32_t wide = Pieces(area, fineX, kMostWide), high = Pieces(area + 8, fineY, kMostHigh);
    const int32_t count = high * wide;
    // Doesn't fit: draw nothing
    if (count > kMost)
        return uint32_t(high);
    Store32(to + 84, uint32_t(count));
    // Where the area begins and how large it is, on the screen and in the picture
    const double left = Real(area), top = Real(area + 8), u0 = Real(picture), v0 = Real(picture + 8);
    const double width = Single(Real(area + 4) - left), height = Single(Real(area + 12) - top);
    const double uSize = Single(Real(picture + 4) - u0), vSize = Single(Real(picture + 12) - v0);
    const double stepX = Single(Real(kOne) / Float(wide)), stepY = Single(Real(kOne) / Float(high)), over = Real(kOver);
    uint32_t corner = to + 88;
    // x and y go from 0 to 1 over the whole area
    const auto Corner = [&](double x, double y) {
        StoreFloat(corner, Single(x * width + left));
        StoreFloat(corner + 4, Single(y * height + top));
        StoreFloat(corner + 8, Single(x * uSize + u0));
        StoreFloat(corner + 12, Single(y * vSize + v0));
        corner += kQuadSize / 4;
    };
    // Row by row, four corners for each piece, around the clock
    for (int32_t row = 0; row < high; ++row)
    {
        const double y0 = Single(Float(row) * stepY);
        double y1 = Single(Float(row + 1) * stepY);
        if (reachesOver && row == high - 1)
            y1 = Single(y1 + over);
        for (int32_t column = 0; column < wide; ++column)
        {
            const double x0 = Single(Float(column) * stepX);
            double x1 = Single(Float(column + 1) * stepX);
            if (reachesOver && column == wide - 1)
                x1 = Single(x1 + over);
            Corner(x0, y0);
            Corner(x1, y0);
            Corner(x1, y1);
            Corner(x0, y1);
        }
    }
    return uint32_t(high);
})

// Looks after what a flying unit throws or drops (a flare, a shield drain and the like): the pauses between them, their effect, and their
// end.
//   In:  r3 the unit
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820D9638, unit_update_equipment, {
    constexpr uint32_t kPause = 0x82026484, kLowest = 0x8273A1C0, kHighest = 0x82022DBC;
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), equipment = data + uint32_t(Short(data + 1022));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t effect = frame.Address(0);
    // Counts a number of ticks down. Says whether that was the last one
    const auto CountDown = [&](uint32_t at) {
        const int32_t left = Short(equipment + at);
        if (left <= 0)
            return false;
        Store16(equipment + at, uint32_t(left - 1));
        return left == 1;
    };
    const auto IsOn = [&] { return Byte(equipment + 14) > 0; };
    // The pause between two of a series: when it is over, one less is left, and the next pause starts
    if (CountDown(64) && Short(equipment + 66) > 0)
    {
        Store16(equipment + 66, uint32_t(Short(equipment + 66) - 1));
        Store16(equipment + 64, ToWhole(Single(Float(TicksPerSecond(ctx)) * Real(kPause) + Real(kHalf))));
    }
    CountDown(70);
    CountDown(68);
    if (IsOn())
    {
        // The first tick: show the effect at the unit
        if (Load8(equipment + 76) == 0)
        {
            if (const uint32_t tag = Load32(equipment + 24); tag != kNone)
            {
                const uint32_t owner = Load32(equipment + 8);
                if (Load32(equipment + 20) == kNone && Load8(equipment + 15) == 0)
                    Call(ctx, base, sound_choose_variant, tag, equipment + 16, 0u);
                StoreFloat(effect + 8, Real(kOne));
                Store32(effect, owner);
                Store32(effect + 4, Load32(equipment + 24));
                Store32(effect + 12, equipment + 16);
                Store32(equipment + 88, Call(ctx, base, object_attach_at_marker, effect, unit, 157u));
            }
            Call(ctx, base, speech_begun, unit, equipment + 12);
            Store8(equipment + 76, 1);
        }
        // Then three clocks: until it does something, how long it is, and how long it lasts after that
        CountDown(82);
        if (Short(equipment + 80) > 0)
        {
            if (CountDown(80))
                Store32(equipment + 88, kNone);
        }
        else
        {
            if (Load8(equipment + 78) == 0)
                Store8(equipment + 78, 1);
            CountDown(84);
        }
    }
    // Only one machine decides what it does; the others are told
    // What it is for: done once
    const auto Act = [&] {
        if (Load8(equipment + 77) != 0)
            return;
        if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
            Call(ctx, base, speech_ended, unit, uint32_t(Load16(equipment + 12)), Load32(equipment + 20), equipment + 32);
        Store8(equipment + 77, 1);
    };
    // Is it time?
    if (IsOn() && Load16(equipment + 82) == 0)
        Act();
    // All clocks are over: it ends
    if (IsOn() && Load16(equipment + 80) == 0 && Load16(equipment + 84) == 0)
    {
        Act();
        if (const uint32_t thing = Load32(equipment + 20); thing != kNone)
        {
            const uint32_t handler = Call(ctx, base, vocalization_timers_get_for_team, uint32_t(Short(Data(ctx, unit) + 378)));
            if (True(Call(ctx, base, vocalization_unlink, handler, thing)))
                Call(ctx, base, vocalization_delete, thing);
        }
        Store8(equipment + 14, 0);
    }
    // Something that goes back to 0 little by little
    const double value = Real(data + 592);
    StoreFloat(data + 592, Single(Between(-value, Real(kLowest), Real(kHighest)) + value));
    return ctx.r3.u32;
})

// Puts an object and everything that is attached to it on the list of what is drawn, each in the detail that fits how large it is on the
// screen.
//   In:  r3 which entry, counts up; r4 how many are left, counts down; r5 the kinds of passes; r6 the light to use when it has its own; r7
//        for the shader; r8 how detailed; r9 its place, or 0; r10 bits (1 seen, 2 only the coarsest, 4 also the hidden, 8 for the shader)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82469290, render_objects_append, {
    constexpr uint32_t kEntries = kRenderObjects + 12296, kEntrySize = 88, kCount = kRenderObjects + 12294;
    constexpr uint32_t kDrawnSize = 16, kIsOpen = 0x3C008, kCompare = 0x82469B78, kEverything = 6;
    constexpr uint32_t kSeen = 1, kCoarsest = 2, kAlsoHidden = 4, kForShader = 8;
    constexpr uint32_t kIsDrawn = 1, kNoDetail = 4, kIsPlayers = 8, kHasPass = 16, kSecondPass = 32;  // bits of an entry at +84
    const uint32_t index = ctx.r3.u32, left = ctx.r4.u32, ownLight = ctx.r6.u32, shader = ctx.r7.u32, wanted = ctx.r8.u32;
    const uint32_t flags = ctx.r10.u32;
    uint32_t passes = ctx.r5.u32, place = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // The object, and what is known about its light and how it is seen
    const uint32_t entry = kEntries + Load32(index) * kEntrySize;
    const uint32_t data = Data(ctx, Load32(entry + 76)), state = Load32(entry + 72), own = Load32(state + 548);
    const uint32_t light = own != kNone ? state + 16 : ownLight;
    const uint32_t seen = flags & kSeen, forShader = (flags & kForShader) != 0;
    const uint32_t bits = Load8(entry + 84);
    ctx.r3.u64 = 1;
    // Is it drawn as something clear, like glass? So is the player's own body close to the camera
    const uint32_t clear =
        seen != 0 && (flags & kAlsoHidden) == 0 && (((bits & kIsPlayers) != 0 && Load8(state + 572) != 0) || Load8(state + 571) != 0);
    // How detailed: the object's own wish first, then the caller's
    uint32_t detail = Load8(state + 570) != 0 ? uint32_t(Load8(state + 570)) : wanted;
    if ((bits & kNoDetail) != 0 || (flags & kCoarsest) != 0)
        detail = 0;
    // A new line on the list of what is drawn, or 0 when it is full
    const auto Append = [&](uint32_t& which) {
        which = Call(ctx, base, render_object_append);
        if (which == kNone)
            return 0u;
        const uint32_t line = TlsSlot(ctx, tls::kRenderObject) + which * kDrawnSize;
        Store32(line + 8, light);
        Store32(line + 4, shader);
        Store32(line + 12, Load32(entry + 72));
        const uint32_t kind = Call(ctx, base, object_is_watched, Load32(entry + 76));
        Store32(line, (Load32(line) & ~1u) | (kind & 1));
        return line;
    };
    const auto Close = [&] { Store8(TlsSlot(ctx, tls::kRenderObject) + kIsOpen, 0); };
    // It is seen itself
    if ((bits & kIsDrawn) != 0)
    {
        // Some are drawn in one special pass only
        if ((bits & kHasPass) != 0)
            passes = (passes & ~0x300u) | ((bits & kSecondPass) != 0 ? 0x100 : 0x200);
        uint32_t which;
        // With a wanted detail: choose the parts by that
        if (int32_t(detail) > 0)
        {
            if (seen != 0)
            {
                if (const uint32_t line = Append(which); line != 0)
                {
                    if (place == 0)
                        place = Data(ctx, Load32(entry + 76)) + 32;
                    Fractions(ctx, Real(kZero), Real(kZero));
                    Call(ctx, base, see_through_list_add, place, 0u, 0u, 2u, kCompare, which, detail);
                    Call(ctx, base, model_parts_add, line, entry, clear, forShader);
                    if (Load8(line + 5) != 0)
                        Call(ctx, base, render_object_add_extra_parts, line, entry, kEverything);
                }
                Close();
            }
        }
        // Without: everything as it is
        else if (((flags & kAlsoHidden) == 0 && own != kNone) || clear != 0)
        {
            if (const uint32_t line = Append(which); line != 0)
            {
                Call(ctx, base, model_parts_add_sorted, line, entry, passes, seen, clear, forShader);
                if (Load8(line + 5) != 0)
                    Call(ctx, base, render_object_add_extra_parts, line, entry, passes);
            }
            Close();
        }
    }
    // Then what is attached to it
    uint32_t child = Load32(data + 12);
    Store32(index, Load32(index) + 1);
    Store32(left, Load32(left) - 1);
    while (child != kNone && int32_t(Load32(left)) > 0)
    {
        // The function calls itself for each. Index and left are shared, so the entries stay in step
        if (int32_t(Load16(kCount)) > int32_t(Load32(index)))
            Call(ctx, base, render_objects_append, index, left, passes, ownLight, shader, detail, place, flags);
        child = Load32(Data(ctx, child) + 8);
    }
    return ctx.r3.u32;
})

// What the whole screen does in a cut scene, once per tick: black bars that come and go, texts that are shown for some time, the film's
// sound that is loaded ahead, and how loud everything else is.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82119858, cinematic_update_screen, {
    constexpr uint32_t kLoaded = 0x8223FFD8;
    constexpr uint32_t kTitles = 4, kTitleSize = 6, kTitleTagSize = 40, kShotSize = 164, kSoundKinds = 54, kSoundKindSize = 152, kAhead = 15;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const double zero = Real(kZero), one = Real(kOne);
    // {how far the bars are, +4 whether they are wanted, +5 whether a film runs, +8 the texts, .., +32, +36, +40 something that ends after
    // a while}
    const uint32_t cinematic = TlsSlot(ctx, tls::kCinematics);
    // Something that ends after some time
    if (Load32(cinematic + 32) != 0)
    {
        const double left = Single(Real(cinematic + 40) - SecondsPerTick(ctx));
        StoreFloat(cinematic + 40, left);
        if (!(left > zero))
            for (uint32_t at = 32; at <= 40; at += 4)
                Store32(cinematic + at, 0);
    }
    if (cinematic != 0)
    {
        const uint32_t map = Load32(kScenario);
        const bool wanted = Load8(cinematic + 4) != 0;
        // The bars: a second to come, a second to go
        if (wanted || Real(cinematic) > zero)
        {
            const double now = Real(cinematic), step = SecondsPerTick(ctx);
            const double next = wanted ? Single(step + now) : Single(now - step);
            StoreFloat(cinematic, wanted ? (next > one ? one : next) : (next > zero ? next : zero));
        }
        // The texts: up to four at once
        for (uint32_t i = 0; i < kTitles; ++i)
        {
            // {which text, +2 for how many ticks it has been there}
            const uint32_t title = cinematic + 8 + i * kTitleSize;
            const int32_t which = Short(title);
            if (which < 0 || which >= int32_t(Load32(map + 1096)))
                continue;
            const int32_t ticks = int16_t(Load16(title + 2) + 1);
            const uint32_t tag = Load32(map + 1100) + uint32_t(which) * kTitleTagSize;
            Store16(title + 2, uint32_t(ticks));
            Store64(frame.Address(0), uint64_t(int64_t(ticks)));  // the original reads this place again further down
            // Is its time over (how long it stays plus how long it fades)? Then it goes
            if (Single(SecondsPerTick(ctx) * Float(ticks)) < Single(Real(tag + 36) + Real(tag + 32)))
                continue;
            Store16(title, kNone);
            Store16(title + 2, kNone);
        }
    }
    // A cut scene runs
    if (cinematic != 0 && Load8(cinematic + 5) != 0)
        if (const uint32_t film = TlsSlot(ctx, tls::kCinematicNow); Load32(film) != kNone && Load32(film + 4) != kNone)
        {
            // Load the sound that comes next
            const uint32_t shot = Load32(film + 8), tag = TagData(Load32(film + 4)), state = TlsSlot(ctx, tls::kScriptedCamera);
            const uint32_t entry = Load32(tag + 76) + shot * kShotSize;
            const uint32_t tick = Load32(Load16(state + 2) == 5 ? state + 72 : frame.Address(0));
            const int32_t ahead = int32_t(tick - Load32(entry + 152) + kAhead);
            Call(ctx, base, cinematic_shot_prepare_sounds, tag, shot, tick, tick + kAhead);
            if (ahead > 0)
                Call(ctx, base, cinematic_visit_shots, uint32_t(ahead), kLoaded, 0u);
        }
    // While the scene fades, the other sounds get quieter
    double loud = one;
    if (const uint32_t now = TlsSlot(ctx, tls::kCinematics); Load8(now + 48) != 0)
    {
        // The fade is over: say so
        if (int32_t(Now(ctx)) > int32_t(Load32(now + 56)))
        {
            Store8(kMainRequests + 78, 0);
            Store8(kMainRequests + 74, 0);
            Store8(kMainRequests + 76, 1);
        }
        // How dark is it now? The sounds are as loud as the picture is bright
        Call(ctx, base, cinematic_get_bars);
        loud = Single(one - ctx.f1.f64);
    }
    // All kinds of sounds but those that belong to the cut scene
    for (uint32_t i = 0; i < kSoundKinds; ++i)
    {
        const uint32_t sounds = Load32(kGameGlobalsTag);
        if (!True(Call(ctx, base, sound_class_is_valid, i)))
            continue;
        const uint32_t first = Load32(sounds + 188) != 0 ? Load32(sounds + 192) : 0;
        const uint32_t kinds = Load32(TagData(Load32(first + 12)) + 4);
        if ((Load16(kinds + i * kSoundKindSize + 10) & 1) != 0)
            continue;
        Fractions(ctx, loud);
        const uint32_t level = Call(ctx, base, gain_to_decibels);
        Fractions(ctx, zero);
        Call(ctx, base, sound_gain_set, i, level, 0u, 4u);
    }
    return ctx.r3.u32;
})

// Draws one beam (such as a laser), as one or more flat bands.
//   In:  r3 what is drawn {.., +4 the beam, +8 -1 = there is nothing}; r4 is passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82464F60, beam_draw, {
    constexpr uint32_t kBeamSize = 52, kEffectSize = 48, kPlaceSize = 44;
    constexpr uint32_t kDefinitionSize = 520, kShaderNumbers = 0x827BF508;
    constexpr uint32_t kBand = 5, kNoFog = 0xFFFFFFFE;
    constexpr int32_t kFewest = 2, kMost = 128;
    const uint32_t piece = ctx.r3.u32, passed = ctx.r4.u32;
    if (Load32(piece + 8) == kNone)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // The beam belongs to an effect, which is at a place, which knows the tag with the beam's looks
    const uint32_t beam = TlsElement(ctx, tls::kBeamsSecond, Load32(piece + 4), kBeamSize);
    const auto Tag = [&] {
        const uint32_t effect = TlsElement(ctx, tls::kBeams, Load32(beam + 16), kEffectSize);
        return Load32(TlsElement(ctx, tls::kBeamSystems, Load32(effect + 8), kPlaceSize) + 16);
    };
    const uint32_t definition = Load32(TagData(Tag()) + 4) + Load32(beam + 12) * kDefinitionSize, shader = definition + 4;
    Call(ctx, base, vertex_buffer_use, kShaderNumbers);
    // How many points along the beam: its length times how many there are for each unit, from 2 to 128
    Fractions(ctx, Single(Real(beam + 28) * Real(beam + 36)));
    Call(ctx, base, game_ceil);
    const int32_t wanted = int32_t(ppc::Fctiwz(Single(ctx.f1.f64)));
    const uint32_t points = uint32_t(wanted > kMost ? kMost : wanted > kFewest ? wanted : kFewest);
    // Two corners for each point. A beam can be one band, two that cross, or as many as the tag says
    const uint32_t corners = points * 2, kind = Load8(definition + 70);
    const uint32_t bands = kind == 0 ? 1 : kind == 1 ? 2 : Load8(definition + 71);
    // Some beams aren't hidden by fog: then the shader must forget the fog of what was drawn before
    if ((Load16(definition + 68) >> 3 & 1) != 0 && Load32(kAirNow) != kNoFog)
    {
        Store32(kAirNow, kNoFog);
        Call(ctx, base, shader_set_atmosphere, kAirSettings, 1u, 1u);
    }
    // Some can be seen from both sides: until the end, the graphics chip mustn't leave out what is turned away
    const auto BothSides = [&] { return (Load16(definition + 68) & 1) != 0; };
    uint32_t hiddenBefore = 0;
    if (BothSides())
    {
        hiddenBefore = Call(ctx, base, D3D_GetRenderState3bit, Load32(kDevice));
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    }
    // The first beam of a kind: find out which numbers its shader wants
    if (Load32(kBeamDrawInputs) == 0)
    {
        Store32(kBeamDrawInputs, shader);
        Call(ctx, base, shader_parameters_pick_2, kBeamDrawInputs + 4, Call(ctx, base, third_render_state_get_vertex_shader_constants));
    }
    Call(ctx, base, beam_set_shader_numbers_behind, piece, kBeamDrawInputs + 4, passed, points);
    Call(ctx, base, shader_send_function_values, piece, kBeamDrawInputs + 4);
    // Draw it, if its material can be used
    Store8(kShaderObjectIsKnown, 1);
    if (True(Call(ctx, base, material_choose, Tag(), shader, 21u, 0u, 0u, 0u)))
    {
        for (uint32_t i = 0; i < bands; ++i)
            Call(ctx, base, draw_shapes, kBand, i * corners, corners - 2);
        if (Load8(kBeamsSendAtOnce) != 0)
            Call(ctx, base, D3DDevice_BlockUntilIdle, Load32(kDevice));
    }
    // And put everything back
    if (BothSides())
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), hiddenBefore);
    Store8(kShaderObjectIsKnown, 0);
    Call(ctx, base, render_globals_reset);
    return ctx.r3.u32;
})

// Tells the characters of the AI near an object about something that happened to it, such as a noise that it made.
//   In:  r3 the character that the object is, or -1; r4 the object; r5 who is told (0 = only its own group, 1 = groups of its
//        enemies, 2 or more = every group); r6 only where it can be heard; r7 what happened {kind (2 bytes), ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820FAF30, object_tell_groups_nearby, {
    constexpr uint32_t kIsAiOn = 1, kLastTime = 1012, kPlayerSize = 880, kNowhere = 0xFF, kUnits = 4099;
    constexpr uint32_t kReachOfKind0 = 0x8202AF7C, kReach = 0x8202A318;  // how much further than its own size a group is told
    constexpr int32_t kOwnGroup = 0, kEveryGroup = 2;
    const uint32_t actor = ctx.r3.u32, object = ctx.r4.u32, onlyHeard = ctx.r6.u32, event = ctx.r7.u32;
    const int32_t who = int16_t(ctx.r5.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t origin = frame.Address(0), search = frame.Address(20), data = Data(ctx, object);
    ctx.r3.u64 = Call(ctx, base, object_get_origin, object, origin);
    // Which part of the map it is in. When it is attached to something, that is known of the thing it hangs on
    uint32_t place = data + 28;
    if (Load32(data + 16) != kNone)
    {
        uint32_t root = object;
        while (Load32(Data(ctx, root) + 16) != kNone)
            root = Load32(Data(ctx, root) + 16);
        place = Data(ctx, root) + 28;
    }
    // Its team: that of the character, or of the player
    const bool isPlayer = Load8(data + 154) == 0 && Load32(data + 380) != kNone;
    uint32_t team = kNone;
    const uint32_t mind = actor != kNone ? Actor(ctx, actor) : 0;
    if (mind != 0)
        team = uint32_t(Short(mind + 32));
    else if (isPlayer)
        team = Load32(TlsElement(ctx, kPlayers, Load32(data + 380), kPlayerSize) + 312);
    if (Load16(event) == 1 && Load8(data + 154) == 0)
    {
        ctx.r3.u64 = Load32(data + 380);
        if (ctx.r3.u32 != kNone)
            if (const uint32_t record = Call(ctx, base, user_record_find, ctx.r3.u32); record != 0)
                Store16(record + 12, 0);
    }
    // The parts of the map where it can be heard
    uint32_t heardIn = 0;
    if (True(onlyHeard) && Load8(place) != kNowhere)
        heardIn = Call(ctx, base, clusters_in_earshot_get, uint32_t(Load16(place)));
    const double reach = Load16(event) == 0 ? Real(kReachOfKind0) : Real(kReach);
    const auto Tell = [&](uint32_t group) {
        Call(ctx, base, clump_notice_object, group, actor, object, onlyHeard, heardIn, event);
    };
    const auto IsAiOn = [&] { return Load8(TlsSlot(ctx, tls::kAiGlobals) + kIsAiOn) != 0; };
    if (who == kOwnGroup)
    {
        if (mind != 0)
        {
            ctx.r3.u64 = Load32(mind + 108);
            if (ctx.r3.u32 != kNone)
                Tell(ctx.r3.u32);
        }
    }
    else if (who > kOwnGroup && IsAiOn())
    {
        BeginTableSearch(search, TlsSlot(ctx, kActorSquads));
        const double x = Real(origin), y = Real(origin + 4), z = Real(origin + 8);
        while (IsAiOn())
        {
            const uint32_t group = Call(ctx, base, data_iterator_next, search), handle = Load32(search + 4);
            if (group == 0)
                break;
            // Friends don't need to know, unless everybody is told
            if (actor != kNone && who < kEveryGroup)
            {
                const uint32_t itsTeam = uint32_t(Short(group + 18));
                if (team != itsTeam && True(Call(ctx, base, teams_are_enemies, team, itsTeam)))
                    continue;
            }
            // Near enough? A group has a middle (+4) and a size (+24)
            const double limit = Single(Real(group + 24) + reach);
            const double dx = Single(x - Real(group + 4)), dy = Single(y - Real(group + 8)), dz = Single(z - Real(group + 12));
            const double distance = Single(std::sqrt(Single(dy * dy + Single(dz * dz + Single(dx * dx)))));
            if (!(distance < limit))
                continue;
            Tell(handle);
        }
    }
    // Two kinds of events are also remembered for the whole AI
    const int32_t kind = Short(event);
    if (kind == 3)
        Call(ctx, base, flocks_scare_from, origin);
    else if (kind == 1 && (ShiftBit(Load8(data + 154)) & kUnits) != 0 && Load32(data + 380) != kNone)
        Store32(TlsSlot(ctx, tls::kAiGlobals) + kLastTime, Now(ctx));
    return ctx.r3.u32;
})

// Chooses the animations for a biped's mixing board that go with how it stands and what it holds: where its hands hold the
// weapons, what hangs on it, and then all that vehicles have too (aiming and looking).
//   In:  r3 the biped
//   Out: r3 is a leftover, which nobody uses
// (named after its place in the game's own mixing boards; see types/mixing_boards.h)
H3_REPLACE_INT(82121058, biped_mixing_board_choose_animations, {
    constexpr uint32_t kLayouts = mixing_boards::kBoards, kLayoutSize = mixing_boards::kBoardSize;
    constexpr uint32_t kSizes = mixing_boards::kEntrySizes;
    // Numbers of names in the game's list of names (string ids)
    constexpr uint32_t kRightHand = 1024, kLeftHand = 2048;  // flags: for which hand
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), state = data + uint32_t(Short(data + 336));
    if (state == 0)
        return Call(ctx, base, vehicle_mixing_board_choose_animations, unit);
    GuestFrame frame(ctx, base, 80);
    // How it stands (such as crouched), and the names of what it holds
    const uint32_t stance = Load32(state + 136), weapon = Load32(state + 140);
    const uint32_t secondWeapon = Load32(data + uint32_t(Short(data + 1018)) + 60);
    // Its mixing board: there are three, for bipeds, vehicles and giants
    const auto Layout = [&] {
        const uint32_t kind = Load32(state + 116);
        return kind > 2 ? 0 : kLayouts + kind * kLayoutSize;
    };
    // The address of one of its "values"
    const auto Place = [&](uint32_t which) { return state + 176 + Load32(Layout() + 36) + which * Load32(kSizes + 8); };
    const auto Choose = [&](uint32_t which, uint32_t itsStance, uint32_t itsWeapon, uint32_t name, uint32_t how) {
        Call(ctx, base, object_play_overlay, state, Place(which), itsStance, itsWeapon, name, how);
    };
    if (stance == names::kDual)
    {
        // Each hand has its own weapon
        Choose(mixing_boards::kGrip1, names::kDual, weapon, names::kGrip, kRightHand);
        Choose(mixing_boards::kGrip2, names::kDual, secondWeapon, names::kGrip, kLeftHand);
        Choose(mixing_boards::kOffset1, names::kDual, weapon, names::kArmOffsets, kRightHand);
        Choose(mixing_boards::kOffset2, names::kDual, secondWeapon, names::kArmOffsets, kLeftHand);
    }
    else
    {
        Choose(mixing_boards::kGrip1, stance, weapon, names::kGrip, kRightHand);
        Choose(mixing_boards::kGrip2, stance, weapon, names::kGrip, kLeftHand);
        // With one weapon the arms are where the animation has them: empty both
        for (uint32_t which = mixing_boards::kOffset1; which <= mixing_boards::kOffset2; ++which)
        {
            const uint32_t place = Place(which);
            Store32(place, kNone);
            Store32(place + 4, kNone);
            Store16(place + 8, 0xFFFF);
            Store16(place + 10, 0xFFFF);
            Store16(place + 12, 0);
            Store8(place + 14, 0);
            StoreFloat(place + 20, Real(kZero));
        }
    }
    // The fifth of the "aims" is for what hangs on it
    const uint32_t swinging = state + 176 + Load32(Layout() + 44) + Load32(kSizes + 12) * mixing_boards::kPendulum;
    Call(ctx, base, object_play_aiming, state, swinging, stance, weapon, names::kPendulum);
    // Then those for aiming and looking
    return Call(ctx, base, vehicle_mixing_board_choose_animations, unit);
})

// Fills in what a group of AI characters knows about a target that it has just noticed.
//   In:  r3 the group; r4 the target's entry, which is new; r5 what kind of target; f1 how much it matters; r7 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825568C0, target_initialize, {
    constexpr uint32_t kTargetSize = 196, kGroupSize = 264, kKinds = 0x8272D2BC;
    constexpr uint32_t kUnits = 4099, kDevices = 0x800;  // bits for types of objects
    const uint32_t group = ctx.r3.u32, handle = ctx.r4.u32, kind = ctx.r5.u32, object = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t target = TlsElement(ctx, kTargets, handle, kTargetSize);
    const uint32_t groupData = TlsElement(ctx, kActorSquads, group, kGroupSize);
    // How much it matters, what it is, and nobody has seen it yet
    StoreFloat(target + 12, ctx.f1.f64);
    StoreFloat(target + 16, Real(kZero));
    Store16(target + 2, kind);
    Store32(target + 8, object);
    Store32(target + 28, kNone);
    Store16(target + 4, Load16(kKinds + uint32_t(int32_t(int16_t(kind))) * 16) == 0 ? 1 : 0);
    Store32(target + 24, kNone);
    Store32(target + 32, kNone);
    // The object remembers that somebody watches it
    const uint32_t data = Data(ctx, object);
    Store8(data + 187, Load8(data + 187) | 2);

    // Whose it is: {+36 its character, +40 its team, +42 has someone in it, +43 an enemy, +44 a friend, +45 a player}
    const auto SetTeam = [&](uint32_t team) {
        Store16(target + 40, team);
        const uint32_t isEnemy = Call(ctx, base, teams_are_enemies, uint32_t(Short(groupData + 18)), team);
        Store8(target + 43, isEnemy);
        Store8(target + 44, True(isEnemy) ? 0 : 1);
    };
    const auto SetNobody = [&] {
        Store8(target + 45, 0);
        Store8(target + 44, 0);
        Store8(target + 43, 0);
        Store16(target + 40, 0xFFFF);
        Store32(target + 36, kNone);
        Store8(target + 42, 0);
    };
    const uint32_t type = ShiftBit(Load8(data + 154));
    if ((type & kUnits) != 0)
    {
        Store32(target + 36, Load32(data + 364));
        SetTeam(uint32_t(int32_t(int16_t(Load32(data + 376)))));  // a whole number there, of which the lower half counts
        Store8(target + 45, Load32(data + 380) != kNone ? 1 : 0);
        Store8(target + 42, 0);
    }
    else if ((type & kDevices) == 0)
        SetNobody();
    else if (const uint32_t what = Load32(data + 368); what == 0)
    {
        const uint32_t part = data + uint32_t(Short(data + 374));
        Store32(target + 36, Load32(part + 4));
        SetTeam(uint32_t(Short(data + 366)));
        Store8(target + 45, 0);
        Store8(target + 42, Load32(part + 8) != kNone ? 1 : 0);
    }
    else if (what == 1)
        SetNobody();

    // Nothing is known of its place yet
    Call(ctx, base, actor_surroundings_initialize, target + 84);
    Store16(target + 80, 0xFFFF);
    Store16(target + 82, 0xFFFF);
    Store8(target + 79, 0);
    Store8(target + 78, 0);
    Store16(target + 52, 0);
    // Two times from the game's settings for the AI, in seconds there and in ticks here. -1: there is none
    uint32_t firstTicks = kNone, secondTicks = kNone;
    const auto Ticks = [&](double seconds) {
        return ToWhole(Single(seconds * Float(TicksPerSecond(ctx)) + Real(kHalf)));
    };
    if (const uint32_t globals = Load32(kGameGlobalsTag); globals != 0 && int32_t(Load32(globals + 200)) > 0)
    {
        const uint32_t tag = Load32(Load32(globals + 204) + 120), settings = tag != kNone ? TagData(tag) : 0;
        if (settings != 0)
        {
            // The first is by chance between two numbers
            const double least = Real(settings), range = Single(Real(settings + 4) - least);
            const double first = Single(NextRandomUnit(TlsSlot(ctx, kRandomSeed)) * range + least);
            if (first > Real(kZero))
                firstTicks = Ticks(first);
            if (const double second = Real(settings + 8); second > Real(kZero))
                secondTicks = Ticks(second);
        }
    }
    Store16(target + 54, firstTicks);
    Store16(target + 56, secondTicks);
    Store16(target + 48, 0);
    return Call(ctx, base, target_update_watchers, group, handle);
})
