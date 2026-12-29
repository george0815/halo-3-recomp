// Larger functions from many places: rounds of a multiplayer game, how squads of the AI choose who goes first and where to go, what
// happens to objects that are hit, what a player sees of themselves, and the camera's numbers for drawing.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "objects/call_helpers.h"
#include "objects/shared_lock.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace motor_states = h3::native::motor_states;
namespace motor_tasks = h3::native::motor_tasks;
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82081E90, map_get_load_state);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820843F0, game_state_get_level);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(82098258, simulation_is_not_in_step);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209AFA8, eyes_lean);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209E468, breakable_surface_set_get);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A2788, bit_stream_start);
H3_GAME_FUNCTION(820A2DC0, bitstream_write_finish);
H3_GAME_FUNCTION(820A4A40, network_events_apply);
H3_GAME_FUNCTION(820A5240, players_gather_states);
H3_GAME_FUNCTION(820A55F0, tick_update_write);
H3_GAME_FUNCTION(820A58D0, message_list_empty);
H3_GAME_FUNCTION(820A5A00, simulation_update_read);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AA188, ai_task_actor_iterator_new);
H3_GAME_FUNCTION(820AA338, ai_task_actor_iterator_next);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE510, actor_get_current_weapon);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B2C90, aim_record_update);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820BAAE8, matrix4x3_transform_plane);
H3_GAME_FUNCTION(820BF010, character_get_grenade_properties);
H3_GAME_FUNCTION(820C0B78, points_get_direction_and_distance);
H3_GAME_FUNCTION(820C7AA0, actor_get_pathfinding_settings);
H3_GAME_FUNCTION(820CB8A8, actor_get_general_properties_word_6);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D0528, actor_test_way_for_objects);
H3_GAME_FUNCTION(820D0840, points_group_by_distance);
H3_GAME_FUNCTION(820D35E0, swarm_creature_iterator_next);
H3_GAME_FUNCTION(820D8688, direction_turn_toward);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820E1CE8, animation_layers_velocity_get);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E4140, object_get_function_value);
H3_GAME_FUNCTION(820E4318, object_function_override_get);
H3_GAME_FUNCTION(820E5898, equipment_definition_get_type);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820E9A90, character_get_vitality_properties);
H3_GAME_FUNCTION(820EA4F8, function_evaluate);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F0D58, unit_update_boosting_flag);
H3_GAME_FUNCTION(820F1138, real_drive_to_target);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F6048, game_engine_get_state);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820F8B88, sound_get_maximum_distance);
H3_GAME_FUNCTION(820F8C88, sound_find_nearest_listener);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FC838, object_refresh_clusters);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8211A438, game_tan);  // tan
H3_GAME_FUNCTION(8211AC08, actor_choose_position_or_keep);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(82122330, biped_foot_touches_ground);
H3_GAME_FUNCTION(82129B10, sound_instances_crossfade);
H3_GAME_FUNCTION(8212B340, camera_observer_repair);
H3_GAME_FUNCTION(82131060, screen_get_rectangle);
H3_GAME_FUNCTION(8213B140, sound_stop);
H3_GAME_FUNCTION(8213B1A8, sound_end);
H3_GAME_FUNCTION(8213B410, sound_find_similar_channels);
H3_GAME_FUNCTION(8213B968, sound_find_channel_to_steal);
H3_GAME_FUNCTION(8213D038, sound_fade_is_audible);
H3_GAME_FUNCTION(82148FF8, camera_get_window);
H3_GAME_FUNCTION(82149370, video_get_aspect_ratio);
H3_GAME_FUNCTION(82153830, matrix4x3_from_current_view);
H3_GAME_FUNCTION(82168500, device_set_view_area);
H3_GAME_FUNCTION(8216EC10, picture_clear);
H3_GAME_FUNCTION(82170020, render_globals_reset);
H3_GAME_FUNCTION(82170DE8, stencil_set_marks);
H3_GAME_FUNCTION(82170F30, device_set_viewport_planes);
H3_GAME_FUNCTION(821712D0, models_set_object_light);
H3_GAME_FUNCTION(821713F0, part_draw_if_visible);
H3_GAME_FUNCTION(82175810, device_set_model_matrix);
H3_GAME_FUNCTION(82175A78, level_piece_prepare_light);
H3_GAME_FUNCTION(82189688, font_get);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(8218B400, text_draw_all);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(82191810, render_set_color);
H3_GAME_FUNCTION(82192118, render_object_list_constructor);
H3_GAME_FUNCTION(821A47F0, playing_sound_is_wanted);
H3_GAME_FUNCTION(821A5210, sound_find_channel_to_replace);
H3_GAME_FUNCTION(821A76D8, sound_channel_reset);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821BF918, text_list_find);
H3_GAME_FUNCTION(821E5A18, map_get_file_name);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821EFD58, game_get_content_name);
H3_GAME_FUNCTION(821F4460, map_get_importance_of_copy);
H3_GAME_FUNCTION(821F44C8, map_get_importance_of_waiting);
H3_GAME_FUNCTION(822086C8, game_engine_get_leader);
H3_GAME_FUNCTION(82208758, round_end);
H3_GAME_FUNCTION(82208E80, game_results_write);
H3_GAME_FUNCTION(82209710, round_go_to_wished_state);
H3_GAME_FUNCTION(82209A00, scores_update_places);
H3_GAME_FUNCTION(82209F60, round_restart);
H3_GAME_FUNCTION(8220AC98, player_choose_round_message);
H3_GAME_FUNCTION(8220C140, multiplayer_text_get);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(8222C618, wall_sparks_draw);
H3_GAME_FUNCTION(82247028, session_find_console);
H3_GAME_FUNCTION(822470A0, statistics_find_team);
H3_GAME_FUNCTION(82247650, statistics_note_winner);
H3_GAME_FUNCTION(8224EF98, text_fill_in_parts);
H3_GAME_FUNCTION(82274180, clean_up_lists_clear);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(8228EFF0, object_has_animation);
H3_GAME_FUNCTION(822902F8, color_argb_set_clamped);
H3_GAME_FUNCTION(822987C8, pixel32_to_real_argb);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(82325898, damage_reaction_kind_get);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(82328108, unit_take_equipment);
H3_GAME_FUNCTION(823287F0, unit_empty_hands);
H3_GAME_FUNCTION(82328908, unit_give_weapon);
H3_GAME_FUNCTION(823362D8, object_set_damage_reals);
H3_GAME_FUNCTION(823367C0, object_break_shield);
H3_GAME_FUNCTION(8233A4E0, object_begin_effect);
H3_GAME_FUNCTION(8233A980, damage_part_answer);
H3_GAME_FUNCTION(8233BC50, object_part_start_effects);
H3_GAME_FUNCTION(8233CE18, object_break_off_parts);
H3_GAME_FUNCTION(8233D180, object_destroy_at_once);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82340750, aim_with_gravity);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823A9A60, game_rules_note_change);
H3_GAME_FUNCTION(823AAFC0, object_tell_damage_answer);
H3_GAME_FUNCTION(823B08F8, life_cycle_is_matchmaking);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(823B6E28, network_memory_free);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CAD38, session_write_membership_change);
H3_GAME_FUNCTION(823CC748, session_membership_hash);
H3_GAME_FUNCTION(823D11F0, parameters_clear);
H3_GAME_FUNCTION(823D61A8, shared_players_remove_gone);
H3_GAME_FUNCTION(823D6800, message_lists_join);
H3_GAME_FUNCTION(823D9568, connection_send);
H3_GAME_FUNCTION(823D9CD0, connection_is_too_full);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(82448E38, device_set_marks);
H3_GAME_FUNCTION(82477600, first_person_join_hands);
H3_GAME_FUNCTION(82477868, render_nodes_copy);
H3_GAME_FUNCTION(824FE3F8, weapon_set_dropped_ammunition);
H3_GAME_FUNCTION(8250B200, ai_direction_from_flags);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(8250CE58, reference_frame_vector_to_local);
H3_GAME_FUNCTION(8250D5A8, ai_task_update_leader);
H3_GAME_FUNCTION(8250DBE0, objective_distribute_squads);
H3_GAME_FUNCTION(82510700, ai_task_begin_now);
H3_GAME_FUNCTION(825107E8, task_begin_others_nearby);
H3_GAME_FUNCTION(82510F88, squad_begin_task);
H3_GAME_FUNCTION(82511920, ai_task_on_entry);
H3_GAME_FUNCTION(82518400, actor_path_get_length);
H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);
H3_GAME_FUNCTION(8252CE60, actor_get_melee_movement);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(82557150, prop_reference_new);
H3_GAME_FUNCTION(82557338, prop_reference_attach_to_actor);
H3_GAME_FUNCTION(82557508, actor_prop_unlink);
H3_GAME_FUNCTION(82557A88, clump_find_target_of_object);
H3_GAME_FUNCTION(825622D8, actor_recent_values_reset);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::EngineOfMatch;
    using h3::native::ai::wishes::ForgetDestination;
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

    // One entry of a player's camera
    uint32_t Observer(const PPCContext& ctx, uint32_t player) { return TlsSlot(ctx, tls::kObservers) + player * 968; }

    using namespace h3::native::cseries::vectors;
    // Keeps a number between two others, also when the lower one is above the higher one: then it is the higher one
    double Limit(double value, double low, double high)
    {
        const double atLeast = value > low ? value : low;
        return atLeast < high ? atLeast : high;
    }

    // A number with a fraction and twice the usual size (8 bytes)
    double RealDouble(uint32_t at) { return std::bit_cast<double>(Load64(at)); }

    // The squads, groups in them and flocks of the AI in the tables of the current map
    constexpr uint32_t kTaskSize = 56, kFlockSize = 76;
    // What is known about one task of an AI objective
    uint32_t Task(const PPCContext& ctx, uint32_t objective, uint32_t task)
    {
        const uint32_t first = Load16(TlsElement(ctx, tls::kObjectives, objective, 10) + 2);
        return TlsSlot(ctx, tls::kTaskRecords) + uint32_t(int32_t(int16_t(first + task))) * kTaskSize;
    }
    // Can the AI's memory be used now?
    bool AiIsOn(const PPCContext& ctx) { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; }
}

// Goes on with the state of a multiplayer game once each tick: the wait before a round, the end of a round, the end of the game.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82117508, game_engine_update_round, {
    constexpr uint32_t kState = 57608, kRound = 57610;
    constexpr uint32_t kTicksLeft = 81208, kNextState = 81212, kEndShown = 81216, kScores = 66872;
    constexpr uint32_t kIsOver = 63528;  // in what is known about the whole game: it has ended; +20 who decides
    constexpr uint32_t kPlaying = 1, kRoundEnds = 2, kWaits = 3, kMostRounds = 31;
    constexpr uint32_t kFirstChoice = 65536 - 4104, kChoiceEnd = 65536 - 3752, kChoiceSize = 22;
    const auto Mode = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    const auto IsClient = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    // Only with one of the ten kinds of multiplayer games, and only where the game is decided
    if (EngineOfMatch(ctx) == 0 || IsClient())
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);

    if (Load8(TlsSlot(ctx, kGame) + kIsOver) == 0)
    {
        const uint32_t mode = Mode(), state = Load16(mode + kState);
        // In both of these states a clock runs down
        if (state == kRoundEnds || state == kWaits)
        {
            const int32_t left = int32_t(Load32(mode + kTicksLeft) - 1);
            Store32(mode + kTicksLeft, uint32_t(left));
            if (left <= 0 && state == kWaits)
            {
                // The wait is over: play
                if (!IsClient())
                    Store32(mode + kNextState, kPlaying);
            }
            else if (left <= 0 && Short(mode + kRound) < int32_t(kMostRounds))
            {
                // On to the next round, after a wait
                if (!IsClient())
                    Store32(mode + kNextState, kWaits);
                Call(ctx, base, clean_up_lists_clear, mode + kScores);
            }
            else if (left <= 0)
                Call(ctx, base, game_results_write);
        }
        // Change to the state that is wanted
        Call(ctx, base, round_go_to_wished_state);
        return ctx.r3.u32;
    }

    // The game has ended. This part is done only once
    if (Load8(Mode() + kEndShown) != 0)
        return ctx.r3.u32;
    Store8(Mode() + kEndShown, 1);
    Call(ctx, base, engine_state_note_change, 8u);
    if (Load16(Mode() + kState) == kPlaying)
    {
        // It ended in the middle of a round: decide who has won that one
        if (Load32(Mode() + kNextState) == kPlaying)
            Call(ctx, base, round_end, Call(ctx, base, game_engine_get_leader), 0u, 12u);
        if (Load32(Mode() + kNextState) != kPlaying)
            Call(ctx, base, round_go_to_wished_state);
    }
    // Work out the final places
    Call(ctx, base, round_restart);
    // Tell everybody
    match_news::Send(ctx, base, frame.Address(0), { .kind = match_news::kAnyGame, .which = match_news::any::kGameIsOver });

    // Then choose the next map, unless that was done
    if (Load8(kKeepsStatistics) == 0 || (Load8(kMatchStatistics) != 0 && Load8(kMatchStatistics + 1) != 0))
        return ctx.r3.u32;
    if (const uint32_t statistics = Call(ctx, base, game_engine_get_state); statistics != 0)
    {
        Store8(statistics + 1024, 0);
        Store8(Call(ctx, base, game_engine_get_state) + 1032, 1);
        Call(ctx, base, game_rules_note_change, 0x01000000u);
    }
    // While this is 0, the other threads leave the list alone
    Store8(kKeepsStatistics + 1, 0);
    Call(ctx, base, scores_update_places);
    const uint32_t chosen = Call(ctx, base, statistics_find_team);
    Store8(kMatchStatistics + 1060, 1);
    Store32(kMatchStatistics + 1064, Call(ctx, base, time_get_seconds, 0u));
    if (chosen == kNone)
    {
        // None was chosen by the players: mark the one that comes next in the list
        const uint32_t next = Call(ctx, base, session_find_console, kMatchStatistics, kOwnAddress);
        uint32_t i = 0;
        for (uint32_t at = kFirstChoice; at < kChoiceEnd; at += kChoiceSize, ++i)
            if (Load8(kMatchStatistics + at - 2) != 0)
                Store8(kMatchStatistics + at, i == next ? 1 : 0);
    }
    Store8(kKeepsStatistics + 1, 1);
    Store8(kMatchStatistics + 1, 1);
    Call(ctx, base, statistics_note_winner);
    return ctx.r3.u32;
})

// Prepares what a camera should show when it looks from an object: where it is, where it looks and what is up.
//   In:  r3 the object, or -1; r4 the direction to look (three numbers); r5 the wish for the camera, which gets everything
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822026E8, camera_wish_from_object, {
    // The wish: {bits, +4 where, +16 a shift, .., +36, +40, +44 forward, +56 up, +68 how it moves, .., +148 the time it takes}
    constexpr uint32_t kDistance = 0x82761454, kUnits = 4099, kSeatSize = 228;
    const uint32_t object = ctx.r3.u32, direction = ctx.r4.u32, wish = ctx.r5.u32;
    const uint32_t place = wish + 4, forward = wish + 44, up = wish + 56, moves = wish + 68;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);
    // Begin with nothing
    const double zero = Real(kZero), distance = Real(kDistance);
    StoreFloat(wish + 148, zero);
    Store32(wish, 0);
    Copy(wish + 16, kZeroVector, 12);
    StoreFloat(wish + 36, zero);
    Copy(forward, direction, 12);
    StoreFloat(wish + 40, distance);
    Copy(place, kZeroVector, 12);
    Copy(moves, kZeroVector, 12);
    // Any up that is at a right angle to forward
    Call(ctx, base, vector3d_up_perpendicular, forward, up);
    if (object != kNone)
    {
        const uint32_t data = Data(ctx, object);
        // Where its eyes are, and how fast it moves
        Call(ctx, base, unit_get_eye_place, object, place);
        Call(ctx, base, object_get_velocities, object, moves, 0u);
        const uint32_t vehicle = Load32(data + 16);
        if (vehicle == kNone)
        {
            // A biped on foot: its own up, if it can be asked for
            if ((ShiftBit(Load8(data + 154)) & 1) != 0)
            {
                const uint32_t from = frame.Address(0);
                Copy(from, place, 12);
                Call(ctx, base, eyes_lean, object, from, forward, up);
            }
        }
        else if ((ShiftBit(Load8(ObjectEntry(ctx, vehicle) + 3)) & kUnits) != 0)
        {
            // In a vehicle. The tag of the vehicle says for each seat whether the camera is fastened to it
            const uint32_t itsData = Data(ctx, vehicle), seat = uint32_t(Short(data + 582)) * kSeatSize;
            if ((Load32(Load32(TagData(Load32(itsData)) + 676) + seat) >> 7 & 1) != 0)
            {
                const uint32_t marker = frame.Address(80);
                // Fastened: the vehicle's model has a place for the camera
                if (int16_t(Call(ctx, base, object_markers_get, vehicle, names::kPrimaryTrigger, marker, 1u, 0u)) != 0)
                {
                    Copy(place, marker + 96, 12);
                    Copy(forward, marker + 60, 12);
                    Copy(up, marker + 84, 12);
                }
            }
            else
            {
                // Otherwise the direction turns with the vehicle: find it as the vehicle sees it, make an `up` that is right for
                // the vehicle, and turn both back
                const uint32_t matrix = frame.Address(16);
                Call(ctx, base, matrix4x3_from_forward_and_up, matrix, itsData + 96, itsData + 108);
                double m[3][3];
                for (uint32_t row = 0; row < 3; ++row)
                    for (uint32_t i = 0; i < 3; ++i)
                        m[row][i] = Real(matrix + 4 + row * 12 + i * 4);
                const auto ToVehicle = [&](uint32_t at) {
                    const Vector v = ReadVector(at);
                    const auto Along = [&](uint32_t row) {
                        return Single(m[row][0] * v.x + Single(m[row][2] * v.z + Single(m[row][1] * v.y)));
                    };
                    WriteVector(at, {Along(0), Along(1), Along(2)});
                };
                const auto ToWorld = [&](uint32_t at) {
                    const Vector v = ReadVector(at);
                    const auto Sum = [&](uint32_t i) {
                        return Single(m[0][i] * v.x + Single(m[2][i] * v.z + Single(m[1][i] * v.y)));
                    };
                    WriteVector(at, {Sum(0), Sum(1), Sum(2)});
                };
                ToVehicle(forward);
                Call(ctx, base, vector3d_up_perpendicular, forward, up);
                ToWorld(forward);
                ToWorld(up);
            }
        }
        // The wish is new
        Store32(wish, 1);
    }
    // Repair directions that aren't valid
    Call(ctx, base, camera_observer_repair, wish);
    return ctx.r3.u32;
})

// An AI objective consists of tasks ("defend the door"), and squads work on them. This chooses again which character leads those that work
// on one task: the one with the highest rank.
//   In:  r3 the objective; r4 the task; r5 why (0 = a character came, 1 = one has changed, 2 = one is gone); r6 the character
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825103B8, ai_task_choose_leader, {
    // The task: {its leader, .., +6 the lowest rank of those who work on it, +8 the highest}
    constexpr uint32_t kCame = 0, kIsGone = 2;
    const uint32_t objective = ctx.r3.u32, taskIndex = ctx.r4.u32, actor = ctx.r6.u32;
    const uint32_t why = uint32_t(int32_t(int16_t(ctx.r5.u32)));
    GuestFrame frame(ctx, base, 144);
    const uint32_t task = Task(ctx, objective, taskIndex), before = Load32(task);
    const auto Rank = [&](uint32_t who) { return Call(ctx, base, actor_get_general_properties_word_6, who); };
    if (actor != kNone)
    {
        const uint32_t its = Rank(actor);
        const int32_t number = int16_t(its), highest = Short(task + 8), lowest = Short(task + 6);
        if (why == kCame)
        {
            if (highest == -1)
            {
                // The first one that comes
                Store16(task + 8, its);
                Store16(task + 6, its);
                return ctx.r3.u32;
            }
            if (number > highest)
            {
                // A higher rank than all others: it leads
                Store32(task, actor);
                Store16(task + 8, its);
                return ctx.r3.u32;
            }
            // In the middle of the others: nothing changes
            if (number == highest || number >= lowest)
                return ctx.r3.u32;
            if (before != kNone)
            {
                Store16(task + 6, its);
                return ctx.r3.u32;
            }
        }
        // Neither the leader nor the one with the lowest rank: nothing changes
        else if (actor != before && number > lowest)
            return ctx.r3.u32;
    }

    // Look at all characters that work on it
    const uint32_t search = frame.Address(0);
    uint32_t highest = 0, lowest = 32767, best = kNone;
    bool leaderIsHere = false;
    int16_t count = 0;
    Call(ctx, base, ai_task_actor_iterator_new, objective, taskIndex, search);
    while (Call(ctx, base, ai_task_actor_iterator_next, search) != 0)
    {
        const uint32_t one = Load32(search), properties = Call(ctx, base, character_get_general_properties, Load32(Actor(ctx, one) + 92));
        const uint32_t its = properties != 0 ? Load16(properties + 6) : 0;
        if (one == before)
            leaderIsHere = true;
        else if (int16_t(its) > int16_t(highest))
            best = one;
        if (int16_t(highest) <= int16_t(its))
            highest = its;
        if (int16_t(lowest) > int16_t(its))
            lowest = its;
        ++count;
    }
    // Lets the tasks that are near know that somebody is gone (also of taskIndex team and rank that one was)
    const auto NoteLoss = [&] {
        const uint32_t its = Rank(actor);
        Call(ctx, base, task_begin_others_nearby, objective, taskIndex, uint32_t(Load16(Actor(ctx, actor) + 32)), its);
    };
    // Nobody works on it any more
    if (count == 0)
    {
        if (why == kIsGone)
            NoteLoss();
        Store32(task, kNone);
        Store16(task + 6, 0xFFFF);
        Store16(task + 8, 0xFFFF);
        return ctx.r3.u32;
    }
    const int32_t most = int16_t(highest), least = int16_t(lowest);
    if (most > least && why != kIsGone)
    {
        // Not all have the same rank: one of those with the highest leads
        if (before == kNone)
            Store32(task, best);
        else
        {
            const int32_t leaders = int16_t(Rank(before));
            if (leaderIsHere)
            {
                if (leaders != most)
                    Store32(task, best);
            }
            else
                Store32(task, leaders == most ? best : kNone);
        }
    }
    else if (!leaderIsHere && before != kNone)
        Store32(task, most == Short(task + 8) ? best : kNone);
    // Note the ranks for the next time
    Store16(task + 8, highest);
    Store16(task + 6, lowest);
    if (why != kIsGone)
        return ctx.r3.u32;
    ctx.r3.u64 = Load32(task);
    if (ctx.r3.u32 == kNone)
    {
        // Nobody leads now. If it was the leader who is gone, that makes the others afraid
        if (actor == before)
            Call(ctx, base, ai_task_begin_now, objective, taskIndex);
        NoteLoss();
    }
    else if (count == 1)
        Call(ctx, base, actor_key_slot_set, ctx.r3.u32, 16u, 1u, 3u);  // the last one knows that it is alone
    return ctx.r3.u32;
})

