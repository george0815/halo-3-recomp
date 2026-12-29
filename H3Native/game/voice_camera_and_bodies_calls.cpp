// Larger functions from many places: the voice chat, the motion tracker, steps of drawing the picture, the AI's targets and searches,
// and how objects, bodies and characters are moved.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/graphics_names.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/speech_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

PPC_EXTERN_FUNC(__imp__KeRaiseIrqlToDpcLevel);
PPC_EXTERN_FUNC(__imp__KeAcquireSpinLockAtRaisedIrql);
PPC_EXTERN_FUNC(__imp__KeReleaseSpinLockFromRaisedIrql);
PPC_EXTERN_FUNC(__imp__KfLowerIrql);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(8208B8A0, party_session_find);
H3_GAME_FUNCTION(82094818, network_game_get_session);
H3_GAME_FUNCTION(82095390, player_get_group);
H3_GAME_FUNCTION(820957F0, game_or_lobby_has_teams);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209CD60, game_state_heap_mapped_unlocked);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209F098, ray_intersects_sphere);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820B1F00, pathfinding_surface_find);
H3_GAME_FUNCTION(820B3838, actor_get_posture);
H3_GAME_FUNCTION(820B3C10, actor_update_prop_importance);
H3_GAME_FUNCTION(820B4F08, actor_set_target);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B57F0, objective_task_get);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820BAC68, map_place_set);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820C3490, actor_get_evasion_properties);
H3_GAME_FUNCTION(820C4370, tick_part_of_second);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C8F30, actor_get_retreat_properties);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D2588, actor_get_search_properties);
H3_GAME_FUNCTION(820D2F90, prop_reference_seen_flag_40);
H3_GAME_FUNCTION(820D63A0, timer_update_with_reset);
H3_GAME_FUNCTION(820D64C8, object_move_by_type);
H3_GAME_FUNCTION(820D9470, unit_choose_next_weapon);
H3_GAME_FUNCTION(820DB5A8, matrix4x3_to_orientation);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820DD9E0, object_update_damage);
H3_GAME_FUNCTION(820DE760, object_update_floating);
H3_GAME_FUNCTION(820DF3F0, physics_body_prepare_step);
H3_GAME_FUNCTION(820DF6E0, device_has_moving_body);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E3AF0, rooms_connect_thing);
H3_GAME_FUNCTION(820E8418, object_has_mode_animation);
H3_GAME_FUNCTION(820EB010, physics_body_part_get_angular_velocity);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820EE690, biped_push_out_of_ground);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F4228, object_is_map_variant_placed);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820F6D30, effect_new_data_initialize);
H3_GAME_FUNCTION(820F6DD8, effect_make);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(8210B4E0, biped_get_airborne_change);
H3_GAME_FUNCTION(8210F3F8, bones_calculate);
H3_GAME_FUNCTION(8210F668, object_bodies_get_ball);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(8213E8E0, sound_piece_begin);
H3_GAME_FUNCTION(8214C310, device_set_shader_threads);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214CEC0, vertex_buffer_use);
H3_GAME_FUNCTION(8214D060, shader_constants_clear_dirty);
H3_GAME_FUNCTION(8214D118, device_choose_vertex_shader);
H3_GAME_FUNCTION(8214D200, drawing_kind_get_number);
H3_GAME_FUNCTION(8214D2D0, device_set_vertex_declaration);
H3_GAME_FUNCTION(8214D4B8, device_choose_pixel_shader);
H3_GAME_FUNCTION(8214D770, device_wait_and_set_texture);
H3_GAME_FUNCTION(8214D8E0, shader_set_numbers);
H3_GAME_FUNCTION(8214DAB8, device_end_writing_memory);
H3_GAME_FUNCTION(8214DD20, device_forget_memory);
H3_GAME_FUNCTION(8214DDE0, shader_constants_set_dirty);
H3_GAME_FUNCTION(8214DE98, device_begin_command_list);
H3_GAME_FUNCTION(8214E7F0, vertex_shader_set_rows);
H3_GAME_FUNCTION(8214E9B8, draw_shapes);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(82150210, vertex_buffer_stop_using);
H3_GAME_FUNCTION(82152228, device_set_scissor);
H3_GAME_FUNCTION(82161398, texture_locate_image);
H3_GAME_FUNCTION(821641F8, draw_list_add_see_through_part);
H3_GAME_FUNCTION(821644B8, render_object_part_add);
H3_GAME_FUNCTION(82166490, controller_get_fade);
H3_GAME_FUNCTION(82166568, screen_get_fade);
H3_GAME_FUNCTION(821665F8, screen_layer_prepare);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(82168D98, view_clear_colors_and_depth);
H3_GAME_FUNCTION(8216A688, device_draw_rectangles);
H3_GAME_FUNCTION(8216A978, chud_widget_draw);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216DF18, device_draw_whole_picture);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(8216F008, device_set_blend_color);
H3_GAME_FUNCTION(8216F0A8, device_set_blend_control);
H3_GAME_FUNCTION(82174830, material_choose);
H3_GAME_FUNCTION(82174D38, draw_listed_corners);
H3_GAME_FUNCTION(82177190, device_set_separate_alpha_blend);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(8217A188, device_set_pixel_constants);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(821859B8, picture_draw_part_on_all);
H3_GAME_FUNCTION(82185D90, screen_step_draw);
H3_GAME_FUNCTION(82185FF0, bitmap_reference_get_image_texture);
H3_GAME_FUNCTION(8218BE78, motion_tracker_make_dots);
H3_GAME_FUNCTION(8218C068, display_mark_corners);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(82196118, device_set_mixing);
H3_GAME_FUNCTION(821B6FA8, bit_count);
H3_GAME_FUNCTION(822043F0, frustum_corner_distance);
H3_GAME_FUNCTION(82204940, observer_set_place);
H3_GAME_FUNCTION(82204AF8, camera_keep_before_wall);
H3_GAME_FUNCTION(82205078, observer_find_distance);
H3_GAME_FUNCTION(8220ECA0, shader_set_constants);
H3_GAME_FUNCTION(8222D3A0, particle_vertex_buffer_get);
H3_GAME_FUNCTION(8222D3F0, particle_state_buffer_get);
H3_GAME_FUNCTION(8222D440, fade_part_get);
H3_GAME_FUNCTION(82230060, distance_fade_get);
H3_GAME_FUNCTION(82230558, particle_vertex_offset_get);
H3_GAME_FUNCTION(822305E0, particle_state_offset_get);
H3_GAME_FUNCTION(822345B0, effect_stop);
H3_GAME_FUNCTION(822638D0, object_looks_list_add);
H3_GAME_FUNCTION(82263AF8, weighted_index_pick);
H3_GAME_FUNCTION(822B24C8, collision_tree_test);
H3_GAME_FUNCTION(8231CF70, object_update_with_children);
H3_GAME_FUNCTION(8231E8C0, object_include_in_sphere);
H3_GAME_FUNCTION(8231F2A8, object_update_colors);
H3_GAME_FUNCTION(8231F860, object_update_attached_effects);
H3_GAME_FUNCTION(82329BF8, unit_update_shaking);
H3_GAME_FUNCTION(8232D770, unit_check_seat_change);
H3_GAME_FUNCTION(8232FBB8, object_find_havok_component_region);
H3_GAME_FUNCTION(82333B78, line_find_first_room);
H3_GAME_FUNCTION(82333DA8, light_set_flag_2);
H3_GAME_FUNCTION(82334538, light_update_ball);
H3_GAME_FUNCTION(823349B0, attached_frame_update);
H3_GAME_FUNCTION(82346660, object_put_back_stuck_part);
H3_GAME_FUNCTION(82346BA8, object_visit_joined_parts);
H3_GAME_FUNCTION(82347760, unit_begin_usual_movement);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82355E10, unit_request_animation);
H3_GAME_FUNCTION(823577D8, unit_begin_action);
H3_GAME_FUNCTION(82361F60, unit_change_seat_animation);
H3_GAME_FUNCTION(82383EB8, unit_choose_leg_animation);
H3_GAME_FUNCTION(823842B8, unit_update_landing);
H3_GAME_FUNCTION(823846F8, animation_name_get_kind);
H3_GAME_FUNCTION(82396718, motor_task_weapon_draw_key);
H3_GAME_FUNCTION(823ACAF0, object_correct_from_host);
H3_GAME_FUNCTION(823B5BF0, session_part_set_number);
H3_GAME_FUNCTION(823C02F0, voice_player_speaks);
H3_GAME_FUNCTION(823C04B0, network_user_has_mark);
H3_GAME_FUNCTION(823C0A08, network_user_has_setting_16);
H3_GAME_FUNCTION(823C0BD8, network_player_is_flagged);
H3_GAME_FUNCTION(823C24E0, network_peer_get_session_id);
H3_GAME_FUNCTION(823C2F70, voice_get_playlist_rules);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(8241FFC0, voice_is_recent);
H3_GAME_FUNCTION(82420868, voice_dead_can_hear);
H3_GAME_FUNCTION(82420DB8, voice_play_notice_sound);
H3_GAME_FUNCTION(824229B0, network_player_is_alive_or_just_died);
H3_GAME_FUNCTION(82422A88, network_player_is_playing);
H3_GAME_FUNCTION(8244C170, water_parts_draw);
H3_GAME_FUNCTION(82468F70, object_definition_get_shield_impact_override);
H3_GAME_FUNCTION(82472128, player_sees_through_helmet);
H3_GAME_FUNCTION(8249CEC8, visor_part_prepare);
H3_GAME_FUNCTION(8249F1B8, chud_draw_state_initialize);
H3_GAME_FUNCTION(824FD748, actor_new);
H3_GAME_FUNCTION(825001C8, actor_take_body);
H3_GAME_FUNCTION(82500580, actor_set_team);
H3_GAME_FUNCTION(82501138, actor_delete);
H3_GAME_FUNCTION(825044D8, actor_notice_own_body);
H3_GAME_FUNCTION(82504C30, actor_set_flag_2616_bit_11);
H3_GAME_FUNCTION(825051F0, actor_set_wish_15);
H3_GAME_FUNCTION(82518118, actor_get_way_direction);
H3_GAME_FUNCTION(82518400, actor_path_get_length);
H3_GAME_FUNCTION(8251E6D0, actor_cry);
H3_GAME_FUNCTION(82524C80, actor_claim_vehicle);
H3_GAME_FUNCTION(82524D80, actor_release_swarm);
H3_GAME_FUNCTION(825340C8, behavior_flee_wants);
H3_GAME_FUNCTION(825347B8, actor_is_at_firing_position);
H3_GAME_FUNCTION(825348F0, actor_could_see_from_point);
H3_GAME_FUNCTION(82534B48, actor_choose_point_to_search);
H3_GAME_FUNCTION(8254C5D8, squad_group_count);
H3_GAME_FUNCTION(8254D910, squad_add_actor);
H3_GAME_FUNCTION(8254DC60, actor_switch_on);
H3_GAME_FUNCTION(8254FA38, actor_evade_from_enemy);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(825638E8, actor_alertness_update);
H3_GAME_FUNCTION(82563C90, prop_reference_state_update);
H3_GAME_FUNCTION(82563F78, prop_reference_level_update);
H3_GAME_FUNCTION(825641C8, actor_target_fright_difference);
H3_GAME_FUNCTION(82575E38, path_search_add_step);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(825A31F0, D3D_SetShaderConstantB);
H3_GAME_FUNCTION(825A3DF0, D3DDevice_BlockUntilIdle);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A4EB8, D3DDevice_SetRenderState_FillMode);
H3_GAME_FUNCTION(825A4F38, device_set_alpha_mixing);
H3_GAME_FUNCTION(825A4FA8, device_set_new_alpha_factor);
H3_GAME_FUNCTION(825A5018, device_set_old_alpha_factor);
PPC_EXTERN_FUNC(sub_825A7860);
PPC_EXTERN_FUNC(sub_825A79B8);
PPC_EXTERN_FUNC(sub_825AA870);

namespace
{
    namespace entry_points = h3::native::entry_points;  // ways of drawing
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    namespace vertex_types = h3::native::vertex_types;  // what is known about each corner
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    using namespace h3::native::objects::call_helpers;
    namespace actions = h3::native::actions;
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

    constexpr uint32_t kSession = 0x82809E78;   // what is known about the players of a network game: +192 one entry of 36 bytes each
    constexpr uint32_t kVoice = 0x830909F0;     // the voice chat's state
    constexpr uint32_t kScenario = 0x827CFF08;  // where the address of the current map's data is
    constexpr uint32_t kGlobals = 0x827CF604;   // where the address of the data for the whole game is
    constexpr uint32_t kBodies = 0x828C425C;    // where the address of the physics' table of bodies is
    constexpr uint32_t kTwo = 0x820242D8;       // 2.0
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kNothing = 0x8272D274;   // the number that stands for "no choice" when an AI character decides
    constexpr uint32_t kFilters = 0x827C6178;   // how each of the pictures that are drawn from is made smooth now
    constexpr uint32_t kPropSize = 60, kSquadSize = 176, kBodySize = 144, kPlayersInSession = 16;

    // Whole numbers with the nearest float
    double Float(int64_t value) { return Single(double(value)); }

    // The current tick
    uint32_t Now(const PPCContext& ctx) { return Load32(TlsSlot(ctx, kGameTime) + 12); }

    // The body that the physics moves for an object
    uint32_t Body(uint32_t handle) { return Element(Load32(kBodies), handle, kBodySize); }

    // Is this a game of several consoles (or a film of one), where somebody can talk?
    bool SeveralPlayers()
    {
        const int32_t kind = int32_t(Load32(kSession + 16));
        return kind > 0 && kind <= 2;
    }

    // Chooses how a picture that is drawn from is made smooth, if it isn't set like that already
    void ChooseFilter(PPCContext& ctx, uint8_t* base, uint32_t sampler, uint32_t filter)
    {
        const uint32_t now = kFilters + sampler * 4;
        if (Load32(now) == filter)
            return;
        Store32(now, filter);
        Call(ctx, base, texture_set_filter_mode, Load32(kDevice), sampler, filter, filter);
    }

    // Tells the graphics chip about numbers that were changed: bits of one of the device's words
    void NoteChange(uint32_t word, uint64_t bits) { Store64(word, Load64(word) | bits); }

    // Copies floats, one after the other
    void CopyReals(uint32_t to, uint32_t from, uint32_t count)
    {
        for (uint32_t i = 0; i < count; ++i)
            StoreFloat(to + i * 4, Real(from + i * 4));
    }
}

// Voice chat with players on other consoles: tells the voice chat which of the own players still wants to hear each of them. That is
// done when enough time has passed since the last time.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824202B0, voice_listeners_update, {
    constexpr uint32_t kEverySoOften = 0x82029738, kClock = 0x828C447C;  // the clock can be stopped: {1, .., +4 the time it shows}
    constexpr uint32_t kLastTimes = 452;                                 // in the voice chat's state: one time for each player
    ppc::FlushModeOff flushModeOff(ctx);
    // Only in a running game over the network
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0 || Load32(game + 16) != 2)
        return ctx.r3.u32;
    // Bit 0 of a player's entry: there is such a player. Bit 1: at this console
    const auto Is = [](uint32_t player, uint32_t bit) {
        return Load8(kSession + 953) != 0 && (Load8(kSession + 192 + player * 36) >> bit & 1) != 0;
    };
    const double limit = Real(kEverySoOften);
    for (uint32_t other = 0; other < kPlayersInSession; ++other)
    {
        // Only players at other consoles, who can talk
        if (!Is(other, 0) || Is(other, 1) || !True(Call(ctx, base, network_player_is_flagged, other)))
            continue;
        if (!True(Call(ctx, base, network_player_is_playing, other)) || True(Call(ctx, base, network_player_is_alive_or_just_died, other)))
            continue;
        const uint32_t last = kVoice + kLastTimes + other * 4;
        const bool stopped = Load8(kClock) != 0;
        const uint32_t before = Load32(last);
        const uint32_t now = stopped ? Load32(kClock + 4) : Call(ctx, base, system_milliseconds);
        if (Float(int32_t(now - before)) < limit)
            for (uint32_t own = 0; own < kPlayersInSession; ++own)
            {
                // Each player at this console, unless one of the two has switched the other one off
                if (!Is(own, 0) || !Is(own, 1) || !True(Call(ctx, base, network_player_is_flagged, own)))
                    continue;
                if (!True(Call(ctx, base, voice_dead_can_hear, kVoice, own, other)))
                    continue;
                if (True(Call(ctx, base, network_user_has_mark, own, other)) || True(Call(ctx, base, network_user_has_mark, other, own)))
                    continue;
                Call(ctx, base, voice_play_notice_sound, kVoice, own, 0u);
            }
        Store32(last, 0);
    }
    return ctx.r3.u32;
})