// Updates up to four lines of a display that come one after the other, such as medals: how far each has moved, and how much it can
// still be seen.
//   In:  r3 the four lines, 36 bytes each {in use, .., +12 since when, +16 shown, +20 which place it goes to, +24 which place it is
//        at, +28 the same but moving smoothly, +32 how much it can be seen}
// (name unconfirmed)
H3_REPLACE_INT(82134F08, display_lines_update, {
    constexpr uint32_t kLines = 4, kLineSize = 36, kCampaign = 1;
    constexpr uint32_t kMoveTime = 0x82033BC0, kStays = 0x82022BC4, kFades = 0x82026484, kCurve = 0x82000CE0;
    const uint32_t lines = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const auto Line = [&](uint32_t which) { return lines + which * kLineSize; };
    const auto InUse = [&](uint32_t line) { return Load8(line) != 0; };
    const auto IsShown = [&](uint32_t line) { return Load8(line + 16) != 0; };
    // Is there a new one? Then the others move one place further
    const double one = Real(kOne);
    uint32_t added = kNone;
    for (uint32_t i = 0; i < kLines; ++i)
        if (InUse(Line(i)) && !IsShown(Line(i)))
            added = i;
    if (added != kNone)
    {
        for (uint32_t i = 0; i < kLines; ++i)
            if (InUse(Line(i)) && IsShown(Line(i)))
                StoreFloat(Line(i) + 20, Single(Real(Line(i) + 20) + one));
        // The new one begins at the first place, now
        Store8(Line(added) + 16, 1);
        Store32(Line(added) + 12, Now(ctx));
    }

    // In the campaign there is room for three, elsewhere for four
    const double room = Float(Load32(TlsSlot(ctx, kGame) + 16) == kCampaign ? 3 : 4), outside = Single(room + one);
    const double step = Single(one / Single(Float(TicksPerSecond(ctx)) * Real(kMoveTime)));
    for (uint32_t i = 0; i < kLines; ++i)
    {
        const uint32_t line = Line(i);
        if (!InUse(line) || !IsShown(line))
            continue;
        // Go a step towards the place
        if (const double now = Real(line + 24), goal = Real(line + 20); now < goal)
        {
            const double next = Single(now + step);
            StoreFloat(line + 24, next > goal ? goal : next);
            if (Real(line + 24) > outside)
                StoreFloat(line + 24, outside);
        }
        // Between two places it is slow at first, then faster
        ctx.f1.f64 = Real(line + 24);
        Call(ctx, base, game_floor);
        const double whole = Single(ctx.f1.f64), part = Single(Real(line + 24) - whole);
        Fractions(ctx, part, RealDouble(kCurve));
        Call(ctx, base, game_pow);
        StoreFloat(line + 28, Single(Single(ctx.f1.f64) + whole));
        // On its way out it can be seen less and less
        double seen = one;
        if (whole == room)
            seen = Single(one - part);
        else if (whole > room)
            seen = Real(kZero);
        StoreFloat(line + 32, seen);
        // And it fades after some time
        const double second = Float(TicksPerSecond(ctx)), fadeTime = Single(second * Real(kFades));
        const uint32_t stays = ToWhole(Single(second * Real(kStays) + Real(kHalf)));
        const double faded = ClampToUnit(Single(Float(int32_t(Now(ctx) - stays - Load32(line + 12))) / fadeTime));
        StoreFloat(line + 32, Single(Single(one - faded) * Real(line + 32)));
        if (Real(line + 32) < Real(kAlmostNothing))
            Store8(line, 0);
    }
    return ctx.r3.u32;
})

// Decides again which squad works on which task of an AI objective.
//   In:  r3 the objective
//   Out: r3 = 1, or 0 if there is nothing to do
// (name unconfirmed)
H3_REPLACE_INT(8250D890, objective_share_out_tasks, {
    constexpr uint32_t kSquadSize = 176, kTaskDefinitionSize = 204, kNoSquad = 0xFFFF, kHasSquad = 64;
    const uint32_t objective = ctx.r3.u32, objectives = Load32(Load32(kScenario) + 1824);
    const uint32_t plan = TlsElement(ctx, tls::kObjectives, objective, 10);
    // It has two lists of objectives, which begin at +4 and +6
    if (Load8(plan + 8) == 0 || (Load16(plan + 4) == kNoSquad && Load16(plan + 6) == kNoSquad))
        return 0;
    GuestFrame frame(ctx, base, 139088);
    const uint32_t counts = frame.Address(0), places = frame.Address(800), more = frame.Address(4992);
    // Begin with empty lists
    Call(ctx, base, memory_fill, places, 0u, 4188u);
    Call(ctx, base, memory_fill, counts, 0u, 800u);
    const uint32_t definition = objectives + objective * 20;
    const auto Parent = [&](uint32_t task) { return Short(Load32(definition + 12) + task * kTaskDefinitionSize + 146); };
    // For each task: {how many characters, .., +4 the highest rank there, +6 a bit}
    const int32_t tasks = int32_t(Load32(definition + 8));
    for (int32_t i = 0; i < tasks; ++i)
    {
        const uint32_t task = Task(ctx, objective, uint32_t(i)), count = counts + uint32_t(i) * 8;
        Store16(count + 4, Load16(task + 8));
        Store8(count + 6, Load16(task + 10) >> 2 & 1);
    }
    // Tasks can be parts of other tasks: the highest rank also counts for those, if theirs is lower or if they have none
    for (int32_t i = 0; i < tasks; ++i)
    {
        const uint32_t most = Load16(counts + uint32_t(i) * 8 + 4);
        if (most == kNoSquad)
            continue;
        for (int32_t parent = Parent(uint32_t(i)); parent != -1; parent = Parent(uint32_t(parent)))
        {
            const uint32_t at = counts + uint32_t(parent) * 8 + 4;
            if (Short(at) != -1 && Short(at) >= int16_t(most))
                break;
            Store16(at, most);
        }
    }
    // Count who works on each task already, also for the tasks that it is a part of
    const auto Squad = [&](uint32_t which) { return TlsElement(ctx, tls::kSquads, which, kSquadSize); };
    for (uint32_t which = Load16(plan + 4); which != kNoSquad; which = Load16(Squad(which) + 168))
    {
        const uint32_t squad = Squad(which);
        for (int32_t i = Short(squad + 98); i != -1; i = Parent(uint32_t(i)))
        {
            const uint32_t task = Task(ctx, objective, uint32_t(i)), count = counts + uint32_t(i) * 8;
            Store16(task + 10, Load16(task + 10) | kHasSquad);
            Store16(count, Load16(count) + Load16(squad + 20));
        }
    }
    // Now give the tasks out
    Call(ctx, base, objective_distribute_squads, uint32_t(int32_t(int16_t(objective))), kNone, counts, more, places);
    // Then the objectives of both lists that have got a new one (+170) begin with it
    for (const uint32_t list : {4u, 6u})
        for (uint32_t which = Load16(plan + list); which != kNoSquad;)
        {
            const uint32_t squad = Squad(which), next = Load16(squad + 168);
            if (Load8(squad + 170) != 0)
                Call(ctx, base, squad_begin_task, uint32_t(int32_t(int16_t(which))));
            which = next;
        }
    return 1;
})

// Chooses which other creature of its flock a creature follows: one in front of it, and not too far away. It rather keeps the one
// that it has.
//   In:  r3 the flock; r4 the creature (an object)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8255C048, creature_choose_whom_to_follow, {
    constexpr uint32_t kFlockDefinitionSize = 72, kNoFlock = 0xFFFF, kIsCreature = 1, kIsDead = 4;
    constexpr uint32_t kNearPart = 0x8273C0B0, kKeepPart = 0x8273D02C, kKeepMore = 0x8202B128;
    const uint32_t flock = TlsElement(ctx, tls::kFlocks, ctx.r3.u32, kFlockSize), creature = ctx.r4.u32, data = Data(ctx, creature);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t tag = TagData(Load32(flock + 4));
    const uint32_t own = Load32(data + 368) == kIsCreature ? data + uint32_t(Short(data + 374)) : 0;
    // The map says which flock this one follows
    const uint32_t definition = Load32(Load32(kScenario) + 1552) + uint32_t(Short(flock + 2)) * kFlockDefinitionSize;
    if (Load16(definition + 70) == kNoFlock)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 224);
    const uint32_t creatures = frame.Address(0), origin = frame.Address(8), vector = frame.Address(24), search = frame.Address(52);
    Call(ctx, base, object_get_origin, creature, origin);
    Call(ctx, base, object_get_orientation, creature, vector, 0u);
    // Forget the one before if it is dead
    if (const uint32_t followed = Load32(own + 32); followed != kNone && (Load32(Data(ctx, followed) + 276) & kIsDead) != 0)
        Store32(own + 32, kNone);
    // Find that flock among those that are alive
    if (AiIsOn(ctx))
        BeginTableSearch(search, TlsSlot(ctx, tls::kFlocks));
    uint32_t handle;
    for (;;)
    {
        if (!AiIsOn(ctx))
            return ctx.r3.u32;
        const uint32_t entry = Call(ctx, base, data_iterator_next, search);
        handle = Load32(search + 4);
        if (entry == 0)
            return ctx.r3.u32;
        if (Load8(entry + 16) != 0 && Load16(entry + 2) == Load16(definition + 70))
            break;
    }

    // Give each of its creatures a mark, and keep the one with the highest
    const double zero = Real(kZero), one = Real(kOne);
    Store32(creatures + 4, kNone);
    Store32(creatures, Load32(TlsElement(ctx, tls::kFlocks, handle, kFlockSize) + 8));
    uint32_t best = kNone;
    double bestMark = zero;
    if (Call(ctx, base, swarm_creature_iterator_next, creatures) != 0)
    {
        const double sight = Real(tag + 36), closeBy = Single(sight * Real(kNearPart));
        const uint32_t before = Load32(own + 32);
        const Vector from = ReadVector(origin), forward = ReadVector(vector);
        do
        {
            const uint32_t other = Load32(creatures + 4);
            const bool isBefore = other == before;
            Call(ctx, base, object_get_origin, other, vector);
            const Vector to = ReadVector(vector);
            Vector way{Single(to.x - from.x), Single(to.y - from.y), Single(to.z - from.z)};
            double distance = Single(std::sqrt(Single(way.x * way.x + Single(way.z * way.z + Single(way.y * way.y)))));
            // Make the way one long. Two at the same place have none
            if (std::fabs(distance) < Real(kAlmostNothing))
                distance = zero;
            else
            {
                const double by = Single(one / distance);
                way = {Single(by * way.x), Single(way.y * by), Single(way.z * by)};
            }
            const double ahead = Single(forward.x * way.x + Single(forward.z * way.z + Single(forward.y * way.y)));
            // How near: 1 = close by, 0 = as far as it can see. The one before may be a bit further away
            double near = zero;
            if ((distance < sight || (isBefore && distance < Single(sight * Real(kKeepPart)))) && !(distance > sight))
                near = distance < closeBy ? one : ClampToUnit(Single(Single(sight - distance) / Single(sight - closeBy)));
            // Nearness counts twice. In front or right behind is better than at the side
            double mark = Single(near * Real(kTwo) + std::fabs(ahead));
            if (isBefore)
                mark = Single(mark * Real(kKeepMore));
            if (mark > bestMark)
            {
                bestMark = mark;
                best = other;
            }
        } while (Call(ctx, base, swarm_creature_iterator_next, creatures) != 0);
    }
    // A new one: note it, and start its clock anew
    if (Load32(own + 32) != best)
    {
        Store16(own + 38, 0);
        Store32(own + 32, best);
    }
    return ctx.r3.u32;
})

// Works out how a flying character that stays upright (such as a Sentinel) is turned: its forward and its up. If it may tilt, its up goes
// to the wanted one little by little.
//   In:  r3 what it remembers {.., +100 the up that it wants}; r4 the address for forward; r5 the address for up; r6 the character's
//        movement in this tick {.., +12 bits, .., +260 its forward now, +272 its up now}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B1B38, flying_character_get_axes_upright, {
    constexpr uint32_t kMayTilt = 0x40, kForward = 0x8203AACC, kUp = 0x8203AAE4, kTurnSpeed = 0x82058944;
    const uint32_t state = ctx.r3.u32, forwardOut = ctx.r4.u32, upOut = ctx.r5.u32, movement = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const double zero = Real(kZero);
    const auto Normalize = [&](uint32_t at) {
        Call(ctx, base, vector3d_normalize, at);
        return ctx.f1.f64;
    };
    if ((Load32(movement + 12) & kMayTilt) == 0)
    {
        // It stays level: forward without its height, and straight up
        Copy(forwardOut, movement + 260, 12);
        Copy(upOut, kUp, 12);
        StoreFloat(forwardOut + 8, zero);
        if (Normalize(forwardOut) == zero)
            Copy(forwardOut, kForward, 12);
        return ctx.r3.u32;
    }
    const uint32_t up = frame.Address(0), vector = frame.Address(16), turned = frame.Address(32);
    const Vector itsUp = ReadVector(movement + 272), itsForward = ReadVector(movement + 260);
    Copy(up, state + 100, 12);
    Vector now = ReadVector(up);
    // Turn the up that it has towards the wanted one (now), a bit in each tick, around the direction at right angles to both
    WriteVector(vector, Cross(itsUp, now));
    bool isThere = false;
    if (Normalize(vector) == zero)
    {
        const double same = Single(itsUp.x * now.x + Single(itsUp.z * now.z + Single(itsUp.y * now.y)));
        // No axis: both ups are the same (it is there already), or opposite. Then any axis will do
        if (same > zero)
            isThere = true;
        else
            Copy(vector, movement + 272, 12);
    }
    if (!isThere)
    {
        // How far it may turn in one tick, and the sine and cosine that turning needs
        const double angle = Single(SecondsPerTick(ctx) * Real(kTurnSpeed));
        Copy(turned, movement + 272, 12);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        const double sine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        Fractions(ctx, sine, cosine);
        Call(ctx, base, vector3d_rotate_about_axis, turned, vector);
        // Has it gone past the goal? Then the goal itself is taken
        const Vector axis = ReadVector(vector), side = Cross(ReadVector(turned), now);
        if (Single(side.x * axis.x + Single(side.z * axis.z + Single(side.y * axis.y))) > zero)
        {
            Copy(up, turned, 12);
            now = ReadVector(up);
        }
    }
    // Forward: as before, but at right angles to the new up
    WriteVector(vector, Cross(now, Cross(itsForward, now)));
    // It would look straight along its up: try to get a forward from its old up, or else take the usual directions
    if (Normalize(vector) == zero)
    {
        WriteVector(vector, Cross(now, Cross(now, itsUp)));
        if (Normalize(vector) == zero)
        {
            Copy(upOut, kUp, 12);
            Copy(forwardOut, kForward, 12);
            return ctx.r3.u32;
        }
    }
    Copy(forwardOut, vector, 12);
    Copy(upOut, up, 12);
    return ctx.r3.u32;
})

// Lets a character of the AI begin to charge at its enemy, if it is one of those that do.
//   In:  r3 the character; r4 what it does now {.., +12 the kind of target, +16 .., +36 until when, .., +74 and +76 which
//        animations, +80 and +84 how far away for each}; r5 1 = at once
//   Out: r3 = 1 if it charges
// (name unconfirmed)
H3_REPLACE_INT(8252CF50, actor_begin_charge, {
    constexpr uint32_t kIsFlying = 1, kIsBusy = 2, kMayFly = 1, kNoAnimation = 0xFFFF;
    constexpr uint32_t kLongTime = 0x82022850, kExtraWay = 0x8203385C, kVehicleKind = 4, kLongKind = 36;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, atOnce = ctx.r5.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t properties = Call(ctx, base, actor_get_charge_properties, handle), data = Data(ctx, Load32(actor + 20));
    // Not while it is in the air and busy; and only some can do it in the air
    const uint32_t bits = Load8(data + 21);
    if ((bits & kIsFlying) != 0 && ((bits & kIsBusy) != 0 || (Load32(properties) & kMayFly) == 0))
        return 0;
    if (properties == 0)
        return 0;
    // Which animation it can begin with, which comes then, and the ways that they go
    const uint32_t first = frame.Address(16), second = frame.Address(18), firstWay = frame.Address(32), secondWay = frame.Address(36);
    const double zero = Real(kZero), half = Real(kHalf);
    const auto Forget = [&] {
        Store16(first, 0);
        Store16(second, 0);
        StoreFloat(firstWay, zero);
        StoreFloat(secondWay, zero);
    };
    // Half an animation, for one that goes both ways
    const auto Half = [&](uint32_t at) { return uint32_t(Short(at) / 2); };
    Forget();
    double seconds = Real(properties + 20);
    // For how long it may try
    if (Load8(state + 12) == kVehicleKind && Load16(state + 16) == kLongKind)
        seconds = Real(kLongTime);
    Store16(state + 40, 0xFFFF);
    Store32(state + 36, ToWhole(Single(Float(TicksPerSecond(ctx)) * seconds + half)) + Now(ctx));
    const uint32_t isFlying = Load8(data + 21) & 1;
    StoreFloat(state + 84, zero);
    Store16(state + 76, 0);
    Store8(state + 70, 0);
    Store8(state + 45, isFlying);
    StoreFloat(state + 80, Real(properties + 12));
    // The jump at the end of the charge
    double way;
    Store32(frame.Address(4), secondWay);
    // Which animation fits? "first" goes one way only, "second" there and back
    if (True(Call(ctx, base, actor_get_melee_movement, handle, atOnce, 0u, isFlying, 0u, first, firstWay, second)))
    {
        if (const uint32_t animation = Load16(first); animation != kNoAnimation)
        {
            way = Real(firstWay);
            Store16(state + 74, animation);
        }
        else if (True(atOnce))
        {
            way = zero;
            Store16(state + 74, 0);
        }
        else
        {
            way = Single(Real(secondWay) * half);
            Store16(state + 74, Half(second));
        }
    }
    else
    {
        way = Real(firstWay);
        Store16(state + 74, 0);
    }
    Store8(state + 71, 0);
    // The run before it
    if (!True(atOnce))
    {
        const uint32_t moves = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
        const double extra = moves != 0 ? Single(Real(moves + 4) + Real(kExtraWay)) : zero;
        way = Single(extra + way);
        const double wanted = Real(state + 80);
        StoreFloat(state + 80, wanted > way ? wanted : way);
        StoreFloat(firstWay, zero);
        StoreFloat(secondWay, zero);
        Store16(second, 0);
        Store16(first, 0);
        Store32(frame.Address(4), secondWay);
        if (True(Call(ctx, base, actor_get_melee_movement, handle, atOnce, 0u, uint32_t(Load8(state + 45)), 1u, second, firstWay, first)))
        {
            if (const uint32_t animation = Load16(second); animation != kNoAnimation)
            {
                Store16(state + 76, animation);
                StoreFloat(state + 84, Single(Real(firstWay) + extra));
            }
            else
            {
                const double itsWay = Single(Single(Real(secondWay) * half) + extra);
                Store16(state + 76, Half(first));
                StoreFloat(state + 84, itsWay);
            }
        }
    }
    // If it has a way that is ready, forget that, unless the way leads to this same enemy
    const uint32_t now = Actor(ctx, handle);
    const bool hasWay = Load8(now + 1836) != 0 && Load16(now + 1828) == 1;
    const bool isToEnemy = Load16(actor + 1724) == 4 && Load32(actor + 1728) == Load32(actor + 1196);
    if (hasWay && !isToEnemy)
    {
        ForgetDestination(ctx, base, now);
    }
    return 1;
})

// Goes through what can happen to one part of an object when it is damaged, and starts what hasn't happened yet: at once, or after a
// time.
//   In:  r3 the model's data {.., +200 the parts}; r4 the object; r5 is passed on; r6 where it was hit (one byte); r7 which part;
//        r8 the damage {.., +48 bits}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8233BC50, object_part_start_effects, {
    constexpr uint32_t kPartSize = 68, kEffectSize = 136;
    // Bits of the effect {.., +8 bits, +12 how much damage it takes, .., +82 the rule, +84 its number, +96 the wait, +112 what else
    // begins, +124 the chance, +132 the strength}
    constexpr uint32_t kForStrong = 0x200000, kNotByForce = 0x1000000, kOnlyByForce = 0x800000;
    constexpr uint32_t kByForce = 0x200, kAtOnce = 0x400;  // bits of the damage
    const uint32_t model = ctx.r3.u32, object = ctx.r4.u32, passed = ctx.r5.u32, where = ctx.r6.u32;
    const uint32_t part = ctx.r7.u32, damage = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t definition = Load32(model + 200) + part * kPartSize, data = Data(ctx, object);
    // What the object remembers for the part: {a bit for each effect that has begun, +2, +3 where it was hit, +4 the ticks that are left
    // (12 bits) and the effect that waits (4 bits)}
    const uint32_t state = data + uint32_t(Short(data + 328)) + part * 8;
    const double zero = Real(kZero), one = Real(kOne);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 12)); ++i)
    {
        const uint32_t effect = Load32(definition + 16) + i * kEffectSize, bit = ShiftBit(i);
        if ((Load16(state) & bit) != 0 || Real(effect + 12) != zero)
            continue;
        if (const int32_t rule = Short(effect + 82); (rule == 1 && Load32(effect + 84) != 0) || (rule == 2 && Load32(effect + 84) == 0))
            continue;
        // Some happen only now and then
        if (Real(effect + 124) != zero && NextRandomUnit(TlsSlot(ctx, kRandomSeed)) < Real(effect + 124))
            continue;
        // Some effects are only for weak hits, others only for strong ones
        const double strength = Real(effect + 132);
        const bool forStrong = (Load32(effect + 8) & kForStrong) != 0;
        if ((strength < one && forStrong) || (strength > one && !forStrong))
            continue;
        // Some effects only come from being pushed hard, others never do
        const uint32_t bits = Load32(damage + 48);
        if ((Load32(effect + 8) & ((bits & kByForce) != 0 ? kNotByForce : kOnlyByForce)) != 0)
            continue;
        if (!(Real(effect + 96) > zero) || (bits & kAtOnce) != 0)
        {
            // It begins now
            Store16(state, Load16(state) | bit);
            Call(ctx, base, damage_part_answer, model, object, passed, where, part, i, damage);
            continue;
        }
        // It begins later. Only one can wait: if there is another one, that begins now
        const uint32_t waits = Load16(state + 4), other = waits >> 12;
        if ((waits & 0xFFF) != 0 && other != i && (Load16(state) & ShiftBit(other)) == 0)
        {
            Store16(state, Load16(state) | bit);
            Call(ctx, base, damage_part_answer, model, object, passed, uint32_t(Load8(state + 3)), part, other, damage);
        }
        const uint32_t left = Load16(state + 4) & 0xFFF;
        Store8(state + 3, where);
        Store16(state + 4, left | i << 12);
        Call(ctx, base, object_wake, object);
        if (const uint32_t now = Load16(state + 4); (now & 0xFFF) == 0)
        {
            const double wait = Real(effect + 96);
            const uint32_t ticks = ToWhole(Single(Float(TicksPerSecond(ctx)) * wait + Real(kHalf)));
            Store16(state + 4, (ticks & ~0xF000u) | (now & 0xF000));
            // While it waits, something else can be seen
            ctx.r3.u64 = Load32(effect + 112);
            if (ctx.r3.u32 != kNone)
            {
                const uint32_t how = Load32(effect + 8) >> 20 & 1;
                Call(ctx, base, object_begin_effect, ctx.r3.u32, object, passed, Load32(effect + 116), how, 0u);
                Call(ctx, base, object_tell_damage_answer, object, part, i, 1u);
            }
        }
    }
    Store8(state + 2, 255);
    return ctx.r3.u32;
})

// Sends the settings of a network game to the players that don't have the newest ones: to some only what has changed, to others
// everything.
//   In:  r3 the session {.., +8 the connections, .., +16 which one this is, .., +32 bits for the players, +40 the newest settings,
//        .., +9560 the ones before}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823D0E90, session_send_parameters, {
    constexpr uint32_t kConnectionSize = 4328, kPlayerSize = 280, kKnownSize = 12, kKind = 26, kIsReady = 7, kMessageSize = 10184;
    constexpr uint32_t kSessionState = 424440, kIsEnding = 9, kWantsMore = 1u << 26;
    const uint32_t session = ctx.r3.u32, players = session + 32;
    GuestFrame frame(ctx, base, 20464);
    const uint32_t changes = frame.Address(0), everything = frame.Address(10192);
    Call(ctx, base, parameters_clear, changes);
    Call(ctx, base, parameters_clear, everything);
    const auto ConnectionOf = [&](uint32_t player) { return Load32(session + (player + 1592) * kKnownSize); };
    const auto Connection = [&](uint32_t which) { return Load32(session + 8) + which * kConnectionSize; };
    // Is the last message still on its way? Then the connection notes that more is to come
    const auto IsBusy = [&](uint32_t which) {
        return True(Call(ctx, base, connection_is_too_full, Load32(session + 8), Load32(session + 16), which, kKind));
    };
    const auto NoteMore = [&](uint32_t which) {
        const uint32_t data = Connection(which) + 56;
        if (Load32(data + 2572) == 5 && (Load64(data + 4320) & kWantsMore) == 0)
            Store64(data + 4320, Load64(data + 4320) | kWantsMore);
    };
    // Who needs which of the two? {+19100 a player that needs nothing, +19108 the number of the settings that they have}
    uint32_t needChanges = 0, needAll = 0;
    for (uint32_t i = Call(ctx, base, bit_vector16_first_set, players); i != kNone; i = Call(ctx, base, bit_vector16_next_set, players, i))
    {
        const uint32_t connection = ConnectionOf(i), known = Load32(session + i * kKnownSize + 19108);
        // Leave out those that aren't connected, not ready, or that have the newest settings already
        if (connection == kNone || int32_t(Load32(session + i * kPlayerSize + 108)) < 4 ||
            Load8(session + i * kKnownSize + 19100) != 0 || Load32(Connection(connection) + 2728) != kIsReady ||
            known == Load32(session + 40))
            continue;
        if (IsBusy(connection))
        {
            NoteMore(connection);
            continue;
        }
        if (Load32(session + kSessionState) == kIsEnding)
            continue;
        // Has it exactly the settings before these? Then the changes are enough
        if (known != kNone && known == Load32(session + 9560))
            needChanges |= ShiftBit(i);
        else
            needAll |= ShiftBit(i);
    }
    // Write the messages that are needed
    if (needAll != 0)
        Call(ctx, base, session_write_membership_change, players, session + 40, 0u, everything);
    if (needChanges != 0)
        Call(ctx, base, session_write_membership_change, players, session + 40, session + 9560, changes);
    // And send them
    for (uint32_t i = Call(ctx, base, bit_vector16_first_set, players); i != kNone; i = Call(ctx, base, bit_vector16_next_set, players, i))
    {
        const uint32_t connection = ConnectionOf(i), bit = ShiftBit(i);
        if (((needChanges | needAll) & bit) == 0)
            continue;
        const uint32_t message = (needChanges & bit) != 0 ? changes : everything;
        if (Load32(Connection(connection) + 2728) != kIsReady)
            continue;
        if (IsBusy(connection))
        {
            NoteMore(connection);
            continue;
        }
        // From now on it counts as having them; the message is sent until it arrives
        Store32(session + i * kKnownSize + 19108, Load32(session + 40));
        if (connection != kNone)
            Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 0u, kKind, kMessageSize, message);
    }
    if (needAll != 0 || needChanges != 0)
    {
        // Remember what was sent, with a number that says whether it is the same
        Call(ctx, base, memory_copy, players + 9528, players + 8, 9520u);
        Store32(players + 19048, Call(ctx, base, session_membership_hash, kNone, players + 9528));
    }
    return ctx.r3.u32;
})

// Updates an AI objective once each tick: counts who works on each of its tasks, and looks after each task.
//   In:  r3 the objective
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8250D248, objective_update, {
    constexpr uint32_t kSquadSize = 176, kIsAwake = 0x80, kLostLeader = 4, kLossTime = 0x82022850;
    const uint32_t objective = ctx.r3.u32;
    const auto Objective = [&] { return TlsElement(ctx, tls::kObjectives, objective, 10); };
    if (Load8(Objective() + 8) == 0)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t scenario = Load32(kScenario), definition = Load32(scenario + 1824) + objective * 20;
    // Count anew
    for (int32_t i = 0; i < int32_t(Load32(definition + 8)); ++i)
        Store16(Task(ctx, objective, uint32_t(i)) + 28, 0);
    int16_t awake = 0;
    const auto Squad = [&](uint32_t which) { return TlsElement(ctx, tls::kSquads, which, kSquadSize); };
    for (uint32_t which = Load16(Objective() + 4); which != 0xFFFF; which = Load16(Squad(which) + 168))
    {
        // {.., +2 bits, .., +20 how many characters, .., +96 its objective, +98 its task there}
        const uint32_t squad = Squad(which);
        const int32_t itsObjective = Short(squad + 96), itsTask = Short(squad + 98);
        if (itsObjective >= 0 && itsObjective < int32_t(Load32(scenario + 1820)) && itsTask >= 0 &&
            itsTask < int32_t(Load32(Load32(scenario + 1824) + uint32_t(itsObjective) * 20 + 8)))
        {
            const uint32_t task = Task(ctx, uint32_t(itsObjective), uint32_t(itsTask));
            Store16(task + 28, Load16(task + 28) + Load16(squad + 20));
        }
        if ((Load16(squad + 2) & kIsAwake) != 0)
            ++awake;
    }
    for (uint32_t which = Load16(Objective() + 6); which != 0xFFFF; which = Load16(Squad(which) + 168))
        if ((Load16(Squad(which) + 2) & kIsAwake) != 0)
            ++awake;
    for (int32_t i = 0; i < int32_t(Load32(definition + 8)); ++i)
    {
        // Did somebody begin with this task just now? Then its script runs
        Call(ctx, base, ai_task_on_entry, objective & 0xFFFF, uint32_t(i));
        const uint32_t task = Task(ctx, objective, uint32_t(i));
        if ((Load16(task + 10) & kLostLeader) != 0)
        {
            // The loss of its leader is forgotten after some time
            const int32_t limit = ppc::Fctiwz(Single(Float(TicksPerSecond(ctx)) * Real(kLossTime) + Real(kHalf)));
            if (int32_t(Now(ctx) - Load32(task + 12)) > limit)
                Store16(task + 10, Load16(task + 10) & ~kLostLeader);
        }
        // Look after its leader
        Call(ctx, base, ai_task_update_leader, objective, uint32_t(i));
    }
    // None of its squads is awake: it needs no more updates
    if (awake == 0)
        Store8(Objective() + 8, 0);
    return ctx.r3.u32;
})

// Works out how fast a flying character moves: what it wants itself, plus what its animation adds.
//   In:  r3 the skeleton's data; r4 the character's movement in this tick {.., +4 1 = done, +8 its physics tag, .., +24, +28 the
//        animation, +32 the size, .., +40 f1, .., +236 the direction wanted, .., +336 the speed, +340 the result, +352 and +356 how
//        quickly it gets there}; f1 the angle by which it leans; f2 how far it crouches (0 to 1)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820E24A0, flying_character_get_velocity, {
    constexpr uint32_t kShakes = 0x828C426B, kShakeSize = 0x8203385C;
    const uint32_t skeleton = ctx.r3.u32, movement = ctx.r4.u32, result = movement + 340;
    const double crouched = ctx.f2.f64, one = Real(kOne), zero = Real(kZero);
    StoreFloat(movement + 40, ctx.f1.f64);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t tag = Load32(movement + 8);
    Store8(movement + 4, 1);
    // How much of the full speed is wanted
    const Vector wanted = ReadVector(movement + 236);
    const double length = Single(std::sqrt(Single(wanted.z * wanted.z + Single(wanted.x * wanted.x + Single(wanted.y * wanted.y)))));
    const double most = length < one ? length : one, missing = Single(one - most);
    double part = one;
    // Slower when it crouches: the tag has the part of the speed that is left
    if (const double slowest = Real(tag + 172); slowest > zero)
    {
        if (crouched == one)
            part = slowest;
        else if (crouched > zero)
            part = Single(Single(slowest - one) * crouched + one);
    }
    // From the tag: the highest speeds forward and to the side, and how quickly it speeds up (+156) or slows down (+160)
    const double size = Real(movement + 32), speed = Single(Real(movement + 336) * part);
    const double quick = Single(Single(one - missing) * Real(tag + 156) + Single(Real(tag + 160) * missing));
    const double sideways = Single(Single(Real(tag + 152) * size) * speed);
    const double forward = Single(Single(Real(tag + 148) * size) * speed);
    const double quickness = Single(Single(quick * size) * speed);
    StoreFloat(movement + 352, quickness);
    StoreFloat(movement + 356, quickness);
    WriteVector(result, {Single(wanted.x * forward), Single(wanted.y * sideways), Single(wanted.z * sideways)});
    // What the animation itself moves
    const uint32_t moved = frame.Address(8), direction = frame.Address(24);
    Call(ctx, base, animation_layers_velocity_get, Load32(movement + 28), skeleton, moved, frame.Address(0));
    const double sizeNow = Real(movement + 32);
    const Vector step{Single(Real(moved) * sizeNow), Single(Real(moved + 4) * sizeNow), Single(Real(moved + 8) * sizeNow)};
    WriteVector(moved, step);
    Copy(direction, moved, 12);
    Call(ctx, base, vector3d_normalize, direction);
    // In its direction the animation decides: take away what the steps do there, and add what it does
    const Vector along = ReadVector(direction), own = ReadVector(result);
    const double same = ppc::Neg(Single(own.x * along.x + Single(own.y * along.y + Single(own.z * along.z))));
    WriteVector(result, {Single(same * along.x + own.x), Single(along.y * same + own.y), Single(along.z * same + own.z)});
    const Vector without = ReadVector(result);
    WriteVector(result, {Single(without.x + step.x), Single(without.y + step.y), Single(without.z + step.z)});
    if (Load8(kShakes) != 0)
    {
        // For tests: shakes it in all directions, in a pattern that comes from the bits of the time
        const uint32_t bits = Now(ctx) * Load32(movement + 24);
        const double half = Real(kHalf), minusOne = Real(kMinusOne), shake = Real(kShakeSize);
        const auto Pattern = [&](uint32_t first) {
            const double on = (bits & first) != 0 ? one : zero, way = (bits & first << 3) != 0 ? one : minusOne;
            return Single(Single(((bits & first << 6) != 0 ? one : half) * Single(way * on)) * shake);
        };
        const Vector now = ReadVector(result);
        WriteVector(result, {Single(now.x + Single(Pattern(1) * forward)), Single(now.y + Single(Pattern(2) * sideways)),
                             Single(now.z + Single(Pattern(4) * sideways))});
    }
    return ctx.r3.u32;
})

// Chooses the picture (surface) that is drawn into. There are four at a time, with numbers 0 to 3.
//   In:  r3 the graphics device; r4 which of the four; r5 the picture, or 0 for none
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214CAB0, device_set_render_target, {
    // Places in the device: the pictures (and at the fifth place the one for the depth), the same as they were before, which colors
    // of each may be written, whether numbers above 1 are wanted, and the bits for the graphics chip that are made of all that
    constexpr uint32_t kTargets = 12432, kDepth = 12448, kBefore = 12720, kColors = 11852, kIsWide = 12020, kColorInfo = 10372;
    constexpr uint32_t kColorMask = 10460, kModes = 10940, kDepthModes = 10943, kChanged = 16, kFormatBits = 0x000F0000;
    const uint32_t device = ctx.r3.u32, which = ctx.r4.u32, surface = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const auto NoteChange = [&](uint64_t bits) { Store64(device + kChanged, Load64(device + kChanged) | bits); };
    Store32(device + kTargets + which * 4, surface);
    if (surface != 0)
    {
        // The chip has the first one apart from the other three
        const uint32_t place = which == 0 ? 0 : which + 1;
        const uint64_t bit = uint64_t(1) << 63 >> ((7 + place) & 0xFF);
        Store32(device + kColorInfo + place * 4, Load32(surface + 28));
        ctx.r3.u64 = Load64(device + kChanged);
        NoteChange(bit);
        const uint32_t wide = Load32(device + kIsWide + which * 4), info = Load32(surface + 28), format = info >> 16 & 15;
        if ((format == 2 || format == 3 || format == 10 || format == 12) && (info >> 19 & 1) != wide)
        {
            // The picture's way to store numbers has two forms: take the one that is wanted
            const uint32_t narrow = wide - 1;
            const uint32_t form = (((format + 3) << 1 & ~narrow) | ((format >> 1) - 3 & narrow)) << 16 & kFormatBits;
            Store32(surface + 28, (info & ~kFormatBits) | form);
            Store32(device + kColorInfo + place * 4, (Load32(device + kColorInfo + place * 4) & ~kFormatBits) | form);
            ctx.r3.u64 = bit;
            NoteChange(bit);
        }
    }
    if (which == 0)
    {
        const uint32_t modes = Load8(device + kDepthModes) & ~4u;
        Store8(device + kDepthModes, modes);
        uint32_t sized = surface;
        if (surface != 0)
        {
            // Three formats keep their numbers in a way that the chip has to know of
            if (const uint32_t format = Load16(surface + 28) & 15; format == 5 || format == 7 || format == 15)
            {
                Store8(device + kDepthModes, modes | 4);
                NoteChange(1u << 20);
            }
        }
        else
            sized = Load32(device + kDepth);
        // The size of the picture is the size of the area to draw
        if (sized != 0)
            Call(ctx, base, device_set_view_area, device, sized);
        // Can the chip draw both this and the next step in one go? Only if the pictures stay the same
        const auto CanStay = [&] {
            const uint32_t bits = Load8(device + kModes);
            if (Load32(device + 12708) != 0 || (bits & 0x0C) != 0 || Load8(device + 12179) != 0)
                return false;
            if ((bits & 0x10) != 0)
                return true;
            if ((bits & 0x20) == 0)
                return false;
            for (uint32_t i = 0; i < 20; i += 4)
                if (const uint32_t now = Load32(device + kTargets + i); now != 0 && now != Load32(device + kBefore + i))
                    return false;
            return true;
        };
        const uint32_t stays = CanStay() ? 1 : 0;
        Store8(device + kModes, (Load8(device + kModes) & ~1u) | stays);
    }
    else if (which > 3)
        return ctx.r3.u32;
    // Which colors are written: four bits for each picture
    const uint32_t colors = Load32(device + kTargets + which * 4) != 0 ? Load32(device + kColors + which * 4) & 15 : 0;
    Store32(device + kColorMask, (Load32(device + kColorMask) & ~(15u << which * 4)) | colors << which * 4);
    NoteChange(uint64_t(1) << 37);
    return ctx.r3.u32;
})

// Finds a channel for a sound that is about to be played. It may have to end another sound for that.
//   In:  r3 the sound; r4 the address for how it was found (0 = there was a free one, 5 and 6 = too many of its kind, 13 = from the
//        same object)
//   Out: r3 = the channel, or -1
// (name unconfirmed)
H3_REPLACE_INT(821A4EA8, sound_find_channel, {
    constexpr uint32_t kSoundSize = 192, kChannelSize = 36, kNoChannel = 0xFFFF, kOneForEach = 2;
    constexpr uint32_t kTooManyOfKind = 5, kTooMany = 6, kSameObject = 13;
    const uint32_t sound = ctx.r3.u32, reason = ctx.r4.u32;
    GuestFrame frame(ctx, base, 208);
    const uint32_t counts = frame.Address(0), sounds = Load32(Load32(kPlayedSounds) + 68);
    const auto Sound = [&](uint32_t handle) { return sounds + (handle & 0xFFFF) * kSoundSize; };
    const uint32_t data = Sound(sound);
    Store32(reason, 0);
    // It has one already
    if (const uint32_t channel = Load16(data + 176); channel != kNoChannel)
        return channel;
    // Of some classes of sounds, each object can only have one at a time (such as what it says)
    const uint32_t tag = TagData(Load32(data + 12));
    const auto OneForEach = [&](uint32_t itsTag) {
        const uint32_t soundClass = Call(ctx, base, sound_class_get, uint32_t(Byte(itsTag + 2)));
        return (Load16(soundClass + 8) & kOneForEach) != 0;
    };
    // Which sounds are there already? {+0 how many, +2 which; +34 the most; +36 none is possible; +38, +40 and +72 the same for its kind}
    const auto IsFull = [&](uint32_t many, uint32_t most) { return Short(counts + many) >= Short(counts + most); };
    const uint32_t owner = OneForEach(tag) ? Load32(data + 16) : kNone;
    if (owner != kNone)
    {
        uint32_t other = kNone, otherChannel = kNone, found = kNone;
        const int32_t count = Short(Load32(kSoundSystem) + 656);
        const uint32_t channels = Load32(kSoundChannels), tags = Load32(kSoundTags);
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t channel = channels + uint32_t(i) * kChannelSize, playing = Load32(channel);
            if (playing == kNone)
                continue;
            const uint32_t its = Sound(playing);
            if (Load32(its + 16) != owner || !OneForEach(TagData(Load32(its + 12))))
                continue;
            // The channel must be of the right kind; otherwise the sound there has to end, and another channel is needed
            if (Load8(Load32(tags + 4) + uint32_t(Short(tag + 4)) * 3 + 1) == Load8(channel + 8))
            {
                found = uint32_t(i);
                Store32(reason, kSameObject);
                Store8(data + 27, (Load8(its + 27) & ~15u) | (Load8(data + 27) & 15));
                break;
            }
            otherChannel = uint32_t(i);
            other = playing;
        }
        if (found != kNone)
        {
            // Count what plays at the moment
            Call(ctx, base, sound_find_similar_channels, counts, sound);
            // Too many? Then one of those has to end as well
            uint32_t ends = kNone, why = 0, list = 0, many = 0;
            if (IsFull(38, 72))
            {
                why = kTooManyOfKind;
                list = counts + 40;
                many = Load16(counts + 38);
            }
            else if (IsFull(0, 34))
            {
                why = kTooMany;
                list = counts + 2;
                many = Load16(counts);
            }
            if (int16_t(many) > 0)
            {
                const int32_t channel = int16_t(Call(ctx, base, sound_find_channel_to_steal, sound, list, many));
                if (channel == -1)
                    return kNone;
                ends = Load32(Load32(kSoundChannels) + uint32_t(channel) * kChannelSize);
            }
            if (ends != kNone)
                Call(ctx, base, sound_stop, ends, why);
            if (other != kNone && ends != kNone)
                Call(ctx, base, sound_stop, other, kSameObject);
            if (otherChannel != kNone)
                Call(ctx, base, sound_channel_reset, otherChannel);
            return found;
        }
    }
    Call(ctx, base, sound_find_similar_channels, counts, sound);
    // No object, or it is silent: look at all channels
    if (Load8(counts + 36) != 0)
    {
        Store32(reason, kTooManyOfKind);
        return kNone;
    }
    if (IsFull(38, 72))
    {
        Store32(reason, kTooManyOfKind);
        return Call(ctx, base, sound_find_channel_to_steal, sound, counts + 40, uint32_t(Load16(counts + 38)));
    }
    if (IsFull(0, 34))
    {
        Store32(reason, kTooMany);
        return Call(ctx, base, sound_find_channel_to_steal, sound, counts + 2, uint32_t(Load16(counts)));
    }
    // There is room: take a free one
    return Call(ctx, base, sound_find_channel_to_replace, sound, reason);
})

// Works out how a flying character is turned that leans into its curves: while it is tilted (such as after a hit) it turns back upright,
// otherwise its up follows from its forward and from how far it leans.
//   In:  r3 its tilt {1 = it is tilted, +4 around what and how fast it turns}; r4 forward; r5 up; r6 the character's movement in this tick
//        {.., +8 its physics tag, .., +40 the angle by which it leans, .., +260 its forward now, +272 its up now}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82300158, flying_character_get_axes_banked, {
    constexpr uint32_t kForward = 0x8203AACC, kLeft = 0x8203AAD8, kUp = 0x8203AAE4;
    constexpr uint32_t kLeast = 0x82000C20, kMost = 0x82024F00;
    const uint32_t tilt = ctx.r3.u32, forward = ctx.r4.u32, up = ctx.r5.u32, movement = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t first = frame.Address(16), second = frame.Address(32);
    const double zero = Real(kZero);
    // Makes a direction one long, and gives how long it was
    const auto Normalize = [&](uint32_t at) {
        Call(ctx, base, vector3d_normalize, at);
        return ctx.f1.f64;
    };
    const auto Cosine = [&](double angle) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    };
    const auto Sine = [&](double angle) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    };
    // Makes one direction right-angled to another
    const auto TakeAway = [&](uint32_t from, uint32_t other) {
        const Vector a = ReadVector(from), b = ReadVector(other);
        const double same = Single(b.z * a.z + Single(b.x * a.x + Single(b.y * a.y)));
        WriteVector(from, {Single(a.x - Single(b.x * same)), Single(a.y - Single(b.y * same)), Single(a.z - Single(b.z * same))});
        return Normalize(from);
    };
    if (int32_t(Load32(tilt)) > 0)
    {
        // It is tilted: turn it back up. The tag says how fast that can be, and how quickly it gets that fast
        const double least = Real(kLeast), most = Real(kMost);
        // Two pairs of limits that are so wide that they limit nothing
        StoreFloat(second, least);
        StoreFloat(second + 4, most);
        StoreFloat(second + 8, least);
        StoreFloat(second + 12, most);
        Copy(up, movement + 272, 12);
        Copy(forward, movement + 260, 12);
        const uint32_t settings = Load32(movement + 8);
        // How should it turn so that its up becomes the world's up? That changes how fast it turns (tilt +4)
        ctx.f1.f64 = zero;
        ctx.f2.f64 = SecondsPerTick(ctx);
        ctx.f3.f64 = Real(settings + 164);
        ctx.f4.f64 = Real(settings + 168);
        Store32(frame.Address(12), 0);
        Call(ctx, base, direction_turn_toward, 0u, movement + 260, up, kUp, movement + 272, tilt + 4, second);
        // Turn it by what that makes in one tick
        Copy(second, tilt + 4, 12);
        const double angle = Single(Normalize(second) * SecondsPerTick(ctx));
        const double cosine = Cosine(angle), sine = Sine(angle);
        Fractions(ctx, sine, cosine);
        Call(ctx, base, vector3d_rotate_about_axis, up, second);
        // Forward must stay at right angles to up. If both are the same, start with the usual directions
        if (TakeAway(forward, up) == zero)
        {
            Copy(up, kUp, 12);
            Copy(forward, kForward, 12);
        }
        // It doesn't turn any more: it is upright again
        if (angle == zero)
            Store32(tilt, 0);
        return ctx.r3.u32;
    }
    // It isn't: find the direction to the side, and up from that
    const Vector f = ReadVector(forward);
    const Vector side{Single(f.y - Single(f.z * zero)), Single(Single(f.z * zero) - f.x), Single(f.x * zero - Single(f.y * zero))};
    WriteVector(second, side);
    WriteVector(first, {Single(f.z * side.y - Single(f.y * side.z)), Single(f.x * side.z - Single(f.z * side.x)),
                        Single(f.y * side.x - Single(f.x * side.y))});
    // It looks straight up or down: there is no "to the side", so take the usual directions
    if (Normalize(first) == zero)
    {
        Copy(first, kForward, 12);
        Copy(second, kLeft, 12);
    }
    // Turn it around forward by the angle
    const double cosine = Cosine(Real(movement + 40)), sine = Sine(Real(movement + 40));
    const Vector a = ReadVector(first);
    Normalize(second);
    const Vector b = ReadVector(second);
    WriteVector(up, {Single(b.x * sine + Single(a.x * cosine)), Single(b.y * sine + Single(a.y * cosine)),
                     Single(b.z * sine + Single(a.z * cosine))});
    // At last both are one long and at right angles
    Normalize(forward);
    TakeAway(up, forward);
    return ctx.r3.u32;
})