// The AI considers to jump aside, because it sees an enemy who is dangerous. If it decides to do so, that starts at once.
//   In:  r3 actor
//   Out: r3 = -1 always: this isn't a behavior of its own
// (name from the game's own list of behaviors: "evasion_impulse")
H3_REPLACE_INT(820C3238, impulse_evasion, {
    const uint32_t handle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t actor = Actor(ctx, handle);
    // {+0 how much danger it takes, +4 seconds between two times, +8 how likely, +12 a distance}
    const uint32_t settings = Call(ctx, base, actor_get_evasion_properties, handle);
    if (settings == 0)
        return kNone;
    // Is it doing something like that already?
    for (const uint32_t behavior : {behaviors::kMeleeCharge, behaviors::kMeleeLeapingCharge})
        if (int16_t(Call(ctx, base, actor_find_behavior_depth, handle, behavior)) != -1)
            return kNone;
    // Only while it looks at a target, and only those who are the player's enemies
    if (Load32(actor + 1196) == kNone || !True(Call(ctx, base, teams_are_enemies, uint32_t(Short(actor + 32)), 1u)))
        return kNone;
    const uint32_t target = TlsElement(ctx, kProps, Load32(actor + 1196), kPropSize);
    const double limit = Real(settings);
    // It has to see the target (1 or 2), and well (the upper half of +30, a number with a sign)
    if (Byte(target + 28) < 1 || Byte(target + 28) > 2 || (Byte(target + 30) >> 4) < 1)
        return kNone;
    if (Load8(actor + 1405) != 0 || Load8(actor + 1404) != 0)
        return kNone;
    // Enough danger, or the target is close
    const bool danger = limit > Real(kZero) && Real(actor + 1432) > limit;
    if (!danger && !(Real(target + 52) < Real(settings + 12)))
        return kNone;
    // Not too soon after the last time
    if (const uint32_t last = Load32(actor + 744); last != kNone)
    {
        const uint32_t time = TlsSlot(ctx, kGameTime);
        if (!(Single(Float(int32_t(Load32(time + 12) - last)) * Real(time + 8)) > Real(settings + 4)))
            return kNone;
    }
    // Some games make the AI do this always. Else it is a matter of luck
    const uint32_t game = TlsSlot(ctx, kGame);
    const uint32_t rules = Load32(game + 16) == 1 ? Load32(game + 340) : 0;
    if ((rules >> 2 & 1) == 0)
    {
        ctx.f1.f64 = Real(settings + 8);
        Call(ctx, base, tick_part_of_second);
        const double chance = ctx.f1.f64;
        if (!(NextRandomUnit(TlsSlot(ctx, kRandomSeed)) < chance))
            return kNone;
    }
    if (!True(Call(ctx, base, actor_evade_from_enemy, handle)))
        return kNone;
    // It starts now: forget the danger, remember when
    StoreFloat(actor + 1432, Real(kZero));
    Store32(actor + 744, Now(ctx));
    Call(ctx, base, actor_cry, handle, h3::native::cries::kDodge);
    return kNone;
})

// A character hurts itself when it hits the ground too fast, and dies if it falls without end.
//   In:  r3 the character
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8210EE80, biped_check_fall, {
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t settings = Load32(Load32(kGlobals) + 372);  // {.., +104 the damage of a fall, +108 the speed from which on it hurts}
    const uint32_t data = Data(ctx, object), state = data + uint32_t(Short(data + 358)), tag = TagData(Load32(data));
    // Does nothing hurt this one? The state, the kind of character or the moment can say so
    const bool safe = (Load32(data + 372) >> 9 & 1) != 0 || (Load32(tag + 784) >> 2 & 1) != 0 || (Load32(data + 276) >> 8 & 1) != 0;
    // Some kinds of characters can fall faster than others
    const double own = Real(tag + 1036), factor = own > Real(kZero) ? own : Real(kOne);
    const auto Decided = [&] { return Load32(TlsSlot(ctx, kGame) + 16) == 2; };  // the console that leads the game decides that
    if (Decided() || Load32(data + 16) != kNone)
        return ctx.r3.u32;

    // How fast does it go down? What it stands on may go down with it, that doesn't count
    const uint32_t change = frame.Address(0), speeds = frame.Address(8), groundSpeed = frame.Address(24), turn = frame.Address(40);
    Call(ctx, base, object_get_velocities, object, speeds, 0u);
    double down = Real(speeds + 8);
    if ((Load16(state + 4) & 1) != 0 && True(Call(ctx, base, biped_get_airborne_change, object, change)))
        down = Single(down - Real(change));
    Call(ctx, base, object_get_center_of_mass, object, speeds);
    if (True(Call(ctx, base, object_early_mover_transform_point, object, speeds, groundSpeed, turn, 0u, 0u)))
        down = Single(down - Real(groundSpeed + 8));
    if (Load8(data + 1218) != 1)
        return ctx.r3.u32;  // it isn't in the air
    if (!(down < ppc::Neg(Single(Real(settings + 108) * factor))))
        return ctx.r3.u32;

    if (!safe && (Load32(data + 276) >> 2 & 1) == 0)
    {
        // Hurt it. The damage is described by {+0 what kind, +4 flags, +8 who did it, .., +128 where, .., +136 a kind of place}
        const uint32_t damage = frame.Address(64);
        Store16(data + 1096, Load16(data + 1096) | 16);
        Store16(damage + 128, 0xFFFF);
        Call(ctx, base, object_placement_data_initialize, damage, Load32(settings + 104));
        Store8(damage + 136, 4);
        Store32(damage + 4, Load32(damage + 4) | 4);
        Call(ctx, base, unit_get_damage_owner, object, damage + 8);
        Call(ctx, base, object_cause_damage, damage, object, kNone, kNone, kNone, 0u);
    }
    // Some objects are taken away when they fall out of the map
    if (Decided() || (Load32(data + 4) >> 18 & 1) == 0 || Load32(data + 380) != kNone)
        return ctx.r3.u32;
    if (True(Call(ctx, base, object_is_map_variant_placed, object)))
        return ctx.r3.u32;
    return Call(ctx, base, object_delete, object);
})

// What to show for a player in the voice chat: nothing, that they can't talk, that they can, or that they are talking.
//   In:  r3 player; r4 where to store what to show {0 nothing, 1 no microphone, 2 can't be heard, 3 can talk, 4 talks};
//        r5 where to store the second part {0 nothing, 1 or 2: switched off}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed, and so are the meanings)
H3_REPLACE_INT(82118B80, player_get_voice_state, {
    const uint32_t player = ctx.r3.u32, shownTo = ctx.r4.u32, secondTo = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t link = frame.Address(0);  // {.., +4 how good the connection is, .., +13 a flag}
    const auto Show = [&](uint32_t shown, uint32_t second) {
        Store32(shownTo, shown);
        Store32(secondTo, second);
        return ctx.r3.u32;
    };
    const uint32_t entry = kSession + 192 + player * 36;
    if (Load8(kSession + 953) == 0 || !True(Call(ctx, base, game_in_progress)))
        return Show(0, 0);
    if ((Load8(entry) & 1) == 0 || (Load8(entry) >> 1 & 1) == 0)
        return Show(0, 0);
    if (!SeveralPlayers())
        return Show(2, 0);
    // What this player's console says about the microphone
    const uint32_t microphone = Load16(entry + 6);
    if ((microphone & 1) == 0)
        return Show(0, 0);
    if ((microphone & 2) != 0 || (microphone & 8) != 0)
        return Show(1, 0);
    if ((microphone & 4) != 0)
        return Show(2, 0);
    if (Load32(kSession + 20) == 2 && True(Call(ctx, base, voice_get_playlist_rules, link)))
    {
        const uint32_t quality = Load32(link + 4);
        if (quality == 3)
            return Show(2, 0);
        if (Load8(link + 13) == 0)
        {
            // The original asks the same twice, too
            if (!True(Call(ctx, base, game_or_lobby_has_teams)) && quality == 2)
                return Show(2, 0);
            if (!True(Call(ctx, base, game_or_lobby_has_teams)) && True(Call(ctx, base, network_user_has_setting_16, player)))
            {
                // Nobody else is there who could listen
                const uint32_t listeners = Call(ctx, base, player_get_group, player);
                if (Call(ctx, base, bit_count, listeners) <= 1)
                    return Show(1, 0);
            }
        }
    }
    // One bit for each player who is talking right now
    ctx.r3.u64 = kVoice;
    if (Load8(kVoice) != 0 && (ShiftBit(player) & Load32(kVoice + 840)) != 0)
        return True(Call(ctx, base, voice_player_speaks, player)) ? Show(4, 2) : Show(4, 0);
    if (!True(Call(ctx, base, voice_is_recent, kVoice, player)))
        return Show(3, 0);
    return True(Call(ctx, base, voice_player_speaks, player)) ? Show(3, 1) : Show(3, 0);
})

// Measures how bright the picture is, so that the eye can get used to it: draws the picture smaller and smaller, and at last into one
// of eight tiny pictures, which are used in turn.
//   In:  r3 the picture; r4 state {+0 which of the eight is used now, +4 which one before, .., +268 how fast the eye adapts};
//        r5, r6 the pictures to use in between
//   Out: r3 = which picture has the result, or 0 if everything was done
// (name unconfirmed)
H3_REPLACE_INT(82185B38, picture_measure_brightness, {
    constexpr uint32_t kTest = 0x8273762C;    // for the game's makers: {.., +32 after which step to stop, .., +40 switched on}
    constexpr uint32_t kCounter = 0x828C4700;
    constexpr uint32_t kFirstOfEight = 42;    // the number of the first tiny picture
    constexpr uint32_t kMakeSmall = 49, kAdapt = 35;  // the shaders
    const uint32_t picture = ctx.r3.u32, state = ctx.r4.u32, first = ctx.r5.u32, second = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    const auto StopsAt = [](int32_t step) { return Load8(kTest + 40) != 0 && int32_t(Load32(kTest + 32)) == step; };
    if (StopsAt(1))
        return ctx.r3.u32;
    const double one = Real(kOne);
    // Draws one picture into another with a shader
    const auto Draw = [&](uint32_t shader, uint32_t from, uint32_t to, uint32_t filter, double number) {
        Store32(frame.Address(12), 0);  // the whole picture
        ctx.f1.f64 = number;
        ctx.f2.f64 = ctx.f3.f64 = ctx.f4.f64 = one;
        Call(ctx, base, screen_step_draw, shader, from, to, filter, 1u);
    };
    // Gets the result out of the graphics chip's own memory
    const auto GetResult = [&](uint32_t of) { Call(ctx, base, surface_copy_to_memory, of, surfaces::kNone, 0u, 0u, 0u); };
    Draw(kMakeSmall, picture, first, 1, one);
    GetResult(first);
    if (StopsAt(2))
        return first;
    Draw(kMakeSmall, first, second, 1, one);
    GetResult(second);
    if (Load8(kTest + 40) != 0 && int32_t(Load32(kTest + 32)) > 2)
        return second;

    // The next one of the eight
    const uint32_t now = Load32(kCounter);
    Store32(state + 4, Load32(state));
    Store32(state, now);
    Store32(kCounter, now + 1);
    if (int32_t(now + 1) >= 8)
        Store32(kCounter, 0);

    // A picture that says how much each part of the screen counts
    const uint32_t tag = Load32(Load32(kGlobals) + 1272), weights = tag == kNone ? 0 : TagData(tag);
    const uint32_t texture = frame.Address(16);
    const uint32_t found = Call(ctx, base, bitmap_reference_get_image_texture, texture, weights, int32_t(Load32(weights)) > 7 ? 7u : 0u);
    Store32(texture, Load32(found));
    Call(ctx, base, device_choose_texture, 1u, texture);
    Call(ctx, base, device_set_texture_clamp, 1u, 1u, 1u, 1u);
    ChooseFilter(ctx, base, 1, 2);

    // The eye adapts step by step: from the last tiny picture to this one
    Draw(kAdapt, second, Load32(state) + kFirstOfEight, 2, Real(state + 268));
    GetResult(Load32(state) + kFirstOfEight);
    return 0;
})

// Calculates by which angles the camera has to turn sideways and up, so that a place on the screen gets into its middle.
//   In:  r3 the camera's numbers {+0, +4, +8, +16, +24, +52, +56 parts of its matrix, +72, +76 a corner of the screen, +80, +84 its
//        size, +96, +104, +108 how the lens bends the picture}; r4 the place {x, y}; r5, r6 where to store the two angles
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218B9C8, camera_get_angles_to_screen_place, {
    constexpr uint32_t kFour = 0x8202A1A4;  // 4.0: the number in front of the last part of the equation below
    const uint32_t camera = ctx.r3.u32, place = ctx.r4.u32, sidewaysTo = ctx.r5.u32, upTo = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const double zero = Real(kZero), one = Real(kOne), two = Real(kTwo);
    // The place in relation to the screen's middle, in the lens's own measure
    const double width = Real(camera + 80), height = Real(camera + 84);
    const double fromX = Single(Real(place) - Single(Real(camera + 72) + width));
    const double fromY = Single(Real(place + 4) - Single(height + Real(camera + 76)));
    const double bend = ppc::Neg(Real(camera + 96));
    const double outer = Single(bend * bend - one), middle = Single(bend * two);
    const double x = Single(Single(fromX / width) / Real(camera + 104));
    const double y = Single(Single(fromY / height) / Real(camera + 108));
    // Where does the line through that place meet the lens? That is a quadratic equation, a * t * t + b * t + c = 0
    const double steep = Single(Single(y * y + Single(x * x)) + one);
    const double under = Single(middle * middle - Single(Single(outer * steep) * Real(kFour)));
    if (!(under > zero))
    {
        StoreFloat(sidewaysTo, zero);
        StoreFloat(upTo, zero);
        return ctx.r3.u32;
    }
    const double root = Single(std::sqrt(under)), twice = Single(steep * two);
    const double solutionA = Single(Single(root - middle) / twice);
    const double solutionB = Single(Single(ppc::Neg(middle) - root) / twice);
    const double along = solutionA > solutionB ? solutionA : solutionB;

    // The direction to there
    const uint32_t direction = frame.Address(24), forward = frame.Address(40), middleLine = frame.Address(8), flat = frame.Address(56);
    StoreFloat(direction, Single(x * along));
    StoreFloat(direction + 4, Single(y * along));
    StoreFloat(direction + 8, Single(along + bend));
    Call(ctx, base, vector3d_normalize, direction);
    const auto Put = [](uint32_t to, double a, double b, double c) {
        StoreFloat(to, a);
        StoreFloat(to + 4, b);
        StoreFloat(to + 8, c);
    };
    // The angle between two directions, but never quite 0, because it is divided by
    const auto Angle = [&](uint32_t a, uint32_t b) {
        Call(ctx, base, vector3d_angle_between_any, a, b);
        return ctx.f1.f64;
    };
    const auto NotNothing = [](double angle) { return angle < Real(kAlmostNothing) ? Real(kAlmostNothing) : Single(angle); };

    // Sideways: seen from above. The angle is measured in parts of the angle to the edge of the screen
    const double z = Real(direction + 8);
    Put(forward, Real(camera), zero, Real(camera + 8));
    Put(middleLine, Real(camera + 16), zero, Real(camera + 24));
    Put(flat, Real(direction), zero, z);
    const bool left = Single(Real(camera) * z - Single(Real(camera + 8) * Real(direction))) > zero;
    const double edge = NotNothing(Angle(forward, middleLine));
    const double sideways = Angle(forward, flat);
    StoreFloat(sidewaysTo, Single(sideways * Single((left ? Real(kMinusOne) : one) / edge)));

    // Up: seen from the side
    Put(direction, zero, Real(direction + 4), z);
    Put(forward, zero, Real(camera + 4), Real(camera + 8));
    Put(flat, zero, Real(camera + 52), Real(camera + 56));
    const bool below = Single(Real(camera + 8) * Real(direction + 4) - Single(Real(camera + 4) * z)) > zero;
    const double upperEdge = NotNothing(Angle(forward, flat));
    const double up = Angle(forward, direction);
    StoreFloat(upTo, Single(up * Single((below ? Real(kMinusOne) : one) / upperEdge)));
    return ctx.r3.u32;
})

// Draws the motion tracker: the wave that runs outward, and a point for everyone who moves.
//   In:  r3 its state {.., +2840 the points, 16 bytes each, +3160 how visible each one is, +3244 how many, .., +3252 a counter}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218BC20, motion_tracker_draw, {
    constexpr uint32_t kQuads = 13, kCornerSize = 24, kPointSize = 4 * kCornerSize;
    constexpr uint32_t kTenth = 0x82022DBC, kFull = 0x82026484, kTo255 = 0x82000A2C;
    constexpr uint32_t kInterface = 0x828C48DC, kScreen = 0x828977A0;  // {.., +144 the place's settings, +148 its middle}
    constexpr int32_t kSteps = 10;
    const uint32_t state = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 11776);
    const uint32_t texture = frame.Address(0), middle = frame.Address(8), element = frame.Address(16);
    const uint32_t points = frame.Address(176), marks = frame.Address(2096);

    // How to draw: the shader, the picture with the points, and how it is made smooth
    Call(ctx, base, chud_draw_state_initialize, element, 8u);
    const uint32_t mode = Call(ctx, base, drawing_kind_get_number, vertex_types::kChudFancy, 0u, 0u);
    Call(ctx, base, device_set_vertex_declaration, Load32(kDevice), mode);
    if (!True(Call(ctx, base, visor_part_prepare, element, 1u)))
        return ctx.r3.u32;
    const uint32_t device = Load32(kDevice);
    Call(ctx, base, device_change_block, device, 0u);
    const uint32_t bitmap = Load32(Load32(kInterface) + 188);
    // The picture with the points is in the tag of the display
    Store32(texture, kNone);
    Call(ctx, base, bitmap_get_image_texture, bitmap, 0u, texture, middle, 0u);
    Call(ctx, base, device_choose_texture, 0u, texture);
    Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
    ChooseFilter(ctx, base, 0, 2);

    // What was seen in the last ten steps: the older, the weaker. They are kept in a ring
    for (int32_t i = 1; i <= kSteps; ++i)
    {
        // Make the dots of this step (four corners each), and draw them with one command
        const int32_t which = int32_t(Load32(state + 3252) + uint32_t(i)) % kSteps;
        ctx.f1.f64 = Single(Float(i) * Real(kTenth));
        const int32_t corners = int32_t(Call(ctx, base, motion_tracker_make_dots, state, uint32_t(which), 0u, marks));
        if (corners > 0)
            Call(ctx, base, device_draw_corners_now, device, kQuads, uint32_t(corners) * 4, marks, kCornerSize);
    }

    // And what there is right now
    if (int32_t(Load32(state + 3244)) <= 0)
        return ctx.r3.u32;
    // How large the points are, how they are turned, and where the middle of the tracker is on the screen
    const uint32_t settings = Load32(kScreen + 144);
    const double full = Real(kFull), size = Real(settings + 32), turn = Real(settings + 36), to255 = Real(kTo255);
    Copy(middle, kScreen + 148, 8);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(state + 3244)); ++i)
    {
        // How visible it is, as a whole number from 0 to 255
        const int32_t visible = ppc::Fctiwz(Single(Real(state + 3160 + i * 4) * to255));
        Store32(texture, uint32_t(visible));
        ctx.f1.f64 = full;
        ctx.f2.f64 = turn;
        ctx.f3.f64 = size;
        Call(ctx, base, display_mark_corners, state, points + i * kPointSize, state + 2840 + i * 16, uint32_t(visible), 0u, 0u, middle);
    }
    // Draw them all at once
    const uint32_t count = Load32(state + 3244);
    if (int32_t(count) > 0)
        Call(ctx, base, device_draw_corners_now, device, kQuads, count * 4, points, kCornerSize);
    return ctx.r3.u32;
})