// Works out in which direction something has to be thrown or shot to hit a place, when gravity pulls it down on the way.
//   In:  f1 the highest speed; f2 how much gravity pulls at it (1 = as usual); r5 from where; r6 to where; r7 the address for the lowest
//        speed that gets there, or 0; r8 how high it should fly at least, or 0; r9 the speed to use, or 0; r10 1 = in a high arc; on the
//        stack the addresses for: the direction, the speed, the time, the way, the speed upwards, the speed along the ground
//   Out: r3 = 1 if it can get there
// (name unconfirmed)
H3_REPLACE_INT(82340750, aim_with_gravity, {
    constexpr uint32_t kQuarter = 0x82033BC0, kFour = 0x8202A1A4, kUp = 0x8203AAE4;
    const double fastest = ctx.f1.f64, pull = ctx.f2.f64;
    const uint32_t from = ctx.r5.u32, to = ctx.r6.u32, lowestOut = ctx.r7.u32, arc = ctx.r8.u32, wanted = ctx.r9.u32;
    const bool isHigh = True(ctx.r10.u32);
    const uint32_t directionOut = Load32(ctx.r1.u32 + 84), speedOut = Load32(ctx.r1.u32 + 92), timeOut = Load32(ctx.r1.u32 + 100);
    const uint32_t wayOut = Load32(ctx.r1.u32 + 108), upwardsOut = Load32(ctx.r1.u32 + 116), alongOut = Load32(ctx.r1.u32 + 124);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // The way from start to goal, and how strongly gravity pulls: the level's own number times that of the thing
    const Vector a = ReadVector(from), b = ReadVector(to);
    const Vector way{Single(b.x - a.x), Single(b.y - a.y), Single(b.z - a.z)};
    const uint32_t direction = frame.Address(0), wayAt = frame.Address(16);
    WriteVector(wayAt, way);
    const double zero = Real(kZero), gravity = Single(Real(TlsSlot(ctx, tls::kPhysicsConstants)) * pull);
    const double flat = Single(way.y * way.y + Single(way.x * way.x));
    if (!(gravity > zero) || (!(Single(std::sqrt(flat)) > Real(kAlmostNothing)) && !(way.z > Real(kAlmostNothing))))
    {
        // It flies straight, or nearly straight down
        ctx.f1.f64 = fastest;
        return Call(ctx, base, points_get_direction_and_distance, 0u, from, to, directionOut, speedOut, timeOut, wayOut);
    }
    // The time t for a speed v solves (g*g/4) * t^4 + (g*z - v*v) * t^2 + distance^2 = 0
    const double square = Single(way.z * way.z + flat), first = Single(Single(gravity * gravity) * Real(kQuarter));
    const double middle = Single(gravity * way.z), twice = Single(first * Real(kTwo));
    const double product = Single(Single(square * first) * Real(kFour)), least = ppc::Neg(Single(std::sqrt(product)));
    // The lowest speed that gets there, and how long it takes then
    const double lowestSquare = Single(middle - least);
    const double lowestTime = Single(std::sqrt(Single(Single(Real(kMinusOne) / twice) * least)));
    const double lowest = lowestSquare < zero ? zero : Single(std::sqrt(lowestSquare));
    // Which speed should it have? As fast as it can, or the one that the caller names, or one that gives a higher arc
    if (lowestOut != 0)
        StoreFloat(lowestOut, lowest);
    double speed = fastest;
    if (wanted != 0)
        speed = Real(wanted);
    else if (arc != 0 && Real(arc) > zero)
    {
        // The speed that takes a given part of that time, unless that is too fast
        const double time = Limit(Single(Real(arc) * lowestTime), Real(kTiny), lowestTime), timeSquare = Single(time * time);
        const double needed = ppc::Neg(Single(timeSquare * first + Single(square / timeSquare)));
        const double itsSpeed = Single(std::sqrt(Single(middle - needed)));
        if (fastest > itsSpeed)
            speed = itsSpeed;
    }
    // Solve it for that speed. There are two times that fit: the shorter one is a flat throw, the longer one a high arc
    bool canReach = false;
    double time = 0.0;
    if (!(speed < lowest))
    {
        const double half = Single(ppc::Fnmsub(speed, speed, middle)), inside = Single(half * half - product);
        if (half < zero && !(inside < zero))
        {
            const double both = Single(Single(std::sqrt(inside)) * Float(isHigh ? 1 : -1) - half), timeSquare = Single(both / twice);
            if (timeSquare > zero)
            {
                canReach = true;
                time = Single(std::sqrt(timeSquare));
            }
        }
    }
    uint32_t result = 1;
    if (!canReach)
    {
        // Too slow: then at least with the lowest speed
        result = 0;
        time = lowestTime;
        speed = lowest;
    }
    // Back from the time to a direction. fall = the speed that gravity takes away in half of the time
    const double perTime = Single(Real(kOne) / time), length = Single(time * speed);
    const double fall = Single(Single(time * gravity) * Real(kHalf));
    const double x = Single(perTime * way.x), y = Single(perTime * way.y), upwards = Single(perTime * way.z + fall);
    // The direction to start in: as fast along the ground as needed, and as much higher as it will fall
    WriteVector(direction, {x, y, upwards});
    const double along = Single(std::sqrt(Single(y * y + Single(x * x))));
    Call(ctx, base, vector3d_normalize, direction);
    // No direction comes out: aim straight at the goal, or up if start and goal are the same place
    if (ctx.f1.f64 == zero)
    {
        Copy(direction, wayAt, 12);
        result = 0;
        Call(ctx, base, vector3d_normalize, direction);
        if (ctx.f1.f64 == zero)
            Copy(direction, kUp, 12);
    }
    Copy(directionOut, direction, 12);
    // Hand out what was asked for
    const auto Give = [](uint32_t at, double value) {
        if (at != 0)
            StoreFloat(at, value);
    };
    Give(wayOut, length);
    Give(speedOut, speed);
    Give(upwardsOut, upwards);
    Give(alongOut, along);
    Give(timeOut, time);
    return result;
})

// Looks for a free way in roughly a given direction: tries up to ten, each turned by chance, and takes the first one with nothing in
// it, or else the one that goes furthest.
//   In:  r3 from where; r4 the direction; f1 and f2 the least and most that it turns sideways; f3 and f4 the same upwards;
//        r10 the address for the way
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82568650, find_free_direction, {
    constexpr uint32_t kForward = 0x8203AACC, kLeft = 0x8203AAD8, kHowFar = 0x820242D4;
    constexpr int kTries = 10;
    const uint32_t from = ctx.r3.u32, wanted = ctx.r4.u32, out = ctx.r10.u32;
    const double leastSideways = ctx.f1.f64, mostSideways = ctx.f2.f64, leastUp = ctx.f3.f64, mostUp = ctx.f4.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    const uint32_t way = frame.Address(0), best = frame.Address(16), far = frame.Address(32), hit = frame.Address(64);
    const double zero = Real(kZero), one = Real(kOne);
    // The axis to turn up and down around: at right angles to the direction, flat
    const double x = Real(wanted), y = ppc::Neg(Real(wanted + 4));
    WriteVector(way, {y, x, zero});
    Copy(best, kForward, 12);
    // Make it one long. If the direction goes straight up there is no such axis: take "left"
    Call(ctx, base, vector3d_normalize, way);
    if (ctx.f1.f64 == zero)
        Copy(way, kLeft, 12);
    const Vector axis = ReadVector(way);
    const double howFar = Real(kHowFar), rangeSideways = Single(mostSideways - leastSideways), rangeUp = Single(mostUp - leastUp);
    const auto Cosine = [&](double angle) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    };
    const auto Sine = [&](double angle) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    };
    double longest = zero;
    bool isFree = false;
    for (int i = 0; i < kTries && !isFree; ++i)
    {
        // Two numbers by chance, one for each angle. They come from the game's own numbers, so a film plays the same again
        const uint32_t seed = TlsSlot(ctx, kRandomSeed);
        const double sideways = Single(NextRandomUnit(seed) * rangeSideways + leastSideways);
        const double up = Single(NextRandomUnit(seed) * rangeUp + leastUp);
        Copy(way, wanted, 12);
        // Turn it up or down...
        const double cosineUp = Cosine(up), sineUp = Sine(up);
        const Vector v = ReadVector(way), side = Cross(v, axis);
        const double part = Single(Single(v.x * axis.x + Single(v.z * axis.z + Single(v.y * axis.y))) * Single(one - cosineUp));
        const Vector w{Single(ppc::Fnmsub(side.x, sineUp, Single(v.x * cosineUp + Single(part * axis.x)))),
                       Single(ppc::Fnmsub(side.y, sineUp, Single(v.y * cosineUp + Single(part * axis.y)))),
                       Single(ppc::Fnmsub(side.z, sineUp, Single(axis.z * part + Single(v.z * cosineUp))))};
        // ... and then around the vertical
        const double cosine = Cosine(sideways), sine = Sine(sideways);
        const double flatX = Single(w.x * zero), flatY = Single(w.y * zero), flatZ = Single(w.z * zero);
        const double turned = Single(Single(Single(flatX + flatY) + w.z) * Single(one - cosine)), little = Single(turned * zero);
        const Vector to{Single(ppc::Fnmsub(Single(w.y - flatZ), sine, Single(w.x * cosine + little))),
                        Single(ppc::Fnmsub(Single(flatZ - w.x), sine, Single(w.y * cosine + little))),
                        Single(ppc::Fnmsub(Single(flatX - flatY), sine, Single(w.z * cosine + turned)))};
        // Is something there, up to how far it looks?
        WriteVector(way, to);
        WriteVector(far, {Single(to.x * howFar), Single(to.y * howFar), Single(to.z * howFar)});
        Store16(hit + 32, 0xFFFF);
        isFree = !True(Call(ctx, base, collision_test_vector, Whole{Load64(kLineTestWay)}, 0u, from, far, kNone, kNone, kNone, hit));
        // Something is in the way: how far does it go?
        if (const double distance = Real(hit + 4); !isFree && distance > longest)
        {
            longest = distance;
            Copy(best, way, 12);
        }
    }
    // Ten times something right in front of it: there is no way
    if (!isFree && !(longest > zero))
        return 0;
    const uint32_t chosen = isFree ? way : best;
    Call(ctx, base, vector3d_normalize, chosen);
    Copy(out, chosen, 12);
    return 1;
})

// Finds the nearest place on an edge of a walkable area, such as the edge of a roof, and whether a character may step over it there.
//   In:  r3 the areas {.., +12 how many edges, +16 the edges, .., +52 the corners}; r4 which edge; r5 the place {x, y, z, what it stands
//        on}; r6 the way that it goes, or 0; r7 the address for the place on the edge, or 0; r8 the same for the direction across; r9
//        the same for which end it is (0 = none, 1 = the first, 2 = the second)
//   Out: r3 = 1 if it is at an end that may be passed
// (name unconfirmed)
H3_REPLACE_INT(8256AA10, area_edge_find_place, {
    constexpr uint32_t kNear = 0x82022DB8, kEdgeSize = 16, kPassFirst = 0x400, kPassSecond = 0x800;
    const uint32_t areas = ctx.r3.u32, which = ctx.r4.u32, place = ctx.r5.u32, way = ctx.r6.u32;
    const uint32_t placeOut = ctx.r7.u32, acrossOut = ctx.r8.u32, endOut = ctx.r9.u32;
    // There is no such edge
    if (int32_t(which) >= int32_t(Load32(areas + 12)))
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t vector = frame.Address(0), local = frame.Address(16);
    // An edge has 16 bytes {the numbers of its two corners, +4 flags, ..}. Look its corners up in the list of all corners
    const auto Edge = [&] { return Load32(areas + 16) + which * kEdgeSize; };
    const auto Corner = [&](uint32_t number) { return ReadVector(Load32(areas + 52) + uint32_t(Load16(Edge() + number * 2)) * 12); };
    const double zero = Real(kZero);
    const auto Normalize = [&] {
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    };
    // The direction across the edge, flat
    {
        const Vector a = Corner(0), b = Corner(1);
        WriteVector(vector, {Single(b.y - a.y), ppc::Neg(Single(b.x - a.x)), zero});
    }
    // Both corners are in the same place: it has no direction
    if (!(Normalize() > zero))
        return 0;
    const Vector across = ReadVector(vector);
    if (way != 0)
    {
        // It must go across it, and not away from it
        // Turn the way to how the surface lies that it stands on
        Call(ctx, base, reference_frame_vector_to_local, uint32_t(Load16(place + 12)), way, local);
        const Vector go = ReadVector(local);
        if (Single(go.y * across.y + Single(go.z * across.z + Single(go.x * across.x))) < zero)
            return 0;
    }
    if (acrossOut != 0)
        Copy(acrossOut, vector, 12);
    // The nearest place on the edge: how far along it from the first corner
    const Vector a = Corner(0), b = Corner(1);
    WriteVector(vector, {Single(b.x - a.x), Single(b.y - a.y), Single(b.z - a.z)});
    const double length = Normalize();
    if (!(length > zero))
        return 0;
    const Vector along = ReadVector(vector), at = ReadVector(place);
    const double x = Single(at.x - a.x), y = Single(at.y - a.y), z = Single(at.z - a.z);
    // (never before the first corner, nor behind the second one)
    double distance = Limit(Single(x * along.x + Single(z * along.z + Single(y * along.y))), zero, length);
    if (endOut != 0)
        Store8(endOut, 0);
    // Which end does it go to? Without a way, it can be either
    bool toFirst = true, toSecond = true;
    if (way != 0)
    {
        const Vector go = ReadVector(local);
        const double side = Single(go.x * across.y + Single(go.z * across.z + Single(go.y * ppc::Neg(across.x))));
        toFirst = side > zero;
        toSecond = !toFirst;
    }
    // Close to an end that may be passed: take exactly that end
    const double near = Real(kNear);
    bool mayPass = false;
    const auto NoteEnd = [&](uint32_t end) {
        if (mayPass && endOut != 0)
            Store8(endOut, end);
    };
    if (toFirst)
    {
        if (distance < near && (Load16(Edge() + 4) & kPassFirst) != 0)
        {
            mayPass = true;
            distance = zero;
        }
        NoteEnd(1);
    }
    if (toSecond)
    {
        if (Single(length - distance) < near && (Load16(Edge() + 4) & kPassSecond) != 0)
        {
            mayPass = true;
            distance = length;
        }
        NoteEnd(2);
    }
    // From how far along it is back to a place in the world
    if (placeOut != 0)
        WriteVector(placeOut, {Single(along.x * distance + a.x), Single(along.y * distance + a.y), Single(along.z * distance + a.z)});
    return mayPass ? 1 : 0;
})

// Steers a tank: turns its body to where the driver wants to go, as seen from where the driver looks. When that is behind it, the
// tank goes backwards instead of turning all the way.
//   In:  r3 the tank's state {.., +12 0 = it goes backwards, .., +24 how fast it turns}; r4 the tank
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8236F818, tank_update_steering, {
    constexpr uint32_t kForward = 0x8203AACC, kHalfTurn = 0x82024F00, kMinusHalfTurn = 0x82000C20;
    constexpr uint32_t kLeast = 0x82029240, kMost = 0x82029244, kTurnSize = 0x82058918, kBrakes = 2, kTurns = 8;
    const uint32_t state = ctx.r3.u32, object = ctx.r4.u32, data = Data(ctx, object);
    const bool wasBackwards = Load8(state + 12) == 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // How far the driver pushes the stick, and the numbers from the tank's tag
    const double speed = Real(data + 684), moveX = Single(Real(data + 496) * speed), moveY = Single(Real(data + 500) * speed);
    const uint32_t numbers = Load32(TagData(Load32(data)) + 788);
    Call(ctx, base, unit_update_boosting_flag, object, 0u);
    const uint32_t bits = Load16(data + 1096);
    Store16(data + 1096, (Load32(data + 392) & kBrakes) != 0 ? bits | kTurns : bits & ~kTurns);

    // Flat directions, one long. If there is none, another one is taken
    struct Flat
    {
        double x, y;
    };
    const double zero = Real(kZero), one = Real(kOne);
    const auto IsShort = [](double length) { return std::fabs(length) < Real(kAlmostNothing); };
    const Flat forward{Real(kForward), Real(kForward + 4)};
    const double lookX = Real(data + 400), lookY = Real(data + 404);
    // The stick, turned to where the driver looks: that is where the tank should go
    Flat look{lookX, lookY};
    if (const double length = Single(std::sqrt(Single(lookX * lookX + Single(lookY * lookY)))); !IsShort(length))
    {
        const double by = Single(one / length);
        look = {Single(by * lookX), Single(by * lookY)};
    }
    const Flat moves{Single(look.x * moveX - Single(moveY * look.y)), Single(look.x * moveY + Single(look.y * moveX))};
    const double bodyX = Real(data + 96), bodyY = Real(data + 100);
    Flat body = forward;
    if (const double length = Single(std::sqrt(Single(bodyY * bodyY + Single(bodyX * bodyX)))); !IsShort(length))
    {
        const double by = Single(one / length);
        body = {Single(by * bodyX), Single(bodyY * by)};
    }
    // From which angle on it goes backwards. If it does so already, that begins earlier, or it would change its mind all the time
    const double limit = Between(Real(numbers), zero, Real(kHalfTurn));
    const double angle = wasBackwards ? Single(Real(kHalfTurn) - limit) : limit;
    // The middle between where the driver looks and where the tank points
    Flat aim = forward;
    if (const double length = Single(std::sqrt(Single(lookY * lookY + Single(lookX * lookX)))); !IsShort(length))
    {
        const double by = Single(one / length);
        aim = {Single(by * lookX), Single(lookY * by)};
    }
    const double missing = Single(one - Single(aim.y * body.y + Single(aim.x * body.x)));
    const double middleX = Single(Single(body.x * missing) + aim.x), middleY = Single(Single(body.y * missing) + aim.y);
    Flat middle = body;
    if (const double length = Single(std::sqrt(Single(middleY * middleY + Single(middleX * middleX)))); !IsShort(length))
    {
        const double by = Single(one / length);
        middle = {Single(by * middleX), Single(middleY * by)};
    }
    const auto AngleTo = [&](const Flat& from) {
        Fractions(ctx, Single(moves.y * from.x + Single(ppc::Neg(from.y) * moves.x)),
                  Single(from.y * moves.y + Single(from.x * moves.x)));
        Call(ctx, base, game_atan2);
        return Single(ctx.f1.f64);
    };
    const bool backwards = !(std::fabs(AngleTo(middle)) < angle);
    const double turn = AngleTo(body);
    double wanted = zero;
    if (backwards)
        wanted = turn > zero ? Real(kMinusHalfTurn) : Real(kHalfTurn);
    wanted = Single(wanted + turn);
    // Remember whether it goes forward, unless the driver does nothing
    const bool isStill = Single(moveY * moveY + Single(moveX * moveX)) == zero;
    Store8(state + 12, isStill ? uint32_t(Load8(state + 12)) : backwards ? 0u : 1u);
    // How fast it turns: not faster than the tag allows
    const double most = Real(numbers + (backwards ? 8 : 4));
    const uint32_t limits = numbers + (backwards ? 28 : 12);
    const double part = Single(Between(Single(most * wanted), Real(kLeast), Real(kMost)) * Real(kTurnSize));
    // Come closer to that, as quickly as the tag allows
    Fractions(ctx, Single(Real(part < zero ? limits + 4 : limits) * part), one, SecondsPerTick(ctx));
    Call(ctx, base, real_drive_to_target, state + 24, limits);
    return ctx.r3.u32;
})

// Lets a character that has jumped or fallen land: for some ticks its body goes down and up again. Says which animation goes with it.
//   In:  r3 the character (an object); r4 what it does {.., +4 the name of the animation}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823842B8, unit_update_landing, {
    // The landing: {.., +32 0 = soft, 1 = hard, +34 ticks so far, +35 how many ticks, .., +52 the speed, +56 the way so far}
    constexpr uint32_t kNotLanding = 0xFFFF, kUsesNames = 0x828C443F, kOtherWay = 0x82058C58;
    // Names of animations (string ids)
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const double zero = Real(kZero), one = Real(kOne);
    StoreFloat(data + 1684, zero);
    const uint32_t move = data + uint32_t(Short(data + 358));
    const uint32_t event = Load16(move + 32) != 1 ? 5 : 8;
    // One tick more
    const int32_t ticks = Byte(move + 35);
    Store8(move + 34, Load8(move + 34) + 1);
    const int32_t now = Byte(move + 34);
    const bool isShort = now >= ticks && now <= 1;
    if (now >= ticks)
    {
        // It is over
        Store16(move + 32, kNotLanding);
        Store8(move + 34, 0);
        Store8(move + 35, 0);
        StoreFloat(data + 1684, zero);
    }
    // At its first tick, others hear it (but not while a film is wound on)
    const uint32_t film = TlsSlot(ctx, tls::kCinematics);
    if ((film == 0 || Load8(film + 5) == 0) && (Load8(move + 34) == 1 || isShort))
    {
        ctx.f1.f64 = one;
        Call(ctx, base, biped_foot_touches_ground, object, event, 2u);
    }
    if (Load16(move + 32) == kNotLanding)
        return ctx.r3.u32;
    const uint32_t name = Load32(data + uint32_t(Short(data + 336)) + 144);
    // The landing of a long leap has an animation of its own. The sound may have moved the character's data: look up where it is now
    const auto Animation = [&] { return Data(ctx, object) + uint32_t(Short(Data(ctx, object) + 336)); };
    if ((name == names::kLeapAirborne || name == names::kLeapLand)
        && True(Call(ctx, base, object_has_animation, Animation(), names::kCurrent, names::kCurrent, names::kCurrent, names::kLeapLand)))
    {
        Store32(out + 4, names::kLeapLand);
        return ctx.r3.u32;
    }
    const uint32_t before = Load32(out + 4);
    StoreFloat(data + 1684, zero);
    const int32_t which = Short(move + 32);
    if (which == 1)
    {
        Store32(out + 4, names::kLandHard);
        if (Load8(kUsesNames) == 0)
            return ctx.r3.u32;
    }
    else if (which != 0)
        return ctx.r3.u32;
    Store32(out + 4, names::kIdle);
    if (const int32_t all = Byte(move + 35); all > 0)
    {
        // Slower towards the end
        const double part = Single(Float(Byte(move + 34)) / Float(all)), left = Single(one - ClampToUnit(Single(part * part)));
        const double speed = Real(move + 52), way = Single(speed + Real(move + 56));
        StoreFloat(move + 56, way);
        StoreFloat(move + 52, Single(speed * Real(kHalf)));
        const double lean = Single(left * way);
        StoreFloat(data + 1684, which == 1 ? ppc::Neg(lean) : Single(lean * Real(kOtherWay)));
    }
    // Walking (forwards, back, left, right) goes on after a soft landing
    if (which == 0 && before >= names::kMoveFront && before <= names::kMoveRight)
        Store32(out + 4, before);
    return ctx.r3.u32;
})