// Updates an object and everything that is attached to it, once in each tick: what it does, its movement, its effects.
//   In:  r3 object
//   Out: r3 = 1 if something happened, so that it has to be updated in the next tick, too
// (name unconfirmed)
H3_REPLACE_INT(8231CF70, object_update_with_children, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // Flags of the entry. 2: is awake, 4: was woken again meanwhile, 0x20: doesn't move, only its effects do
    const uint32_t entry = ObjectEntry(ctx, object), flags = Load8(entry + 2);
    if ((flags & 2) == 0)
        return 0;
    uint32_t busy = 0;  // only its lowest byte counts
    if ((flags & 0x20) == 0)
    {
        const uint32_t data = Load32(entry + 12);
        Store8(entry + 2, flags & 0xFB);
        if ((Load32(data + 172) >> 2 & 1) != 0)
            Call(ctx, base, object_family_wake, object);
        // In a game over the network, some objects are led by another console
        const int32_t kind = Byte(TlsSlot(ctx, kGame) + 20);
        if ((kind == 4 || kind == 5) && (Load8(data + 214) & 1) != 0)
            Call(ctx, base, object_correct_from_host, object);

        // Each part that it can have: a timer, functions, its kind's own work, and what it carries
        if (Load16(Data(ctx, object) + 336) != 0xFFFF)
        {
            const uint32_t timer = data + uint32_t(Short(data + 336));
            if (Load32(timer + 124) != kNone)
                busy = Call(ctx, base, timer_update_with_reset, timer);
        }
        busy |= Call(ctx, base, object_move_by_type, object);
        busy |= Call(ctx, base, object_update_damage, object);
        busy |= Call(ctx, base, object_update_colors, object);
        busy |= Call(ctx, base, object_update_floating, object);

        // What is attached to it: +12 is the first one, +8 leads to the next one
        for (uint32_t child = Load32(data + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
            busy |= Call(ctx, base, object_update_with_children, child);

        // The physics' part
        if (Load32(data + 160) != kNone && (Load32(data + 172) >> 7 & 1) != 0)
        {
            Call(ctx, base, physics_body_prepare_step, Body(Load32(data + 160)));
            if ((Load32(data + 172) >> 9 & 1) == 0 && (Load8(entry + 2) & 4) == 0)
                Call(ctx, base, object_family_wake, object);
        }
        if (True(Call(ctx, base, device_has_moving_body, object)))
            Call(ctx, base, object_changed, object, 0x4000u);
    }
    else
        busy = 1;
    Call(ctx, base, object_update_attached_effects, object);
    busy &= 0xFF;
    if (busy != 0)
        return busy;
    // Nothing happened: it may sleep, unless something woke it
    if (const uint32_t after = Load8(entry + 2); (after & 4) == 0)
        Store8(entry + 2, after & 0xFD);
    return 0;
})

// Goes from one part of a body to all that are joined with it (an arm to the shoulder, that to the head, ...), and does something for
// each of them once.
//   In:  r3 object; r4, r5 passed on; f1 a number, passed on; r7 the part before this one; r8 bits of the parts that are done;
//        r9 this part; r10 what the call for this part gave
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82346BA8, object_visit_joined_parts, {
    constexpr uint32_t kPartOf = 0x2002, kKindOf = 0x2001;  // names of properties
    const uint32_t object = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, done = ctx.r8.u32;
    const uint32_t part = ctx.r9.u32;
    const double number = ctx.f1.f64;
    GuestFrame frame(ctx, base, 128);
    // The physics' objects have a list of properties: {name, .., +8 value, 64 bits of which the lower half is used}
    const auto Property = [](uint32_t thing, uint32_t name) {
        const uint32_t count = Load32(thing + 80), list = Load32(thing + 76);
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
            if (Load32(list + i * 16) == name)
                return Load32(list + i * 16 + 12);
        return 0u;
    };
    const uint32_t body = Body(Load32(Data(ctx, object) + 160));
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(body + 120)); ++i)
    {
        // A joint has two sides. Which one is the other part, if this one is part of it?
        const uint32_t joint = Load32(Load32(body + 116) + i * 12 + 8), first = Load32(joint + 20), second = Load32(joint + 24);
        const uint32_t firstPart = Property(first, kPartOf), kind = Property(second, kKindOf);
        const uint32_t secondPart = kind != 0 && kind != kNone ? Property(second, kPartOf) : kNone;
        uint32_t other = kNone;
        if (firstPart == part)
            other = secondPart;
        if (secondPart == part)
            other = firstPart;
        if (other == kNone)
            continue;
        const uint32_t word = done + uint32_t(int32_t(other) >> 5) * 4, bit = ShiftBit(other & 31);
        if ((Load32(word) & bit) != 0)
            continue;
        ctx.f1.f64 = number;
        const uint32_t result = Call(ctx, base, object_put_back_stuck_part, object, a, b, 0u, other, i, part);
        Store32(word, Load32(word) | bit);
        // And everything behind that one
        ctx.f1.f64 = number;
        Call(ctx, base, object_visit_joined_parts, object, a, b, 0u, 0u, done, other, result);
    }
    return 1;
})

// Puts all parts of an object's model on the list of what is drawn, or, for a shield that was hit, draws them in the light of the hit.
//   In:  r3 the view; r4 the object to draw {+0 how many regions, +4 its model, +8 a number for the shader, +13 which variant of each
//        region, .., +76 the object, +80 passed on}; r5 1 = this is for its shield; r6 which kind of hit
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82468FD0, model_parts_add, {
    constexpr uint32_t kDrawPart = 0x824696B0;  // slot of the list; the function that draws one entry of it
    constexpr uint32_t kSeeThrough = 0x828C48BC, kPartsWereAdded = 0x828C4843;
    const uint32_t view = ctx.r3.u32, drawn = ctx.r4.u32, which = ctx.r6.u32;
    const bool shield = (ctx.r5.u32 & 0xFF) != 0;
    GuestFrame frame(ctx, base, 208);
    const uint32_t tag = TagData(Load32(drawn + 4)), geometry = tag + 100;
    if (int32_t(Load32(tag + 72)) <= 0)
        return ctx.r3.u32;  // it has no materials, so there is nothing to see
    uint32_t hitShader = 0;
    if (shield)
        hitShader = Call(ctx, base, object_definition_get_shield_impact_override, Load32(Data(ctx, Load32(drawn + 76))), which);
    const uint32_t materials = Load32(tag + 76);
    if (int32_t(Load32(drawn)) <= 0)
        return ctx.r3.u32;
    const uint32_t place = frame.Address(40);
    uint32_t seeThrough = Load32(kSeeThrough);
    for (uint32_t region = 0; int32_t(region) < int32_t(Load32(drawn)); ++region)
    {
        const uint32_t variant = Load8(drawn + 13 + region);
        if (variant == 255)
            continue;  // this region isn't shown
        const uint32_t mesh = Load32(geometry + 8) + variant * 76;  // {how many parts, +4 where, .., +44 flags}
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(mesh)); ++i)
        {
            const uint32_t part = Load32(mesh + 4) + i * 16;
            const int32_t material = Short(part);
            if (material == -1)
                continue;
            const uint32_t shader = Load32(materials + uint32_t(material) * 36 + 12);
            if (shader == kNone)
                continue;
            // Remember if anything of this is see-through
            const uint32_t passedOn = Load32(drawn + 80);
            seeThrough |= Load16(TagData(shader) + 52) >> 2 & 1;
            const uint32_t instance =
                Call(ctx, base, render_object_part_add, view, drawn, passedOn, variant, i, region, uint32_t(material), 6u);
            Store8(kPartsWereAdded, 1);
            if (!shield)
                continue;
            // The part's own middle, if it has one: from there the light of the hit spreads
            Copy(place, kZeroVector, 12);
            if (const int32_t own = Short(part + 2); own != -1 && (Load8(mesh + 44) & 2) == 0)
                Copy(place, Load32(geometry + 32) + uint32_t(own) * 48 + 16, 12);
            Store8(frame.Address(15), 3);
            Store8(frame.Address(7), 0);
            Store32(frame.Address(20), kDrawPart);
            Call(ctx, base, draw_list_add_see_through_part, geometry, mesh, part, region, Load32(drawn + 8), view, instance, place);
            Store32(TlsSlot(ctx, tls::kRenderObject) + instance * 28 + 16412, hitShader);
        }
    }
    Store32(kSeeThrough, seeThrough);
    return ctx.r3.u32;
})

// Finds what is under an object: the ground's material, and in which part of the map that is. Because that takes a while, it is done
// only once in a tick, and the object keeps the answer.
//   In:  r3 object; where to store (0 = not wanted): r5 what the ground is made of, r6 which part of the map, r7 the place, r8 and r9
//        two more numbers about the ground
//   Out: r3 is a leftover, which nobody uses. Without ground everything is "nothing", and the place is the object's own
// (name unconfirmed)
H3_REPLACE_INT(820D2188, object_get_ground_below, {
    constexpr uint32_t kRaise = 0x82022DB8, kHowDeep = 0x82000ABC;  // a bit above the object, and from there how far down
    constexpr uint32_t kWhatToHit = 0x82F03B94;                     // 64 bits: which kinds of things count
    constexpr uint32_t kFlying = 0x94;                              // kinds of vehicles that are never near the ground: 2, 4 and 7
    const uint32_t object = ctx.r3.u32, materialTo = ctx.r5.u32, partTo = ctx.r6.u32, placeTo = ctx.r7.u32;
    const uint32_t thirdTo = ctx.r8.u32, fourthTo = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t data = Data(ctx, object);
    bool found = false;
    if ((ShiftBit(Call(ctx, base, vehicle_get_physics_type, object)) & kFlying) == 0)
    {
        const uint32_t now = Now(ctx);
        if (int32_t(now) > int32_t(Load32(data + 1816)))
        {
            const uint32_t from = frame.Address(0), way = frame.Address(16), hit = frame.Address(32);
            Store16(hit + 32, 0xFFFF);
            Store32(data + 1816, now);
            Call(ctx, base, object_get_origin, object, from);
            StoreFloat(from + 8, Single(Real(from + 8) + Real(kRaise)));
            StoreFloat(way, Real(kZero));
            StoreFloat(way + 4, Real(kZero));
            StoreFloat(way + 8, Real(kHowDeep));
            found = True(Call(ctx, base, collision_test_vector, Whole{Load64(kWhatToHit)}, 0u, from, way, kNone, kNone, kNone, hit));
            if (found)
            {
                // {.., +8 where, .., +56, +60 and +68 numbers of the surface, +72 which tag, +80 which material}
                Copy(data + 1844, hit + 8, 12);
                Store16(data + 1820, Load32(hit + 72));
                Store32(data + 1824, Load32(hit + 80));
                Store32(data + 1836, Load32(hit + 60));
                Store32(data + 1840, Load32(hit + 68));
                if (const uint32_t material = Load32(hit + 80); material != kNone)
                    Store32(data + 1828, Call(ctx, base, pathfinding_surface_find, uint32_t(int16_t(Load32(hit + 72))), material,
                                              Load32(hit + 56), Load32(hit + 60), Load32(hit + 68), hit + 8));
                else
                    Store32(data + 1828, kNone);
            }
        }
        else
            found = true;
    }
    // Give what is wanted
    if (placeTo != 0)
    {
        if (found)
            Copy(placeTo, data + 1844, 12);
        else
            Call(ctx, base, object_get_origin, object, placeTo);
    }
    if (materialTo != 0)
        Store32(materialTo, found ? Load32(data + 1824) : kNone);
    if (thirdTo != 0)
        Store32(thirdTo, found ? Load32(data + 1836) : kNone);
    if (fourthTo != 0)
        Store32(fourthTo, found ? Load32(data + 1840) : kNone);
    if (partTo != 0)
        Store32(partTo, found ? Load32(data + 1828) : kNone);
    return ctx.r3.u32;
})

// Changes a speed toward the one that is wanted, for forward, sideways and up separately: each has its own strength and limit, and none
// can change faster than allowed.
//   In:  f1 how long, in seconds; r4 the speed to change; r5 forward (only its horizontal part counts), and r6 another direction in case
//        r5 points straight up; r7 what is wanted; r8 settings: for each of the three {how much the wish counts, how strong, curve, the
//        largest speed, how much of it with and without speed (both 0: always all)}, then +72 the largest change in a second
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82296078, speed_approach_wish, {
    constexpr uint32_t kAxisSize = 24, kForwardX = 0x8203AACC, kUp = 0x8203AAE4;
    constexpr uint32_t kSlowest = 0x8202974C, kToUnit = 0x82001FC4;  // from which speed on it counts as moving, and 1 / the range
    const uint32_t speed = ctx.r4.u32, forward = ctx.r5.u32, second = ctx.r6.u32, wish = ctx.r7.u32, settings = ctx.r8.u32;
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t wished = frame.Address(0), ownForward = frame.Address(16), ownSpeed = frame.Address(32);
    const uint32_t changed = frame.Address(48), space = frame.Address(64);
    const double zero = Real(kZero), one = Real(kOne), lowest = Real(kSlowest), minusOne = Real(kMinusOne), toUnit = Real(kToUnit);
    // The horizontal direction: the first one of the two that isn't nothing, or else the map's x direction
    const auto Flat = [&](uint32_t direction) {
        Copy(wished, direction, 8);
        StoreFloat(wished + 8, zero);
        Call(ctx, base, vector3d_normalize, wished);
        return ctx.f1.f64 != zero;
    };
    if (!Flat(forward) && !Flat(second))
        Copy(wished, kForwardX, 12);
    // Everything as seen from there
    Call(ctx, base, matrix4x3_from_forward_and_up, space, wished, kUp);
    Call(ctx, base, matrix4x3_inverse_transform_vector, space, forward, ownForward);
    Call(ctx, base, matrix4x3_inverse_transform_vector, space, speed, ownSpeed);
    Call(ctx, base, matrix4x3_inverse_transform_vector, space, wish, wished);
    const double most = Single(Real(settings + 72) * seconds), least = ppc::Neg(most);

    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t axis = settings + i * kAxisSize;
        const double moving = Real(axis + 16), resting = Real(axis + 20);
        // A curve through the wish, which keeps its sign
        double value = Real(wished + i * 4);
        const double sign = value > zero ? minusOne : one;
        ctx.f1.f64 = ppc::Abs(Single(Real(axis) * value));
        ctx.f2.f64 = Real(axis + 8);
        Call(ctx, base, game_pow);
        value = Single(Single(Real(axis + 4) * Single(ctx.f1.f64)) * sign);
        // Not above the largest speed, in both directions
        const double limit = Real(axis + 12), lower = ppc::Neg(limit);
        if ((value > lower ? value : lower) < limit)
        {
            if (!(value > lower))
                value = lower;
        }
        else
            value = limit;
        // Less while it doesn't move
        if (moving != zero || resting != zero)
        {
            const double above = Single(Real(ownForward + i * 4) - lowest);
            const double share = Single(above * toUnit) < zero ? zero : Single(above * toUnit);
            value = Single(Single(Single(moving - resting) * share + resting) * value);
        }
        // Not faster than allowed
        const double now = Real(ownSpeed + i * 4);
        double change = Single(value - now);
        if ((change > least ? change : least) < most)
        {
            if (!(change > least))
                change = least;
        }
        else
            change = most;
        StoreFloat(changed + i * 4, Single(now + change));
    }
    Call(ctx, base, matrix4x3_transform_vector, space, changed, speed);
    return ctx.r3.u32;
})

// How far away are the places that the designers have chosen for a task of the AI? Gives the nearest and the farthest one, and the same
// for the places of the most important areas alone.
//   In:  r3 question {.., +24 x, +28 y, .., +36 is it asked at all, +40 nearest, +44 farthest, +48 found, +52, +56, +60 the same for the
//        important ones, .., +76 which AI character}; r4 which objective; r5 which task of it
//   Out: r3 = 1 if there is such a place
// (name unconfirmed)
H3_REPLACE_INT(8211DF98, task_get_places_distance, {
    constexpr uint32_t kNotUsed = 1, kImportant = 2;  // kinds of areas
    const uint32_t question = ctx.r3.u32, objective = ctx.r4.u32, taskIndex = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t place = frame.Address(0);
    Store8(question + 48, 0);
    // Nobody asks
    if (Load8(question + 36) == 0)
        return Load8(question + 48);
    // The task is in the level's own tag: 20 bytes for each objective, 204 for each task
    const uint32_t scenario = Load32(kScenario), objectives = Load32(scenario + 1824);
    const uint32_t task = Load32(objectives + uint32_t(int16_t(objective)) * 20 + 12) + uint32_t(int16_t(taskIndex)) * 204;
    // Characters in combat only use the areas that are meant for it
    bool combat = false;
    if (Load32(question + 76) != kNone)
        combat = Short(Actor(ctx, Load32(question + 76)) + 1448) == 3;

    // The squares of the distances
    struct Range
    {
        double nearest, farthest;
        bool found = false;
        void Add(double distance)
        {
            if (nearest > distance)
                nearest = distance;
            if (!(farthest > distance))
                farthest = distance;
            found = true;
        }
    };
    Range all{Real(kLargest), Real(kZero)}, important = all;
    const int32_t areas = int32_t(Load32(task + 180));
    const uint32_t list = Load32(task + 184);
    // Go through the areas of the task
    for (int32_t i = 0; i < areas; i = int16_t(i + 1))
    {
        const uint32_t reference = list + uint32_t(i) * 10;  // {what kind, +2 flags, .., +6 which zone of the map, +8 which area there}
        if (combat && (Load16(reference + 2) & 1) == 0)
            continue;
        const uint32_t kind = Load16(reference), zoneIndex = Load16(reference + 6);
        const int32_t areaIndex = Short(reference + 8);
        if (kind == kNotUsed || zoneIndex == 0xFFFF || areaIndex == -1)
            continue;
        // Look the area up: which places of the zone belong to it?
        const uint32_t zone = Load32(scenario + 924) + zoneIndex * 64, area = Load32(zone + 56) + uint32_t(areaIndex) * 108;
        const int32_t first = Short(area + 56), end = first + Short(area + 58);
        for (int32_t p = first; p < end; p = int16_t(p + 1))
        {
            if (p < 0 || p >= int32_t(Load32(zone + 40)))
                continue;
            // Where is the place? Only x and y count, up and down doesn't
            Call(ctx, base, ai_point_get_world_position, Load32(zone + 44) + uint32_t(p) * 40, place);
            const double x = Single(Real(question + 24) - Real(place)), y = Single(Real(question + 28) - Real(place + 4));
            const double distance = Single(x * x + Single(y * y));
            all.Add(distance);
            if (kind == kImportant)
                important.Add(distance);
        }
    }
    // None at all
    if (!all.found)
        return Load8(question + 48);
    // The distances themselves, from their squares
    StoreFloat(question + 40, Single(std::sqrt(all.nearest)));
    StoreFloat(question + 44, Single(std::sqrt(all.farthest)));
    Store8(question + 48, 1);
    if (!(important.found))
        return 1;
    StoreFloat(question + 52, Single(std::sqrt(important.nearest)));
    StoreFloat(question + 56, Single(std::sqrt(important.farthest)));
    Store8(question + 60, 1);
    return 1;
})

// Remembers how an object moved since the last tick, so that pictures between two ticks can be calculated.
//   In:  r3 object; r4 its number in the list of those that are shown between ticks (304 bytes each)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8232EFC8, object_note_movement, {
    constexpr uint32_t kMovementSize = 304;
    const uint32_t object = ctx.r3.u32, index = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // {.., +36 middle before, +48 middle, +60 speed before, +72 speed, +84 turning before, +96 turning, +108 matrix before, +160 matrix,
    // +212 the movement as a matrix, +264 there are two ticks, +265 there is one}
    const uint32_t entry = TlsSlot(ctx, tls::kEarlyMovers) + index * kMovementSize;
    const uint32_t part = frame.Address(0), region = frame.Address(4), inverse = frame.Address(16);
    bool known = false;
    if (const uint32_t handle = Load32(Data(ctx, object) + 160); handle != kNone)
    {
        const uint32_t body = Body(handle);
        known = True(Call(ctx, base, object_find_havok_component_region, object, region, part));
        if (known)
        {
            // What was new in the last tick is old now
            if (Load8(entry + 265) != 0)
            {
                Call(ctx, base, memory_copy, entry + 108, entry + 160, 52u);
                Store8(entry + 264, 1);
                Copy(entry + 60, entry + 72, 12);
                Copy(entry + 84, entry + 96, 12);
                Copy(entry + 36, entry + 48, 12);
            }
            const uint32_t which = Load32(part);
            Call(ctx, base, body_part_get_place, body, which, entry + 160);
            Call(ctx, base, physics_body_part_get_velocity, body, which, entry + 72);
            Call(ctx, base, physics_body_part_get_angular_velocity, body, which, entry + 96);
            Call(ctx, base, body_get_center, body, which, entry + 48);
            Store8(entry + 265, 1);
        }
    }
    if (!known)
    {
        Store8(entry + 265, 0);
        Store8(entry + 264, 0);
        return ctx.r3.u32;
    }
    if (Load8(entry + 265) == 0 || Load8(entry + 264) == 0)
        return ctx.r3.u32;

    // The movement: back by the old matrix, and forward by the new one
    Call(ctx, base, matrix4x3_inverse, entry + 108, inverse);
    Call(ctx, base, matrix4x3_multiply, entry + 160, inverse, entry + 212);
    // Small errors would make it bend things. So its three directions get exactly square to each other again
    const uint32_t forward = entry + 216, left = entry + 228, up = entry + 240;
    for (const uint32_t direction : {forward, left, up})
        Call(ctx, base, vector3d_normalize, direction);
    {
        // Take away what `up` has of `forward`
        const double x = Real(forward), y = Real(forward + 4), z = Real(forward + 8);
        const double upX = Real(up), upY = Real(up + 4), upZ = Real(up + 8);
        const double shared = Single(upX * x + Single(upZ * z + Single(upY * y)));
        StoreFloat(up, Single(upX - Single(shared * x)));
        StoreFloat(up + 4, Single(upY - Single(y * shared)));
        StoreFloat(up + 8, Single(upZ - Single(z * shared)));
        Call(ctx, base, vector3d_normalize, up);
    }
    // `left` is what stands on both
    const double x = Real(forward), y = Real(forward + 4), z = Real(forward + 8);
    const double upX = Real(up), upY = Real(up + 4), upZ = Real(up + 8);
    StoreFloat(left + 8, Single(upX * y - Single(x * upY)));
    StoreFloat(left, Single(z * upY - Single(upZ * y)));
    StoreFloat(left + 4, Single(upZ * x - Single(z * upX)));
    Call(ctx, base, vector3d_normalize, left);
    return ctx.r3.u32;
})

// Lets a unit take a weapon into its hands again that it had put away, and begins the animation for it.
//   In:  r3 character; r4 the wish {.., +4 task, +8 action, +12 1 = slowly, +13 1 = at once, without animation}
//   Out: r3 = 0 not possible, 1 it has done it already, 2 the animation has begun
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(823964B8, motor_task_weapon_draw_begin, {
    constexpr uint32_t kSpeed = 0x8202AEE0, kDrawFast = 974;
    constexpr uint32_t kFirstUse = 139, kSecondUse = 138;  // what the thing must be good for: tried in this order
    const uint32_t unit = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // What a character carries: +608 four things. +602 and +603 say which of them are in its hands
    const auto Carried = [](uint32_t data, int32_t slot) { return Load32(data + 608 + uint32_t(slot) * 4); };
    const uint32_t data = Data(ctx, unit);
    if (const int32_t slot = Byte(data + 602); slot != -1 && Carried(data, slot) != kNone)
        return 1;
    const bool atOnce = Load8(wish + 13) != 0;
    if (!atOnce && !True(Call(ctx, base, motor_action_may_begin, unit, Load32(wish + 8), 15u)))
        return 0;

    // Has it something to use?
    uint32_t use = kFirstUse;
    uint32_t found = Call(ctx, base, unit_choose_next_weapon, unit, use, kNone, 0u);
    if (int16_t(found) == -1)
    {
        use = kSecondUse;
        found = Call(ctx, base, unit_choose_next_weapon, unit, use, kNone, 0u);
        if (int16_t(found) == -1)
            return 1;
    }
    const int32_t slot = int16_t(found);
    Store8(data + 606, found);
    const uint32_t current = Data(ctx, unit);
    if (Byte(current + 602) == slot || Byte(current + 603) == slot)
        return 1;
    const uint32_t thing = Carried(current, slot);
    if (thing == kNone)
        return 1;
    // Each thing says with two names which set of animations belongs to it
    const uint32_t tag = TagData(Load32(Data(ctx, thing))), nameA = Load32(tag + 1020), nameB = Load32(tag + 1024);
    if (!True(Call(ctx, base, object_has_mode_animation, unit, use, nameA, nameB)))
        return 1;
    const uint32_t animation = kDrawFast + (Load8(wish + 12) == 0 ? 1 : 0);
    Call(ctx, base, unit_change_seat_animation, unit, nameA, nameB, 1u);
    if (Load8(wish + 13) == 0)
    {
        Store8(frame.Address(7), 1);
        ctx.f1.f64 = Real(kSpeed);
        if (Call(ctx, base, unit_begin_action, unit, Load32(wish + 4), Load32(wish + 8), animation, use, 2u, 12u) != 0)
            return 2;
    }
    // That animation isn't there: another one for the same
    if (Load8(wish + 13) == 0)
    {
        Store8(frame.Address(7), 0);
        ctx.f1.f64 = Real(kZero);
        if (!True(Call(ctx, base, unit_request_animation, unit, use, nameA, nameB, 12u, 0u, 2u, 29u)))
            return 1;
    }
    Call(ctx, base, motor_task_weapon_draw_key, unit);
    return 1;
})

// Clears a rectangle of the picture. The graphics chip can clear whole blocks much faster (40 by 8 points, or more points if each has
// several samples). So the middle is cleared that way, and only the edges point by point.
//   In:  r3 device; r4 left, r5 top, r6 right, r7 bottom; r8 what to clear; r10 how the memory is laid out {bits 0-13 how wide, 16-17
//        how many samples, 18-31 how high}; f1 the depth; on the stack: the color, and two more numbers for the edges and the middle
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216A428, device_clear_rectangle, {
    constexpr uint32_t kFastClear = 0x82722610;  // 0 switches the fast way off
    const uint32_t device = ctx.r3.u32, x0 = ctx.r4.u32, y0 = ctx.r5.u32, x1 = ctx.r6.u32, y1 = ctx.r7.u32;
    const uint32_t what = ctx.r8.u32, layout = ctx.r10.u32, given = ctx.r1.u32;
    const double depth = ctx.f1.f64;
    GuestFrame frame(ctx, base, 208);
    // How many times two to divide by for points with several samples
    const uint32_t samples = layout >> 16 & 3, halfX = samples < 2 ? 1 : 0, halfY = samples == 0 ? 1 : 0;
    const uint32_t blockX = 40u << halfX, blockY = 8u << halfY;
    // The whole blocks inside
    const uint32_t left = (blockX + x0 - 1) / blockX * blockX, right = x1 / blockX * blockX;
    const uint32_t top = (blockY + y0 - 1) / blockY * blockY, bottom = y1 / blockY * blockY;
    const auto Put = [](uint32_t to, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
        Store32(to, a);
        Store32(to + 4, b);
        Store32(to + 8, c);
        Store32(to + 12, d);
    };
    const auto Clear = [&](uint32_t count, uint32_t rectangles, uint32_t how, uint32_t firstAt, uint32_t secondAt) {
        const uint32_t color = Load32(given + 84);
        Store32(frame.Address(4), Load32(given + secondAt));
        ctx.f1.f64 = depth;
        return Call(ctx, base, device_draw_rectangles, device, count, rectangles, what, 0u, how, color, Load32(given + firstAt));
    };
    const uint32_t middle = frame.Address(16), edges = frame.Address(32);
    if (int32_t(left) >= int32_t(right) || int32_t(top) >= int32_t(bottom) || Load32(kFastClear) == 0)
    {
        Put(middle, x0, y0, x1, y1);
        return Clear(1, middle, layout, 92, 108);
    }
    // What is left over at the four sides
    uint32_t count = 0;
    if (int32_t(left) > int32_t(x0))
        Put(edges + count++ * 16, x0, y0, left, y1);
    if (int32_t(right) < int32_t(x1))
        Put(edges + count++ * 16, right, y0, x1, y1);
    if (int32_t(top) > int32_t(y0))
        Put(edges + count++ * 16, left, y0, right, top);
    if (int32_t(bottom) < int32_t(y1))
        Put(edges + count++ * 16, left, bottom, right, y1);
    if (count != 0)
        Clear(count, edges, layout, 92, 108);
    // For the middle, the memory is treated as if each point had four samples. Then the picture has fewer points
    const uint32_t wide = ShiftRight(layout & 0x3FFF, halfX), high = ShiftRight(layout >> 18, halfX);
    Put(middle, uint32_t(int32_t(left) >> halfX), uint32_t(int32_t(top) >> halfY), uint32_t(int32_t(right) >> halfX),
        uint32_t(int32_t(bottom) >> halfY));
    return Clear(1, middle, (high & 0x3FFF) << 18 | 0x20000 | (layout & 0xC000) | wide, 100, 116);
})

// Draws one picture into another with a shader, over its whole size. Most effects of the whole screen are made of such steps.
//   In:  r3 shader; r4 the picture to read; r5 the one to draw into; r6 how it is made smooth; r7 what is outside of the picture;
//        f1 to f4 a number of the shader with four parts; on the stack: which part of the picture (0 = all)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82185D90, screen_step_draw, {
    constexpr uint32_t kPictures = 0x82832A88, kPictureSize = 80;
    constexpr uint32_t kOneDouble = 0x82000C88;  // 1.0 as a double
    constexpr uint64_t kFirstNumbers = uint64_t(1) << 63;
    const uint32_t shader = ctx.r3.u32, from = ctx.r4.u32, to = ctx.r5.u32, filter = ctx.r6.u32, outside = ctx.r7.u32;
    const double numbers[] = {ctx.f1.f64, ctx.f2.f64, ctx.f3.f64, ctx.f4.f64};
    const uint32_t part = Load32(ctx.r1.u32 + 92);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // The picture to read
    Call(ctx, base, texture_choose_surface, 0u, from);
    Call(ctx, base, device_set_texture_clamp, 0u, outside, outside, outside);
    if (Load32(kFilters) != filter)
    {
        Store32(kFilters, filter);
        if (filter <= 7)
            Call(ctx, base, texture_set_filter_mode, Load32(kDevice), 0u, filter, filter);
    }
    // The one to draw into, and no second one
    Call(ctx, base, render_target_choose, 0u, to);
    Call(ctx, base, render_target_choose, 1u, surfaces::kNone);
    if (!True(Call(ctx, base, device_choose_own_shader, shader, vertex_types::kScreen, 0u, entry_points::kDefault)))
        return ctx.r3.u32;

    // {.., +68 width, +72 height}
    const auto Surface = [&](uint32_t which) { return Call(ctx, base, drawing_table_find_entry, kPictures + which * kPictureSize, which); };
    const auto PartOfOne = [](uint32_t points) { return Single(ppc::LoadDouble(kOneDouble) / double(int32_t(points))); };
    // The shader wants to know how large one point is, and the four numbers
    const double pointX = PartOfOne(Load32(Surface(from) + 68)), pointY = PartOfOne(Load32(Surface(from) + 72));
    uint32_t device = Load32(kDevice);
    StoreFloat(device + 6032, pointX);
    StoreFloat(device + 6036, pointY);
    StoreFloat(device + 6040, Real(kZero));
    StoreFloat(device + 6044, Real(kZero));
    NoteChange(device + 8, kFirstNumbers);
    device = Load32(kDevice);
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat(device + 6048 + i * 4, numbers[i]);
    NoteChange(device + 8, kFirstNumbers);

    const uint32_t height = Load32(Surface(to) + 72), width = Load32(Surface(to) + 68);
    if (part == 0)
        Call(ctx, base, device_draw_whole_picture, width, height);
    else
        Call(ctx, base, picture_draw_part_on_all, width, height, part);
    // Nothing to read from any more
    const uint32_t nothing = frame.Address(0);
    Store32(nothing, kNone);
    return Call(ctx, base, device_choose_texture, 0u, nothing);
})

// A camera that follows something from a distance: keeps it out of walls, and moves it.
//   In:  r3 which player's camera; r4 the place to look at; f1 how long
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82202FA8, following_camera_update, {
    constexpr uint32_t kCameraSize = 968;
    constexpr uint32_t kCornerSize = 0x82035544, kSizeFactor = 0x8202215C;
    const uint32_t which = ctx.r3.u32, target = ctx.r4.u32;
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    // {.., +4 its definition, +8 flags, .., +256 and +260 objects that don't stand in its way, +264 in use, +268 where it is, ..}
    const uint32_t camera = TlsSlot(ctx, tls::kObservers) + which * kCameraSize + 4;
    if (Load8(camera + 264) == 0 || (Load32(camera + 8) & 0x10) != 0)
        return ctx.r3.u32;
    ctx.f1.f64 = Real(camera + 332);
    ctx.f2.f64 = Real(camera + 372);
    Call(ctx, base, frustum_corner_distance);
    const double corner = ctx.f1.f64;  // how far the corners of its picture are away
    // The definition can bring a direction in which to give way
    const uint32_t definition = Load32(camera + 4);
    const uint32_t giveWay = (Load32(definition) & 0x400) != 0 ? definition + 136 : 0;

    const uint32_t distance = frame.Address(32), place = frame.Address(40), direction = frame.Address(56);
    Copy(place, target, 12);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(place + i) - Real(camera + 268 + i)));
    Call(ctx, base, vector3d_normalize, direction);
    const double far = ctx.f1.f64;
    StoreFloat(distance, far);

    // What doesn't count as in the way
    uint32_t firstFree = kNone, secondFree = kNone;
    const uint32_t flags = Load32(definition);
    if ((flags & 0x40) != 0)
    {
        firstFree = Load32(camera + 256);
        secondFree = Load32(camera + 260);
    }
    if ((flags & 0x20) != 0)
    {
        Store32(camera + 256, kNone);
        Store32(camera + 260, kNone);
        if (int32_t(Load32(definition + 160)) > 0)
            Store32(camera + 256, firstFree = Load32(definition + 152));
        if (int32_t(Load32(definition + 160)) > 1)
            Store32(camera + 260, secondFree = Load32(definition + 156));
    }

    // If a certain ball is in the line of sight, everything stays as it is
    if ((Load32(camera + 8) & 0x2000) != 0)
    {
        const uint32_t now = Load32(camera + 4), way = frame.Address(88), start = frame.Address(72);
        const double back = ppc::Neg(far), length = Real(now + 176);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(start + i, Single(back * Real(direction + i) + Real(place + i)));
        StoreFloat(way + 8, length);
        StoreFloat(way, Single(length * Real(kZero)));
        StoreFloat(way + 4, Single(length * Real(kZero)));
        ctx.f1.f64 = Single(Real(now + 180) * Real(kSizeFactor));
        if (True(Call(ctx, base, ray_intersects_sphere, now + 164, way, start)))
            return ctx.r3.u32;
    }
    // Before a wall, nearer to it if there is something behind, and at last to where it should be
    if ((Load32(Load32(camera + 4)) & 0x400) != 0)
        Call(ctx, base, camera_keep_before_wall, which, place, firstFree, secondFree, giveWay);
    Store32(frame.Address(4), distance);
    ctx.f1.f64 = corner;
    ctx.f2.f64 = Real(kCornerSize);
    ctx.f3.f64 = seconds;
    Call(ctx, base, observer_find_distance, which, place, direction, camera + 320, giveWay, distance, firstFree, secondFree);
    ctx.f1.f64 = Real(distance);
    Call(ctx, base, observer_set_place, which, place, 0u, direction);
    return ctx.r3.u32;
})