// Works out the numbers that turn places in the world into places on the screen, for one camera.
//   In:  r3 the camera {where, +12 forward, +24 up, .., +84 the window, +92 how near and +96 how far it sees, +100 a plane};
//        r4 and f1 are passed on; r5 the address for the numbers
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82148C88, camera_get_projection, {
    constexpr uint32_t kAcross = 0x82000B84, kDown = 0x820588D0;
    const uint32_t camera = ctx.r3.u32, out = ctx.r5.u32;
    const double near = Real(camera + 92), far = Real(camera + 96), zero = Real(kZero), one = Real(kOne);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t up = frame.Address(0), side = frame.Address(16), back = frame.Address(32), window = frame.Address(48);
    ctx.r5.u64 = window;
    // Which part of the picture is it, and how wide does it see? (from the camera's window)
    Call(ctx, base, camera_get_window, camera);
    // The three directions of the camera: to the side, up, and backwards
    const Vector forward = ReadVector(camera + 12), sideways = Cross(forward, ReadVector(camera + 24));
    WriteVector(back, {ppc::Neg(forward.x), ppc::Neg(forward.y), ppc::Neg(forward.z)});
    WriteVector(side, sideways);
    WriteVector(up, Cross(sideways, forward));
    Call(ctx, base, vector3d_normalize, side);
    Call(ctx, base, vector3d_normalize, up);
    Call(ctx, base, vector3d_normalize, back);
    // With where it is, that is its matrix; the other way around is what is needed for drawing
    Copy(out + 56, side, 12);
    Copy(out + 68, up, 12);
    Copy(out + 80, back, 12);
    Copy(out + 92, camera, 12);
    StoreFloat(out + 52, one);
    Call(ctx, base, matrix4x3_inverse, out + 52, out);
    // How large a point of the screen is
    const double wide = Float(Short(camera + 90) - Short(camera + 86)), high = Float(Short(camera + 88) - Short(camera + 84));
    const double perColumn = wide > Real(kAlmostNothing) ? Single(Real(kAcross) / wide) : one;
    const double perRow = high > Real(kAlmostNothing) ? Single(Real(kDown) / high) : one;
    const double scaleX = Real(window + 40), scaleY = Real(window + 44), half = Real(kHalf);
    // (the shaders need that for things whose size is given in points, such as thin lines)
    const double sizeX = Single(Single(scaleX * Real(window + 16)) * perColumn);
    const double sizeY = Single(Single(scaleY * Real(window + 20)) * perRow);
    Copy(out + 104, window + 48, 16);
    StoreFloat(out + 184, Single(sizeX * half));
    StoreFloat(out + 188, Single(sizeY * half));
    // The plane that everything must be behind: the usual one at the far end, or one of its own (for mirrors)
    double planeX = zero, planeY = zero, planeZ = one, planeAt = ppc::Neg(far);
    if (far == zero)
    {
        Call(ctx, base, matrix4x3_transform_plane, out, camera + 100, back);
        planeX = Real(back);
        planeY = Real(back + 4);
        planeZ = Real(back + 8);
        planeAt = Real(back + 12);
    }
    // Work out how a distance becomes a number between 0 and 1. That row of the matrix also bends to a plane that leans
    const double by = Single(one / planeZ), distance = ppc::Neg(Single(by * planeAt));
    const double leansX = std::fabs(Single(by * planeX)), leansY = std::fabs(Single(by * planeY));
    const double range = Single(near / Single(Single(Single(leansX + leansY) + one) * Single(near - distance)));
    const double depthPart = Single(by * range);
    double depthX = Single(depthPart * planeX), depthY = Single(depthPart * planeY), depthZ = range;
    double depthAt = ppc::Neg(Single(range * distance));
    // The plane points the other way round: turn all four numbers around
    if (depthAt > zero && far == zero)
    {
        depthX = ppc::Neg(depthX);
        depthY = ppc::Neg(depthY);
        depthZ = ppc::Neg(depthZ);
        depthAt = ppc::Neg(depthAt);
    }
    // The second matrix, 4 by 4
    const uint32_t matrix = out + 120;
    Call(ctx, base, memory_fill, matrix, 0u, 64u);
    StoreFloat(matrix + 8, ppc::Neg(depthX));
    StoreFloat(matrix + 24, ppc::Neg(depthY));
    StoreFloat(matrix + 32, ppc::Neg(Real(window + 32)));
    StoreFloat(matrix + 36, ppc::Neg(Real(window + 36)));
    StoreFloat(matrix, scaleX);
    StoreFloat(matrix + 20, scaleY);
    StoreFloat(matrix + 40, ppc::Neg(depthZ));
    StoreFloat(matrix + 44, Real(kMinusOne));
    StoreFloat(matrix + 56, depthAt);
    return ctx.r3.u32;
})

// Collects the models that a player sees of themselves: up to two weapons, the hands with each, and the body.
//   In:  r3 which player; r4 the player's character (an object); r6 the address for up to four models, 3340 bytes each
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(821534C0, first_person_get_models, {
    constexpr uint32_t kViewSize = 9264, kWeaponSize = 4540, kModelSize = 3340, kNodeSize = 52, kMostNodes = 64;
    constexpr int32_t kMost = 4;
    constexpr uint32_t kIsThere = 1, kIsSeen = 2, kHasHands = 4, kHasWeapon = 8, kHasCamera = 16;  // bits of a weapon
    const uint32_t player = ctx.r3.u32, object = ctx.r4.u32, models = ctx.r6.u32;
    GuestFrame frame(ctx, base, 224);
    const uint32_t matrix = frame.Address(0), camera = frame.Address(64);
    const uint32_t view = TlsSlot(ctx, tls::kFirstPersonWeapons) + player * kViewSize, weapons = view + 48;
    const uint32_t either = Load32(weapons) | Load32(weapons + kWeaponSize);
    int32_t count = 0;
    const auto Model = [&] { return models + uint32_t(count) * kModelSize; };
    // Where the player looks from. An animation of the weapon can move that
    Call(ctx, base, matrix4x3_from_current_view, matrix);
    if (Load32(weapons + 4468) != kNone && (Load32(weapons) & kHasCamera) != 0)
    {
        Call(ctx, base, matrix4x3_inverse, weapons + 4472, camera);
        Call(ctx, base, matrix4x3_multiply, matrix, camera, matrix);
    }
    Call(ctx, base, memory_copy, view + 9200, matrix, kNodeSize);
    // In the campaign, the skull "Blind" hides the weapons and hands
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isOwn = Load32(view + 4) == object && object != kNone;
    const bool isHidden = Load32(game + 16) == 1 && (Load32(game + 344) >> 1 & 1) != 0;
    const bool showsWeapons = (either & kIsSeen) != 0 && (either & kIsThere) != 0 && !isHidden && isOwn;

    uint32_t hands = 0;
    for (uint32_t i = 0; i < 2 && showsWeapons; ++i)
    {
        const uint32_t weapon = weapons + i * kWeaponSize, bits = Load32(weapon);
        if ((bits & kIsSeen) == 0 || (bits & kIsThere) == 0)
            continue;
        uint32_t held = 0;
        if (hands != 0 || count < kMost)
        {
            // The hands: one model for both weapons
            if (hands == 0 && (bits & kHasWeapon) != 0 && Load32(weapon + 28) != kNone)
            {
                hands = Model();
                ++count;
            }
            if (hands != 0 && Load32(weapon + 28) != kNone)
                Call(ctx, base, render_nodes_copy, object, Load32(weapon + 28), 1u, matrix, Load32(weapon + 1136), weapon + 1140,
                    weapon + 872, hands);
            // The weapon itself
            if (count < kMost && (Load32(weapon) & kHasHands) != 0 && Load32(weapon + 20) != kNone)
            {
                held = Model();
                ++count;
                Call(ctx, base, render_nodes_copy, Load32(weapon + 12), Load32(weapon + 20), 1u, matrix, kNone, weapon + 1140, weapon + 360,
                     held);
            }
        }
        // Fasten the weapon to the hand
        if (i == 0 && hands != 0 && held != 0)
            Call(ctx, base, first_person_join_hands, player, hands, held);
    }

    // The body, if its model fits the character's skeleton, and if the player looks down far enough to see it
    const uint32_t body = Load32(view + 36);
    if (count >= kMost || body == kNone || !isOwn)
        return uint32_t(count);
    const uint32_t data = Data(ctx, object), definition = TagData(body);
    const uint32_t model = Load32(TagData(Load32(data)) + 64);
    if (model == kNone)
        return uint32_t(count);
    const uint32_t skeleton = Load32(TagData(model) + 12);
    if (skeleton == kNone)
        return uint32_t(count);
    const uint32_t itsNodes = TagData(skeleton);
    if (Load32(definition + 48) != Load32(itsNodes + 48) || Load32(definition + 44) != Load32(itsNodes + 44))
        return uint32_t(count);
    if (const double height = Real(definition + 96); height != Real(kZero) && !(Real(matrix + 12) < height))
        return uint32_t(count);
    const uint32_t one = Model(), nodes = uint32_t(Short(data + 314)) / kNodeSize;
    // The body takes the places of the bones from the character itself
    Store32(one + 4, object);
    Store32(one, body);
    Store32(one + 8, 0);
    Call(ctx, base, memory_copy, one + 12, data + uint32_t(Short(data + 316)), std::min(nodes, kMostNodes) * kNodeSize);
    return uint32_t(count + 1);
})

// An object is destroyed or dies: does everything that belongs to it, such as effects of its parts and what happens to those who sit in
// it.
//   In:  r3 the object; r4 what it was hit with, or 0; r5 is passed on; r6 the damage {.., +16, .., +44 and +46 an animation, +48 bits,
//        +52 the kind}; r7 1 = also tell what it sits in; r8 where it was hit
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82336398, object_destroy_or_kill, {
    constexpr uint32_t kIsDead = 4, kNobodyLeft = 0x8000, kCanBeEmptied = 0x4000, kPartSize = 68;
    constexpr uint32_t kIsFire = 0x20000, kIsHeavy = 0x100, kNoSeat = 0xFFFF, kStaysInSeat = 11, kIsVehicle = 2;
    const uint32_t object = ctx.r3.u32, weapon = ctx.r4.u32, passed = ctx.r5.u32, damage = ctx.r6.u32;
    const uint32_t tellCarrier = ctx.r7.u32, where = ctx.r8.u32, data = Data(ctx, object);
    if ((Load32(data + 276) & kIsDead) != 0)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const auto SetKind = [&](uint32_t bit, uint32_t kind) {
        if (weapon == 0 || (Load32(weapon + 4) & bit) == 0)
            return;
        Store32(damage + 16, 0);
        Store32(damage + 52, kind);
    };
    // Fire and heavy hits count as a kind of their own
    SetKind(kIsFire, 2);
    SetKind(kIsHeavy, 4);
    // No life left: note that, and let go of what it carries
    StoreFloat(data + 248, Real(kZero));
    Store32(damage + 48, Load32(damage + 48) | 1);
    Call(ctx, base, object_break_shield, object, passed, damage);
    Store32(data + 276, Load32(data + 276) | kIsDead);
    // Tell the network, and put it into the lists of the rooms again
    Call(ctx, base, object_changed, object, 1u);
    Call(ctx, base, object_refresh_clusters, object);
    // The rest is decided by the host of a network game
    const auto Decides = [&] { return Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient; };
    if (Decides())
        if (const uint32_t model = Call(ctx, base, object_get_damage_info, object); model != 0)
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(model + 196)); ++i)
                if ((Load32(Load32(model + 200) + i * kPartSize + 4) & 2) != 0)
                    Call(ctx, base, object_part_start_effects, model, object, passed, where, i, damage);
    if (Decides() && Load8(data + 154) == 1)
    {
        // A vehicle: those who sit in it die too, unless the seat protects them
        for (uint32_t rider = Load32(data + 12); rider != kNone;)
        {
            const uint32_t its = Data(ctx, rider);
            if (Load8(its + 154) == 0)
                if (const uint32_t seat = Load16(its + 582);
                    seat != kNoSeat && !True(Call(ctx, base, unit_seat_test_flag, Load32(its + 16), seat, kStaysInSeat)))
                    Call(ctx, base, object_destroy_at_once, rider, 0u, 0u, 0u, passed, where);
            rider = Load32(its + 8);
        }
    }
    if (Decides() && Load32(data + 16) != kNone && True(tellCarrier))
    {
        // It sits in a vehicle itself. Was it the last one there?
        const uint32_t vehicle = Load32(data + 16), its = Data(ctx, vehicle), search = frame.Address(0);
        if ((Load32(its + 276) & kCanBeEmptied) != 0 && (ShiftBit(Load8(its + 154)) & kIsVehicle) != 0)
        {
            bool isLast = true;
            Call(ctx, base, vehicle_passenger_iterator_new, search, vehicle);
            while (True(Call(ctx, base, object_passenger_iterator_next, search)))
                if (Load16(search + 20) != kNoSeat && Load32(search + 16) != object)
                    isLast = false;
            if (isLast)
            {
                Store32(its + 276, Load32(its + 276) | kNobodyLeft);
                Call(ctx, base, object_wake, Load32(data + 16));
            }
        }
    }
    if (Load16(damage + 44) != 0 || Load16(damage + 46) != 0)
        Call(ctx, base, object_break_off_parts, object, uint32_t(Load16(damage + 44)), uint32_t(Load16(damage + 46)));
    if ((Load32(damage + 48) & 4) != 0 && Decides())
        // Bit 4 of the damage: nothing of it stays
        Call(ctx, base, object_delete, object);
    return ctx.r3.u32;
})

// Takes a character into a "clump": a group of AI characters that are near each other. They share what they know about their enemies.
//   In:  r3 the clump; r4 the character
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82555120, clump_add_actor, {
    constexpr uint32_t kGroupSize = 264, kTargetSize = 196, kFar = 0x82022838;
    // For each thread, a list of all objects that says which of them were seen in this walk {1 = in use, +4 the number of the walk, +8
    // the number of the last walk for each object}
    constexpr uint32_t kMarksSize = 16392;
    const uint32_t group = ctx.r3.u32, actor = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const auto Group = [&] { return TlsElement(ctx, kActorSquads, group, kGroupSize); };
    const auto Prop = [&](uint32_t handle) { return TlsElement(ctx, kProps, handle, kPropSize); };
    const auto Target = [&](uint32_t handle) { return TlsElement(ctx, kTargets, handle, kTargetSize); };
    const auto Forget = [&](uint32_t slot, uint32_t handle) { Call(ctx, base, datum_delete, TlsSlot(ctx, slot), handle); };
    Store16(Group() + 16, Load16(Group() + 16) + 1);
    // Forget what the character knows only vaguely
    for (uint32_t prop = Load32(Actor(ctx, actor) + 100); prop != kNone;)
    {
        const uint32_t its = Prop(prop), next = Load32(its + 36);
        if (Byte(its + 28) <= 0)
        {
            Call(ctx, base, actor_prop_unlink, its);
            Forget(kProps, prop);
        }
        prop = next;
    }
    // Now it is the first one in the group's list
    const uint32_t data = Actor(ctx, actor);
    Store32(data + 108, group);
    Store32(data + 112, Load32(Group() + 32));
    Store32(Group() + 32, actor);
    if (Load8(data + 9) != 0 && Load8(Group() + 36) == 0)
    {
        StoreFloat(Group() + 44, Real(kFar));
        Store8(Group() + 36, 1);
    }
    if (Load8(data + 12) != 0)
        Store8(Group() + 80, 1);

    // Begin a new walk
    const auto Marks = [&] { return kObjectSearches + (TlsSlot(ctx, tls::kThreadIndex) - 1) * kMarksSize; };
    const auto Mark = [&](uint32_t object) { return Marks() + 8 + (object & 0xFFFF) * 4; };
    Store8(Marks(), 1);
    Store32(Marks() + 4, Load32(Marks() + 4) + 1);
    // Puts what a character knows about a target at the front of the target's list
    const auto Link = [&](uint32_t prop, uint32_t target) {
        const uint32_t its = Target(target), first = Load32(its + 32);
        if (first != kNone)
            Store32(Prop(first) + 48, prop);
        Store32(Prop(prop) + 44, first);
        Store32(its + 32, prop);
        Store32(Prop(prop) + 12, target);
    };
    // What the character knows, the group knows too
    for (uint32_t prop = Load32(Actor(ctx, actor) + 100); prop != kNone;)
    {
        const uint32_t its = Prop(prop), next = Load32(its + 36);
        Store32(Mark(Load32(its + 16)), Load32(Marks() + 4));
        const uint32_t target = Call(ctx, base, clump_find_target_of_object, group, Load32(its + 16));
        if (target != kNone)
        {
            Link(prop, target);
            if (const uint32_t entry = Target(target); Byte(its + 28) >= 1 && Short(entry + 4) <= 0)
            {
                Store16(entry + 4, 1);
                Call(ctx, base, aim_record_update, entry + 84, Load32(entry + 8), kNone, 0u);
            }
        }
        else
        {
            // There is no room for one more target: forget it
            Call(ctx, base, actor_prop_unlink, its);
            if (Load32(its + 20) != kNone)
                Forget(kTrackings, Load32(its + 20));
            Forget(kProps, prop);
        }
        prop = next;
    }
    // And what the group knows already, the character learns
    for (uint32_t target = Load32(Group() + 28); target != kNone;)
    {
        const uint32_t its = Target(target), next = Load32(its + 28), mark = Mark(Load32(its + 8));
        const uint32_t before = Load32(mark), walk = Load32(Marks() + 4);
        Store32(mark, walk);
        if (before != walk)
            if (const uint32_t prop = Call(ctx, base, prop_reference_new, target); prop != kNone)
            {
                Link(prop, target);
                Call(ctx, base, prop_reference_attach_to_actor, actor, prop);
            }
        target = next;
    }
    Store8(Marks(), 0);
    return ctx.r3.u32;
})

// Writes the message for the middle of a player's screen, such as "waiting for players" or what a place of the map asks them to do.
//   In:  r3 the player's number on this console, or -1; r4 the address for the text (256 letters of 16 bits); r6 1 = leave out some
//   Out: r3 = 1 if there is one (it can be empty)
// (name unconfirmed)
H3_REPLACE_INT(82134638, player_get_screen_message, {
    constexpr uint32_t kPause = 57608;
    constexpr uint32_t kIsEnding = 63528, kMultiplayer = 2, kMostLetters = 256, kMessageSize = 36;
    // Numbers of texts
    constexpr uint32_t kFirstPause = 230, kSecondPause = 231, kPlayerPauses = 232;
    const uint32_t player = ctx.r3.u32, out = ctx.r4.u32;
    const bool leavesOut = True(ctx.r6.u32);
    GuestFrame frame(ctx, base, 2192);
    const uint32_t session = TlsSlot(ctx, tls::kGameEngineGlobals);
    if (EngineOfMatch(ctx) == 0)
        return 0;
    // The network game is just being set up or ended: an empty text
    if (True(Call(ctx, base, simulation_is_not_in_step)))
    {
        Store16(out, 0);
        return 1;
    }
    // The data of the display (HUD), with its list of texts at +108
    const auto Display = [] { return Load32(TagData(Load32(Load32(kGameGlobalsTag) + 416)) + 16); };
    const auto Widget = [&] { return player != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (player + 46) * 4) : kNone; };
    // Fills in what stands for something else in the text, such as the name of a button
    const auto Finish = [&](uint32_t text) {
        Call(ctx, base, text_fill_in_parts, Widget(), text, 0u, kMostLetters, out);
        return 1u;
    };
    const auto Print = [&](uint32_t which, uint32_t text) {
        Store16(text, 0);
        Call(ctx, base, multiplayer_text_get, which, text);
        Call(ctx, base, wide_text_print, out, kMostLetters, text);
        return 1u;
    };
    const int32_t pause = Short(session + kPause);
    if (pause == 2 && Load8(TlsSlot(ctx, kGame) + kIsEnding) == 0)
        return Print(kFirstPause, frame.Address(1056));
    if (pause == 3)
        return Print(kSecondPause, frame.Address(32));
    if (pause == 1 && !leavesOut)
    {
        // Only for games with more than one player
        const uint32_t game = TlsSlot(ctx, kGame);
        if (Load32(game + 16) != kMultiplayer)
            return 0;
        if (Load8(game + 830) <= 1)
        {
            Store16(out, 0);
            return 1;
        }
        const uint32_t text = frame.Address(544), list = Load32(Display() + 108);
        Store16(text, 0);
        Call(ctx, base, text_list_find, list, kPlayerPauses, text);
        return Finish(text);
    }

    // The message for what is near the player {+20 its kind, +28 which one}
    const uint32_t message = TlsSlot(ctx, tls::kLocalGameEngineGlobals) + player * 12, which = Load32(message + 28);
    uint32_t text = kNone, display = 0;
    if (Load32(message + 20) != kNone && which != kNone)
    {
        display = Display();
        const uint32_t entry = Load32(display + 292) + which * kMessageSize;
        if (const uint32_t widget = Widget(); widget != kNone)
        {
            const uint32_t kindNow = Call(ctx, base, player_choose_round_message, widget);
            if (const uint32_t kind = Load32(TlsSlot(ctx, tls::kLocalGameEngineGlobals) + player * 12 + 20); kindNow == kind)
            {
                // There can be another text for games with teams
                text = Load32(entry + (True(Call(ctx, base, engine_has_teams)) ? 12 : 8));
                if (leavesOut && ((kind >= 26 && kind <= 28) || (kind >= 5 && kind <= 7)))
                    text = kNone;
            }
        }
    }
    if (text == kNone || text == 0)
    {
        Store16(out, 0);
        return 0;
    }
    const uint32_t letters = frame.Address(1568);
    Store16(letters, 0);
    Call(ctx, base, text_list_find, Load32(display + 108), text, letters);
    return Finish(letters);
})