// Draws one decal: a flat picture on a surface, such as a bullet hole, blood or a burnt spot.
//   In:  r3 the decal {.., +4 which part of its definition, +8 its decal system, .., +24 and +26 where its corners are in the
//        memory, +28 flags, .., +68 the corners if there are only four}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82230668, decal_draw, {
    constexpr uint32_t kSystemSize = 80, kKindSize = 116;
    constexpr uint32_t kNow = 0x828C29D0;         // the decal that is drawn now, for functions that the material calls
    constexpr uint32_t kDepthMode = 0x8281DAB4;   // what the device was told last
    constexpr uint32_t kTo255 = 0x82000A2C;
    const uint32_t decal = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t system = TlsElement(ctx, tls::kDecalSystems, Load32(decal + 8), kSystemSize), tag = Load32(system + 4);
    const uint32_t kind = Load32(TagData(tag) + 24) + Load32(decal + 4) * kKindSize;  // {.., +4 flags, +8 the material, .., +104 pass}
    const uint32_t pass = Load32(kind + 104), number = frame.Address(4);
    Store32(number, 1);
    Call(ctx, base, D3D_SetShaderConstantB, Load32(kDevice), 2u, number, 1u);
    // The material
    const uint32_t kindFlags = Load32(kind + 4);
    Store32(kNow, decal);
    if (!True(Call(ctx, base, material_choose, Load32(system + 4), kind + 8, (~(kindFlags >> 1) & 1) << 2, 0u, 0u, 0u)))
        return ctx.r3.u32;
    Store32(kNow, 0);

    // Pass 0 is before the light: the decal changes the color and direction of the surface below. How is it mixed with that?
    if (pass == 0)
    {
        if ((Load32(kind + 4) & 1) == 0)
            Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 7u);
        else
        {
            // By a fixed share that the kind says
            Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
            if (Load32(kDepthMode) != 4)
            {
                Store32(kDepthMode, 4);
                Call(ctx, base, device_set_separate_alpha_blend, Load32(kDevice), 1u);
                Call(ctx, base, device_set_alpha_mixing, Load32(kDevice), 0u);
                Call(ctx, base, device_set_new_alpha_factor, Load32(kDevice), 14u);
                Call(ctx, base, device_set_old_alpha_factor, Load32(kDevice), 7u);
            }
            const uint32_t share = ToWhole(Single(Real(kind + 108) * Real(kTo255)));
            Store32(frame.Address(0), share);
            Call(ctx, base, device_set_blend_color, Load32(kDevice), share << 24);
        }
        if ((Load32(kind + 4) >> 1 & 1) != 0)
            Call(ctx, base, device_set_blend_control, Load32(kDevice), 1u, 0x10706u);
    }

    // How visible: less when it is far away, or near its end
    Call(ctx, base, distance_fade_get, system);
    const double byDistance = ctx.f1.f64;
    Call(ctx, base, fade_part_get, decal);
    const uint32_t visible = frame.Address(8);
    StoreFloat(visible, Single(byDistance * ctx.f1.f64));
    Call(ctx, base, shader_set_constants, 32u, 1u, visible);
    Call(ctx, base, vertex_shader_set_rows, 228u, 1u, decal + 52);
    if ((Load32(decal + 28) >> 1 & 1) != 0)
        return Call(ctx, base, device_draw_corners_now, Load32(kDevice), 6u, 4u, decal + 68, 32u);
    // Many: they are in a list that the graphics chip reads by itself
    Call(ctx, base, vertex_buffer_use, Call(ctx, base, particle_vertex_buffer_get, decal) + 8);
    const uint32_t count = Load16(decal + 26), states = Call(ctx, base, particle_state_offset_get, decal);
    const uint32_t vertices = Call(ctx, base, particle_vertex_offset_get, decal);
    const uint32_t list = Call(ctx, base, particle_state_buffer_get, decal);
    return Call(ctx, base, draw_listed_corners, list + 8, vertices, 0u, states, count);
})

// Calculates the ball around an object that contains it completely, or makes a known ball larger so that it contains this one, too. Then
// the same for everything that is attached to the object.
//   In:  r3 object; r4 the ball's middle, r5 its radius (0 = start with the object's own ball, and keep it in its data)
//   Out: r3 = NONE, the end of the list of what is attached
// (name unconfirmed)
H3_REPLACE_INT(8231E8C0, object_include_in_sphere, {
    const uint32_t object = ctx.r3.u32;
    uint32_t place = ctx.r4.u32, radius = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t ownRadius = frame.Address(0), own = frame.Address(8);
    const uint32_t data = Data(ctx, object), tag = TagData(Load32(data));
    const bool ownThread = TlsSlot(ctx, tls::kThreadIndex) == 1 && True(Call(ctx, base, game_state_heap_mapped_unlocked, 3u));
    double size = 0;
    // The physics may know it exactly: for objects that change their shape (type 10)
    if (ownThread && Load32(data + 160) != kNone && (ShiftBit(uint32_t(Byte(data + 154))) & 0x400) != 0 &&
        (Load32(data + 172) >> 7 & 1) != 0 && True(Call(ctx, base, object_bodies_get_ball, Body(Load32(data + 160)), own, ownRadius)))
        size = Real(ownRadius);
    else
    {
        // Else the ball that its kind has, at the object's place and as large as the object is
        const uint32_t now = Data(ctx, object);
        Call(ctx, base, matrix4x3_transform_point, now + uint32_t(Short(now + 316)), tag + 8, own);
        size = Single(Real(data + 144) * Real(tag + 4));
        if (Load8(data + 154) == 9)
        {
            // Things of type 9 can have another width or height than their kind. The larger one counts
            size = Real(kZero);
            if (object != kNone && Load32(now) != kNone)
            {
                const uint32_t kind = TagData(Load32(now));
                const double width = Real(now + 360) > size ? Real(now + 360) : Real(kind + 248);
                const double height = Real(now + 364) > size ? Real(now + 364) : Real(kind + 252);
                size = Single(Real(now + 144) * (width > height ? width : height));
            }
        }
    }
    if (place == 0)
    {
        place = data + 32;
        radius = data + 44;
        Copy(place, own, 12);
        StoreFloat(radius, size);
    }
    else
    {
        // Large enough to reach the far side of this one
        const double x = Single(Real(own) - Real(place)), y = Single(Real(own + 4) - Real(place + 4));
        const double z = Single(Real(own + 8) - Real(place + 8));
        const double away = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
        const double needed = Single(away + size);
        StoreFloat(radius, Real(radius) > needed ? Real(radius) : needed);
    }
    for (uint32_t child = Load32(data + 12); child != kNone;)
    {
        const uint32_t childData = Data(ctx, child);
        Call(ctx, base, object_include_in_sphere, child, place, radius);
        child = Load32(childData + 8);
    }
    return kNone;
})

// Gives an object or a vehicle to the AI: makes a new AI character for it, and puts that into a squad and a team.
//   In:  r3 object, or NONE; r4 vehicle, if there is no object; r5 which kind of character; r6 squad, or NONE; r7 1 = without being
//        alert
//   Out: r3 = the new character, or NONE
// (name unconfirmed)
H3_REPLACE_INT(824FE198, actor_create_for_object, {
    constexpr uint32_t kUsualTeams = 0x82024268;  // the team for each type of character
    constexpr uint32_t kSwarms = 1020, kSwarmCount = 8;
    const uint32_t object = ctx.r3.u32, vehicle = ctx.r4.u32, character = ctx.r5.u32, passive = ctx.r7.u32;
    uint32_t squad = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t squadData = squad != kNone ? TlsElement(ctx, tls::kSquads, squad, kSquadSize) : 0;
    if ((object == kNone && vehicle == kNone) || character == kNone)
        return kNone;
    const uint32_t handle = Call(ctx, base, actor_new, character);
    if (handle == kNone)
        return kNone;
    const uint32_t actor = Actor(ctx, handle);
    if (object == kNone)
        Call(ctx, base, actor_claim_vehicle, handle, vehicle);
    else
        Call(ctx, base, actor_take_body, handle, object);
    // Its squad
    if (squad == kNone)
        Call(ctx, base, actor_switch_on, handle);
    else
    {
        // Only the index is given: add the rest of the handle
        if ((squad & 0xFFFF0000) == 0)
            squad |= uint32_t(Load16(squadData)) << 16;
        Call(ctx, base, squad_add_actor, handle, uint32_t(int16_t(squad)), 0u);
    }
    const uint32_t data = object != kNone ? Data(ctx, object) : 0;

    // Its team: what the map says for the squad, or the object's own, or the usual one for such a character
    uint32_t team = 0;
    if (squad != kNone)
    {
        if (const uint32_t placed = Load32(Load32(kScenario) + 912) + (squad & 0xFFFF) * 64; placed != 0)
            team = Load16(placed + 36);
    }
    if (team == 0)
    {
        const uint32_t own = data != 0 ? Load32(data + 376) : kNone;
        team = own != kNone && own != 0 ? uint32_t(int16_t(own)) : Load16(kUsualTeams + uint32_t(Short(actor + 4)) * 2);
    }
    Call(ctx, base, actor_set_team, handle, team);
    // The first one decides for the squad
    if (squadData != 0 && Load8(squadData + 122) == 0 && Load16(actor + 32) != 0)
        Store8(squadData + 122, Load16(actor + 32));
    Store16(actor + 768, True(passive) ? 0 : 3);
    Call(ctx, base, actor_notice_own_body, handle);

    // Something is wrong with it: take it away again, unless the AI needs that object for something else
    if (Load8(actor + 880) != 255)
        return handle;
    const uint32_t ai = TlsSlot(ctx, tls::kAiGlobals);
    bool needed = false;
    for (uint32_t i = 0; i < kSwarmCount && !needed; ++i)
        needed = Load32(ai + kSwarms + i * 16) == object;
    if (needed)
        return handle;
    if (Load32(actor + 24) != kNone)
        Call(ctx, base, actor_release_swarm, handle);
    Call(ctx, base, actor_delete, handle, 0u);
    return kNone;
})

// The graphics chip has written results of a calculation (moved particles, for example) into the memory. Ends that, and makes sure that
// what comes next reads the new values.
//   In:  r3 device; r4 which place for such results; r5 the memory {+0 kind and flags, .., +24 or +32, +48 where, ..}; r6 how to wait
//        {1 not at all yet, 2 only until it is in order, else until all is done}
//   Out: r3 = where the next command goes
// (name unconfirmed)
H3_REPLACE_INT(8214DAB8, device_end_writing_memory, {
    constexpr uint32_t kSetPlace = 8198;                           // the chip's own number for the first such place
    constexpr uint32_t kEvent = 0xC0004600, kFlush = 6;            // a command, and what it does
    constexpr uint32_t kSetWait = 1480, kUntilWritten = 0x20000;
    const uint32_t device = ctx.r3.u32, which = ctx.r4.u32, memory = ctx.r5.u32, how = ctx.r6.u32;
    GuestFrame frame(ctx, base, 128);
    // Writes two words behind the last command
    const auto Send = [&](uint32_t a, uint32_t b) {
        const uint32_t place = CommandPlace(ctx, base, device);
        Store32(place + 4, a);
        Store32(place + 8, b);
        return place + 8;
    };
    Store32(device + (which + 2598) * 4, 0);
    uint32_t place = Send(which + kSetPlace, 0);
    const uint32_t current = Load32(device + 10908);
    Store32(device + 48, place);

    // Note until when the memory is in use
    if (current == 0)
    {
        if ((Load32(device + 10912) & Load32(memory)) != 0)
        {
            uint32_t note = Load32(device + 13508);
            if (note >= Load32(device + 13512))
                note = Call(ctx, base, sub_825AA870, device);
            // The highest bit is whatever was on the stack, as in the original
            const uint32_t words = frame.Address(64);
            Store32(words + 4, kNone);
            Store32(words, (Load32(words) & 0x80000000) | 0x40000000 | memory >> 2);
            Copy(note, words, 8);
            Store32(device + 13508, note + 8);
        }
    }
    else
    {
        Store32(memory + 8, current);
        Store32(memory + 12, current);
    }

    // What the chip has kept of that memory from before is old now
    const uint32_t kind = Load32(memory) & 15;
    if (kind == 1)
    {
        // A list
        Call(ctx, base, device_forget_memory, device, ChipPlace(Load32(memory + 24) & 0xFFFFFFFC), Load32(memory + 28) & 0x03FFFFFC);
    }
    else if (kind == 3)
    {
        // A picture, and its smaller versions
        const uint32_t full = Load32(memory + 32) & 0xFFFFF000, smaller = Load32(memory + 48) & 0xFFFFF000;
        const uint32_t size = frame.Address(32);
        Store32(frame.Address(12), frame.Address(40));
        Store32(frame.Address(4), frame.Address(44));
        Store32(frame.Address(20), frame.Address(36));
        Call(ctx, base, texture_locate_image, memory, 0u, 0u, frame.Address(64), frame.Address(56), size, frame.Address(52),
            frame.Address(48));
        Call(ctx, base, device_forget_memory, device, ChipPlace(full), Load32(size));
        if (smaller != 0)
            Call(ctx, base, device_forget_memory, device, ChipPlace(smaller), Load32(size));
    }

    Store32(device + 13488, Load32(device + 13488) - 1);
    place = Send(kEvent, kFlush);
    const uint32_t left = Load32(device + 13488);  // how many such places are still being written
    Store32(device + 48, place);
    if (left == 0 && how != 1)
    {
        Store32(device + 48, Send(kSetWait, kUntilWritten));
        if (how != 2)
            Call(ctx, base, sub_825A79B8, device);
    }
    else
        Call(ctx, base, sub_825A7860, device);
    place = CommandPlace(ctx, base, device);
    const uint32_t after = Load32(device + 13488);
    Store32(device + 48, place);
    Store32(device + 13492, after == 0 && how == 1 ? 1 : 0);
    return place;
})

namespace
{
    // Particles and the points of contrails live in the graphics chip's own memory, where the chip itself moves them. But the game
    // makes the new ones: it collects them in a list, and once per picture the chip copies that list to the right places in its
    // memory. There are two lists, which change places each time: the game fills one while the chip still reads the other
    struct NewOnChip
    {
        uint32_t state;                 // two entries, one for each list
        uint32_t entrySize, count;      // how large an entry is, and where in it is how many new ones it has
        uint32_t next, before;          // where in the state are the addresses of the entry to fill and the one to send
        uint32_t firstList, secondList; // where in an entry are its two lists
        uint32_t shaders, texture, numbers, waits;
    };

    uint32_t SendNewToChip(PPCContext& ctx, uint8_t* base, const NewOnChip& kind)
    {
        constexpr uint32_t kThreads = 0x828C46C0, kThreadMode = 0x8273A25C, kWaitFor = 0x82737664, kBlack = 0x827BF860;
        const uint32_t nextAt = kind.state + kind.next, beforeAt = kind.state + kind.before;
        if (int32_t(Load32(Load32(nextAt) + kind.count)) <= 0)
            return ctx.r3.u32;  // nothing new
        GuestFrame frame(ctx, base, 48);
        // Let the chip use most of its power for this
        if (Load32(kThreadMode) != 4)
        {
            Store32(kThreads, 112);
            Store32(kThreads + 4, 16);
            Call(ctx, base, device_set_shader_threads, Load32(kDevice), 0u, 112u, 16u);
            Store32(kThreadMode, 4);
        }
        // Nothing is drawn: only the memory is written
        Call(ctx, base, render_target_choose, 0u, surfaces::kNone);
        Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 0u);
        Call(ctx, base, render_target_choose, 1u, surfaces::kNone);
        Call(ctx, base, render_target_choose, 2u, surfaces::kNone);
        const uint32_t device = Load32(kDevice);
        CopyReals(device + 2432, Load32(kBlack), 4);
        NoteChange(device, uint64_t(1) << 55);

        // Send the list that was filled last. The game fills the other one now, which begins empty
        const int32_t index = int32_t(Load32(nextAt) - kind.state) / int32_t(kind.entrySize);
        Store32(beforeAt, kind.state + uint32_t(index) * kind.entrySize);
        const uint32_t next = kind.state + uint32_t((index + 1) % 2) * kind.entrySize;
        Store32(nextAt, next);
        Store32(next + kind.count, 0);
        Call(ctx, base, vertex_buffer_use, Load32(beforeAt) + kind.firstList);
        Call(ctx, base, vertex_buffer_use, Load32(beforeAt) + kind.secondList);

        // The two shaders and what they need
        const uint32_t shaders = kind.shaders;
        Call(ctx, base, shader_constants_clear_dirty, shaders + 8);
        Call(ctx, base, device_choose_vertex_shader, TagData(Load32(Load32(shaders + 4) + 12)), Load32(shaders + 36), 0u,
            entry_points::kDefault);
        Call(ctx, base, shader_constants_clear_dirty, shaders + 48);
        Call(ctx, base, device_choose_pixel_shader, TagData(Load32(Load32(shaders + 44) + 12)), entry_points::kDefault);
        Call(ctx, base, device_wait_and_set_texture, Load32(kDevice), 0u, Load32(kind.texture + 4), 0u);
        Call(ctx, base, shader_set_numbers, shaders + 8, Load32(shaders + 12), kind.numbers);
        // One point for each new particle: its shader writes it to its place in the memory
        Call(ctx, base, draw_shapes, 0u, 0u, Load32(Load32(beforeAt) + kind.count));

        // And back to normal
        Call(ctx, base, device_end_writing_memory, Load32(kDevice), 0u, Load32(kind.texture + 4), 0u);
        Call(ctx, base, vertex_buffer_stop_using, Load32(beforeAt) + kind.firstList);
        Call(ctx, base, vertex_buffer_stop_using, Load32(beforeAt) + kind.secondList);
        Call(ctx, base, shader_constants_set_dirty, shaders + 8);
        Call(ctx, base, shader_constants_set_dirty, shaders + 48);
        // Wait for the results: right now, or later when they are needed
        if (Load8(kind.waits) != 0)
            return Call(ctx, base, D3DDevice_BlockUntilIdle, Load32(kDevice));
        const uint32_t ticket = Call(ctx, base, device_begin_command_list, Load32(kDevice));
        Store32(kWaitFor, ticket);
        return ticket;
    }
}

// Gives the new points of all contrails (the bands that fast things leave behind) to the graphics chip. contrail_add_profile
// collects them, and contrails_update_on_chip moves them from then on.
//   Out: r3 is a leftover, which nobody uses
// (name after what it does)
H3_REPLACE_INT(8214DED0, contrails_send_new_to_chip, {
    return SendNewToChip(ctx, base,
                      {0x8313DC80, 848, 840, 1700, 1696, 720, 780, 0x827BE9B8, 0x827BE978, 0x8313E360, 0x828C4842});
})

// The same for new particles (sparks, smoke), which have larger entries. particles_update_on_chip moves them from then on.
//   Out: r3 is a leftover, which nobody uses
// (name after what it does)
H3_REPLACE_INT(8214FFA8, particles_send_new_to_chip, {
    return SendNewToChip(ctx, base,
                      {0x8313D0C0, 1072, 1064, 2148, 2144, 944, 1004, 0x827BE7D0, 0x827BE794, 0x8313D960, 0x828C4841});
})

// Tells the graphics chip which part of the picture to draw into, but not beyond the edges of what it draws into.
//   In:  r3 device; f1 left, f2 top, f3 width, f4 height; f5, f6 the smallest and largest depth
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82151F10, device_set_view_area_inside, {
    constexpr uint32_t kOneHalf = 0x82001918;  // 0.5
    const uint32_t device = ctx.r3.u32;
    const double left = ctx.f1.f64, top = ctx.f2.f64, width = ctx.f3.f64, height = ctx.f4.f64, nearest = ctx.f5.f64, farthest = ctx.f6.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // What is drawn into: a picture, or only the depth
    uint32_t surface = Load32(device + 12432);
    if (surface == 0)
        surface = Load32(device + 12448);
    if (surface == 0)
        return ctx.r3.u32;
    // When the picture is drawn in pieces, its whole size counts and not that of a piece. That is so if all five things that are
    // drawn into are still those from when that began
    const auto AllSame = [&] {
        for (uint32_t i = 0; i < 20; i += 4)
            if (const uint32_t now = Load32(device + 12432 + i); Load32(device + 12720 + i) != now && now != 0)
                return false;
        return true;
    };
    const uint32_t bits = Load8(device + 10940);
    const bool whole = (bits & 0x10) != 0 || ((bits & 0x20) != 0 && AllSame());
    // Where does it end to the right and below? The size of a picture is packed into one word
    const uint32_t packed = whole ? 0 : Load32(surface + 36);
    int32_t endX = whole ? int32_t(Load32(device + 13172)) : int32_t((packed >> 18) + 1);
    int32_t endY = whole ? int32_t(Load32(device + 13176)) : int32_t((packed >> 3 & 0x7FFF) + 1);
    const uint32_t x = ToWhole(left), y = ToWhole(top);
    // Cut off what is outside. If nothing is left, the area is empty
    endX = std::min(endX, int32_t(ToWhole(width) + x));
    endY = std::min(endY, int32_t(ToWhole(height) + y));
    int32_t w = int32_t(uint32_t(endX) - x), h = int32_t(uint32_t(endY) - y);
    if (w < 0 || h < 0)
        w = h = 0;
    const double realW = Float(w), realH = Float(h);
    // Remember it, so that the game can ask for it later
    StoreFloat(device + 12640, left);
    StoreFloat(device + 12644, top);
    StoreFloat(device + 12656, nearest);
    StoreFloat(device + 12660, farthest);
    Store32(device + 12664, 0);
    StoreFloat(device + 12648, realW);
    StoreFloat(device + 12652, realH);
    Call(ctx, base, device_set_scissor, device, device + 12668);

    // The chip wants half the size and the middle, and the depth as a start and a length
    const double halfW = Single(realW * Real(kOneHalf)), halfH = Single(realH * Real(kOneHalf));
    StoreFloat(device + 10524, nearest);
    StoreFloat(device + 10520, Single(farthest - nearest));
    StoreFloat(device + 10504, halfW);
    StoreFloat(device + 10508, Single(halfW + left));
    StoreFloat(device + 10512, ppc::Neg(halfH));
    StoreFloat(device + 10516, Single(halfH + top));
    // Mark these six numbers as new, so that they are sent with the next drawing
    NoteChange(device + 16, 0x07E00000);
    return ctx.r3.u32;
})

// Chooses for each region of a model (a leg, the head, a window, ...) which of its variants to show, for a certain state such as
// "damaged". If a region has several fitting ones, it is a matter of luck. A changed region can start an effect, too.
//   In:  r3 object; r4 its model's tag; r5 which set of variants, or NONE; r6 only this region, or -1; r7 the state wanted, or -1 = the
//        one each region has now; r8 1 = also if nothing would change; r9 a flag to switch, or -1; r10 for each region a bit: on or off;
//        on the stack: which variant each region shows now (a byte each), and the regions' states {its set of variants, +1 state,
//        +2 flags, .., +4 its effect}, 8 bytes each
//   Out: r3 = 1 if something was changed
// (name unconfirmed)
H3_REPLACE_INT(822635A8, object_choose_region_variants, {
    constexpr uint32_t kKindOfEffect = 3, kNoMarker = 574;
    const uint32_t object = ctx.r3.u32, model = ctx.r4.u32, set = ctx.r5.u32, only = ctx.r6.u32, wanted = ctx.r7.u32;
    const bool always = (ctx.r8.u32 & 0xFF) != 0;
    const uint32_t flag = ctx.r9.u32, flagOf = uint32_t(int16_t(ctx.r10.u32));
    const uint32_t shown = Load32(ctx.r1.u32 + 84), states = Load32(ctx.r1.u32 + 92);
    GuestFrame frame(ctx, base, 1184);
    const uint32_t countAt = frame.Address(0), effect = frame.Address(16), choices = frame.Address(128);
    const uint32_t tag = TagData(model);
    uint32_t changed = 0;
    // Each region for itself: which state should it have, and which flags?
    for (uint32_t region = 0; int32_t(region) < int32_t(Load32(tag + 160)); ++region)
    {
        const uint32_t entry = states + region * 8;
        const int32_t state = wanted != kNone ? int32_t(wanted) : Byte(entry + 1);
        uint32_t flags = Load8(entry + 2);
        if (flag != kNone)
            flags = (ShiftBit(region) & flagOf) != 0 ? flags | ShiftBit(flag) : flags & ~ShiftBit(flag);
        // A state never goes back (nothing repairs itself), and what isn't shown stays so
        if (state < Byte(entry + 1) && !always)
            continue;
        if (Load8(shown + region) == 255 && !always)
            continue;
        if (only != kNone && only != region)
            continue;
        // {.., +24 the regions, 24 bytes each: which variants there are, ..}, and +4 for each region which of those to use
        Store32(countAt, 0);
        const uint32_t sets = Load32(tag + 104);
        const int32_t use = model != kNone && set != kNone ? Byte(sets + set * 56 + 4 + region) : -1;
        if (use != -1)
        {
            const uint32_t variants = Load32(sets + set * 56 + 24) + uint32_t(use) * 24;
            Call(ctx, base, object_looks_list_add, variants, uint32_t(Byte(entry)), uint32_t(state), flags, 0u, countAt, 32u, choices);
        }
        // Draw one of those that fit. Those with more weight come up more often
        const uint32_t chosen = Call(ctx, base, weighted_index_pick, Load32(countAt), choices);
        if (chosen == kNone)
            continue;
        // {+0 which variant, +4 its set, +8 its state, +12 flags, +16 an effect, +20 where, ..}
        const uint32_t choice = choices + chosen * 28;
        const uint32_t variant = Load32(choice), variantSet = Load32(choice + 4);
        const int32_t newState = int32_t(Load32(choice + 8));
        Store8(shown + region, variant);
        const int32_t oldState = Byte(entry + 1);
        Store8(entry, variantSet);
        if (oldState != newState)
        {
            // Stop the effect of the old state, and start the one of the new
            if (const uint32_t old = Load32(entry + 4); old != kNone)
                Call(ctx, base, effect_stop, old, 1u);
            if (const uint32_t effectTag = Load32(choice + 16); effectTag != kNone)
            {
                Store32(effect, 0);
                Call(ctx, base, effect_new_data_initialize, effect);
                const uint32_t where = Load32(choice + 20);
                Store32(effect + 4, effectTag);
                Store32(effect + 8, object);
                Store32(effect + 64, kNoMarker);
                Store32(effect + 68, kNoMarker);
                Store32(effect + 60, where);
                Store32(effect, kKindOfEffect);
                Store32(entry + 4, Call(ctx, base, effect_make, effect));
            }
        }
        // Remember the new state and its flags
        changed = 1;
        Store8(entry + 1, uint32_t(newState));
        Store8(entry + 2, Load32(choice + 12));
    }
    return changed;
})

// Counts what is left of a group of squads: how many of its characters are alive, how strong they are, and so on. Groups can have groups
// inside.
//   In:  r3 the group
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254C5D8, squad_group_count, {
    constexpr uint32_t kGroupSize = 36;
    const uint32_t handle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // {.., +2 the highest state of alarm, +4 first group inside, +8 first squad, +12 next group, .., +22 is anyone in a fight, +24 how
    // many were alive when that was counted first, +26 how many are now, +28 the same before, +30 how many can fight, +32 their strength}
    const auto Group = [&](uint32_t which) { return TlsElement(ctx, tls::kSquadGroups, which, kGroupSize); };
    const uint32_t group = Group(handle);
    double strength = Real(kZero);
    int16_t members = 0, fighters = 0;
    uint32_t fighting = 0;
    Store16(group + 2, 0);
    Store16(group + 26, 0);
    uint32_t leftover = handle;
    for (uint32_t child = Load32(group + 4); child != kNone;)
    {
        Call(ctx, base, squad_group_count, child);
        const uint32_t inside = Group(child);
        leftover = Load16(inside + 30);
        members = int16_t(members + Load16(inside + 24));
        fighters = int16_t(fighters + Load16(inside + 30));
        fighting |= Load8(inside + 22);
        if (Short(inside + 2) > Short(group + 2))
            Store16(group + 2, Load16(inside + 2));
        Store16(group + 26, uint32_t(Load16(group + 26)) + Load16(inside + 26));
        // The average strength: weighted by how many each group has
        if (Short(inside + 26) > 0)
            strength = Single(Real(inside + 32) * Float(Short(inside + 26)) + strength);
        child = Load32(inside + 12);
    }
    // {+2 flags, +8 how many are alive, .., +16, +24 strength, +30, .., +46 state of alarm, .., +120 next squad of this group}
    for (uint32_t next = Load32(group + 8); next != kNone;)
    {
        const uint32_t squad = TlsElement(ctx, tls::kSquads, next, kSquadSize);
        leftover = Load16(squad + 2);
        members = int16_t(members + Load16(squad + 16));
        fighters = int16_t(fighters + Load16(squad + 30));
        fighting |= Load16(squad + 2) >> 5 & 1;
        const double alive = Real(squad + 8);
        Store16(group + 26, ToWhole(Single(Float(Short(group + 26)) + alive)));
        if (alive > Real(kZero))
            strength = Single(Real(squad + 24) * alive + strength);
        if (Byte(squad + 46) > Short(group + 2))
            Store16(group + 2, uint32_t(Byte(squad + 46)));
        next = uint32_t(int32_t(Short(squad + 120)));
    }
    const int32_t alive = Short(group + 26);
    StoreFloat(group + 32, alive > 0 ? Single(strength / Float(alive)) : Real(kZero));
    // Now there are some who can fight, and before there were none: remember how many it had
    if (Short(group + 30) <= 0 && Short(group + 30) >= -1 && fighters > 0)
        Store16(group + 28, Load16(group + 24) == 0xFFFF ? uint32_t(uint16_t(members)) : Load16(group + 24));
    Store16(group + 24, uint32_t(uint16_t(members)));
    Store16(group + 30, uint32_t(uint16_t(fighters)));
    Store8(group + 22, fighting);
    return leftover;
})

// Finds out where a light is: in which part of the map, which it needs to be drawn, and tells the lists of all lights about it.
//   In:  r3 the light
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8210DCC8, light_connect_to_map, {
    constexpr uint32_t kLightSize = 228;
    constexpr uint32_t kMapParts = 0x828A1ECC;    // one bit for each piece of the map that is loaded
    constexpr uint32_t kMapTrees = 0x827CF608;    // for both threads 64 addresses: how to search in each piece
    constexpr uint32_t kSearchLength = 0x820334A8;  // 0.01
    const uint32_t handle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 7328);
    // {.., +2 flags, +4 its kind, .., +12, +20 where it is, +32 how far it shines, .., +52 the place to search from, +64 the piece and
    // room of the map, +68 and +80 what it belongs to, ..}
    const uint32_t light = TlsElement(ctx, tls::kLights, handle, kLightSize), kind = TagData(Load32(light + 4));
    const uint32_t flags = Load16(light + 2), room = light + 64, from = light + 52;
    if ((flags & 2) == 0 || (flags & 8) != 0)
        return ctx.r3.u32;  // it is switched off, or this was done already
    if ((flags & 4) != 0)
        Call(ctx, base, line_find_first_room, light + 124, light + 136, light + 152, light + 148);
    if (!True(Call(ctx, base, attached_frame_update, light)))
        return Call(ctx, base, light_set_flag_2, handle, 0u);
    Call(ctx, base, light_update_ball, handle);

    // The room it is in: by its place, or else where the object is that it belongs to
    Call(ctx, base, cluster_reference_from_point, room, from);
    const bool alone = (Load16(light + 2) & 1) != 0 && (Load32(kind) & 2) != 0;
    if (Load8(room) == 255 && !alone)
    {
        if (const uint32_t object = Load32(light + 68); object != kNone)
            Call(ctx, base, object_get_root_location, object, room);
        else if (const uint32_t other = Load32(light + 80); other != kNone)
            Call(ctx, base, object_get_root_location, other, room);
        else
            Call(ctx, base, cluster_reference_from_point, room, light + 20);
    }
    if (Load8(room) == 255)
    {
        // Still unknown. Then look for the nearest surface, in each piece of the map until one is found
        const uint32_t result = frame.Address(32);  // {how many were found, .., +1028 in which room}
        const uint32_t pieces = Load32(kMapParts);
        for (uint32_t piece = 0; piece < 32; ++piece)
        {
            if ((pieces >> piece & 1) == 0)
                continue;
            ctx.f1.f64 = Real(kSearchLength);
            const uint32_t tree = Load32(kMapTrees + (TlsSlot(ctx, tls::kThreadIndex) * 64 + piece) * 4);
            Call(ctx, base, collision_tree_test, tree, 5u, 0u, 0u, from, 0u, result);
            if (int32_t(Load32(result)) > 0)
            {
                Call(ctx, base, map_place_set, room, piece, Load32(result + 1028));
                break;
            }
        }
    }
    // Now it can be put into the list of each room that it reaches
    const uint32_t none = frame.Address(16);
    Store32(frame.Address(4), 0);
    Store8(none, 0);
    Store32(frame.Address(12), none);
    ctx.f1.f64 = Real(light + 32);
    Call(ctx, base, rooms_connect_thing, Load32(ctx.r13.u32) + tls::kClusterLights, handle, light + 12, light + 20, none, room, 0u, 0u);
    Store16(light + 2, Load16(light + 2) | 8);
    return ctx.r3.u32;
})

// Notes the results of a character's movement in this tick: the state it is in now, what it did on the ground, and how far it was moved.
//   In:  r3 character; r4 its state {.., +4 what it does, ..}; r5 the movement {.., +44 where it was, +56 where it is}; r6 what the
//        movement gave {flags, +4 what to do now, +8 passed on}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82384050, biped_note_movement, {
    constexpr uint32_t kLanding = 12, kSoon = 0x82022DBC;  // a state, and the time that it lasts
    const uint32_t object = ctx.r3.u32, state = ctx.r4.u32, moved = ctx.r5.u32, result = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t data = Data(ctx, object);
    const uint32_t biped = data + uint32_t(Short(data + 358)), animation = data + uint32_t(Short(data + 336));
    Call(ctx, base, unit_choose_leg_animation, object, Load32(result + 4), uint32_t(Load8(result + 8)), state, state + 4, state + 8);
    // Some kinds of characters go on with what they did before, shortly after they have landed
    if (Load32(data + 380) != kNone && (Load32(TagData(Load32(data)) + 908) >> 2 & 1) != 0)
    {
        const uint32_t doing = Load32(state + 4);
        if (doing == kLanding && Load8(biped + 10) == 1)
        {
            // +12 counts the ticks for which it has been doing the same (+11 is 0 then)
            const uint32_t ticks = Load8(biped + 11) == 0 ? (Load8(biped + 12) + 1u) & 0xFF : 0;
            Store8(biped + 12, ticks);
            if (Single(Real(TlsSlot(ctx, kGameTime) + 8) * Float(ticks)) < Real(kSoon))
                Store32(state + 4, Load32(animation + 144));
        }
        Store8(biped + 11, Call(ctx, base, animation_name_get_kind, animation, doing));
    }
    // In the air, or not
    if (Load8(data + 1218) == 1 && Load16(biped + 32) != 0xFFFF)
        Call(ctx, base, unit_update_landing, object, state);
    else
        StoreFloat(data + 1684, Real(kZero));

    const uint32_t flags = uint32_t(Load16(biped + 8)) & 0xFFFE;
    Store16(biped + 8, flags);
    if ((Load32(result) & 4) == 0)
        return 1;
    // It was pushed by something. What does that mean for the way it moves now?
    const uint32_t way = Load8(data + 1218);
    bool stop = true;
    if (way == 4)
    {
        // Remember how far, for the next tick
        Store16(biped + 8, flags | 1);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(biped + 40 + i, Single(Real(moved + 56 + i) - Real(moved + 44 + i)));
        stop = false;
    }
    else if (way == 6)
    {
        const uint32_t climb = data + uint32_t(Short(data + 362));
        if (Load32(climb + 60) != kNone && !(Byte(climb + 66) > Byte(climb + 67)))
            stop = false;
        else if (const uint32_t now = Data(ctx, object); Load8(now + 1218) == 6 && (Load32(now + 1224) >> 4 & 1) != 0)
            Call(ctx, base, biped_push_out_of_ground, object);
    }
    if (stop)
        Call(ctx, base, unit_begin_usual_movement, object);
    return 1;
})