// Works out one of an object's numbers that change (such as "how damaged" or "how hot"), as its tag describes it: made of up to three
// others.
//   In:  r3 the object; r4 the description {+0 bits, +4 the number that it is made of, .., +12 one that turns it on and off, +16 the
//        least that counts, +20 a curve, .., +40 one to multiply with}; r5 is passed on; r6 the address for the number; r7 the address
//        for a byte that is passed on
//   Out: r3 = 1 if the number is in use
// (name unconfirmed)
H3_REPLACE_INT(8231C388, object_evaluate_function, {
    // Bits of the description
    constexpr uint32_t kIsTurnedAround = 1, kIsNeverOff = 2, kIsAlwaysOn = 4, kStartsByChance = 8, kKeepsNumber = 16, kNeedsMore = 32;
    constexpr uint32_t kByTime = 3;  // a kind of curve
    // (what turns a whole number from 0 to 65535 into one from 0 to 1)
    constexpr uint32_t kPerRandomUnit = 0x82000B34;  // 0.000015259022
    const uint32_t object = ctx.r3.u32, description = ctx.r4.u32, passed = ctx.r5.u32, out = ctx.r6.u32, byteOut = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Somebody can have set the number by hand (such as a script)
    if (True(Call(ctx, base, object_function_override_get, object, Load32(description + 4), out)))
        return 1;
    const double zero = Real(kZero), one = Real(kOne);
    // What kind of description is it?
    const uint32_t number = frame.Address(4), bits = Load32(description);
    const bool canTurnOn = (bits & kIsNeverOff) == 0, isByTime = Load8(Load32(description + 32)) == kByTime;
    // Sends a number through the description's curve
    const auto Evaluate = [&](double x) {
        Fractions(ctx, x, one);
        Call(ctx, base, function_evaluate, description + 20);
        return ctx.f1.f64;
    };
    // Reads another number, and a byte that stays 1 only if it is 1 for all of them
    const auto Get = [&](uint32_t which, uint32_t at, uint32_t byteAt) {
        return Call(ctx, base, object_get_function_value, object, which, passed, at, byteAt);
    };
    // The number that it is made of
    StoreFloat(number, zero);
    uint32_t isOn = Get(Load32(description + 4), number, byteOut);
    double value = 0.0;
    if (isByTime)
    {
        // The curve runs by the clock. For some, each object starts at another place in it
        const uint32_t clock = TlsSlot(ctx, kGameTime);
        Store8(byteOut, 0);
        double time = Single(Float(int32_t(Load32(clock + 12))) * Real(clock + 8));
        if ((bits & kStartsByChance) != 0)
            time = Single(Float(int32_t((object * 0x0019660D + 0x3C6EF35F) >> 16)) * Real(kPerRandomUnit) + time);
        value = Evaluate(time);
        value = Single(value * Real(number));
        StoreFloat(number, value);
    }
    // The usual case: turn it around if wanted (1 becomes 0), and send it through the curve
    else if (True(isOn) || canTurnOn)
    {
        if ((Load32(description) & kIsTurnedAround) != 0)
            StoreFloat(number, Single(one - Real(number)));
        value = Evaluate(Real(number));
        StoreFloat(number, value);
        if (canTurnOn)
            isOn = value > zero ? 1 : 0;
    }
    else
        value = Real(number);

    // The second number, if there is one: multiply with it. Now both have to be in use
    if (const uint32_t other = Load32(description + 40); other != 0)
    {
        const uint32_t otherByte = frame.Address(0), factor = frame.Address(8);
        StoreFloat(factor, zero);
        Store8(otherByte, 0);
        const uint32_t otherIsOn = Get(other, factor, otherByte);
        value = Single(Real(factor) * Real(number));
        StoreFloat(number, value);
        Store8(byteOut, Load8(byteOut) != 0 && Load8(otherByte) != 0 ? 1 : 0);
        isOn = True(isOn) && True(otherIsOn) ? 1 : 0;
    }
    // Too small a number doesn't count, but some descriptions are always in use
    if (const double least = Real(description + 16); True(isOn) && least > zero)
        isOn = value > least ? 1 : 0;
    if ((Load32(description) & kIsAlwaysOn) != 0)
        isOn = 1;
    // The third number only says whether this one is in use
    if (const uint32_t other = Load32(description + 12); other != 0 && True(isOn))
    {
        const uint32_t otherByte = frame.Address(1), condition = frame.Address(16);
        StoreFloat(condition, zero);
        Store8(otherByte, 0);
        bool otherIsOn = True(Get(other, condition, otherByte));
        if (otherIsOn && (Load32(description) & kNeedsMore) != 0)
            otherIsOn = Real(condition) != zero;
        isOn = otherIsOn ? 1 : 0;
        value = Real(number);
        Store8(byteOut, Load8(byteOut) != 0 && Load8(otherByte) != 0 ? 1 : 0);
    }
    // The result, between 0 and 1. If it isn't in use it is 0, unless the description wants to keep it
    StoreFloat(out, True(isOn) || (Load32(description) & kKeepsNumber) != 0 ? ClampToUnit(value) : zero);
    return isOn;
})

// How important a character of the AI is to the players just now: near them, in front of them, or in their vehicle. It is worked out
// once and then remembered.
//   In:  r3 the character (an object)
//   Out: f1 = how important
// (name unconfirmed)
H3_REPLACE_FLOAT(82522430, unit_get_importance, {
    constexpr uint32_t kFar = 0x82000958, kPerDistance = 0x82058C0C, kChance = 0x82058C08, kLeast = 0x82028FCC;
    constexpr uint32_t kFactor = 0x82022518, kBase = 0x820226CC, kIsCarried = 0x04000000;
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    const uint32_t data = Data(ctx, object), handle = Load32(data + 364);
    if (handle == kNone)
        return zero;
    const uint32_t actor = Actor(ctx, handle);
    // Already worked out
    if (Load8(actor + 1020) != 0)
        return Real(actor + 1024);
    if (actor == 0)
        return zero;
    // For each player
    const uint32_t players = frame.Address(68), origin = frame.Address(40), toActor = frame.Address(8), facing = frame.Address(24);
    // Start a walk through the table of players
    Store32(players, TlsSlot(ctx, kPlayers));
    Store32(players + 4, kNone);
    Store32(players + 8, kNone);
    double most = zero;
    bool anybody = false;
    while (const uint32_t player = Call(ctx, base, data_iterator_next, players))
    {
        const uint32_t unit = Load32(player + 40);
        if (unit == kNone)
            continue;
        // What do they sit in? (What is carried itself doesn't count)
        uint32_t vehicle = Load32(Data(ctx, unit) + 16);
        while (vehicle != kNone && (Load32(Data(ctx, vehicle) + 4) & kIsCarried) != 0)
            vehicle = Load32(Data(ctx, vehicle) + 16);
        anybody = true;
        Call(ctx, base, object_get_origin, unit, origin);
        const Vector at = ReadVector(origin), own = ReadVector(actor + 856);
        const double x = Single(at.x - own.x), y = Single(at.y - own.y), z = Single(at.z - own.z);
        const double square = Single(x * x + Single(z * z + Single(y * y)));
        double importance = zero;
        if (vehicle != kNone && vehicle == Load32(actor + 904))
            // Both are in the same vehicle: a number by chance
            importance = Single(NextRandomUnit(TlsSlot(ctx, kRandomSeed)) * Real(kChance) + Real(kLeast));
        else if (!(square > Real(kFar)))
        {
            // The nearer, the more important
            double part = zero;
            WriteVector(toActor, {Single(own.x - at.x), Single(own.y - at.y), Single(own.z - at.z)});
            Copy(facing, Data(ctx, unit) + 424, 12);
            Call(ctx, base, vector3d_normalize, toActor);
            if (ctx.f1.f64 > zero)
            {
                part = Single(ppc::Fnmsub(square, Real(kPerDistance), one));
                // Less if the player looks away
                const Vector to = ReadVector(toActor), look = ReadVector(facing);
                const double same = Single(look.x * to.x + Single(look.z * to.z + Single(look.y * to.y)));
                if (same < zero)
                    part = Single(Single(Single(ClampToUnit(Single(same + one)) + one) * part) * half);
                // And less if the character knows only little about the player
                const uint32_t prop = Call(ctx, base, actor_find_prop_of_object, Load32(data + 364), unit, 0u, 0u);
                if (prop != kNone && Byte(TlsElement(ctx, kProps, prop, kPropSize) + 30) < 16)
                    part = Single(part * half);
            }
            importance = Single(part * Real(kFactor) + Real(kBase));
        }
        // The player to whom it matters most decides
        if (importance > most)
            most = importance;
    }
    if (!anybody)
        most = one;
    StoreFloat(actor + 1024, most);
    Store8(actor + 1020, 1);
    return most;
})

// Works out the numbers of a camera's window: how wide and high it sees, and where its middle is.
//   In:  r3 the camera {.., +40 how much it sees (an angle), .., +48 the window, .., +72 the size of all, .., +84 the part drawn};
//        r4 the borders {left, right, bottom, top} from -1 to 1, or 0 for all; r5 the address for the numbers;
//        f1 how much wider than high, or 0 to work it out
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82148FF8, camera_get_window, {
    constexpr uint32_t kMinusHalf = 0x820254E4, kIsTest = 0x8272CAFE, kFirst = 0x82025888, kSecond = 0x82058840;
    const uint32_t camera = ctx.r3.u32, borders = ctx.r4.u32, out = ctx.r5.u32;
    const double wanted = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const double one = Real(kOne), half = Real(kHalf);
    // Which part of the whole picture is drawn at once?
    const double partWide = Single(Float(Short(camera + 90)) / Float(Short(camera + 74)));
    const double partHigh = Single(Float(Short(camera + 88)) / Float(Short(camera + 72)));
    StoreFloat(out + 16, Single(Float(Short(camera + 54) - Short(camera + 50)) * partWide));
    StoreFloat(out + 20, Single(Float(Short(camera + 52) - Short(camera + 48)) * partHigh));
    if (borders == 0)
    {
        for (uint32_t i = 0; i < 16; i += 8)
        {
            StoreFloat(out + i, Real(kMinusOne));
            StoreFloat(out + i + 4, one);
        }
    }
    else
        Copy(out, borders, 16);
    {
        const double left = Real(out), right = Real(out + 4), bottom = Real(out + 8), top = Real(out + 12);
        const double wide = Single(Single(right - left) * half), high = Single(Single(top - bottom) * half);
        StoreFloat(out + 24, wide);
        StoreFloat(out + 28, high);
        StoreFloat(out + 32, Single(Single(Single(left + right) / wide) * Real(kMinusHalf)));
        StoreFloat(out + 36, Single(Single(Single(bottom + top) / high) * Real(kMinusHalf)));
    }
    // How much is seen at a distance of 1: the tangent of half the angle
    ctx.f1.f64 = Single(Real(camera + 40) * half);
    Call(ctx, base, game_tan);
    double size = Single(ctx.f1.f64);
    double shape = wanted;
    // A rectangle is {top, left, bottom, right}, 16 bits each
    if (wanted == Real(kZero))
    {
        // By the shape of the television
        shape = Single(Real(out + 16) / Real(out + 20));
        Call(ctx, base, video_get_aspect_ratio);
        const double television = ctx.f1.f64;
        const uint32_t screen = frame.Address(0);
        Call(ctx, base, screen_get_rectangle, screen);
        const double itsShape = Single(Float(Short(screen + 6) - Short(screen + 2)) / Float(Short(screen + 4) - Short(screen)));
        if (!(std::fabs(Single(itsShape - television)) < Real(kAlmostNothing)))
            shape = Single(Single(shape / itsShape) * television);
    }
    const uint32_t film = TlsSlot(ctx, tls::kCinematics);
    if (film != 0 && Load8(film + 5) != 0)
    {
        if (Load32(Call(ctx, base, video_mode_get) + 12) == 0)
        {
            // An old television: less of the height is used
            const uint32_t screen = frame.Address(40);
            Call(ctx, base, screen_get_rectangle, screen);
            const double part = Single(Real(out + 20) / Float(Short(screen + 4)));
            StoreFloat(out + 8, Single(Real(out + 8) * part));
            StoreFloat(out + 12, Single(part * Real(out + 12)));
        }
        else if (Load8(kIsTest) != 0)
            size = Single(Single(size * Real(kFirst)) * Real(kSecond));
    }
    // The factors for drawing, and the four sides as seen from the camera
    const double wide = Single(Real(out + 24) * shape), high = Single(Real(out + 28) * size);
    const double middleX = Real(out + 32), middleY = Real(out + 36);
    const double perHigh = Single(one / high), perWide = Single(one / Single(wide * size));
    StoreFloat(out + 44, perHigh);
    StoreFloat(out + 40, perWide);
    const double y = Single(one / perHigh), x = Single(one / perWide);
    StoreFloat(out + 56, ppc::Neg(Single(Single(middleY + one) * y)));
    StoreFloat(out + 60, ppc::Neg(Single(Single(middleY - one) * y)));
    StoreFloat(out + 48, ppc::Neg(Single(Single(middleX + one) * x)));
    StoreFloat(out + 52, ppc::Neg(Single(Single(middleX - one) * x)));
    return ctx.r3.u32;
})

// What a character's way consists of: is there one that is ready? {.., +1828 its state (1 = ready), .., +1836 1 = there is one}
static bool HasWay(uint32_t actor)
{
    return Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1;
}

// Finds a place to fire from that fits the character's present orders, and lets it go there.
//   In:  r3 the character; r4 the reason (1 = an attack); r5 the address for "it may move freely", or 0; r6 the address for "the way is
//        not on the ground only", or 0; r7 the address for how long the way is, or 0; r8 a byte for the search; r9 1 = not the place
//        that it has now
//   Out: r3 = 1 if it has a way
// (name unconfirmed)
H3_REPLACE_INT(8250C430, actor_find_place_and_go, {
    constexpr uint32_t kSearchSize = 5924, kNoPlace = 0x8272D274, kStepSize = 28, kIsOther = 6;
    const uint32_t actor = ctx.r3.u32, reason = ctx.r4.u32, freeOut = ctx.r5.u32, otherOut = ctx.r6.u32, lengthOut = ctx.r7.u32;
    const uint32_t how = ctx.r8.u32, notTheSame = ctx.r9.u32;
    GuestFrame frame(ctx, base, 6224);
    const uint32_t data = Actor(ctx, actor);
    uint32_t result = 0;
    uint32_t orders = 0, target = kNone;
    // Which orders does it have, and which place belongs to them? (+60: it can go somewhere at all)
    if (Load8(data + 60) != 0)
    {
        orders = Load32(data + 92);
        if (const uint32_t its = Call(ctx, base, character_get_morph_properties, orders); its != 0)
            target = Load32(its + 44);
    }
    if (target != kNone)
    {
        // While it searches, the character has the orders of the place
        const uint32_t before = Load8(data + 916), search = frame.Address(160);
        Store32(data + 92, target);
        Store8(data + 916, 0);
        // Say what kind of place it looks for. All that isn't filled in is 0
        Call(ctx, base, memory_fill, search, 0u, kSearchSize);
        Store8(search + 1860, how);
        Store16(search, 0);
        Store8(search + 94, reason == 1 ? 1 : 0);
        // Leave out the place that it has
        if (const uint32_t now = Load32(data + 1488); True(notTheSame) && now != Load32(kNoPlace))
        {
            Store8(search + 1932, 1);
            Store8(search + 1933, 1);
            Store32(search + 1934, now);
        }
        // Search. The list of places that it works with is large, and must be given back
        const uint32_t flag = frame.Address(0), kind = frame.Address(4), listAt = frame.Address(8), found = frame.Address(16);
        const uint32_t list = Call(ctx, base, shared_buffer_take);
        Store32(listAt, list);
        const uint32_t place = Call(ctx, base, actor_choose_position_or_keep, actor, search, found, kind, list, flag);
        // Found one, and it could be sent there
        if (place != Load32(kNoPlace) &&
            Call(ctx, base, actor_set_firing_position, actor, place, found, Load32(kind), Load8(flag) != 0 ? list : 0u,
                1u) != Load32(kNoPlace))
        {
            result = 1;
            if (otherOut != 0)
            {
                // Does the way have a step that isn't on the ground?
                if (Load8(found + 96) != 0)
                    Store8(otherOut, 1);
                else if (HasWay(Actor(ctx, actor)))
                {
                    const uint32_t way = data + 1836;
                    for (int32_t i = 0; i < Byte(way + 62); i = int16_t(i + 1))
                    {
                        const uint32_t step = way + 64 + uint32_t(i) * kStepSize;
                        if (Load16(step) == kIsOther)
                            Store8(otherOut, 1);
                        else if (True(Call(ctx, base, pathfinding_sector_reference_valid, step + 4)))
                        {
                            const uint32_t surface = Load32(step + 4);
                            Store32(kind, surface);
                            const uint32_t area = Call(ctx, base, structure_bsp_get_pathfinding_data, surface >> 16);
                            const uint32_t bits = Load16(Load32(area + 4) + uint32_t(int16_t(surface)) * 8);
                            Store8(otherOut, ~bits >> 4 & 1);
                        }
                        if (Load8(otherOut) != 0)
                            break;
                    }
                }
            }
            // How far does it have to go? 0 if it is there already
            if (lengthOut != 0)
            {
                double length = Real(kZero);
                if (HasWay(Actor(ctx, actor)))
                {
                    Call(ctx, base, actor_path_get_length, actor, kNone);
                    length = ctx.f1.f64;
                }
                StoreFloat(lengthOut, length);
            }
        }
        // No place or no way: it can't go anywhere now
        if (result == 0)
            Store8(Actor(ctx, actor) + 60, 0);
        // Give the memory back, and the character its own orders again
        Call(ctx, base, shared_buffer_release, listAt);
        Store32(data + 92, orders);
        Store8(data + 916, before);
    }
    if (freeOut != 0)
    {
        // It may move freely while it is on its way, but not in an attack while it climbs on a wall
        constexpr uint32_t kOnItsWay = 2;
        bool isFree = Load16(Actor(ctx, actor) + 1828) == kOnItsWay;
        if (const uint32_t object = Load32(data + 20); isFree && object != kNone && reason == 1)
            if (const uint32_t its = Data(ctx, object); Load32(its + uint32_t(Short(its + 358))) == motor_states::kClimb)
                isFree = false;
        Store8(freeOut, isFree ? 1 : 0);
    }
    return result;
})

// The speed with which a character has to jump to land on its enemy, who runs on in the meantime.
//   In:  r3 the character; r4 its object; r5 1 = aim anew; r7 the address for the speed
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82516748, actor_get_jump_speed, {
    constexpr uint32_t kIsJumping = 0x40, kAddedSpeed = 0x82042914;
    const uint32_t actor = ctx.r3.u32, object = ctx.r4.u32, aimAnew = ctx.r5.u32, out = ctx.r7.u32, data = Actor(ctx, actor);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    // The jump is dealt with: take the bit away
    const auto Finish = [&] {
        Store32(data + 1720, Load32(data + 1720) & ~kIsJumping);
        return 1u;
    };
    // Not from a vehicle, and only if it wants to jump
    if (Load32(data + 904) != kNone || (Load32(data + 1720) & kIsJumping) == 0)
        return Finish();
    const double zero = Real(kZero), one = Real(kOne);
    // What the character remembers of the jump: +2108 the direction, flat, +2116 how fast forward, +2120 how fast upwards, +2124 the
    // enemy
    const auto Aim = [&] {
        const uint32_t prop = Load32(data + 2124);
        // Without an enemy, or for something that isn't a character, the old aim stays
        if (prop == kNone || !True(aimAnew) || (ShiftBit(Load8(Load32(TlsSlot(ctx, tls::kObjects) + 68) + (object & 0xFFFF) * 16 + 3)) & 1) == 0)
            return;
        const uint32_t numbers = Call(ctx, base, actor_get_charge_properties, actor);
        if (numbers == 0)
            return;
        const uint32_t itsProp = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kProps), prop);
        if (itsProp == 0)
            return;
        const uint32_t enemy = Call(ctx, base, prop_reference_position, itsProp);  // {.., +4 where, .., +16 its middle, +28 its speed}
        const uint32_t direction = frame.Address(48), forwards = frame.Address(60), upwards = frame.Address(64);
        const uint32_t place = frame.Address(72), way = frame.Address(88), lowest = frame.Address(100), hit = frame.Address(112);
        const double most = Real(numbers + 40), speed = Real(data + 2116);
        Copy(place, enemy + 4, 12);
        const Vector itsPlace = ReadVector(place), itsSpeed = ReadVector(enemy + 28);
        // How long will it take? By the speed of the last time
        double time = Real(kTwo);
        if (speed > zero)
        {
            const double x = Single(Real(data + 856) - itsPlace.x), y = Single(Real(data + 860) - itsPlace.y);
            const double z = Single(Real(data + 864) - itsPlace.z);
            time = Single(Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))) / speed);
        }
        Store16(hit + 32, 0xFFFF);
        WriteVector(direction, {itsSpeed.x, itsSpeed.y, zero});
        WriteVector(way, {Single(itsSpeed.x * time), Single(itsSpeed.y * time), Single(time * zero)});
        Call(ctx, base, vector3d_normalize, direction);
        double distance = ctx.f1.f64;
        if (distance > zero)
        {
            // Where will the enemy be then? A wall can stop them
            const double radius = Real(TagData(Load32(Data(ctx, object))) + 920);
            if (True(Call(ctx, base, collision_test_vector, Whole{Load64(kLineTestFlight)}, 0u, enemy + 16, way, kNone, kNone, kNone, hit)))
            {
                const Vector w = ReadVector(way);
                const double length = Single(std::sqrt(Single(w.x * w.x + Single(w.z * w.z + Single(w.y * w.y)))));
                distance = Single(length * Real(hit + 4));
            }
            const double go = Single(distance - radius);
            const Vector d = ReadVector(direction), e = ReadVector(enemy + 4);
            WriteVector(place, {Single(d.x * go + e.x), Single(d.y * go + e.y), Single(go * d.z + e.z)});
        }
        // Can it get there? If not, then with a little more than the lowest speed that would
        const auto Try = [&](double fastest, uint32_t lowestOut) {
            Store32(frame.Address(4), direction);
            Store32(frame.Address(12), 0);
            Store32(frame.Address(20), 0);
            Store32(frame.Address(28), 0);
            Store32(frame.Address(36), upwards);
            Store32(frame.Address(44), forwards);
            Fractions(ctx, fastest, one);
            return True(Call(ctx, base, aim_with_gravity, ctx.r3.u32, ctx.r4.u32, data + 856, place, lowestOut, 0u, 0u, 0u));
        };
        if (!Try(most, lowest) && !Try(Single(Real(lowest) + Real(kAddedSpeed)), 0))
            return;
        // Remember the new aim: both speeds, and the direction along the ground
        Copy(data + 2116, forwards, 4);
        Copy(data + 2120, upwards, 4);
        StoreFloat(direction + 8, zero);
        Call(ctx, base, vector3d_normalize, direction);
        if (ctx.f1.f64 > zero)
            Copy(data + 2108, direction, 8);
    };
    Aim();
    const double speed = Real(data + 2116);
    // The speed: along the ground in that direction, and upwards
    WriteVector(out, {Single(Real(data + 2108) * speed), Single(Real(data + 2112) * speed), Real(data + 2120)});
    return Finish();
})