// Chooses which console of a network game is the best to talk to about the game's settings, and remembers it.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823C1150, network_choose_partner, {
    constexpr uint32_t kVersions = 0x828089D4;    // this program's version, in two numbers: the second one comes first
    constexpr uint32_t kPeerSize = 280;
    GuestFrame frame(ctx, base, 80);
    const uint32_t chosenAt = frame.Address(0);
    Store32(kSession, kNone);
    if (Load8(kSession + 953) == 0)
        return ctx.r3.u32;
    // The state of the connection: in the lobby, or in the game
    const uint32_t kind = Load32(kSession + 20);
    ctx.r3.u64 = 0;
    Store32(chosenAt, 0);
    if (kind == 1)
        Call(ctx, base, party_session_find, chosenAt);
    else if (kind == 2)
        Call(ctx, base, network_game_get_session, chosenAt);
    if (!True(ctx.r3.u32))
        return ctx.r3.u32;
    const uint32_t peers = Call(ctx, base, network_peer_get_session_id);
    const uint32_t session = Load32(chosenAt), own = Load32(kSession + 24), leader = Load32(kSession + 28);
    if (peers == 0 || own == kNone || leader == kNone)
        return ctx.r3.u32;
    // The current choice: {.., +40 bit 0 = there is one, +44 who}
    const uint32_t choice = session + 0x657E0;
    if (own != leader)
    {
        // Another console leads the game, and it has decided that
        if ((Load32(choice + 40) & 1) != 0)
            Store32(kSession, Load32(choice + 44));
        return ctx.r3.u32;
    }

    // Look for the best one: who is there, has a fitting version and knows the same state, and of those the one with the newest version
    uint32_t best = kNone;
    int32_t bestVersion = 0;
    Store32(chosenAt, best);
    uint32_t peer = Call(ctx, base, bit_vector16_first_set, peers);
    const int32_t second = int32_t(Load32(kVersions)), first = int32_t(Load32(kVersions + 4));
    while (peer != kNone)
    {
        const uint32_t entry = peers + peer * kPeerSize;
        const bool known = (Load32(peers + 36 + (uint32_t(int32_t(peer) >> 5)) * 4) & ShiftBit(peer & 31)) != 0;
        if (known && own != peer && Load32(entry + 232) != 3 && int32_t(Load32(entry + 220)) >= first)
        {
            const int32_t version = int32_t(Load32(entry + 224));
            if (version >= second && Load16(entry + 248) == Load32(peers + 36) && version > bestVersion)
            {
                best = peer;
                bestVersion = version;
            }
        }
        peer = Call(ctx, base, bit_vector16_next_set, peers, peer);
    }
    Store32(chosenAt, best);
    // Nobody: then this console itself, if it needs nobody else for that
    if (best == kNone)
    {
        const bool alone = !SeveralPlayers() ||
                           (True(Call(ctx, base, game_in_progress)) && Load32(TlsSlot(ctx, kGame) + 16) == 1);
        if (alone)
            Store32(chosenAt, best = own);
    }
    if ((Load32(choice + 40) & 1) == 0 || Load32(choice + 44) != best)
    {
        Call(ctx, base, session_part_set_number, choice, chosenAt);
        best = Load32(chosenAt);
    }
    Store32(kSession, best);
    return ctx.r3.u32;
})

// Draws the water: gives the graphics chip all numbers that are the same for all of it (the camera's depth, the fog, the numbers
// for under
// the water and so on), and then draws its visible parts.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244BF08, water_draw, {
    constexpr uint32_t kNear = 0x8273A240, kFar = 0x8273A244;
    constexpr uint32_t kUnderwater = 0x82825D7C;  // the fog under water (see underwater_fog_draw); +16 = 1 the camera is in it
    constexpr uint32_t kSwitches = kUnderwater + 16;
    constexpr uint32_t kUsual = 0x820254A0, kFog = 0x827E7CB0, kExtra = 0x828C46E9, kIsFine = 0x8272CDCA;
    constexpr uint64_t kBase = 0x40000000, kLater = 512, kLast = 256;  // which numbers have changed
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, device_set_pixel_constants, Load32(kDevice), 213u, 0x830F5CE0u, 4u, 1536u);
    // With these the shader can calculate a distance from the depth
    const double nearest = Real(kNear), farthest = Real(kFar);
    uint32_t device = Load32(kDevice);
    StoreFloat(device + 9488, Single(Real(kOne) / nearest));
    StoreFloat(device + 9492, ppc::Neg(Single(Single(farthest - nearest) / Single(nearest * farthest))));
    StoreFloat(device + 9496, Real(kZero));
    StoreFloat(device + 9500, Real(kZero));
    NoteChange(device + 8, kLater);

    // Four numbers at a time; the device can be another one after a call
    const auto Set = [](uint32_t at, uint32_t from, uint32_t word, uint64_t bits) {
        const uint32_t now = Load32(kDevice);
        CopyReals(now + at, from, 4);
        NoteChange(now + word, bits);
    };
    Set(4064, kUnderwater - 20, 0, kBase);
    device = Load32(kDevice);
    StoreFloat(device + 4048, Real(0x82022850));
    CopyReals(device + 4052, kUsual, 3);
    NoteChange(device, kBase);
    Set(9504, kFog, 8, kLater);
    Set(9520, kUnderwater - 2112, 8, kLater);
    Call(ctx, base, device_set_bool_constants, Load32(kDevice), 103u, kSwitches, 1u);
    Set(9536, kUnderwater + 12, 8, kLast);
    Set(9552, kUnderwater, 8, kLast);
    Call(ctx, base, rasterizer_set_depth_mode, 0u);

    // Which side is left out: seen from under the water it is the other one. And into which parts of the picture it is drawn
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), Load32(kSwitches) == 0 ? 2u : 6u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    if (Load8(kExtra) != 0)
        Call(ctx, base, D3DDevice_SetRenderState_FillMode, Load32(kDevice), 37u);
    // With or without the finer triangles of water_tessellate
    Call(ctx, base, water_parts_draw, Load8(kIsFine) != 0 ? entry_points::kStaticPerPixel : entry_points::kStaticPerVertex);
    return Call(ctx, base, D3DDevice_SetRenderState_FillMode, Load32(kDevice), 0u);
})

// The AI keeps away from its enemy: goes from one place to the next, and gives up if that takes too long.
//   In:  r3 actor; r4 what it remembers for this {.., +36 the place it goes to, +40 why, +44 how many ticks, +48 it has arrived, .., +51 it
//        needs a new way, +52, +53 it is done, +54 the place is new}
//   Out: r3 = 1 to go on, 0 when it is done
// (name from the game's own list of behaviors: "flee")
H3_REPLACE_INT(82534268, behavior_flee_decide, {
    const uint32_t handle = ctx.r3.u32, memory = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t actor = Actor(ctx, handle);
    // Nobody is there any more from whom to keep away
    if (Load32(memory + 40) == kNone && Load32(actor + 1204) == kNone)
        return 0;
    const int32_t ticks = int16_t(Load16(memory + 44) + 1);
    Store16(memory + 44, uint32_t(ticks));
    const auto NeedsWay = [&] { Store8(memory + 51, 1); };
    if (Load32(memory + 36) == Load32(kNothing))
        NeedsWay();
    else if (Load32(actor + 1488) == Load32(kNothing))
    {
        // It has lost its place
        NeedsWay();
        Store32(memory + 36, Load32(kNothing));
    }
    else if (True(Call(ctx, base, actor_is_at_firing_position, handle)))
    {
        const uint32_t settings = Call(ctx, base, actor_get_retreat_properties, handle);
        const auto TooLong = [&] {
            if (settings == 0 || !(Real(settings + 56) > Real(kZero)))
                return false;
            const double rate = Float(Short(TlsSlot(ctx, kGameTime) + 4));
            const int32_t most = ppc::Fctiwz(Single(rate * Real(settings + 56) + Real(kHalf)));
            Store32(frame.Address(0), uint32_t(most));
            return ticks > most;
        };
        if (Load16(memory + 48) != 0)
            NeedsWay();
        else if (TooLong())
        {
            Call(ctx, base, actor_set_wish_15, handle, 0u);
            Store8(memory + 54, 1);
        }
        else if (int16_t(Call(ctx, base, behavior_flee_wants, handle)) > 0)
        {
            // The enemy has seen it here: not this place again
            NeedsWay();
            Call(ctx, base, actor_recent_value_add, handle, Load32(actor + 1488), 0u);
        }
        else
        {
            Copy(memory + 36, actor + 1488, 4);
            const uint32_t how = Load8(actor + 1444);
            Store8(memory + 51, 0);
            Store8(memory + 52, how);
            Store8(memory + 54, 1);
        }
    }
    // It isn't on its way, and nothing was decided just now
    if (Load8(actor + 60) != 0 && Load8(memory + 54) == 0)
    {
        if (Load32(memory + 36) != Load32(kNothing) && Load16(memory + 48) == 0
            && True(Call(ctx, base, actor_could_see_from_point, handle, memory))) NeedsWay();
        if (Load8(memory + 51) != 0)
        {
            Call(ctx, base, actor_choose_point_to_search, handle, 1u, memory);
            if (Load32(memory + 36) == Load32(kNothing))
            {
                // There is no better place
                Store8(memory + 53, 1);
                Store8(Actor(ctx, handle) + 60, 0);
            }
        }
    }
    return Load8(memory + 53) == 0 ? 1 : 0;
})

// The AI looks at all targets that it knows, and chooses the one to care about most.
//   In:  r3 actor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B4C98, actor_choose_target, {
    const uint32_t handle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t actor = Actor(ctx, handle);
    const uint32_t posture = Call(ctx, base, actor_get_posture, handle);
    // +1176 how many it knows, +1178 the greatest danger, +1180 who that is
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(actor + 1176 + i, 0);
    // Go through its list of targets, one after the other
    double bestValue = Real(kZero);
    uint32_t best = kNone, mostDangerous = kNone, danger = 0;
    bool currentIsKnown = false;
    for (uint32_t target = Load32(Actor(ctx, handle) + 100); target != kNone;)
    {
        // {.., +12 what all characters know about it, +20 what this one knows, +31 flags, +36 the next one, .., +56 how interesting}
        const uint32_t entry = TlsElement(ctx, kProps, target, kPropSize);
        const uint32_t tracking = Load32(entry + 20), next = Load32(entry + 36);
        uint32_t own = 0;
        if (tracking != kNone)
            if (const uint32_t at = Load32(TlsSlot(ctx, kTrackings) + 68) + (tracking & 0xFFFF) * 256; at != 0)
                own = at + 116;
        const uint32_t shared = TlsElement(ctx, kTargets, Load32(entry + 12), 196);
        // (8 = something about it has changed, 1 = it counts as a target)
        if ((Load8(entry + 31) & 8) != 0)
            Call(ctx, base, actor_update_prop_importance, handle, target);
        if ((Load8(entry + 31) & 1) != 0)
        {
            if (target == Load32(actor + 1196))
                currentIsKnown = true;
            if (const double value = Real(entry + 56); value > bestValue)
            {
                best = target;
                bestValue = value;
            }
            // How dangerous is it? The greatest danger is remembered separately
            const uint32_t now = Call(ctx, base, prop_reference_state_update, handle, posture, entry);
            if (int16_t(now) > int16_t(danger))
            {
                danger = now;
                mostDangerous = target;
            }
            // Bring up to date what it knows about this one, and count it
            if (own != 0)
            {
                Call(ctx, base, prop_reference_level_update, entry, own);
                Call(ctx, base, actor_target_fright_difference, handle, entry, shared, own);
                Store8(actor + 1176, Load8(actor + 1176) + 1u);
            }
        }
        target = next;
    }
    // Note the result
    Store16(actor + 1178, danger);
    const uint32_t current = Load32(actor + 1196);
    Store32(actor + 1180, mostDangerous);
    // Another one than now? Not if it was told to stay with the current one, and still knows that one
    if (best != current && ((Load16(actor + 1188) >> 3 & 1) == 0 || !currentIsKnown))
    {
        Call(ctx, base, actor_set_target, handle, best);
        Call(ctx, base, actor_key_slot_set, handle, 13u, 1u, 3u);
    }
    // For how long hasn't it seen its target? In ticks; -1 = it never did
    const uint32_t chosen = Load32(actor + 1196);
    const int32_t sees = chosen != kNone ? Byte(TlsElement(ctx, kProps, chosen, kPropSize) + 28) : 0;
    if (sees == 1 || sees == 2)
        Store32(actor + 1212, 0);
    else if (const int32_t unseen = int32_t(Load32(actor + 1212)); unseen != -1 && unseen < 0x7FFF)
        Store32(actor + 1212, uint32_t(unseen + 1));
    Store16(actor + 1188, Load16(actor + 1188) & 0xFFFD);
    Call(ctx, base, actor_alertness_update, handle);
    return ctx.r3.u32;
})

// How fast shall an AI character go? Slower when it is about to run somebody down who is no enemy, or when the task says how far away from
// the leader it should be.
//   In:  r3 actor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B8A00, actor_choose_speed, {
    constexpr uint32_t kSlowest = 0x82022514;                                // the speed when it only follows
    constexpr uint32_t kAhead = 0x8202974C, kExactlyAhead = 0x82028FCC;      // how much of the way leads forward
    constexpr uint32_t kUsualDistance = 0x82022850, kMore = 0x82022DB8;
    const uint32_t handle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t actor = Actor(ctx, handle);
    const int32_t seat = Short(actor + 908);
    const bool drives = seat == 3 || seat == 5;
    const double zero = Real(kZero);
    const uint32_t distance = frame.Address(0), forward = frame.Address(8), way = frame.Address(24);
    if (drives && True(Call(ctx, base, actor_get_way_direction, handle, distance, way)))
    {
        const uint32_t vehicle = Load32(actor + 904);
        Copy(forward, actor + 940, 12);
        const uint32_t settings = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(Data(ctx, vehicle)));
        StoreFloat(forward + 8, zero);
        Call(ctx, base, vector3d_normalize, forward);
        const double turning = Real(settings + 44);  // how much room it needs to turn
        const double sameWay = Single(Real(way + 8) * Real(forward + 8) +
                                      Single(Real(way) * Real(forward) + Single(Real(forward + 4) * Real(way + 4))));
        if (Real(distance) < Single(turning * turning) && sameWay > Real(kAhead))
        {
            if (sameWay > Real(kExactlyAhead))
                Call(ctx, base, actor_set_flag_2616_bit_11, handle, 1u);
            return ctx.r3.u32;
        }
    }
    // Somebody has decided it already
    if (const double wanted = Real(actor + 1752); wanted != zero)
    {
        Store8(actor + 1631, 1);
        StoreFloat(actor + 1632, wanted);
        return ctx.r3.u32;
    }
    const uint32_t squad = Load32(actor + 48);
    if (squad == kNone || Load8(actor + 903) != 0 || !drives || Load8(actor + 1631) == 0)
        return ctx.r3.u32;
    const uint32_t task = Call(ctx, base, objective_task_get, TlsElement(ctx, tls::kSquads, squad, kSquadSize));
    if (task == 0)
        return ctx.r3.u32;
    const int32_t kind = Short(task + 8);
    if (kind == 0)
    {
        if (Load16(actor + 1448) != 2)
            StoreFloat(actor + 1632, Real(kSlowest));
        return ctx.r3.u32;
    }
    if (kind != 3 || True(Call(ctx, base, teams_are_enemies, uint32_t(Short(actor + 32)), 1u)))
        return ctx.r3.u32;
    // Go with the leader: the closer, the slower. Wait if the leader is far behind
    const double most = Real(task + 12) > zero ? Real(task + 12) : Real(kUsualDistance), now = Real(actor + 1416);
    if (now > most)
    {
        Store8(actor + 1621, 1);
        return ctx.r3.u32;
    }
    const double half = Single(most * Real(kHalf));
    if (now > half)
        StoreFloat(actor + 1632, Single(Single(Single(most - now) / half) * Real(kMore) + Real(kSlowest)));
    return ctx.r3.u32;
})

// Calculates where parts of a body (its "bones") are for an animation: some are moved by the physics, and the others stay as they are in
// relation to the part they hang on. Goes from one part to all that hang on it.
//   In:  r3 {.., +8 object}; r4 the part to begin with; r5 bits of the parts whose matrix is known; r6 bits of those that are wanted; r7
//        where to store each part's turning and place, in relation to the one it hangs on (0 = not wanted); r8 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8210F3F8, bones_calculate, {
    constexpr uint32_t kMatrixSize = 52, kBoneSize = 12, kResultSize = 32;
    const uint32_t owner = ctx.r3.u32, bone = ctx.r4.u32, known = ctx.r5.u32, wanted = ctx.r6.u32, results = ctx.r7.u32;
    GuestFrame frame(ctx, base, 224);
    // Everything that is needed from the tags: the list of bones, and the shape in which the model was built
    const uint32_t data = Data(ctx, Load32(owner + 8)), model = TagData(Load32(TagData(Load32(data)) + 64));
    const uint32_t skeleton = TagData(Load32(model + 60)), shape = TagData(Load32(model + 12));
    // {.., +6 the part it hangs on, +8 the next one on the same part, +10 the first one that hangs on it}
    const auto Bone = [&](uint32_t which) { return Load32(skeleton + 316) + which * kBoneSize; };
    const auto Matrix = [&](int32_t which) { return data + uint32_t(Short(data + 316)) + uint32_t(which) * kMatrixSize; };
    const uint32_t entry = Bone(bone);
    // The first bone hangs on nothing, so there is nothing to work out for it
    if (const int32_t parent = Short(entry + 6); parent != -1)
    {
        const uint32_t word = uint32_t(int32_t(bone) >> 5) * 4, bit = ShiftBit(bone & 31), result = results + bone * kResultSize;
        const uint32_t matrix = frame.Address(0), relation = frame.Address(64);
        if ((Load32(known + word) & bit) == 0)
        {
            if ((Load32(wanted + word) & bit) != 0)
            {
                // It stays as the model was built: {.., +12 place, +24 turning}
                const uint32_t built = Load32(shape + 52) + bone * 96;
                Call(ctx, base, matrix3x3_from_quaternion, matrix + 4, built + 24);
                StoreFloat(matrix, Real(kOne));
                Copy(matrix + 40, built + 12, 12);
                Call(ctx, base, matrix4x3_multiply, Matrix(parent), matrix, Matrix(int16_t(bone)));
                // From now on it is known, so those that hang on it can be worked out
                Store32(known + word, Load32(known + word) | bit);
                if (results != 0)
                {
                    Copy(result, built + 24, 16);
                    Copy(result + 16, built + 12, 12);
                    StoreFloat(result + 28, Real(kOne));
                }
            }
        }
        else
        {
            // The physics has moved it: how does it stand to the part it hangs on?
            if (results != 0)
            {
                Call(ctx, base, matrix4x3_inverse, Matrix(parent), matrix);
                Call(ctx, base, matrix4x3_multiply, matrix, Matrix(int16_t(bone)), relation);
                Call(ctx, base, matrix4x3_to_orientation, relation, result);
            }
        }
    }
    // Then everything that hangs on it, one after the other, in the same way
    for (int32_t child = Short(entry + 10); child != -1;)
    {
        const uint32_t next = Bone(uint32_t(child));
        Call(ctx, base, bones_calculate, owner, uint32_t(child), known, wanted, results);
        child = Short(next + 8);
    }
    return ctx.r3.u32;
})

// Draws the turbulence of one player's display: what bends it, as when the shield is hit. This is a picture of its own, which
// says for each point by how much it is moved.
//   In:  r3 player
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82166220, chud_draw_turbulence, {
    constexpr uint32_t kSomethingDrawn = 0x828C48DB, kInterface = 0x828C48DC, kBlend = 0x8281DAB8;
    constexpr uint32_t kTurbulence = surfaces::kChudTurbulence;
    constexpr uint32_t kWidgets = 680, kWidgetSize = 24;
    const uint32_t player = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    Store8(kSomethingDrawn, 0);
    if (!True(Call(ctx, base, player_sees_through_helmet, player)) || Load32(kInterface) == 0 || player > 3)
        return ctx.r3.u32;
    // How much at all: for the player, for the map, and for this picture
    const double size = Real(TlsSlot(ctx, tls::kChudUserData) + player * 10368 + 568);
    Call(ctx, base, controller_get_fade, player);
    const double byPlayer = ctx.f1.f64;
    Call(ctx, base, screen_get_fade);
    ctx.f1.f64 = Single(Single(byPlayer * ctx.f1.f64) * size);
    if (!True(Call(ctx, base, screen_layer_prepare, player, 0u, 1u, 0u)))
        return ctx.r3.u32;

    // Start with "nothing is moved", which is the middle of the values
    Call(ctx, base, render_target_choose, 0u, kTurbulence);
    Call(ctx, base, depth_target_choose, surfaces::kNone);
    const double zero = Real(kZero);
    const uint32_t color = frame.Address(16);
    StoreFloat(color, Real(kHalf));
    StoreFloat(color + 4, Real(kHalf));
    StoreFloat(color + 8, zero);
    StoreFloat(color + 12, zero);
    DrawCloser(ctx, base);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    if (Load32(kBlend) != 1)
    {
        Store32(kBlend, 1);
        Call(ctx, base, device_set_mixing, Load32(kDevice), 1u);
    }
    ctx.f1.f64 = zero;
    Call(ctx, base, view_clear_colors_and_depth, 1u, color, 0u, 0u);

    // Each part of the display ("chud widget") {.., +2 which kind, ..}
    const auto Next = [&](uint32_t last) { return Call(ctx, base, data_next_handle, TlsSlot(ctx, kWidgets + player * 4), last); };
    for (uint32_t handle = Next(kNone); handle != kNone; handle = Next(handle))
    {
        const uint32_t thing = TlsElement(ctx, kWidgets + player * 4, handle, kWidgetSize);
        const uint32_t kind = TlsSlot(ctx, tls::kChudUserData) + (uint32_t(Byte(thing + 2)) + player * 864) * 12;
        Call(ctx, base, chud_widget_draw, player, thing, Load32(kind), 1u);
    }
    // Only if there was something, the picture is needed
    if (Load8(kSomethingDrawn) != 0)
        Call(ctx, base, surface_copy_to_memory, kTurbulence, surfaces::kNone, 0u, 0u, 0u);
    return ctx.r3.u32;
})

// Vehicles don't start at once when somebody gets in, and don't stop at once either: for each seat that needs power, moves its number
// between 0 (off) and 1 (on).
//   In:  r3 the vehicle
//   Out: r3 = 1 if one of the numbers has changed
// (name unconfirmed)
H3_REPLACE_INT(82322F40, unit_update_powered_seats, {
    constexpr uint32_t kWhenCarried = 1 << 25;
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, object), tag = TagData(Load32(data));
    if ((Load32(tag + 248) >> 11 & 1) != 0)
        return 0;
    Call(ctx, base, unit_check_seat_change, object);
    Call(ctx, base, unit_update_shaking, object);
    // Something to do as soon as it is carried by another object
    if ((Load32(data + 372) & kWhenCarried) != 0 && Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient && Load32(data + 16) != kNone &&
        Load16(data + 582) != 0xFFFF)
    {
        Store32(data + 372, Load32(data + 372) & ~kWhenCarried);
        Call(ctx, base, unit_begin_plain_task, object, actions::kVehicleExitImmediate);
    }
    // The driver, and who sits at the gun
    const uint32_t driver = data + 664, gunner = data + 668;
    const double zero = Real(kZero), one = Real(kOne);
    uint32_t changed = 0;
    for (uint32_t seat = 0; int32_t(seat) < int32_t(Load32(tag + 648)); ++seat)
    {
        bool on = false;
        if (seat == 0)
            on = Load32(driver) != kNone || (Load32(data + 372) >> 1 & 1) != 0;
        else if (seat == 1)
            on = Load32(gunner) != kNone && Load32(gunner) != Load32(driver);
        // Not if it is broken, or while it can't be used for a moment
        if ((Load32(data + 276) >> 2 & 1) != 0 || Short(data + 874) > 0)
            on = false;
        const uint32_t power = data + 684 + seat * 4;
        const double now = Real(power), goal = on ? one : zero;
        if (now == goal)
            continue;
        // How many seconds it takes. The original uses the same time for both, although the data has a second one for switching off
        const double seconds = Real(Load32(tag + 652) + seat * 8);
        double next = goal;
        if (seconds > zero)
        {
            const double step = Single(one / Single(Float(Short(TlsSlot(ctx, kGameTime) + 4)) * seconds));
            next = on ? Single(step + now) : Single(now - step);
            if (on ? next > one : next < zero)
                next = goal;
        }
        StoreFloat(power, next);
        changed = 1;
    }
    return changed;
})

// The AI searches for a target that it has lost: goes to where it was last, looks at places, and says what to look at.
//   In:  r3 actor; r4 what it remembers for this {.., +36 done with the first place, +37 it was sent there, +38 how long to look, in ticks}
//   Out: r3 is a leftover, which nobody uses
// (name from the game's own list of behaviors: "uncover")
H3_REPLACE_INT(8253DA28, behavior_uncover_act, {
    constexpr uint32_t kLookAt = 1512, kLookWhere = 1516;  // in the actor: how to look, and at what {what kind, place}
    const uint32_t handle = ctx.r3.u32, memory = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t actor = Actor(ctx, handle), target = Load32(actor + 1196);
    // What does it know about the target?
    const uint32_t entry = target != kNone ? TlsElement(ctx, kProps, target, kPropSize) : 0;
    uint32_t known = 0;
    if (entry != 0 && Load32(entry + 20) != kNone)
        known = Load32(TlsSlot(ctx, kTrackings) + 68) + (Load32(entry + 20) & 0xFFFF) * 256;
    if (known == 0)
    {
        Store8(memory + 36, 1);
        return ctx.r3.u32;
    }
    known += 116;
    const uint32_t settings = Call(ctx, base, actor_get_search_properties, handle);
    if (Load8(memory + 36) == 0)
    {
        const bool arrived = Load8(memory + 37) != 0 && Load16(actor + 1828) == 2;
        Store8(memory + 36, arrived ? 1 : 0);
        if (!arrived && Load16(known + 76) == 0 && True(Call(ctx, base, prop_reference_seen_flag_40, entry)))
        {
            // It can see from here that nobody is there: not this place again
            Call(ctx, base, actor_recent_value_add, handle, Load32(actor + 1488), 0u);
            Store8(memory + 36, 1);
        }
    }
    // Look for one second after the last trace
    if (Load16(known + 8) == 2)
    {
        if (Short(memory + 38) > 0)
            Store16(memory + 38, Load16(memory + 38) - 1u);
    }
    else
        Store16(memory + 38, Load16(TlsSlot(ctx, kGameTime) + 4));

    bool ahead = false;
    if (Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1)
    {
        // On a long way it looks where it goes
        Call(ctx, base, actor_path_get_length, handle, kNone);
        ahead = !(ctx.f1.f64 < Real(kTwo)) && Short(memory + 38) <= 0;
    }
    if (ahead)
    {
        Store16(actor + kLookAt, 3);
        Store32(actor + kLookWhere, 0);
    }
    else if (Load16(known + 76) == 0)
    {
        // At the target's last place
        Store16(actor + kLookAt, 4);
        Store32(actor + kLookWhere, 2);
    }
    else if (Load16(known + 76) == 1)
    {
        // At the place where it may hide
        const uint32_t place = frame.Address(0);
        Call(ctx, base, ai_point_get_world_position, known + 84, place);
        Store16(actor + kLookAt, 4);
        Store32(actor + kLookWhere, 3);
        Copy(actor + kLookWhere + 4, place, 12);
    }
    const uint32_t weapon = Load8(actor + 825);
    Store8(actor + 1627, 1);
    Store8(actor + 1663, 1);
    Store8(actor + 1623, weapon);
    // Some kinds of characters sneak while they aren't alarmed
    if (settings != 0 && (Load32(settings) & 2) != 0 && Short(actor + 770) <= 3)
        Store8(actor + 1624, 1);
    return ctx.r3.u32;
})

// Begins the search for a way around obstacles: from the start (or from the obstacle that contains the start) to the goal.
//   In:  r3 the search; f1 how wide the one who goes is; r4 the obstacles {.., +2 how many, .., +12 each: 20 bytes {flags, +2 which group,
//        .., +8 x, +12 y, +16 radius}}; r6.. passed on; r9 the goal; on the stack: a number and three flags
//   Out: r3 = 0 if the goal is inside of an obstacle, so that there is no way
// (name unconfirmed)
H3_REPLACE_INT(825761C8, path_search_begin, {
    const uint32_t search = ctx.r3.u32, obstacles = ctx.r4.u32, how = ctx.r5.u32, startA = ctx.r7.u32, startB = ctx.r8.u32;
    const uint32_t goal = ctx.r9.u32, passedOn = ctx.r10.u32, stack = ctx.r1.u32;
    const uint32_t number = Load16(stack + 86), flagA = Load8(stack + 95), flagB = Load8(stack + 111);
    const bool mustReach = Load8(stack + 103) != 0;
    const double width = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(search, width);
    Store32(search + 8, obstacles);
    Store8(search + 4, how);
    Store8(search + 43, 0);
    Copy(search + 12, goal, 12);
    Store32(search + 24, passedOn);

    const auto Obstacle = [&](int32_t which) { return obstacles + 12 + uint32_t(which) * 20; };
    // The square of the goal's distance from the middle of an obstacle
    const auto Away = [&](uint32_t obstacle) {
        const double y = Single(Real(obstacle + 12) - Real(goal + 4)), x = Single(Real(obstacle + 8) - Real(goal));
        return Single(x * x + Single(y * y));
    };
    const auto Reach = [&](uint32_t obstacle) { return Single(Real(obstacle + 16) + width); };
    // Is the goal inside of one? Then every obstacle of the same group doesn't count
    int32_t group = -1;
    for (int32_t i = 0; i < Short(obstacles + 2); i = int16_t(i + 1))
        if (const double reach = Reach(Obstacle(i)); !(Away(Obstacle(i)) > Single(reach * reach)))
        {
            group = Short(Obstacle(i) + 2);
            break;
        }

    Store16(search + 30, 0xFFFF);
    Store16(search + 32, 0xFFFF);
    Store8(search + 42, flagA);
    Store8(search + 44, flagB);
    Store16(search + 3762, 0xFFFF);
    Store16(frame.Address(6), 0xFFFF);
    StoreFloat(search + 36, Real(kLargest));  // the shortest way that is known
    Store16(search + 28, uint32_t(group));
    Store16(search + 40, number);
    Store16(search + 46, 0);
    Store16(search + 3632, 0);
    // The first step
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, path_search_add_step, search, startA, startB, kNone, 0u, 0u, kNone);

    // Mark the obstacles that contain the goal
    for (int32_t i = 0; i < Short(obstacles + 2); i = int16_t(i + 1))
    {
        const uint32_t obstacle = Obstacle(i);
        const double inside = Single(Reach(obstacle) - Single(std::sqrt(Away(obstacle))));
        if (!(inside > Real(kZero)))
            continue;
        if (mustReach && inside > Single(Real(search) * Real(kTwo)))
            return 0;  // too deep inside
        Store16(obstacle, Load16(obstacle) | 2);
    }
    return 1;
})

// Begins to read or write a piece of a file while the game goes on: takes an empty order from the store of orders, fills it in, and puts
// it on the list. Only one thread can do that at a time.
//   In:  r3 the queue {.., +4 list of orders in use, .., +16 list of free ones, +24 where the list is in each order, .., +32 how many, ..,
//        +92 how large a block is}; r4 what to do, eight numbers; r5 flags
//   Out: r3 = what the start gave, or 0x8007000E: no order is free
// (name unconfirmed)
H3_REPLACE_INT(8213E670, file_order_begin, {
    constexpr uint32_t kLock = 0x827CEBD8;  // {the lock, +4 how often its owner has it, +8 which thread, +12 what to go back to}
    constexpr uint32_t kOutOfMemory = 0x8007000E;
    const uint32_t queue = ctx.r3.u32, what = ctx.r4.u32, flags = ctx.r5.u32, thread = ctx.r13.u32;
    GuestFrame frame(ctx, base, 64);
    // While the lock is held, this thread can't be interrupted
    const uint32_t before = Call(ctx, base, __imp__KeRaiseIrqlToDpcLevel);
    if (Load32(kLock + 4) == 0 || Load32(kLock + 8) != thread)
    {
        Call(ctx, base, __imp__KeAcquireSpinLockAtRaisedIrql, kLock);
        Store32(kLock + 8, thread);
        Store8(kLock + 12, before);
    }
    Store32(kLock + 4, Load32(kLock + 4) + 1);
    const auto Unlock = [&] {
        if (Load32(kLock + 4) == 0 || Load32(kLock + 8) != thread)
            return;
        Store32(kLock + 4, Load32(kLock + 4) - 1);
        if (Load32(kLock + 4) != 0)
            return;
        const uint32_t back = Load8(kLock + 12);
        Store8(kLock + 12, 0);
        Store32(kLock + 8, 0);
        Call(ctx, base, __imp__KeReleaseSpinLockFromRaisedIrql, kLock);
        Call(ctx, base, __imp__KfLowerIrql, back);
    };

    // The lists are rings: {next, previous}. An empty one points at itself
    const uint32_t inUse = queue + 4, unused = queue + 16, first = Load32(unused);
    const uint32_t order = first != unused ? first - Load32(queue + 24) : 0;
    if (order == 0)
    {
        // The original gives the lock back twice. Usually the second time does nothing
        Unlock();
        Unlock();
        return kOutOfMemory;
    }
    // Take it out of one list, and put it at the end of the other
    if (Load32(first) != first)
    {
        Store32(Load32(first) + 4, Load32(first + 4));
        Store32(Load32(first + 4), Load32(first));
        Store32(first + 4, first);
        Store32(first, first);
    }
    const uint32_t link = Load32(inUse + 8) + order;
    Store32(link, inUse);
    Store32(link + 4, Load32(inUse + 4));
    Store32(inUse + 4, link);
    Store32(Load32(link + 4), link);
    // Give it a number, which is never 0
    uint32_t number = Load32(inUse + 28) + 1;
    if (number == 0)
        ++number;
    Store32(inUse + 28, number);
    Store32(order + 112, number);

    // {.., +8 the file, +12 which block, +16 .. +36 more about what to do, ..}
    for (const uint32_t i : {117u, 118u, 119u})
        Store8(order + i, 0);
    Store32(order + 8, Load32(what));
    const uint32_t blockSize = Load16(queue + 92);
    Store32(order + 12, h3::native::cseries::whole_numbers::DivideUnsigned(Load32(what + 4), blockSize));
    Copy(order + 16, what + 8, 24);
    const uint32_t result = Call(ctx, base, sound_piece_begin, queue, order, flags);
    Unlock();
    return result;
})