// A character of the AI goes around its enemy: looks for the next place, and decides whether it goes on with that.
//   In:  r3 the character; r4 the state of that behavior {.., +36 ticks to wait, +38 ticks until it gives up, .., +42 1 = goes on}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "perimeter")
H3_REPLACE_INT(82549618, behavior_perimeter_decide, {
    constexpr uint32_t kSearchSize = 5924, kNoPlace = 0x8272D274;
    constexpr uint32_t kNearer = 0x82022DBC, kLeastFar = 0x82022BA4, kWait = 0x82024264, kSameWay = 0x8202215C, kLine = 52;
    const uint32_t actor = ctx.r3.u32, state = ctx.r4.u32, data = Actor(ctx, actor);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6224);
    const uint32_t enemy = TlsElement(ctx, kProps, Load32(data + 1196), kPropSize);
    // Does it know well where the enemy is? {.., +28 how much it knows, .., +52 how far}
    const auto KnowsWell = [&] { return Byte(enemy + 28) >= 1 && Byte(enemy + 28) <= 2; };
    // Look for another place, if it can go somewhere at all
    if (Load8(data + 60) != 0)
    {
        const uint32_t search = frame.Address(192), flag = frame.Address(0), kind = frame.Address(8), listAt = frame.Address(20);
        const uint32_t found = frame.Address(48);
        Call(ctx, base, memory_fill, search, 0u, kSearchSize);
        Store16(search, 0);
        if (Call(ctx, base, actor_get_current_weapon, actor) == kNone)
        {
            // How far from the enemy the place should be
            const double distance = Real(enemy + 52), least = Real(kOne), most = Real(kLeastFar);
            StoreFloat(search + 2256, Real(kNearer));
            StoreFloat(search + 2260, distance < least ? least : distance);
            StoreFloat(search + 2264, distance < most ? most : distance);
            Store8(search + 2268, 1);
        }
        // Search. The list of places that it works with is large, and must be given back
        Store8(search + 1860, 1);
        const uint32_t list = Call(ctx, base, shared_buffer_take);
        Store32(listAt, list);
        Call(ctx, base, actor_recent_values_reset, actor);
        const uint32_t place = Call(ctx, base, actor_choose_position_or_keep, actor, search, found, kind, list, flag);
        if (place != Load32(kNoPlace) && Load32(data + 1488) != place)
        {
            // Another place is better if it is nearer, or if the character doesn't know well where the enemy is
            const double nearer = Single(Real(enemy + 52) - Real(kNearer));
            if (Real(found + 48) < Single(nearer * nearer) || !KnowsWell())
                Call(ctx, base, actor_set_firing_position, actor, place, found, Load32(kind), Load8(flag) != 0 ? list : 0u, 1u);
        }
        // It is on its way: how long it waits when it has arrived, in ticks
        if (HasWay(Actor(ctx, actor)))
            Store16(state + 36, ToWhole(Single(Float(TicksPerSecond(ctx)) * Real(kWait) + Real(kHalf))));
        Call(ctx, base, shared_buffer_release, listAt);
    }
    // Is it over with this? Only one that stands and knows well where its enemy is thinks about that
    if (Load8(state + 42) == 0 || HasWay(Actor(ctx, actor)) || True(Call(ctx, base, unit_has_active_stimulus, Load32(data + 20)))
        || !KnowsWell()) return 1;
    // It stands. After some time, does the enemy go away from it, in the same direction as it looks? Then it says so and gives up
    if (Short(state + 38) <= 0)
        return 1;
    Store16(state + 38, Load16(state + 38) - 1);
    if (Short(state + 38) > 0 || Load32(enemy + 20) == kNone)
        return 1;
    const uint32_t tracking = TlsElement(ctx, kTrackings, Load32(enemy + 20), kTrackingSize);
    if (tracking == 0)
        return 1;
    const double zero = Real(kZero);
    const uint32_t itsWay = frame.Address(8), look = frame.Address(24);
    Copy(itsWay, tracking + 156, 8);
    StoreFloat(itsWay + 8, zero);
    Copy(look, data + 940, 12);
    Call(ctx, base, vector3d_normalize, itsWay);
    if (!(ctx.f1.f64 > zero))
        return 1;
    // 1 = exactly the same direction. Line 52 is what it says then
    const double same = Single(Real(look) * Real(itsWay) + Single(Real(itsWay + 4) * Real(look + 4)));
    if (same > Real(kSameWay) && True(Call(ctx, base, unit_begin_plain_task, Load32(data + 20), kLine)))
        Store8(state + 42, 0);
    return 1;
})

// Marks the places in a list that are too close to something in the way, so that a character doesn't choose them.
//   In:  r3 the character; r4 the search {.., +20 1 = keep them in the list}; r5 how many places; r6 the places, 136 bytes each
//        {.., +12 where, .., +76 1 = can be used, +77 1 = something is in the way}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8255ECB8, actor_mark_blocked_places, {
    constexpr uint32_t kPlaceSize = 136, kUp = 0x8203AAE4, kIsFlat = 0x1000, kFarOnFoot = 0x82022850, kFarInVehicle = 0x82032900;
    constexpr uint32_t kLeastRadius = 0x8203385C, kInVehicle = 385, kOnFoot = 391, kObstacleSize = 20;
    const uint32_t actor = ctx.r3.u32, search = ctx.r4.u32, places = ctx.r6.u32, data = Actor(ctx, actor);
    const int32_t count = int16_t(ctx.r5.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 5392);
    // On foot other things are in the way than in a vehicle. (surface = what it stands on)
    const uint32_t what = Load32(data + 904) != kNone ? kInVehicle : kOnFoot, surface = data + 936;
    const double zero = Real(kZero), leastRadius = Real(kLeastRadius);
    // Bring up to date what is known about that surface
    Call(ctx, base, actor_update_own_location, actor);
    // Which way is up for the ground that it stands on? Mostly the third axis
    uint32_t axis = 2;
    bool isPositive = true;
    if (True(Call(ctx, base, pathfinding_sector_reference_valid, surface)))
    {
        const uint32_t which = Load32(surface), normal = frame.Address(56);
        Store32(frame.Address(48), which);
        // Which plane of the level is it? A flat one points straight up, others are calculated
        const uint32_t area = Call(ctx, base, structure_bsp_get_pathfinding_data, which >> 16);
        const int32_t plane = Short(Load32(area + 4) + uint32_t(int16_t(which)) * 8);
        ctx.r3.u64 = uint32_t(plane);
        if ((uint32_t(plane) & kIsFlat) != 0)
            Copy(normal, kUp, 12);
        else
            Call(ctx, base, ai_direction_from_flags, uint32_t(plane), normal);
        // The largest of the three numbers says which axis it is, and its sign to which side
        const double x = std::fabs(Real(normal)), y = std::fabs(Real(normal + 4)), z = std::fabs(Real(normal + 8));
        if (z < y || z < x)
            axis = y < x ? 0 : 1;
        isPositive = Real(normal + axis * 4) > zero;
    }
    // How large is it? A vehicle that it drives counts too
    uint32_t object = Load32(data + 20);
    if (!True(Call(ctx, base, record_object_is_creature, Actor(ctx, actor))) && Load8(data + 899) != 0)
        object = Load32(data + 904);
    // Its radius is in the tag of the character, or of the vehicle, but it is never less than 0.2
    uint32_t numbers = 0, at = 0;
    if (Load8(data + 899) == 0 && !True(Call(ctx, base, record_object_is_creature, Actor(ctx, actor))))
    {
        numbers = Call(ctx, base, character_get_movement_properties, Load32(data + 92));
        at = 4;
    }
    else
    {
        numbers = Call(ctx, base, actor_get_vehicle_properties, actor, Load32(Data(ctx, object)));
        at = 36;
    }
    double radius = leastRadius;
    if (numbers != 0)
        if (const double its = Real(numbers + at); its > leastRadius)
            radius = its;

    // Collect what is in the way: {+2 how many, .., +20 for each {x, y, radius}}
    const uint32_t ignored = frame.Address(80), obstacles = frame.Address(112);
    for (uint32_t i = 0; i < 10; i += 2)
        Store16(obstacles + i, 0);
    Call(ctx, base, actor_get_pathfinding_settings, actor, ignored);
    // How far around itself it looks. The function's last arguments are in memory
    ctx.f1.f64 = Real(Load32(data + 904) == kNone ? kFarOnFoot : kFarInVehicle);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(20), kZeroVector);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(36), object);
    Store32(frame.Address(44), kNone);
    Call(ctx, base, actor_test_way_for_objects, actor, what, axis, isPositive ? 1u : 0u, ignored, obstacles, 0u, data + 856);
    // Those that are so near each other that nobody fits between them count as one
    ctx.f1.f64 = radius;
    Call(ctx, base, points_group_by_distance, obstacles);
    const int32_t found = Short(obstacles + 2);
    // Go through the places and compare each with all that is in the way
    for (int32_t i = 0; i < count && found > 0; ++i)
    {
        const uint32_t place = places + 12 + uint32_t(i) * kPlaceSize;
        if (Load8(place + 64) == 0)
            continue;
        const double x = Real(place), y = Real(place + 4);
        bool isBlocked = false;
        for (int32_t j = 0; j < found && !isBlocked; ++j)
        {
            const uint32_t obstacle = obstacles + 20 + uint32_t(j) * kObstacleSize;
            const double away = Single(Real(obstacle) - x), side = Single(Real(obstacle + 4) - y);
            const double distance = Single(std::sqrt(Single(side * side + Single(away * away))));
            // It reaches into the place's middle
            isBlocked = Single(Single(Real(obstacle + 8) + radius) - distance) > radius;
        }
        if (!isBlocked)
            continue;
        // Note it, and take the place out, unless the search wants to keep such places
        Store8(place + 65, 1);
        if (Load8(search + 20) == 0)
            Store8(place + 64, 0);
    }
    return ctx.r3.u32;
})

// How much a vehicle speeds up in this tick to come a given distance and then stand.
//   In:  r3 1 = it may not go below or above certain speeds; r4 1 = divide by the weight; f1 the weight; f2 how far it still is, with a
//        sign; f3 the strongest push; f4 the speed now; f5 the highest speed; f6 how much nearer to count it; f7 the power for a push
//        that depends on the distance, or 0; on the stack: 1 = push as hard as possible, and the address for how much of the highest
//        speed it has
//   Out: f1 = the change of speed
// (name unconfirmed)
H3_REPLACE_FLOAT(8225DD88, speed_change_to_stop_at, {
    constexpr uint32_t kLeastSpeed = 0x82022024, kMostBack = 0x82021694;
    const bool isLimited = True(ctx.r3.u32), byWeight = True(ctx.r4.u32);
    const double weight = ctx.f1.f64, way = ctx.f2.f64, strongest = ctx.f3.f64, speed = ctx.f4.f64, highest = ctx.f5.f64;
    const double nearer = ctx.f6.f64, power = ctx.f7.f64;
    const bool isFull = Load8(ctx.r1.u32 + 95) != 0;
    const uint32_t partOut = Load32(ctx.r1.u32 + 100);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const double zero = Real(kZero), one = Real(kOne), tiny = Real(kTiny), distance = std::fabs(way), tick = SecondsPerTick(ctx);
    const auto Sign = [&](double x) { return x == zero ? 0.0 : x < zero ? -1.0 : 1.0; };
    const auto Positive = [&](double x) { return x < zero ? ppc::Neg(x) : x; };
    double push = strongest;
    if (power > tiny)
    {
        Fractions(ctx, distance, power);
        Call(ctx, base, game_pow);
        push = Single(Single(ctx.f1.f64) * strongest);
    }
    // The change in one tick, and how far the speed goes in one tick
    const double change = byWeight && weight > tiny ? Single(Single(push / weight) * tick) : Single(tick * push);
    const double step = Single(tick * speed), size = Positive(change);
    const double left = Single(ppc::Fnmsub(Sign(way), nearer, way));
    double wanted = 0.0;
    if (change > tiny)
    {
        if (isFull)
            wanted = Single(change + speed);
        else if (std::fabs(Single(Single(Single(Single(std::fabs(speed) / size) + one) * step) * Real(kHalf))) < distance)
            // There is still room: faster towards it
            wanted = Single(Sign(left) * (size > distance ? distance : size) + speed);
        else
            // As fast as it can be here to stand in time
            wanted = Single(Single(std::sqrt(Single(Single(size * distance) * Real(kTwo)))) * Sign(speed));
        const double least = isLimited ? Real(kLeastSpeed) : speed;
        const double more = wanted > least ? wanted : least;
        wanted = !(more < highest) ? highest : more;
    }
    else
    {
        // It brakes, or goes backwards
        const double slower = Single(change + speed), back = ppc::Neg(highest), more = slower > back ? slower : back;
        const double most = isLimited ? Real(kMostBack) : speed;
        wanted = more < most ? more : most;
    }
    StoreFloat(partOut, Positive(highest) > tiny ? Positive(Single(speed / highest)) : zero);
    // Not more than one tick can do
    const double difference = Single(wanted - speed), least = ppc::Neg(size), more = difference > least ? difference : least;
    return more < size ? more : size;
})

// Prepares what happens in the next tick of a game: from the network's messages, or, on the host, by collecting it and running it
// through the same way of writing and reading that the others get it by.
//   In:  r3 the simulation {.., +8 its kind, .., +40 the tick, .., +5036 the first message that waits, .., +5044 and +5072 lists}; r4 1 =
//        also what the players do; r5 the address for the tick's data; r6 the address for {bits, two numbers}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A46C0, simulation_build_update, {
    constexpr uint32_t kBuffer = 0x20000, kUpdateSize = 5288;
    const uint32_t simulation = ctx.r3.u32, withPlayers = ctx.r4.u32, update = ctx.r5.u32, info = ctx.r6.u32;
    GuestFrame frame(ctx, base, 131296);
    const auto Count = [&](uint32_t at, uint32_t by) { Store32(simulation + at, Load32(simulation + at) + by); };
    const uint32_t kind = Load32(simulation + 8);
    if (h3::native::simulation_world::RepeatsSteps(kind))
    {
        // The host has sent it: take the first message of those that wait
        const uint32_t message = Load32(simulation + 5036);
        Call(ctx, base, memory_copy, update, message + 4, kUpdateSize);
        Copy(info, message + 5292, 12);
        // Take it out of the list: the next one is the first now, and if it was the last one, too, there is none
        const uint32_t next = Load32(message + 5316);
        Store32(simulation + 5036, next);
        if (Load32(simulation + 5040) == message)
            Store32(simulation + 5040, 0);
        Call(ctx, base, network_memory_free, message);
        Count(5028, kNone);
        Count(5032, kNone);
        Count(5016, 1);
        return ctx.r3.u32;
    }
    Store16(info, Load16(info) | 1);
    // The number of this tick, the time, and the seed for everything by chance. Others can check these
    Store32(update, Load32(simulation + 40));
    Store32(update + 5184, Now(ctx));
    Store32(update + 5188, Load32(TlsSlot(ctx, kRandomSeed)));
    // Something that was kept for this tick {.., +28 its number, +36 its data, .., +132 1 = there is one}
    const uint32_t saved = Load32(kSimulationWatcher);
    Store8(update + 3924, 0);
    if (Load8(saved + 132) != 0)
    {
        Store32(update + 3928, Load32(saved + 28));
        Call(ctx, base, memory_copy, update + 3932, saved + 36, 96u);
        Call(ctx, base, shared_players_remove_gone, saved);
        Store8(update + 3924, 1);
        Store8(saved + 132, 0);
    }
    Call(ctx, base, network_events_apply);
    // Bits of the update
    constexpr uint32_t kHasPlayers = 1, kFirst = 2, kSecond = 4, kHasList = 8;
    const auto Bits = [&] { return uint32_t(Load16(update + 4)); };
    Store16(update + 4, True(withPlayers) ? Bits() | kHasPlayers : Bits() & ~kHasPlayers);
    if ((Bits() & kHasPlayers) != 0)
    {
        // What the players do. Then two notes that are only sent once
        Call(ctx, base, players_gather_states, simulation, update);
        const uint32_t now = Load32(simulation + 8);
        if (!h3::native::simulation_world::IsClient(now) && Load8(simulation + 51) != 0)
        {
            Store16(update + 4, Bits() | kFirst);
            Store8(simulation + 51, 0);
        }
        if (Load8(simulation + 52) != 0)
        {
            Store16(update + 4, Bits() | kSecond);
            Store8(simulation + 52, 0);
        }
    }
    // Two lists {1 = there is one, .., +12 how many, ..}: empty at first, then taken from the simulation
    const uint32_t first = update + 5232, second = update + 5260;
    for (const uint32_t list : {first, second})
    {
        for (uint32_t i = 4; i <= 24; i += 4)
            Store32(list + i, 0);
        Store8(list, 1);
    }
    const auto HasSome = [](uint32_t list) { return Load8(list) != 0 && int32_t(Load32(list + 12)) > 0; };
    const uint32_t itsFirst = simulation + 5044, itsSecond = simulation + 5072;
    if (HasSome(itsFirst))
        Call(ctx, base, message_lists_join, first, itsFirst);
    if (HasSome(itsSecond))
        Store16(update + 4, Bits() | kHasList);
    if ((Bits() & (kHasPlayers | kHasList)) != 0 && HasSome(itsSecond))
        Call(ctx, base, message_lists_join, second, itsSecond);

    // Write it to a buffer, as for the network {the start, the end, the size, 1}, ...
    const uint32_t stream = frame.Address(0), buffer = frame.Address(160);
    Store32(stream, buffer);
    Store32(stream + 4, buffer + kBuffer);
    Store32(stream + 8, kBuffer);
    Store32(stream + 12, 1);
    Call(ctx, base, bitstream_reset, stream, 0u);
    Call(ctx, base, bit_stream_start, stream, 1u);
    Call(ctx, base, tick_update_write, stream, update);
    Call(ctx, base, bitstream_write_finish, stream);
    for (const uint32_t list : {first, second})
        if (Load8(list) != 0)
        {
            Call(ctx, base, message_list_empty, list);
            Store8(list, 0);
        }
    // ... and read it again, so that the host has exactly what the others get
    Call(ctx, base, bitstream_reset, stream, 3u);
    Call(ctx, base, simulation_update_read, stream, update);
    return ctx.r3.u32;
})

// Draws one piece of the map's walls and floors: chooses its picture and settings, and gives the order to the graphics chip.
//   In:  r3 which entry of the list of pieces {+0 bits, +4 which part of the map, +6 which piece, .., +10 which step, +12 a material's
//        number, or 0}; r4 is passed on; r5 bits: only draw it if it has one of these
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82175490, map_piece_draw, {
    // Where the drawing keeps its things {.., +4 and +68 two addresses for each part of the map, .., +6280 the list, .., +30912 the last
    // part, +30916 the last kind of piece, +30920 the last piece}
    constexpr uint32_t kPieceSize = 120, kKindSize = 184, kPartSize = 108, kMaterialSize = 36, kNoLight = 255, kIsUnlit = 2;
    constexpr uint32_t kLastPicture = 0x8319A414, kCounter = 0x828C29C7;
    const uint32_t entry = kDrawingSteps + 6280 + ctx.r3.u32 * 16, passed = ctx.r4.u32, wanted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 160);
    const auto Finish = [&] {
        Store8(kShaderObjectIsKnown, 0);
        Call(ctx, base, render_globals_reset);
        return ctx.r3.u32;
    };
    // Not seen, or not wanted in this pass
    if (Load8(entry + 12) == 0 || (Load32(entry) & wanted) == 0)
        return Finish();
    const uint32_t part = uint32_t(Short(entry + 4)), number = Load16(entry + 6);
    const uint32_t map = TagData(Load32(Load32(Load32(kScenario) + 24) + part * kPartSize + 12));
    const uint32_t buffers = Load32(kDrawingSteps + 68 + part * 4), other = Load32(kDrawingSteps + 4 + part * 4);
    const uint32_t materials = Load32(map + 196), piece = Load32(map + 436) + number * kPieceSize;
    const int32_t kindNumber = Short(piece + 52);
    const uint32_t kind = Load32(kStructurePieces + TlsSlot(ctx, tls::kThreadIndex) * 256 + part * 12) + uint32_t(kindNumber) * kKindSize;
    // The settings stay the same for pieces that follow each other
    if (part != Load32(kDrawingSteps + 30912))
    {
        Store32(kDrawingSteps + 30912, part);
        Store32(kDrawingSteps + 30916, kNone);
        Store32(kDrawingSteps + 30920, kNone);
    }
    if (uint32_t(kindNumber) != Load32(kDrawingSteps + 30916))
    {
        Call(ctx, base, device_set_viewport_planes, Load32(buffers + 20) + uint32_t(Load16(kind + 178)) * 44);
        Store32(kDrawingSteps + 30916, uint32_t(kindNumber));
    }
    if (number != Load32(kDrawingSteps + 30920))
    {
        Call(ctx, base, device_set_model_matrix, piece);
        Store32(kDrawingSteps + 30920, number);
    }
    {
        const uint32_t which = Load16(entry + 6), marks = frame.Address(32);
        Store8(marks, part);
        Store8(marks + 1, 0);
        const uint32_t mark = Load16(marks), light = uint32_t(Short(Load32(map + 436) + which * kPieceSize + 112));
        Store32(frame.Address(12), 0);
        Store32(frame.Address(20), which);
        Store32(frame.Address(28), 0);
        ctx.f1.f64 = Real(kOne);
        Call(ctx, base, models_set_object_light, 1u, part, kNone, which, mark, light, mark, light);
    }
    // Its corners, and the step of drawing
    const uint32_t mesh = Load32(buffers + 8) + uint32_t(Load16(kind + 176)) * 76;
    const uint32_t step = Load32(mesh + 4) + uint32_t(Load16(entry + 10)) * 16;
    Store32(frame.Address(4), piece);
    const uint32_t shader = Call(ctx, base, level_piece_prepare_light, passed, part, other, buffers, mesh, step, materials, entry);
    Call(ctx, base, stencil_set_marks, uint32_t(Load8(entry + 12)), 0u, 0u, 0u);
    // Some materials shine: then the step after this counts how much of it can be seen
    const auto Light = [&] { return uint32_t(Load8(materials + uint32_t(Short(step)) * kMaterialSize + 32)); };
    const auto Shines = [&] { return Light() != kNoLight && (Load16(piece + 54) & kIsUnlit) == 0; };
    uint32_t lightData = 0;
    if (Shines())
    {
        const uint32_t which = Light();
        if (const uint32_t lights = Call(ctx, base, breakable_surface_set_get, uint32_t(Short(entry + 4)),
            uint32_t(Load16(entry + 6))); lights != 0) if (const uint32_t its = lights + which * 56; its != 0) lightData = its + 8;
        if (const uint32_t picture = Load32(kPictureNumber); picture != Load32(kLastPicture))
        {
            Store32(kLastPicture, picture);
            ctx.f1.f64 = Real(kZero);
            Call(ctx, base, picture_clear, 32u, 0u);
        }
        // The next number; 0 is left out
        uint32_t counter = (Load8(kCounter) + 1) & 0xFF;
        if (counter == 0)
            counter = 1;
        Store8(kCounter, counter);
        Call(ctx, base, device_set_marks, 14u, counter);
    }
    const int64_t steps = int64_t(Short(entry + 10)) * 0x10000 + Short(kind + 176);
    const uint64_t key = (uint64_t(steps) << 32) + uint64_t(int64_t(int32_t(buffers)));
    // Draw it, unless the chip already knows that nothing of it can be seen
    Call(ctx, base, part_draw_if_visible, Whole{key}, buffers, mesh, step, shader, lightData, materials);
    if (Shines())
    {
        Call(ctx, base, device_set_marks, 15u, uint32_t(Load8(kCounter)));
        Call(ctx, base, wall_sparks_draw, uint32_t(Short(entry + 4)), uint32_t(Load16(entry + 6)), Light());
    }
    return Finish();
})

// Goes through all sounds that wait or play, and decides which go on, which end, and which only go on silently.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A4888, sounds_update_playing, {
    constexpr uint32_t kSoundSize = 192, kChannelSize = 36, kLimitSize = 36;
    // Bits of a sound
    constexpr uint32_t kIsSilent = 0x4, kHasStarted = 0x40, kHasNewPart = 0x80, kHasChannel = 0x200, kEnds = 0x800;
    // Why a sound ends
    constexpr uint32_t kIsOver = 2, kIsNotHeard = 3, kTooMany = 15;
    GuestFrame frame(ctx, base, 128);
    const auto Sound = [&](uint32_t handle) { return Load32(Load32(kPlayedSounds) + 68) + (handle & 0xFFFF) * kSoundSize; };
    const auto End = [&](uint32_t handle, uint32_t why) { Call(ctx, base, sound_stop, handle, why); };
    // Notes the time from which on it is silent, and how long that may be
    const auto NoteSilence = [&](uint32_t handle, uint32_t howLong) {
        const uint32_t its = Sound(handle);
        Store32(its + 180, Call(ctx, base, sound_fade_is_audible, handle));
        Store8(its + 178, 0);
        Store32(its + 184, howLong);
        Store32(its + 188, kNone);
        Store16(its + 4, Load16(its + 4) | kHasNewPart);
    };
    const auto Update = [&](uint32_t handle) {
        const uint32_t its = Sound(handle), tag = TagData(Load32(its + 12)), channels = Load32(kSoundChannels);
        const int32_t limit = Byte(tag + 16), channel = Short(its + 176);
        const uint32_t limits = limit == -1 ? 0 : Load32(Load32(kSoundTags) + 164) + uint32_t(limit) * kLimitSize;
        // Its channel is changing just now: later
        if (channel != -1 && Load8(channels + uint32_t(channel) * kChannelSize + 9) != 0)
            return;
        const uint32_t bits = Load16(its + 4);
        if ((bits & kEnds) != 0)
        {
            Call(ctx, base, sound_end, handle, uint32_t(Byte(its + 179)));
            return;
        }
        if ((bits & kHasChannel) != 0 && (bits & kHasStarted) != 0)
        {
            // Has the voice of the console nothing more to play?
            const int32_t voice = Short(channels + uint32_t(channel) * kChannelSize + 12);
            if (Short(kSoundPlaces + uint32_t(voice) * 32) >> 12 <= 1)
            {
                End(handle, kIsOver);
                return;
            }
        }
        if (limits != 0)
        {
            const int32_t place = Byte(its + 168), group = int32_t(Load32(its + 148));
            if (place != -1 && place < int32_t(Load32(limits + 24)) && group == int32_t(Load32(limits + 28)) &&
                group < int32_t(Load32(limits + 32)))
            {
                End(handle, kTooMany);
                return;
            }
        }
        if (!True(Call(ctx, base, playing_sound_is_wanted, handle)))
        {
            // Nobody can hear it. Some may go on for a while
            if ((Load16(Sound(handle) + 24) & 0x8000) != 0)
                NoteSilence(handle, 3000);
            else
                End(handle, kIsNotHeard);
            return;
        }
        if ((Load16(tag) & 4) != 0)
            Store16(its + 24, Load16(its + 24) | 1);
        // Who hears it best?
        const uint32_t place = its + 24;
        double distance;
        if ((Load16(place) & 8) != 0)
            distance = Real(place + 64);
        else
        {
            Call(ctx, base, sound_get_maximum_distance, Load32(its + 12));
            distance = ctx.f1.f64;
        }
        Fractions(ctx, Real(kZero), distance);
        // kNone: too far away for all players
        const uint32_t listener = Call(ctx, base, sound_find_nearest_listener, place, 0u, 0u, 0u);
        const bool wasSilent = (Load16(its + 4) & kIsSilent) != 0;
        if (listener == kNone)
        {
            // It can be heard again: let it come in within half a second
            if (wasSilent)
                return;
            NoteSilence(handle, 2000);
            Store16(its + 4, Load16(its + 4) | kIsSilent);
            return;
        }
        Store8(its + 169, listener);
        if (wasSilent)
        {
            ctx.f1.f64 = Real(kHalf);
            Call(ctx, base, sound_instances_crossfade, 0u, 0u, ctx.r5.u32, handle, kNone);
            Store16(its + 4, Load16(its + 4) & ~kIsSilent);
        }
    };
    for (uint32_t handle = Call(ctx, base, data_next_handle, Load32(kPlayedSounds), kNone); handle != kNone;)
    {
        Update(handle);
        // The next one: a handle is its number and a counter, 16 bits each
        const uint32_t sounds = Load32(kPlayedSounds);
        const uint32_t next = Call(ctx, base, data_next_index, sounds, (handle + 1) & 0xFFFF);
        handle = next == kNone ? kNone : uint32_t(Load16(Load32(sounds + 68) + Load32(sounds + 36) * next)) << 16 | next;
    }
    return ctx.r3.u32;
})

// Chooses which map the game should copy from the disc to the hard disk next, so that it is there when it is needed. That depends
// on what is loaded now, what the player has chosen, and what is there already.
//   In:  r3 the address for the answer, or 0 {the file (256 letters), +256 how important it is, +260 1 = only if nothing of it is
//        there yet, +261 1 = stop copying}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821EFE08, map_choose_to_copy, {
    // Files: "levels/solo/005_intro/005_intro" (the first level), "levels/shared/shared/shared", "levels/ui/mainmenu/mainmenu" and
    // "levels/shared/shared/campaign". The shared ones have what several maps need
    constexpr uint32_t kFirstLevel = 0x8203AF28, kSharedMaps = 0x820014C8, kMainMenu = 0x820011D4, kCampaignMaps = 0x82001304;
    constexpr uint32_t kPathSize = 256, kResultSize = 264;
    constexpr uint32_t kFirstLevelId = 3005;
    const uint32_t out = ctx.r3.u32, scenario = Load32(kScenario);
    GuestFrame frame(ctx, base, 1776);
    const uint32_t map = frame.Address(0), campaign = frame.Address(4), result = frame.Address(16);
    const auto CopyPath = [&](uint32_t to, uint32_t from, uint32_t size) { Call(ctx, base, csstrncpy, to, from, size); };
    const auto GetState = [&](uint32_t path) { return Call(ctx, base, map_get_load_state, path); };
    // How far is the first level (0 = not at all, 1 = it waits, 2 = it is being copied, 3 or 4 = it is there)? And which level has
    // the player chosen? Without a choice it is the first one
    const uint32_t firstLevelState = GetState(kFirstLevel);
    Call(ctx, base, game_state_get_level, campaign, map);
    bool isFirstLevel = Load32(campaign) == 1 && Load32(map) == kFirstLevelId;
    uint32_t isSessionReady = Call(ctx, base, life_cycle_is_matchmaking);
    // The session of a network game can have chosen another map. If that map is there on this console, the session is ready
    if (True(Call(ctx, base, network_session_get_map_ids, campaign, map)))
    {
        const uint32_t now = Load32(map);
        if (now != kFirstLevelId)
            isFirstLevel = false;
        if (!True(isSessionReady))
            isSessionReady = Call(ctx, base, level_table_find, Load32(kMatchLevels), now, frame.Address(800));
    }
    // What kind of map is loaded? 0 = campaign, 2 = the main menu
    const bool isLoaded = scenario != 0;
    const int32_t type = isLoaded ? Short(scenario) : -1;
    const bool isMenu = type == 2, isCampaign = type == 0;
    // The answer, still empty: no file, importance 0
    Store8(result + 260, 1);
    Store8(result + 261, 0);
    Store8(result, 0);
    Store32(result + 256, 0);
    // Hands the answer out
    const auto Finish = [&] {
        if (out != 0)
            Call(ctx, base, memory_copy, out, result, kResultSize);
        return 1u;
    };
    // The same, with a file and how important it is
    const auto Take = [&](uint32_t path, uint32_t importance) {
        CopyPath(result, path, kPathSize);
        Store32(result + 256, importance);
        Store8(result + 255, 0);
        return Finish();
    };
    // The files that everything needs come first, if they haven't been begun
    if (GetState(kSharedMaps) == 0)
        return Take(kSharedMaps, 5);
    if (GetState(kMainMenu) == 0)
        return Take(kMainMenu, 6);
    // A network game is about to begin: copy nothing now, and stop what is being copied
    if (True(isSessionReady))
    {
        Store8(result + 261, 1);
        return Finish();
    }
    if ((isMenu || !isLoaded) && isFirstLevel && (firstLevelState == 0 || firstLevelState == 1))
        return Take(kFirstLevel, 4);
    // The main menu, but another level was chosen now. If the first level is being copied, or waits for that, with the importance 4
    // (see above), it isn't so important any more
    if (isMenu && !isFirstLevel)
    {
        uint32_t importance = Call(ctx, base, map_get_importance_of_copy, kFirstLevel);
        if (importance == kNone)
            importance = Call(ctx, base, map_get_importance_of_waiting, kFirstLevel);
        if (importance == 4)
        {
            Store8(result + 260, 0);
            return Take(kFirstLevel, 0);
        }
    }
    if (GetState(kCampaignMaps) == 0)
        return Take(kCampaignMaps, 3);
    // In the campaign: the level that comes next
    if (isCampaign)
    {
        const uint32_t path = frame.Address(544);
        Call(ctx, base, game_get_content_name, path);
        return Load8(path) != 0 ? Take(path, 0) : Finish();
    }
    // Something else than the main menu, or both switches are on: nothing to load ahead
    if (!isMenu || (Load8(kMovieRuns + 1) != 0 && Load8(kMovieRuns) != 0))
        return Finish();
    // In the main menu: the level that the player has chosen, so that it is there already. The last answer is remembered
    const uint32_t path = frame.Address(288);
    Call(ctx, base, game_state_get_level, map, campaign);
    const uint32_t campaignNow = Load32(map);
    if (const uint32_t mapNow = Load32(campaign); campaignNow != kNone && mapNow != kNone)
    {
        if (campaignNow == Load32(kChosenMapRemembered) && mapNow == Load32(kChosenMapRemembered + 4))
            CopyPath(path, kChosenMapRemembered + 8, 260);
        else
        {
            // Ask for the file of that map, and remember it with the two numbers that it belongs to
            Store8(path, 0);
            Call(ctx, base, map_get_file_name, campaignNow, mapNow, path, kPathSize);
            CopyPath(kChosenMapRemembered + 8, path, 260);
            Store32(kChosenMapRemembered, campaignNow);
            Store32(kChosenMapRemembered + 4, mapNow);
        }
    }
    return Load8(path) != 0 ? Take(path, 0) : Finish();
})

// Decides how a character or vehicle moves when it was hit: not at all, a little, or so that it falls.
//   In:  r3 the object; r4 bits of how it was hit; r5 the hit {.., +4 bits}; r6 the damage {.., +4 bits, +8 its tag, .., +64 and +68
//        how strong, .., +76 the result}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82325BA8, object_react_to_hit, {
    // what the damage does besides
    constexpr uint32_t kStrong = 0x82022850, kIsEmp = 3;
    constexpr uint32_t kOnlyLittle = 0x10, kCantFall = 1u << 18, kIsWeak = 1u << 5;
    const uint32_t object = ctx.r3.u32, how = ctx.r4.u32, hit = ctx.r5.u32, damage = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t tag = TagData(Load32(damage + 8)), data = Data(ctx, object), definition = TagData(Load32(data));
    const auto Entry = [&] { return Load32(TlsSlot(ctx, tls::kObjects) + 68) + (object & 0xFFFF) * 16; };
    const uint32_t mayKill = Load32(damage + 4) & 1;
    const bool isCharacter = (ShiftBit(Load8(Entry() + 3)) & 1) != 0;
    // How its model takes damage
    uint32_t protection = 0;
    if (const uint32_t model = Load32(definition + 64); model != kNone)
        if (const uint32_t its = TagData(model); int32_t(Load32(its + 136)) > 0)
            protection = Load32(its + 140);
    // Strong enough to kill at once?
    const bool isStrong = mayKill != 0 && !(Real(tag + 64) < Real(kStrong));
    // Has it an animation for dying in the air, and is it on its feet?
    const bool canDieInAir = mayKill != 0 &&
                             True(Call(ctx, base, object_has_animation, data + uint32_t(Short(data + 336)), names::kCurrent, names::kCurrent,
                                 names::kCurrent, names::kAirborneDead)) &&
                             isCharacter && True(Call(ctx, base, unit_state_ask_at_28, object));
    // An EMP stuns some characters (those whose tag says "dead physics when stunned")
    if (Load16(tag + 16) == kIsEmp && isCharacter && (Load32(TagData(Load32(data)) + 784) >> 10 & 1) != 0)
    {
        const uint32_t order = frame.Address(32);
        Store8(order, 1);
        Store8(order + 1, 0);
        Store32(order + 8, kNone);
        Store32(order + 4, motor_tasks::kBipedStun);
        Call(ctx, base, motor_submit_task, object, order);
    }
    const bool onlyLittle = (Load32(hit + 4) & kOnlyLittle) != 0;
    Store32(damage + 76, 0);
    // Four answers are possible; several rules change them one after the other
    bool nothing = onlyLittle || (Load32(tag + 20) & kOnlyLittle) != 0 || (Load32(data + 372) & kCantFall) != 0;
    bool less = false, more = false, falls = false;
    const uint32_t entry = Entry(), kind = ShiftBit(Load8(entry + 3));
    // Those in a vehicle and vehicles themselves move less
    if (((kind & 1) != 0 && Load8(Load32(entry + 12) + 1218) == 2) || (kind & 2) != 0)
        less = true;
    else if ((how & 2) != 0 || (how & 0x80) != 0 || ((how & 8) != 0 && protection != 0 && (Load32(protection) & 0x400) != 0))
        more = true;
    else
        less = Load32(data + 380) != kNone || ((Load32(definition + 248) & 0x80) != 0 && (Load32(tag + 20) & 4) == 0) ||
               (Load32(data + 372) & kIsWeak) != 0;
    const uint32_t bits = Load32(tag + 20);
    if ((bits & 0x4000) != 0 && Real(damage + 64) > Real(kZero))
        more = true;
    // Some hits always make a character fall
    if (mayKill != 0 && !isStrong && !canDieInAir && (bits & 0x200000) != 0 && !onlyLittle && (Load32(data + 372) & kCantFall) == 0)
    {
        nothing = false;
        more = false;
        less = true;
        falls = true;
    }
    if (nothing)
        return ctx.r3.u32;
    // How much it has taken so far, with this one
    ctx.f1.f64 = Single(Real(data + 256) + Real(damage + 68));
    ctx.f2.f64 = Single(Real(data + 260) + Real(damage + 64));
    Store32(damage + 76, Call(ctx, base, damage_reaction_kind_get, object, mayKill, isStrong ? 1u : 0u, canDieInAir ? 1u : 0u,
        less ? 1u : 0u, more ? 1u : 0u, falls ? 1u : 0u));
    return ctx.r3.u32;
})

// Draws a line of text in the menus.
//   In:  r3 what is to be drawn {.., +44 the size, +48, +52, +56 how it is written, +60 and +64 two colors, +68, +69 two bytes, +70 how
//        many tabs, +72 their places, +104, +112 the angle, +116 the scale, +120 where, +136 where it can be seen, +152 the text};
//        r4 how far it is moved: {down, right}, 16 bits each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82492C20, text_widget_draw, {
    constexpr uint32_t kFullTurn = 0x820249C8, kStringType = 0x820010B0, kMostTabs = 16;
    constexpr int32_t kMostSizes = 10;
    const uint32_t widget = ctx.r3.u32, moved = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2272);
    const uint32_t printer = frame.Address(64), letters = frame.Address(32), color = frame.Address(48);
    // The one that writes, and a place for the letters' pictures
    Call(ctx, base, render_object_list_constructor, printer);
    Call(ctx, base, font_lock_holder_create, letters);
    // A rectangle is {left, right, top, bottom}
    const double down = Float(Short(moved)), right = Float(Short(moved + 2));
    const auto MoveTo = [&](uint32_t to, uint32_t from) {
        Copy(to, from, 16);
        StoreFloat(to + 8, Single(Real(to + 8) + down));
        StoreFloat(to, Single(Real(to) + right));
        StoreFloat(to + 4, Single(Real(to + 4) + right));
        StoreFloat(to + 12, Single(Real(to + 12) + down));
    };
    const uint32_t where = frame.Address(0), seen = frame.Address(16);
    // The text's rectangle, and the one outside of which nothing is drawn
    MoveTo(where, widget + 120);
    MoveTo(seen, widget + 136);
    // The settings: size, way to write, colors
    const uint32_t size = uint32_t(std::clamp(int32_t(Load32(widget + 44)), 0, kMostSizes));
    Store32(printer + 8, size);
    Store32(printer + 12, Call(ctx, base, font_get, size));
    Copy(printer + 16, widget + 48, 12);
    Call(ctx, base, color_argb_set_clamped, printer, Call(ctx, base, pixel32_to_real_argb, Load32(widget + 60), color), 1u);
    Call(ctx, base, render_set_color, printer, Call(ctx, base, pixel32_to_real_argb, Load32(widget + 64), color));
    uint32_t bits = Load32(printer + 4);
    bits = Load8(widget + 68) != 0 ? bits | 1 : bits & ~1u;
    bits = Load8(widget + 69) != 0 ? bits | 8 : bits & ~8u;
    Store32(printer + 4, bits);
    // Where the text goes on after each tab
    const uint32_t tabs = std::min<uint32_t>(Load16(widget + 70), kMostTabs);
    Store16(printer + 70, tabs);
    if (tabs > 0)
        Call(ctx, base, memory_copy, printer + 72, widget + 72, tabs * 2);
    Copy(printer + 256, widget + 104, 8);
    // The angle, from 0 to a full turn, with its sine and cosine
    const double zero = Real(kZero), turn = Real(kFullTurn);
    double angle = Real(widget + 112);
    while (angle > turn)
        angle = Single(angle - turn);
    while (angle < zero)
        angle = Single(angle + turn);
    StoreFloat(printer + 264, angle);
    if (angle == zero)
    {
        StoreFloat(printer + 268, zero);
        StoreFloat(printer + 272, Real(kOne));
    }
    else
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        StoreFloat(printer + 268, Single(ctx.f1.f64));
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        StoreFloat(printer + 272, Single(ctx.f1.f64));
    }
    // How much larger or smaller than usual
    Copy(printer + 60, widget + 116, 4);
    // Take the rectangles, if they aren't the wrong way around
    const auto Take = [&](uint32_t to, uint32_t from) {
        if (!(Single(Real(from + 4) - Real(from)) < zero) && !(Single(Real(from + 12) - Real(from + 8)) < zero))
            Copy(to, from, 16);
    };
    Take(printer + 104, where);
    Take(printer + 136, seen);
    Store32(printer + 4, Load32(printer + 4) | 32);
    // Write it, then give back what the text needed
    Call(ctx, base, text_draw_all, printer, letters, widget + 152);
    Store32(letters, kStringType);
    Call(ctx, base, font_lock_release, letters + 4);
    return ctx.r3.u32;
})

// Gives a character of the AI what it begins with: how much it can take, its weapons, its grenades and its equipment.
//   In:  r3 the character's tag; r4 the character (an object); r5 and r6 the tags of the weapons, or -1; r7 which grenades, or -1; r8 the
//        tag of the equipment, or -1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824FE5D8, actor_give_equipment, {
    constexpr uint32_t kCampaign = 1, kHeroic = 2, kLegendary = 3, kMythic = 0x100, kCanHoldTwo = 4;
    constexpr uint32_t kInHand = 1, kInOtherHand = 5;
    const uint32_t tag = ctx.r3.u32, object = ctx.r4.u32, first = ctx.r5.u32, second = ctx.r6.u32, grenade = ctx.r7.u32;
    const uint32_t equipment = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1280);
    // How much its body and its shield take. For the two harder levels there can be other numbers
    if (const uint32_t numbers = Call(ctx, base, character_get_vitality_properties, tag); numbers != 0)
    {
        const uint32_t game = TlsSlot(ctx, kGame), shieldAt = frame.Address(0), bodyAt = frame.Address(4);
        const bool isCampaign = Load32(game + 16) == kCampaign;
        const uint32_t level = isCampaign ? uint32_t(Short(game + 332)) : 1;
        const double zero = Real(kZero), easyBody = Real(numbers + 4), easyShield = Real(numbers + 8);
        const double hardBody = Real(numbers + 12), hardShield = Real(numbers + 16);
        const bool hasHard = hardBody > zero || hardShield > zero;
        double body = easyBody, shield = easyShield;
        if (level == kHeroic && hasHard)
        {
            // In the middle between the two
            body = Single(Single(easyBody + hardBody) * Real(kHalf));
            shield = Single(Single(hardShield + easyShield) * Real(kHalf));
        }
        else if (level == kLegendary && hasHard)
        {
            body = hardBody;
            shield = hardShield;
        }
        StoreFloat(shieldAt, shield);
        StoreFloat(bodyAt, body);
        if (isCampaign && (Load32(game + 340) & kMythic) != 0)
        {
            // The skull "Mythic": twice as much
            body = Single(body * Real(kTwo));
            shield = Single(shield * Real(kTwo));
            StoreFloat(bodyAt, body);
            StoreFloat(shieldAt, shield);
        }
        if (body > zero || shield > zero)
            Call(ctx, base, object_set_damage_reals, object, bodyAt, shieldAt);
    }
    // Makes a new object. The description of it is large {.., +340, +347 cleared by hand}
    const auto Prepare = [&](uint32_t description) {
        Store16(description + 340, 0);
        Store8(description + 347, 0);
    };
    const auto Create = [&](uint32_t description, uint32_t what) {
        Call(ctx, base, object_description_begin, description, what, object, 0u);
        return Call(ctx, base, object_new, description);
    };
    const auto Hold = [&](uint32_t weapon, uint32_t where) { return True(Call(ctx, base, unit_give_weapon, object, weapon, where)); };
    const auto FillOrDelete = [&](uint32_t weapon, bool isHeld) {
        if (isHeld)
            Call(ctx, base, weapon_set_dropped_ammunition, tag, weapon);
        else
            Call(ctx, base, object_delete, weapon);
    };
    // The first weapon goes into the hand. Before that, it lets go of what it has
    if (first != kNone)
    {
        const uint32_t description = frame.Address(16);
        Prepare(description);
        Call(ctx, base, unit_empty_hands, object);
        if (const uint32_t weapon = Create(description, first); weapon != kNone)
            FillOrDelete(weapon, Hold(weapon, kInHand));
    }
    // The second one: into the other hand if it can use two at once, or onto the back
    if (second != kNone)
    {
        const uint32_t description = frame.Address(416);
        Prepare(description);
        if (const uint32_t weapon = Create(description, second); weapon != kNone)
        {
            const bool canHoldTwo = (Load32(Call(ctx, base, character_get_general_properties, tag)) & kCanHoldTwo) != 0;
            FillOrDelete(weapon, (canHoldTwo && Hold(weapon, kInOtherHand)) || Hold(weapon, kInHand));
        }
    }
    // Grenades
    if (const int32_t which = int16_t(grenade); which != -1)
        if (const uint32_t numbers = Call(ctx, base, character_get_grenade_properties, tag, grenade); numbers != 0)
        {
            // Between +52 and +54 of them, by chance
            const uint32_t seed = TlsSlot(ctx, kRandomSeed), least = Load16(numbers + 52);
            const int32_t range = int16_t(Load16(numbers + 54) + 1) - int16_t(least);
            const uint32_t random = Load32(seed) * 0x0019660D + 0x3C6EF35F;
            Store32(seed, random);
            const uint32_t count = uint32_t(range) * (random >> 16) >> 16;
            const uint32_t data = Data(ctx, object), at = data + uint32_t(which) + 652;
            Store8(at, count + uint32_t(Byte(at)) + least);
            Store8(data + 651, grenade);
            Store8(data + 650, grenade);
        }
    // Equipment, such as a bubble shield
    if (equipment != kNone && Call(ctx, base, equipment_definition_get_type, equipment, 0u) != kNone)
    {
        const uint32_t description = frame.Address(816);
        Prepare(description);
        if (const uint32_t made = Create(description, equipment); made != kNone)
            Call(ctx, base, unit_take_equipment, object, made);
    }
    return ctx.r3.u32;
})
