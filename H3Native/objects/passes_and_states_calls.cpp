// Larger functions from many places: preparing the graphics chip for a kind of pass, what moves and touches, animations that
// change what somebody does, what an AI character sees and wants, and reading and writing the state of a game.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/graphics_names.h"
#include "types/string_names.h"
#include "types/motor_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace matches = h3::native::matches;  // the game's own names of texts for multiplayer matches

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace motor_states = h3::native::motor_states;
namespace motor_tasks = h3::native::motor_tasks;

H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C990, teams_are_friendly);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820A4288, film_is_watched);
H3_GAME_FUNCTION(820A4320, film_save_state);
H3_GAME_FUNCTION(820A46C0, simulation_build_update);
H3_GAME_FUNCTION(820A5428, player_state_read);
H3_GAME_FUNCTION(820A5FD8, tick_update_accept);
H3_GAME_FUNCTION(820AAF90, script_thread_evaluate);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820BCBD8, actor_get_interest_in_object);
H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);
H3_GAME_FUNCTION(820C17E8, object_limit_direction);
H3_GAME_FUNCTION(820C80F0, actor_prop_set_next_look);
H3_GAME_FUNCTION(820CB8A8, actor_get_general_properties_word_6);
H3_GAME_FUNCTION(820D1370, actor_object_delay_ticks);
H3_GAME_FUNCTION(820D8188, unit_channel_is_blocked);
H3_GAME_FUNCTION(820DC250, record36_initialize);
H3_GAME_FUNCTION(820DC840, object_write_down_animation);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820DF668, physics_any_body_is_active);
H3_GAME_FUNCTION(820E6800, biped_reset_aiming);
H3_GAME_FUNCTION(820E6C18, biped_plan_and_move);
H3_GAME_FUNCTION(820E8C70, biped_move);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(820F0500, direction2d_from_points);
H3_GAME_FUNCTION(820F0608, real_approach);
H3_GAME_FUNCTION(820F08C0, object_update_phantoms);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82108328, animation_get_origin);
H3_GAME_FUNCTION(8210B600, object_hit_describe);
H3_GAME_FUNCTION(8210B880, character_find_support);
H3_GAME_FUNCTION(8211AB20, squad_actor_iterator_new);
H3_GAME_FUNCTION(8211AB80, squad_actor_iterator_next);
H3_GAME_FUNCTION(82120E88, object_update_node_functions);
H3_GAME_FUNCTION(8214A218, particle_get_distance_fade);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214CE50, device_set_color_write_mask_1);
H3_GAME_FUNCTION(8214D200, drawing_kind_get_number);
H3_GAME_FUNCTION(8214D2D0, device_set_vertex_declaration);
H3_GAME_FUNCTION(8214D2E8, device_set_vertex_shader);
H3_GAME_FUNCTION(8214D5B0, device_set_pixel_shader);
H3_GAME_FUNCTION(82156C38, windows_test_ball);
H3_GAME_FUNCTION(821570A8, render_get_projected_size);
H3_GAME_FUNCTION(8215A168, object_collect_for_drawing);
H3_GAME_FUNCTION(8215C360, light_is_drawn_in_view);
H3_GAME_FUNCTION(82163258, shorts_sort);
H3_GAME_FUNCTION(82167268, view_set_shape);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82167F60, device_set_high_precision_blend_all);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(821689E8, device_set_depth_test_enable);
H3_GAME_FUNCTION(82168A58, device_set_slope_scaled_depth_bias);
H3_GAME_FUNCTION(82168B00, device_set_depth_bias);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168C18, device_set_blend_operation);
H3_GAME_FUNCTION(82168C98, device_set_source_blend);
H3_GAME_FUNCTION(82168D18, device_set_destination_blend);
H3_GAME_FUNCTION(8216D528, stencil_choose_way);
H3_GAME_FUNCTION(8216DC58, device_set_low_precision_blend_all);
H3_GAME_FUNCTION(8216EC10, picture_clear);
H3_GAME_FUNCTION(8216EF90, render_target_get_scale);
H3_GAME_FUNCTION(8216F008, device_set_blend_color);
H3_GAME_FUNCTION(8216F0A8, device_set_blend_control);
H3_GAME_FUNCTION(8216F878, device_set_depth_write_enable);
H3_GAME_FUNCTION(8216F898, device_set_depth_function);
H3_GAME_FUNCTION(82170020, render_globals_reset);
H3_GAME_FUNCTION(82170AA8, draw_group_pieces);
H3_GAME_FUNCTION(82170C98, object_set_ambient_light);
H3_GAME_FUNCTION(82170DE8, stencil_set_marks);
H3_GAME_FUNCTION(821711D0, models_set_object);
H3_GAME_FUNCTION(821741D0, model_draw_instances);
H3_GAME_FUNCTION(82176F58, device_set_primitive_restart_enable);
H3_GAME_FUNCTION(82176F78, device_set_primitive_restart_index);
H3_GAME_FUNCTION(82176F98, decals_draw_all);
H3_GAME_FUNCTION(82177040, alpha_choose_mixing);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(82177870, device_copy_to_texture);
H3_GAME_FUNCTION(82180018, draw_list_partition);
H3_GAME_FUNCTION(82180130, see_through_list_sort);
H3_GAME_FUNCTION(82180B70, light_glow_draw_or_list);
H3_GAME_FUNCTION(8218B9C8, camera_get_angles_to_screen_place);
H3_GAME_FUNCTION(8218C068, display_mark_corners);
H3_GAME_FUNCTION(8218CB60, screen_mark_find_place);
H3_GAME_FUNCTION(82192C50, device_set_visible_parts);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(82196118, device_set_mixing);
H3_GAME_FUNCTION(821D67A0, game_memory_before_saving);
H3_GAME_FUNCTION(821D6890, game_state_change_tell_first);
H3_GAME_FUNCTION(821E1E68, film_clip_get_state);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(82235650, effect_set_event);
H3_GAME_FUNCTION(82238708, effect_choose_next_event);
H3_GAME_FUNCTION(822388A0, effect_part_next_phase);
H3_GAME_FUNCTION(82239928, effect_push_object);
H3_GAME_FUNCTION(82239DB0, effect_make_parts);
H3_GAME_FUNCTION(8223BC40, particle_draw_globals_reset);
H3_GAME_FUNCTION(8223E4B8, damage_response_start_for_users);
H3_GAME_FUNCTION(8224D840, script_thread_stack_allocate);
H3_GAME_FUNCTION(8225D210, shape_find_room_around);
H3_GAME_FUNCTION(82266908, motion_sensor_get_range);
H3_GAME_FUNCTION(82277930, game_mode_add_thing);
H3_GAME_FUNCTION(82278020, game_engine_teams_are_enemies);
H3_GAME_FUNCTION(82279760, object_or_its_parts_may_be_used);
H3_GAME_FUNCTION(8228EF98, animation_channel_set_speed);
H3_GAME_FUNCTION(822AD0E0, store_entry_is_unharmed);
H3_GAME_FUNCTION(822E8C10, engine_choose_ball_place);
H3_GAME_FUNCTION(822F8AE8, sample_block_add);
H3_GAME_FUNCTION(822FA988, animation_channel_set_fraction);
H3_GAME_FUNCTION(822FBA78, animation_channel_get_frames_remaining);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(8234B318, weapon_set_rounds);
H3_GAME_FUNCTION(8234B4C8, weapon_set_ammo_fraction);
H3_GAME_FUNCTION(82358270, unit_begin_task);
H3_GAME_FUNCTION(823857A8, biped_turn_to_look);
H3_GAME_FUNCTION(82385BC0, biped_choose_floating_animation);
H3_GAME_FUNCTION(82386188, biped_update_falling_warning);
H3_GAME_FUNCTION(8239F290, simulation_world_flag_get);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823AA190, game_mode_objects_attach);
H3_GAME_FUNCTION(823BD140, simulation_tell_ready);
H3_GAME_FUNCTION(823BF538, simulation_find_console);
H3_GAME_FUNCTION(823C70C0, player_report_clear_part);
H3_GAME_FUNCTION(823D2398, shared_object_get_object);
H3_GAME_FUNCTION(82410130, motion_is_sensible);
H3_GAME_FUNCTION(8241C810, remote_player_get_action);
H3_GAME_FUNCTION(82469E98, level_part_draw);
H3_GAME_FUNCTION(82474178, first_person_try_to_start_movement);
H3_GAME_FUNCTION(82476988, first_person_set_body);
H3_GAME_FUNCTION(82476D28, first_person_start_weapon);
H3_GAME_FUNCTION(8249F880, display_set_shader_numbers);
H3_GAME_FUNCTION(825103B8, ai_task_choose_leader);
H3_GAME_FUNCTION(82513FC8, actor_notice_enemy);
H3_GAME_FUNCTION(8251A9D8, actor_consider_vehicle_seat);
H3_GAME_FUNCTION(82553738, object_get_actor);
H3_GAME_FUNCTION(82557670, actor_group_force_target);
H3_GAME_FUNCTION(82557A88, clump_find_target_of_object);
H3_GAME_FUNCTION(82564B68, actor_prop_raise_awareness);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A31F0, D3D_SetShaderConstantB);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(82622BE8, physics_capsule_construct);
PPC_EXTERN_FUNC(sub_826C07E0);
PPC_EXTERN_FUNC(sub_826C0818);

namespace
{
    namespace match_news = h3::native::game::match_news;
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace vertex_types = h3::native::vertex_types;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    using objects::TruncateToInt32;

    constexpr uint32_t kTwo = 0x820242D8;            // 2.0
    constexpr uint32_t kHalfSize = 0x8275DD10;       // how large a small thing is at least
    constexpr uint32_t kPlayerTypes = 4099;          // one bit for each type of object: those that can carry something

    // Reads a number with double precision
    double Double(uint32_t address) { return h3::GuestRef<double>(address); }

    // Whole numbers with the nearest float
    double Float(int64_t value) { return Single(double(value)); }
    int32_t Half16(uint32_t value) { return int16_t(value); }

    uint32_t BodyOf(uint32_t data) { return Element(Load32(kPhysicsBodies), Load32(data + 160), 144); }

    // A table's entry through the address of the table itself
    uint32_t EntryOf(uint32_t table, uint32_t handle, uint32_t size) { return Element(table, handle, size); }

    // What an AI character knows about its target {.., +2 (short) how sure it is, ..}, or 0
    uint32_t TrackingOf(const PPCContext& ctx, uint32_t prop)
    {
        const uint32_t handle = Load32(prop + 20);
        if (handle == kNone)
            return 0;
        const uint32_t entry = TlsElement(ctx, kTrackings, handle, 256);
        return entry != 0 ? entry + 116 : 0;
    }

    // Is this object carried by another one that holds it? Goes up from one to the next, past those that only lie loosely in
    // it (bit 26)
    bool IsHeld(const PPCContext& ctx, uint32_t data)
    {
        uint32_t carrier = Load32(data + 16);
        while (carrier != kNone)
        {
            const uint32_t carrierData = Data(ctx, carrier);
            if ((Load32(carrierData + 4) & 0x04000000) == 0)
                return true;
            carrier = Load32(carrierData + 16);
        }
        return false;
    }

    // Notes in the graphics chip's state that a group of its numbers was changed, so that they are sent before the next drawing
    void NoteChanged(uint32_t place, uint64_t bits) { Store64(place, Load64(place) | bits); }

    // From now on, what is drawn is added to the picture, as far as its own transparency allows
    void MixByTransparency(PPCContext& ctx, uint8_t* base)
    {
        if (Load32(kBlendWay) == 3)
            return;
        const uint32_t device = Load32(kDevice);
        Store32(kBlendWay, 3);
        Call(ctx, base, device_set_blend_enable, device, 1u);
        Call(ctx, base, device_set_blend_operation, device, 0u);
        Call(ctx, base, device_set_source_blend, device, 6u);
        Call(ctx, base, device_set_destination_blend, device, 7u);
    }

    // Chooses one of the ways to mix, if it isn't the one in use. Gives what the call leaves in r3, or `result`
    uint32_t ChooseMix(PPCContext& ctx, uint8_t* base, uint32_t way, uint32_t result)
    {
        if (Load32(kBlendWay) == way)
            return result;
        Store32(kBlendWay, way);
        return Call(ctx, base, device_set_mixing, Load32(kDevice), way);
    }

    // The common frame of the two functions that let a character act by itself (in the air, and in cover): what it is doing (at 16),
    // how it moves in this tick (64), and what the physics say about that (176). The places are those of the original, because the
    // called functions leave some words as they were
    constexpr uint32_t kDoing = 16, kDoingFlag = 24, kDoingMore = 25, kMotion = 64, kFirstPose = 80, kSecondPose = 124,
                       kPushed = 168, kLength = 172, kPhysics = 176;

    // Lets the character do what was chosen.
    //   change: changes the choice, after the character has looked at it
    // Returns 1 if it began, or if it had begun before
    template <typename Change>
    uint32_t DoChosen(PPCContext& ctx, uint8_t* base, const GuestFrame& frame, uint32_t object, uint32_t begun, Change change)
    {
        const uint32_t flags = frame.Address(0), doing = frame.Address(kDoing), motion = frame.Address(kMotion);
        Call(ctx, base, record44_reset, frame.Address(kFirstPose));
        Call(ctx, base, record44_reset, frame.Address(kSecondPose));
        Store16(frame.Address(kPushed), 0);
        Store32(flags, 0);
        Store32(flags + 4, 0);
        Store32(flags + 8, 0);
        Call(ctx, base, object_write_down_animation, object, doing, flags, motion);
        change();
        const uint32_t done = Call(ctx, base, unit_begin_task, object, 0u, kNone, motion, 1u, uint32_t(Load8(frame.Address(kDoingFlag))));
        return (done != 0 ? 1u : 0u) | begun;
    }
}

// Tests whether something hits one of the shapes of an object on its way, and moves the point to where it would be then.
//   In:  r3 {.., +8 the object, .., +32 its shapes}; r4 which shape; r5 where from; r6 a direction; r7 passed on; r8 the point;
//        r9 room: passed on; f1, f2 passed on; on the stack a byte and two numbers, passed on
//   Out: r3 (byte) 1 if it hits
// (name unconfirmed)
H3_REPLACE_INT(82255318, shape_test_way, {
    const uint32_t test = ctx.r3.u32, which = ctx.r4.u32, from = ctx.r5.u32, direction = ctx.r6.u32, offset = ctx.r7.u32,
                   point = ctx.r8.u32, room = ctx.r9.u32, caller = ctx.r1.u32;
    const double first = ctx.f1.f64, second = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 768);
    const uint32_t place = frame.Address(32);  // {a number, three directions, +40 the way that is tested}
    const uint32_t shape = Load32(Load32(test + 32) + which * 72 + 64);
    uint32_t form = Load32(shape + 16);
    if ((ShiftBit(Load8(ObjectEntry(ctx, Load32(test + 8)) + 3)) & 1) != 0 && Load32(form + 12) == 7)
    {
        // A character's upright capsule: tested a bit thinner, but never thinner than the smallest size
        const double least = Real(kHalfSize), less = Single(least * Real(kTwo)), radius = Real(form + 16);
        ctx.f1.f64 = Single(radius - less) > least ? Single(radius - less) : least;
        form = Call(ctx, base, physics_capsule_construct, frame.Address(160), form + 32, form + 48);
    }
    // Where the shape is
    const uint32_t at = shape + 176;
    StoreFloat(place, Real(kOne));
    Copy(place + 4, at, 12);
    Copy(place + 16, at + 16, 12);
    Copy(place + 28, at + 32, 12);
    Copy(place + 40, direction, 12);
    // Pass on what this function got over the stack
    Store32(frame.Address(28), Load32(caller + 108));
    Store32(frame.Address(20), Load32(caller + 100));
    Store8(frame.Address(15), Load8(caller + 95));
    ctx.f1.f64 = first;
    ctx.f2.f64 = second;
    // Test it, with everything put where it is now
    const uint32_t hit = Call(ctx, base, shape_find_room_around, form, Load32(test + 8), from, place, offset, point, room);
    if (!True(hit))
        return hit;
    // Moves the point along
    Copy(place + 40, point, 12);
    const uint32_t moved = frame.Address(96);
    Call(ctx, base, animation_get_origin, test, moved, place);
    Copy(point, moved + 40, 12);
    return hit;
})

// Brings one of the balls of the game type Oddball back: when it is gone, waits as long as the rules say, then makes a new one.
//   In:  r3 which ball
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822E9190, oddball_update_ball_return, {
    const uint32_t ball = ctx.r3.u32, number = uint32_t(Half16(ball)), waitedAt = (ball + 14435) * 4;
    GuestFrame frame(ctx, base, 560);
    const uint32_t info = Call(ctx, base, engine_record_find, number);
    if (info != 0 && Load32(info) != kNone)
    {
        // It is there: nothing to wait for
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + waitedAt, 0);
        return Call(ctx, base, engine_state_note_change, 64u);
    }
    // One tick more, up to the seconds that the rules ask for
    const int32_t limit = int32_t(uint32_t(Short(TlsSlot(ctx, kGameTime) + 4)) * uint32_t(Short(Load32(kOddballRules) + 444)));
    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
    int32_t waited = int32_t(Load32(match + waitedAt) + 1);
    if (waited > limit)
        waited = limit;
    Store32(match + waitedAt, uint32_t(waited));
    uint32_t result = Call(ctx, base, engine_state_note_change, 64u);
    if (int32_t(Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + waitedAt)) < limit)
        return result;

    // Choose one of the places for balls on the map, and make a new ball there
    const uint32_t kind = frame.Address(0), owner = frame.Address(4), place = frame.Address(8), wish = frame.Address(80);
    result = Call(ctx, base, engine_choose_ball_place, ball, place, kind, owner);
    if (!True(result))
        return result;
    Store16(wish + 340, 0);
    Store8(wish + 347, 0);
    Call(ctx, base, object_description_begin, wish, Load32(kind), kNone, 0u);
    const uint32_t x = Load32(place), y = Load32(place + 4), z = Load32(place + 8);
    Store32(wish + 28, x);
    Store32(wish + 32, y);
    Store32(wish + 36, z);
    // Describe the new ball, and make it
    const uint32_t made = Call(ctx, base, object_new, wish);
    if (made == kNone)
        return made;
    // Remember where that was, so that the next one can come somewhere else
    const uint32_t after = TlsSlot(ctx, tls::kGameEngineGlobals), last = after + ball * 12 + 57760;
    Store16(after + (ball + 28910) * 2, 0);
    Store32(last, x);
    Store32(last + 4, y);
    Store32(last + 8, z);
    Call(ctx, base, engine_state_note_change, 384u);
    Call(ctx, base, game_mode_add_thing, made, number);
    Call(ctx, base, object_attach_to_marker, Load32(owner), matches::kSpawn, made, matches::kSpawn);
    // Tell everybody
    match_news::Send(ctx, base, frame.Address(32), { .kind = match_news::kOddball, .which = match_news::oddball::kNewBall });
    return Call(ctx, base, game_mode_objects_attach, made);
})

// Works out where a player's eyes are (the marker for that, or else the head), seen from the middle of the body, and lets the remembered
// difference follow. The camera uses it.
//   In:  r3 the character
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82345300, unit_update_eye_offset, {
    constexpr uint32_t kSpeed = 0x820334A8;  // 0.01: how fast it follows
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), offset = data + 1204;
    if (Load32(data + 380) == kNone)
        return object;  // no player's
    uint32_t result = Call(ctx, base, unit_channel_is_blocked, object, 2u);
    if (True(result))
        return result;
    result = Call(ctx, base, unit_channel_is_blocked, object, 3u);
    if (True(result))
        return result;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t matrix = data + uint32_t(Short(data + 316)), marker = frame.Address(48);
    // Where are its eyes? The marker for the camera if it has one, or else the head
    if (Half16(Call(ctx, base, object_markers_get, object, names::kFpBodyCam, marker, 1u, 0u)) == 0)
        Call(ctx, base, object_markers_get, object, names::kHead, marker, 1u, 0u);
    const double x = Single(Real(marker + 96) - Real(matrix + 40));
    const double y = Single(Real(marker + 100) - Real(matrix + 44));
    const double z = Single(Real(marker + 104) - Real(matrix + 48));
    // Turns it into the character's own directions
    const uint32_t looks = frame.Address(16), side = frame.Address(32), ahead = frame.Address(0);
    Copy(looks, data + 424, 12);
    Call(ctx, base, object_limit_direction, object, looks, 0u);
    result = Call(ctx, base, direction2d_from_points, looks, data + 108, side, ahead);
    const double own1 = Single(Real(side + 4) * y + Single(Real(side) * x));
    const double own2 = Single(Real(ahead + 4) * y + Single(Real(ahead) * x));
    StoreFloat(ahead + 8, z);
    StoreFloat(ahead, own1);
    StoreFloat(ahead + 4, own2);
    if ((Load8(data + 1096) & 1) == 0)
    {
        // The first time: just take it
        Copy(offset, ahead, 12);
        Store16(data + 1096, Load16(data + 1096) | 256);
        return result;
    }
    // Afterwards the offset follows slowly, so that the camera doesn't jump
    const auto Follow = [&](uint32_t number, double wanted) {
        ctx.f1.f64 = wanted;
        ctx.f2.f64 = Real(kSpeed);
        return Call(ctx, base, real_approach, number);
    };
    Follow(offset, own1);
    Follow(offset + 4, own2);
    return Follow(offset + 8, z);
})

// Chooses the seat of a vehicle that an AI character should have: the one where it is, or the best one out of a list.
//   In:  r3 the AI character; r4 the vehicle, in case it sits in one; r5 the list {the vehicle, +4 (short) which seat, +8 the seat's
//        settings}, 12 bytes each; r6 (short) how many; r7 where the choice goes: 44 bytes {the vehicle, +4 (short) the seat, +8 where,
//        +20 which way, +32 how good, +36 how much it is wanted, +40 three bytes}
//   Out: r3 (byte) 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(8251A4F8, actor_choose_vehicle_seat, {
    const uint32_t actor = ctx.r3.u32, vehicle = ctx.r4.u32, list = ctx.r5.u32, choice = ctx.r7.u32;
    const int32_t count = Half16(ctx.r6.u32);
    const uint32_t data = Actor(ctx, actor), sitsIn = Load32(data + 904);
    if (sitsIn != kNone)
    {
        // It sits in a vehicle already: only that one counts
        if (sitsIn != vehicle || Load32(data + 20) == kNone)
            return 0;
        const uint32_t own = Data(ctx, Load32(data + 20));
        StoreFloat(choice + 32, Real(kOne));
        Store8(choice + 41, 1);
        StoreFloat(choice + 36, Real(kOne));
        Store8(choice + 40, 1);
        Copy(choice + 20, data + 940, 12);
        Store8(choice + 42, 1);
        Copy(choice + 8, data + 856, 12);
        Store16(choice + 4, Load16(own + 582));
        Store32(choice, Load32(own + 16));
        return 1;
    }
    // Try each seat in the list, and keep the best one
    GuestFrame frame(ctx, base, 176);
    const uint32_t best = frame.Address(0), tried = frame.Address(48);
    const double none = Real(kZero);
    StoreFloat(best + 32, none);
    StoreFloat(best + 36, none);
    uint32_t found = 0;
    for (int32_t i = 0; i < count; i = Half16(uint32_t(i + 1)))
    {
        const uint32_t entry = list + uint32_t(i) * 12;
        if ((Load32(Load32(entry + 8)) >> 11 & 1) != 0)
            continue;  // AI characters may not use this one
        if (!True(Call(ctx, base, actor_consider_vehicle_seat, actor, Load32(entry), uint32_t(Load16(entry + 4)), 0u, tried)))
            continue;
        // It must be wanted more than the best one so far, and be at least as good
        const double good = Real(tried + 32), sure = Real(tried + 36);
        if (!(good > none) || !(sure > Real(best + 36)) || good < Real(best + 32))
            continue;
        Call(ctx, base, memory_copy, best, tried, 44u);
        found = 1;
    }
    if (found != 0)
        Call(ctx, base, memory_copy, choice, best, 44u);
    return found;
})

// Chooses which object around it an AI character finds most interesting at the moment, and remembers it: it may look there.
//   In:  r3 the AI character {.., +844 where it looks from, .., +880 .., +1076 four objects that it had before {what, when},
//        +1108 the chosen one, +1112 how interesting it is}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82568A60, actor_choose_interesting_object, {
    constexpr uint32_t kLeast = 0x82022518, kReach = 0x820397E8, kMoreForSame = 0x820224F4, kShort = 0x820242D8,
                       kLong = 0x820242D4, kLessForOld = 0x82022B14;
    constexpr uint32_t kTypes = 7203;
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    // It isn't awake
    if (Load8(data + 60) == 0)
        return actor;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 656);
    const uint32_t list = frame.Address(16), before = Load32(data + 1108);
    const double least = Real(kLeast);
    // Everything of the wanted types within reach
    ctx.f1.f64 = Real(kReach);
    uint32_t foundNear = Call(ctx, base, objects_find_near, 0u, kTypes, data + 880, data + 844, ctx.r7.u32, list, 128u);
    const int32_t count = Half16(foundNear);
    double most = least;
    uint32_t chosen = kNone;
    for (int32_t i = 0; i < count; i = Half16(uint32_t(i + 1)))
    {
        const uint32_t object = Load32(list + uint32_t(i) * 4);
        if (object == Load32(data + 20))
            continue;  // itself
        foundNear = Call(ctx, base, actor_get_interest_in_object, actor, data + 2284, object);
        // It rather stays with the one that it has
        if (object == before && ctx.f1.f64 > least)
            ctx.f1.f64 = Single(ctx.f1.f64 * Real(kMoreForSame));
        // One that it had a short time ago isn't interesting, and one from some time ago less so
        for (uint32_t k = 0; k < 4; ++k)
        {
            if (Load32(data + 1076 + k * 8) != object)
                continue;
            const int32_t since = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(data + 1080 + k * 8));
            foundNear = Call(ctx, base, actor_object_delay_ticks, actor, object);
            const double passed = Float(since), usual = Float(int32_t(foundNear));
            if (passed < Single(usual * Real(kShort)))
                ctx.f1.f64 = Real(kZero);
            else if (passed < Single(usual * Real(kLong)))
                ctx.f1.f64 = Single(ctx.f1.f64 * Real(kLessForOld));
            break;
        }
        // The best one so far
        if (ctx.f1.f64 > most)
        {
            most = ctx.f1.f64;
            chosen = object;
        }
    }
    // Remember it for the next time
    Store32(data + 1108, chosen);
    StoreFloat(data + 1112, chosen != kNone ? most : Real(kZero));
    return foundNear;
})

// Moves a creature (such as an infection form) by the physics in this tick: what it stands on, how it wants to move, and what it bumps into.
//   In:  r3 the creature; r4 where to put what came out {.., +4 bits: 1 it isn't on the ground, 4, ..}
//   Out: r3 1 if it was moved
// (name unconfirmed)
H3_REPLACE_INT(82108098, creature_move_by_physics, {
    constexpr uint32_t kResting = 0x200, kNoted = 8;
    const uint32_t creature = ctx.r3.u32, result = ctx.r4.u32, data = Data(ctx, creature), tag = TagData(Load32(data));
    // Without a body in the physics there is nothing to push
    if (Load32(data + 160) == kNone)
        return 0;
    uint32_t moved = 0;
    // Its body moves, or may be woken up
    if (True(Call(ctx, base, physics_any_body_is_active, BodyOf(data))) || (Load32(data + 172) & 0x80) == 0)
    {
        GuestFrame frame(ctx, base, 272);
        const uint32_t center = frame.Address(80), wish = frame.Address(96), ground = data + 440;
        Call(ctx, base, object_get_origin, creature, center);
        // The values that don't fit into registers
        const uint32_t now = Load32(data + 172);
        Store32(frame.Address(68), data + 388);
        Store32(frame.Address(60), data + 96);
        Store32(frame.Address(52), data + 108);
        Store32(frame.Address(44), center);
        Store8(frame.Address(39), 0);
        Store8(frame.Address(31), 0);
        Store8(frame.Address(23), Load32(tag + 272) >> 3 & 1);
        Store8(frame.Address(15), 0);
        Store8(frame.Address(7), 0);
        Call(ctx, base, object_hit_describe, wish, ground, tag + 272, creature, Load32(data + 160), now >> 9 & 1,
             uint32_t(Load16(data + 364)) >> 5 & 1, 0u);
        // What it stands on decides how it can be pushed
        const uint32_t kind = Load8(data + 442);
        if (kind == 1)
        {
            Copy(wish + 92, ground + 36, 8);
            Store8(wish + 100, 1);
        }
        else if (kind != 2)
            Store8(wish + 104, 0);
        moved = 1;
        Store8(wish + 16, 1);
        Call(ctx, base, character_find_support, ground, result, wish);
        // Note in the creature's bits what came out
        const uint32_t resultBits = Load32(result + 4), flags = Load32(data + 172);
        Store32(data + 172, (resultBits & 4) != 0 ? flags | kNoted : flags & ~kNoted);
        Store16(data + 364, (resultBits & 1) == 0 ? Load16(data + 364) | 1024 : Load16(data + 364) & 64511);
    }
    // Creatures of this kind never rest
    if ((Load32(tag + 272) & 0x20) != 0)
        Store32(data + 172, Load32(data + 172) & ~kResting);
    return moved;
})

// Is an object in the light or the part of the level that is looked at now? If so, it goes on the list of things to draw.
//   In:  r3 {the view}; r4 the object; r5 passed on
//   Out: r3 (byte) 1 if it can be seen
// (name unconfirmed)
H3_REPLACE_INT(8215C180, view_add_object, {
    // The view: two planes' numbers, how it is bounded (0 by planes, 1 by a ball), and the ball
    constexpr uint32_t kFirst = 0x2FC44, kFlags = 0x2FC4C, kBall = 0x2FC54, kRadius = 0x2FC60,
                       kBound = 0x2FC68;
    constexpr uint32_t kRoom = 0x1F1D4, kUsed = 0x1F1D6, kObjects = 0x1F1D8;
    constexpr uint32_t kTakeAll = 0x40;
    const uint32_t holder = ctx.r3.u32, object = ctx.r4.u32, planes = ctx.r5.u32, index = object & 0xFFFF;
    const uint32_t mark = TlsSlot(ctx, tls::kLightData) + index * 24, pass = Load32(kLightFrame);
    if (Load32(mark) == pass)
        return holder;  // it was looked at in this pass already
    const uint32_t view = Load32(holder);
    uint32_t seen = Call(ctx, base, light_is_drawn_in_view, object, Load32(view + kFirst));
    if (True(seen))
    {
        ppc::FlushModeOff flushModeOff(ctx);
        GuestFrame frame(ctx, base, 112);
        const uint32_t whole = frame.Address(0), center = frame.Address(8);
        const uint32_t bounds = TlsElement(ctx, tls::kLights, object, 228), kind = Load32(view + kBound);
        const double radius = Real(bounds + 32);
        Store8(whole, 0);
        Copy(center, bounds + 20, 12);
        seen = 1;
        if (kind == 0)
        {
            ctx.f1.f64 = radius;
            seen = Call(ctx, base, windows_test_ball, view, planes, center, ctx.r6.u32, whole);
        }
        else if (kind == 1)
        {
            // Do the two balls touch?
            const double reach = Single(Real(view + kRadius) + radius);
            const double x = Single(Real(center) - Real(view + kBall)), y = Single(Real(center + 4) - Real(view + kBall + 4)),
                         z = Single(Real(center + 8) - Real(view + kBall + 8));
            const double apart = Single(y * y + Single(z * z + Single(x * x)));
            seen = apart > Single(reach * reach) ? 0 : 1;
        }
        if (!True(seen) && (Load32(Load32(holder) + kFlags) & kTakeAll) == 0)
            return seen;
        // Put it on the list
        const uint32_t used = Load16(kRenderObjects + kUsed);
        if (used >= Load16(kRenderObjects + kRoom))
            return seen;  // the list is full
        Store16(kRenderObjects + kUsed, used + 1);
        Store32(kRenderObjects + kObjects + used * 4, object);
    }
    // Don't look at it again in this pass
    if (Load32(mark) != pass)
        Store32(mark, pass);
    return seen;
})

// Tells the graphics chip how light and dark come out in the picture: the numbers for the shaders, and which of their variants.
//   In:  f1 how bright; f2 a factor; f3 the exponent; r6 (byte) 1 for the plain variant
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216EDB0, device_set_brightness, {
    constexpr uint32_t kBase = 0x82001258, kSecondKind = 0x8273A274;
    const double bright = ctx.f1.f64, factor = ctx.f2.f64;
    const bool plain = (ctx.r6.u32 & 0xFF) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t choice = frame.Address(0);
    // How much brighter than one a point of the picture can be
    ctx.f1.f64 = Double(kBase);
    ctx.f2.f64 = ctx.f3.f64;
    Call(ctx, base, game_pow);
    const double power = Single(ctx.f1.f64);
    Call(ctx, base, render_target_get_scale, 1u);
    const double third = ctx.f1.f64;
    Call(ctx, base, render_target_get_scale, 0u);
    const double fourth = ctx.f1.f64;

    const uint32_t device = Load32(kDevice);
    const auto Set = [&](uint32_t place, double a, double b, double c, double d) {
        StoreFloat(device + place, a);
        StoreFloat(device + place + 4, b);
        StoreFloat(device + place + 8, c);
        StoreFloat(device + place + 12, d);
    };
    // The same numbers for both kinds of shader, and a bit that says which group of numbers changed
    // (a group is four numbers)
    const double none = Real(kZero), product = Single(bright * factor);
    Set(5632, bright, power, third, fourth);
    NoteChanged(device, 32);
    Set(6016, bright, power, third, fourth);
    NoteChanged(device + 8, 1ull << 63);
    Set(5744, factor, product, none, none);
    NoteChanged(device, 16);
    Set(6208, factor, product, none, none);
    NoteChanged(device + 8, 1ull << 60);

    // Which variant: only with the second kind of picture, and only if there is just one picture
    const bool one = !plain && Load8(kTargetsAreSplit) == 0;
    Store32(choice, one && Load32(kTargetFormats) == 2 ? 1 : 0);
    Store32(choice + 4, one && Load32(kSecondKind) == 2 ? 1 : 0);
    return Call(ctx, base, device_set_bool_constants, device, 14u, choice, 2u);
})

// Can a player aim at an object, so that the game helps with it? And is it on the player's own side?
//   In:  r3 the object; r4 passed on; r5 the player's character; r6 the player's side; r7 where the second answer goes (byte)
//   Out: r3 (byte) 1 if it may
// (name unconfirmed)
H3_REPLACE_INT(82279580, object_can_be_aimed_at, {
    constexpr uint32_t kInvisible = 0x820265BC;  // 0.9
    const uint32_t object = ctx.r3.u32, asks = ctx.r5.u32, forWhom = ctx.r6.u32, also = ctx.r7.u32;
    Store8(also, 0);
    if (asks == object)
        return 0;
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    if ((Load8(entry + 2) & 0x10) != 0 || (Load32(data + 4) & 1) != 0)
        return 0;  // it is being taken away, or can't be seen
    const uint32_t type = ShiftBit(Load8(entry + 3));
    if ((type & kPlayerTypes) != 0)
    {
        // A character or a vehicle: only while it lives, and not if it is as good as invisible
        const uint32_t tag = TagData(Load32(data)), group = Load32(data + 376);
        const uint32_t may = (Load32(data + 276) & 4) == 0 && (Load32(tag + 248) & 0x200000) == 0 &&
                                     Real(data + 856) < Real(kInvisible)
                                 ? 1
                                 : 0;
        if ((ShiftBit(uint32_t(Byte(data + 154))) & 2) != 0 && group == kNone)
            return Call(ctx, base, object_or_its_parts_may_be_used, object, 0u, asks, forWhom, also);
        Store8(also, Call(ctx, base, teams_are_friendly, forWhom, group));
        return may;
    }
    if ((type & 0x800) == 0)
        return 1;
    const uint32_t may = (Load32(data + 276) & 4) == 0 ? 1 : 0;
    Store8(also, Call(ctx, base, teams_are_friendly, forWhom, uint32_t(Short(data + 366))));
    return may;
})

// An entry of a store of loaded data isn't needed any more, or is needed again: changes its state and the bits that go with it.
//   In:  r3 the store {its table, .., +28 bits: can be thrown out, .., +36 bits: in use, .., +48, +52 passed on}; r4 which entry;
//        r5 (byte) 1 to let it go; r6 {what the entries are made of}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822AC118, store_entry_change_state, {
    constexpr uint32_t kFree = 1, kLoaded = 3, kUsed = 4;
    const uint32_t store = ctx.r3.u32, handle = ctx.r4.u32, letGo = ctx.r5.u32, pieces = ctx.r6.u32, index = handle & 0xFFFF;
    GuestFrame frame(ctx, base, 64);
    const uint32_t request = frame.Address(0), entry = Load32(Load32(store) + 68) + index * 20;
    const uint32_t wordAt = (index >> 5) * 4, bit = 1u << (index & 31);
    // Ask with the entry's number and address, and who else might use it
    Store32(request, handle);
    Store32(request + 8, Load32(store + 48));
    Store32(request + 12, Load32(store + 52));
    Store32(request + 4, entry);
    const auto ClearBit = [&](uint32_t bits) { Store32(Load32(bits) + wordAt, Load32(Load32(bits) + wordAt) & ~bit); };
    // Gives the entry its new state, and the old one back
    const auto Change = [&](uint32_t state) {
        const uint32_t now = Load32(Load32(store) + 68) + index * 20, old = Load8(now + 3);
        Store8(now + 3, state);
        return old;
    };
    uint32_t result = store;
    if (True(letGo))
    {
        result = Call(ctx, base, store_entry_is_unharmed, request);
        if (!True(result))
        {
            // Nobody else has it: free
            const uint32_t old = Change(kFree);
            if (old >= kUsed)
                ClearBit(store + 36);
            if (old >= kLoaded)
                ClearBit(store + 28);
            Store8(entry + 2, Load8(entry + 2) | 4);
            return result;
        }
    }
    // It is needed, or somebody else still has it: it stays loaded
    const uint32_t old = Change(kLoaded);
    if (old >= kUsed)
        ClearBit(store + 36);
    if (old < kLoaded)
    {
        const uint32_t bits = Load32(store + 28);
        Store32(bits + wordAt, bit | Load32(bits + wordAt));
    }
    // Marks all pieces that it consists of
    const uint32_t made = Load32(pieces), rangeAt = index * 8;
    const int32_t count = Load16(Load32(Load32(made + 292) + 68) + rangeAt + 4);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t first = Load16(Load32(Load32(made + 292) + 68) + rangeAt + 2), bits = Load32(made + 144);
        const uint32_t piece = Load32(Load32(made + 288) + (first + uint32_t(i)) * 4) & 0xFFFF, at = bits + (piece >> 5) * 4;
        result = 1u << (piece & 31) | Load32(at);
        Store32(at, result);
    }
    return result;
})

// Gives a weapon the ammunition that it has when somebody drops it: random numbers between the bounds of its settings.
//   In:  r3 who had it; r4 the weapon
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824FE3F8, weapon_set_dropped_ammunition, {
    constexpr uint32_t kHalfAmmunition = 0x20;
    const uint32_t weapon = ctx.r4.u32, data = Data(ctx, weapon);
    // {.., +148 least, +152 most (how much energy), +156 least, +158 most (short, how many shots)}
    const uint32_t settings = Call(ctx, base, character_get_weapon_properties, ctx.r3.u32, Load32(data));
    if (settings == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const double none = Real(kZero);
    // One of the settings of the match lets everybody drop only half
    const auto Halved = [&] {
        const uint32_t game = TlsSlot(ctx, kGame);
        return Load32(game + 16) == 1 && (Load32(game + 340) & kHalfAmmunition) != 0;
    };
    uint32_t result = settings;
    // A weapon with a battery
    if (Real(settings + 148) > none || Real(settings + 152) > none)
    {
        const double least = Real(settings + 148), range = Single(Real(settings + 152) - least);
        double energy = Single(NextRandomUnit(TlsSlot(ctx, kRandomSeed)) * range + least);
        if (Halved())
            energy = Single(energy * Real(kHalf));
        ctx.f1.f64 = energy;
        result = Call(ctx, base, weapon_set_ammo_fraction, weapon);
    }
    // A weapon with shots
    const int32_t least = Short(settings + 156);
    if (!(least > 0) && Short(settings + 158) <= 0)
        return result;
    const uint32_t shotsAt = frame.Address(0);
    const int32_t end = Half16(uint32_t(Short(settings + 158) + 1));
    int32_t shots = Half16(NextRandomBelow(TlsSlot(ctx, kRandomSeed), end - least) + uint32_t(least));
    Store32(shotsAt, 0);
    Store16(shotsAt, uint32_t(shots));
    if (Halved())
        Store16(shotsAt, uint32_t(TruncateToInt32(Single(Float(shots) * Real(kHalf)))));
    return Call(ctx, base, weapon_set_rounds, weapon, shotsAt);
})

// Puts an object on a player's motion tracker (the radar): takes a free place out of 20, or that of the farthest one.
//   In:  r3 the tracker {20 times: the object, how far away, how many ticks it shows in any case; .., +3248 which player}; r4 the
//        object
//   Out: r3 which place
// (name unconfirmed)
H3_REPLACE_INT(821370D8, motion_tracker_add_object, {
    constexpr uint32_t kPlaces = 20;
    const uint32_t list = ctx.r3.u32, who = ctx.r4.u32;
    double most = Real(kZero);
    uint32_t place = kNone;
    // Look for a free place. On the way, remember the farthest object: it has to go if all are taken
    for (uint32_t i = 0; i < kPlaces; ++i)
    {
        if (Load32(list + i * 12) == kNone)
        {
            place = i;
            break;
        }
        if (Real(list + i * 12 + 4) > most)
        {
            most = Real(list + i * 12 + 4);
            place = i;
        }
    }
    // All are taken and none is farther than 0: use the first one
    if (place == kNone)
        place = 0;
    // It begins with a distance of 0, which is worked out right after this
    const uint32_t entry = list + place * 12;
    StoreFloat(entry + 4, Real(kZero));
    Store32(entry, who);
    Store32(entry + 8, 0);

    // The rest is only for matches: a friend shows for at least a second, even if standing still by then
    const uint32_t data = Data(ctx, who);
    if (Load32(TlsSlot(ctx, kGame) + 16) != 2)
        return place;
    // The match must be running (what it does now is one of the states of the table), and bit 3 of it must be on
    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
    if (EngineOfMatch(ctx) == 0 || (Load32(match) & 8) == 0)
        return place;
    // Only for characters of players
    if ((ShiftBit(uint32_t(Byte(data + 154))) & kPlayerTypes) == 0)
        return place;
    // Who looks at this motion tracker, and whose character is it that comes onto it?
    const uint32_t which = Load32(list + 3248);
    const uint32_t looking = which == kNone ? kNone : Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (which + 46) * 4), other = Load32(data + 380);
    if (other == kNone || looking == kNone)
        return place;
    const uint32_t otherPlayer = TlsElement(ctx, kPlayers, other, 880), player = TlsElement(ctx, kPlayers, looking, 880);
    // Only while a number of the other player (+684) is above 0
    if (Short(otherPlayer + 684) <= 0)
        return place;
    // Do the rules say that their teams (+312) are no enemies? Then show it for one second (+4 = how many ticks that is)
    if (!True(Call(ctx, base, game_engine_teams_are_enemies, Load32(player + 312), Load32(otherPlayer + 312))))
        Store32(entry + 8, uint32_t(Short(TlsSlot(ctx, kGameTime) + 4)));
    return place;
})

// Prepares the graphics chip for one of the layers of what a player sees through (such as the edge of a scope): switches it on,
// if it is to be seen, or off.
//   In:  r3 {.., +88 a color, +100 (byte) it is on, +104 the color in use, +116 two words, +144 a number, .., +156 how strong}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82167D18, layer_prepare, {
    const uint32_t layer = ctx.r3.u32, on = layer + 100;
    GuestFrame frame(ctx, base, 192);
    const uint32_t switchAt = frame.Address(0), offAt = frame.Address(4);
    if (Real(layer + 156) > Real(kZero))
    {
        const uint32_t third = frame.Address(8), second = frame.Address(12), pair = frame.Address(16), values = frame.Address(32);
        // It can be seen: set the shape of the view and the color
        Call(ctx, base, view_set_shape, values);
        Store8(on, 1);
        Copy(on + 4, layer + 88, 12);
        ctx.f1.f64 = Real(kZero);
        Call(ctx, base, screen_mark_find_place, on);
        // By which angles the camera would have to turn to have the middle of the layer in the middle of the screen
        Copy(pair, layer + 116, 8);
        Call(ctx, base, camera_get_angles_to_screen_place, values, pair, second, third);
        ctx.f1.f64 = Real(layer + 144);
        ctx.f3.f64 = Real(third);
        ctx.f2.f64 = Real(second);
        Call(ctx, base, display_set_shader_numbers, layer);
        // Draw into the picture of the colors, without one for how far away things are
        Call(ctx, base, render_target_choose, 0u, surfaces::kAlbedo);
        Call(ctx, base, depth_target_choose, surfaces::kNone);
        ctx.f1.f64 = Real(kOne);
        Call(ctx, base, picture_clear, 15u, 0u);
        // Lay it over what is there, by how much one sees through it, and write all four colors
        MixByTransparency(ctx, base);
        Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
        // Tell the shaders that it is on: their switch number 7
        Store32(switchAt, 1);
        Call(ctx, base, D3D_SetShaderConstantB, Load32(kDevice), 7u, switchAt, 1u);
        return Call(ctx, base, device_set_bool_constants, Load32(kDevice), 7u, switchAt, 1u);
    }
    // It can't be seen: switch it off
    // (the same switch, but off, and what is remembered goes back to 0)
    ChooseMix(ctx, base, 3, 0);
    Store32(offAt, 0);
    Call(ctx, base, D3D_SetShaderConstantB, Load32(kDevice), 7u, offAt, 1u);
    const uint32_t result = Call(ctx, base, device_set_bool_constants, Load32(kDevice), 7u, offAt, 1u);
    Store8(on, 0);
    Copy(on + 4, kZeroVector, 12);
    return result;
})

// Draws all decals of one pass (bullet holes, blood and so on): flat pictures on other surfaces.
//   In:  r3 which pass: 0 before the light, into the pictures of the surfaces' colors and directions; 1 after it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82176D70, decals_draw, {
    constexpr uint32_t kLessPart = 0x82032938;
    constexpr uint32_t kSlope = 0x820254E4, kPush = 0x820254E8, kDrawOne = 0x82035548;
    constexpr uint32_t kForDecals = 6;
    const uint32_t pass = ctx.r3.u32, less = Load8(kDepthIsReversed);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const double part = Real(less != 0 ? kLessPart : kOne);
    const KeptRegister keptPart(ctx.f31, part);  // half of it ends up among the chip's commands
    if (Load32(kDepthWay) != kForDecals || less != Load8(kDepthWasReversed))
    {
        // Decals are drawn a bit nearer than what they lie on, or it would shine through
        const uint32_t slope = frame.Address(0), push = frame.Address(4);
        Store8(kDepthWasReversed, less);
        Store32(kDepthWay, kForDecals);
        Call(ctx, base, device_set_depth_test_enable, Load32(kDevice), 1u);
        Call(ctx, base, device_set_depth_write_enable, Load32(kDevice), 0u);
        Call(ctx, base, device_set_depth_function, Load32(kDevice), less != 0 ? 6u : 3u);
        StoreFloat(slope, Single(part * Real(kSlope)));
        StoreFloat(push, Single(part * Real(kPush)));
        Call(ctx, base, device_set_slope_scaled_depth_bias, Load32(kDevice), Load32(slope));
        Call(ctx, base, device_set_depth_bias, Load32(kDevice), Load32(push));
    }
    // Points that are fully see-through are left out
    Call(ctx, base, device_set_high_precision_blend_all);
    Call(ctx, base, device_set_primitive_restart_enable, Load32(kDevice), 1u);
    Call(ctx, base, device_set_primitive_restart_index, Load32(kDevice), 65535u);
    if (pass == 0)
        Call(ctx, base, render_target_choose, 1u, surfaces::kNormal);
    else
        Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 7u);
    // Which processor's list: the number of the lowest bit
    const uint32_t pool = Load32(kActiveParts), lowest = (0u - pool) & pool;
    Call(ctx, base, models_set_object, 31u - uint32_t(lowest != 0 ? __builtin_clz(lowest) : 32), kDrawOne);
    Call(ctx, base, stencil_choose_way, 10u);
    // Draw all decals of this pass
    Call(ctx, base, decals_draw_all, pass);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 2u);
    // Back to how it was
    Call(ctx, base, device_set_low_precision_blend_all);
    Call(ctx, base, alpha_choose_mixing, 0u);
    Call(ctx, base, rasterizer_set_depth_mode, 0u);
    ChooseMix(ctx, base, 1, 0);
    ChooseMix(ctx, base, 0, 0);
    Call(ctx, base, render_target_choose, 1u, surfaces::kNone);
    Call(ctx, base, stencil_choose_way, 0u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 7u);
    Store8(kShaderObjectIsKnown, 0);
    return Call(ctx, base, render_globals_reset);
})

// Sorts the pieces that were gathered for drawing since the last time: into four groups by how they are drawn, and inside three
// of these so that similar ones follow each other.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217FE30, draw_list_sort, {
    constexpr uint32_t kFirstRest = 0xFFFF;
    constexpr uint32_t kGroups = 0x82865364, kPieceSize = 164, kCompare = 0x82463400;
    const uint32_t first = Load16(kTransparentCounts + Load32(kObjectListDepth) * 2), total = Load32(kTransparentThingCount);
    GuestFrame frame(ctx, base, 10352);
    const uint32_t ends = frame.Address(0), rest = frame.Address(8), sorted = frame.Address(16), room = frame.Address(2064);
    const uint32_t count = Load16(kTransparentOrder + 2056) - first;
    uint32_t result = ctx.r3.u32;
    // Sort what is new
    if (count >= 2)
        result = Call(ctx, base, shorts_sort, kTransparentOrder + first * 2, count, kCompare, Load32(kTransparentOrder + 2060));
    // That is all when they shouldn't be grouped
    if (Load16(kSortingTest) != 0)
        return result;

    // They are sorted by group already: where does each of the four end?
    for (uint32_t group = 0; group < 4; ++group)
        Store16(ends + group * 2, first);
    for (uint32_t i = first; i < total; ++i)
    {
        const uint32_t piece = Load16(kTransparentOrder + i * 2);
        Store16(sorted + i * 2, piece);
        result = piece * kPieceSize;  // the original's leftover, when nothing is sorted below
        Store16(ends + Load32(kGroups + result) * 2, i + 1);
    }
    // An empty group ends where the one before does
    for (uint32_t group = 1; group < 4; ++group)
    {
        if (Load16(ends + group * 2) == first)
            Store16(ends + group * 2, Load16(ends + group * 2 - 2));
    }
    for (uint32_t group = 1; group < 4; ++group)
    {
        const uint32_t begin = Load16(ends + group * 2 - 2), end = Load16(ends + group * 2);
        if (int32_t(end - begin) < 2)
            continue;
        Store16(rest, kFirstRest);
        Call(ctx, base, draw_list_partition, sorted, begin, end, rest);
        const uint32_t from = Load16(rest);
        Store32(kSortedCount, 0);
        result = Call(ctx, base, see_through_list_sort, sorted, begin, end, from, room, from, 0u);
    }
    for (uint32_t i = first; i < total; ++i)
    {
        Store16(kTransparentOrder + i * 2, Load16(sorted + i * 2));
        Store16(kTransparentOrder + 2056, std::max<uint32_t>(Load16(kTransparentOrder + 2056), i + 1));
    }
    return result;
})

// Each tick in the air: counts the ticks, moves the character, chooses the animation (jumping, falling) and begins it.
//   In:  r3 the character
//   Out: r3 (byte) 1 if it began something
// (name unconfirmed)
H3_REPLACE_INT(82385FA0, motor_airborne_move, {
    constexpr uint32_t kFixedLength = 0x82058684;  // 0.13333334
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 592);
    const uint32_t doing = frame.Address(kDoing), motion = frame.Address(kMotion), physics = frame.Address(kPhysics);
    // Start with an empty description of what it does
    Call(ctx, base, record36_initialize, doing);
    const uint32_t data = Data(ctx, object), part = data + uint32_t(Short(data + 358));
    uint32_t begun = 0;
    // Only with a body of its own, and only if nothing holds it
    if (Load32(data + 160) != kNone && !IsHeld(ctx, data))
    {
        Store16(physics + 80, 0xFFFF);
        Store16(physics + 82, 0xFFFF);
        // Warn the player if it falls for long
        Call(ctx, base, biped_update_falling_warning, object);
        // For how many ticks is it in the air? 127 at most
        if (Byte(part + 11) < 127)
            Store8(part + 11, uint32_t(Byte(part + 11) + 1));
        // Choose what it does in the air, and let it look to where its body points
        Call(ctx, base, biped_turn_to_look, object);
        Call(ctx, base, biped_reset_aiming, object);
        ctx.f1.f64 = Real(kZero);
        // Where do the physics want it to be? If they say something, move it there
        if (True(Call(ctx, base, biped_plan_and_move, object, physics, motion, 0u, 1u, ctx.r8.u32, 0u, 0u)))
        {
            Call(ctx, base, biped_choose_floating_animation, object, doing, physics, motion);
            Call(ctx, base, biped_move, object, physics, motion, frame.Address(kDoingMore));
        }
        begun = 1;
    }
    // Begin it. Before that, two things of the animation are changed for the air:
    return DoChosen(ctx, base, frame, object, begun, [&] {
        const uint32_t what = Load32(doing + 4);
        // its length is a fixed one,
        if ((Load32(frame.Address(0)) & 8) != 0 && (what == names::kAirborne || what == names::kAirborneArc))
            StoreFloat(frame.Address(kLength), Real(kFixedLength));
        // and one that follows the arc of a jump gets how far along that the character is
        if (what == names::kAirborneArc)
            StoreFloat(motion + 80, Real(part + 12));
    });
})

// Copies a finished picture out of the graphics chip's own fast memory into the normal one, piece by piece, and notes that it is
// there now.
//   In:  r3 which picture; r4 which part of the chip's memory; r6 (byte) all layers
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82448728, picture_copy_from_chip, {
    constexpr uint32_t kDepthPart = 4;
    constexpr uint32_t kPieces = 0x820254F8, kPiecesSize = 152;
    const uint32_t which = ctx.r3.u32, part = ctx.r4.u32;
    const bool all = (ctx.r6.u32 & 0xFF) != 0;
    GuestFrame frame(ctx, base, 112);
    const uint32_t picture = Call(ctx, base, drawing_table_find_entry, kDrawTargets + which * 80, which);
    const uint32_t layers = std::max<int32_t>(int32_t(Load32(kTargetLayers)), 1);
    const uint32_t source = all || part == kDepthPart ? layers << 4 | part : part;
    // The command for copying: how many points are put together, and from where
    const uint32_t how = Load32(picture + 108) << 26 | source;
    // {+16 how many pieces, +24 their places}, for each size of the picture and each way to divide it
    const uint32_t pieces = kPieces + (Load32(kSmoothingKind) * 6 + Load32(kPieceLayout)) * kPiecesSize;
    const double one = Real(kOne);
    const int32_t count = int32_t(Load32(pieces + 16));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t place = pieces + 24 + uint32_t(i) * 16;
        // Two bits for each piece
        const uint32_t shift = uint32_t(i) * 2 & 63;
        Call(ctx, base, device_set_visible_parts, Load32(kDevice), shift > 31 ? 0u : 3u << shift);
        ctx.f1.f64 = one;
        Store32(frame.Address(20), 0);
        Store32(frame.Address(12), 0);
        Call(ctx, base, device_copy_to_texture, Load32(kDevice), how, place, picture + 8, place, 0u, 0u, 0u);
    }
    const uint32_t result = Call(ctx, base, device_set_visible_parts, Load32(kDevice), 0u);
    // Pictures that share its memory are gone now
    for (uint32_t word = 0; word < 7; ++word)
        Store32(kTargetsInUse + word * 4, Load32(kTargetsInUse + word * 4) & ~Load32(picture + 144 + word * 4));
    const uint32_t bit = Load32(picture + 132), at = kTargetsInUse + uint32_t(int32_t(bit) >> 5) * 4;
    Store32(at, 1u << (bit & 31) | Load32(at));
    return result;
})

// Draws one group of objects half transparent: first their depth alone, so that they don't show through themselves.
//   In:  r3 which group; r4 how visible they are, 0 to 255
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82469B78, draw_group_faded, {
    constexpr uint32_t kTo255 = 0x82039294;
    const uint32_t group = ctx.r3.u32;
    const int32_t visible = ctx.r4.s32;
    ppc::FlushModeOff flushModeOff(ctx);
    if (Load8(kFadeHasBegun) != 0)
    {
        // The end of drawing in two pictures at once
        const uint32_t width = uint32_t(Short(kFadeSize)), height = uint32_t(Short(kFadeSize + 2));
        Store8(kTargetsAreSplit, 0);
        Call(ctx, base, surface_copy_to_memory, surfaces::kAccumLDR, surfaces::kNone, kFadeSize, height, width);
        Store8(kFadeHasBegun, 0);
    }
    // The color for this pass
    const uint32_t entry = TlsSlot(ctx, tls::kRenderObject) + group * 16;
    const uint32_t device = Load32(kDevice);
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(device + 9744 + i, Real(kFadeColor + i));
    NoteChanged(device + 8, 32);
    Call(ctx, base, object_set_ambient_light, Load32(entry + 8), 0u, 5u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    Call(ctx, base, device_set_color_write_mask_1, Load32(kDevice), 15u);
    Call(ctx, base, rasterizer_set_depth_mode, 0u);
    // Half transparent: first only the depth of the group
    if (visible < 255)
    {
        Call(ctx, base, draw_group_pieces, group, 8u, 4u, 1u);
        Call(ctx, base, rasterizer_set_depth_mode, 1u);
    }
    // Then the colors, as strong as it is visible
    const uint32_t now = Load32(kDevice);
    StoreFloat(now + 9728, Single(Float(visible) * Real(kTo255)));
    StoreFloat(now + 9732, Real(kPictureZoomX));
    StoreFloat(now + 9736, Real(kPictureZoomY));
    StoreFloat(now + 9740, Real(kZero));
    NoteChanged(now + 8, 32);
    MixByTransparency(ctx, base);
    Call(ctx, base, draw_group_pieces, group, 12u, 4u, 0u);
    return Call(ctx, base, rasterizer_set_depth_mode, 1u);
})

// One of the rules by which an AI character rates the places where it could stand and shoot (firing positions): a place in a wanted
// direction gets more points, or in the other mode a penalty.
//   In:  r4 what the character wants {.., +85 (byte), .., +1816 (byte) on, .., +1900 (byte) on, +1901 (byte) a penalty instead of
//        points, +1904 the direction}; r5 (short) how many places; r6 the places, 136 bytes each {.., +88 points, +92 penalty, ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8255F5F8, firing_positions_direction_score, {
    constexpr uint32_t kThirtyDegrees = 0x82022160, kFirstPart = 0x820242D8, kSecondPart = 0x82026480;
    const uint32_t settings = ctx.r4.u32, places = ctx.r6.u32;
    uint32_t result = ctx.r3.u32;
    const int32_t count = Half16(ctx.r5.u32);
    // This rule isn't on
    if (Load8(settings + 1816) == 0 || Load8(settings + 1900) == 0 || count <= 0)
        return result;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t direction = frame.Address(0);
    const double none = Real(kZero), one = Real(kOne);
    for (int32_t i = 0; i < count; i = Half16(uint32_t(i + 1)))
    {
        // (+24 from here: whether this place still counts)
        const uint32_t place = places + 52 + uint32_t(i) * 136;
        if (Load8(place + 24) == 0)
            continue;
        const bool less = Load8(settings + 1901) != 0;
        // Its direction, without up and down
        Copy(direction, !less && Load8(settings + 85) != 0 ? place : place + 12, 12);
        StoreFloat(direction + 8, none);
        result = Call(ctx, base, vector3d_normalize, direction);
        // How well does it fit the wanted direction? 1 = exactly, 0 = to the side or behind
        const double y = Single(Real(settings + 1908) * Real(direction + 4) + Single(Real(settings + 1912) * Real(direction + 8)));
        const double along = ClampToUnit(Single(Real(settings + 1904) * Real(direction) + y));
        // A few points for being on the right side at all, and many for being nearly in line: within 30 degrees (60 for a penalty)
        const double limit = Real(less ? kHalf : kThirtyDegrees);
        double amount = Single(ClampToUnit(Single(along / limit)) * Real(kFirstPart));
        if (along > limit)
            amount = Single(ClampToUnit(Single(Single(along - limit) / Single(one - limit))) * Real(kSecondPart) + amount);
        // Write it down: as a penalty, or as points
        if (less)
            StoreFloat(place + 40, Single(-(amount * Real(kFirstPart) - Real(place + 40))));
        else
            StoreFloat(place + 36, Single(Real(place + 36) + amount));
    }
    return result;
})

// Gathers what other consoles (or a saved film) know about the state of the players and of the match, for 16 of each.
//   In:  r3 where it comes from {.., +148 16 times 160 bytes, .., +2708 16 times 144 bytes}; r4 where it goes {.., +8 bits: which
//        states are there, +12 what is in them, +16 the states, .., +1872 bits, +1876 times, +1940 data, .., +4028 bits, +4032 looks}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A5240, players_gather_states, {
    constexpr uint32_t kPlayersMost = 16, kLooksSize = 72, kNew = 2588;
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t what = frame.Address(0);
    uint32_t result = from;
    // Nothing is there yet
    Store32(to + 8, 0);
    Store32(to + 12, 0);
    Store32(to + 1872, 0);
    Store32(to + 4028, 0);
    // What each player's character does
    // Each player's character: read its newest state, and note in two words who has one and what is in them
    for (uint32_t i = 0; i < kPlayersMost; ++i)
    {
        const uint32_t player = from + 148 + i * 160;
        if (Load32(player) == kNone)
            continue;
        Store32(what, 0);
        result = Call(ctx, base, player_state_read, player, to + 16 + i * 116, what);
        if (!True(result))
            continue;
        Store32(to + 12, Load32(to + 12) | Load32(what));
        Store32(to + 8, 1u << i | Load32(to + 8));
    }
    // How they look, for those that changed it
    for (uint32_t i = 0; i < kPlayersMost; ++i)
    {
        const uint32_t player = from + 156 + i * 160, number = Load32(player - 8), looks = to + 4032 + i * kLooksSize;
        // Only somebody who is there already (4)
        if (number == kNone || Load32(player) != 4)
            continue;
        // Find what the network has for this player
        result = Call(ctx, base, simulation_find_console, Load32(player + 20), player + 12);
        if (result == 0)
            continue;
        // Is there something new about this one? One bit for each player says so
        const uint32_t shared = Load32(result + 12) + 16664, bit = ShiftBit(number);
        if (shared == 0 || (Load32(shared + kNew) & bit) == 0)
            continue;
        // Copy it, and take the bit away: it isn't new any more
        Call(ctx, base, memory_copy, looks, shared + (number + 36) * kLooksSize, kLooksSize);
        Store32(shared + kNew, Load32(shared + kNew) & ~bit);
        // Leave it out if something in it can't be right
        result = Call(ctx, base, motion_is_sensible, looks);
        if (!True(result))
            continue;
        result = Call(ctx, base, shared_object_get_object, Load32(looks));
        Store32(looks + 4, result);
        Store32(to + 4028, 1u << i | Load32(to + 4028));
    }
    // The last list: 144 bytes for each, with a time and its data
    for (uint32_t i = 0; i < kPlayersMost; ++i)
    {
        const uint32_t player = from + 2708 + i * 144;
        if (Load32(player) == kNone)
            continue;
        result = Call(ctx, base, remote_player_get_action, player, to + 1876 + i * 4, to + 1940 + i * 124);
        if (True(result))
            Store32(to + 1872, 1u << i | Load32(to + 1872));
    }
    return result;
})

// A character's body goes limp, because it dies: puts it a bit higher, so that it doesn't begin inside of the ground, asks for the
// change, and remembers who did it.
//   In:  r3 the character; r4 who, or kNone; r5 where it was hit, or 0; r6 (byte) passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82347080, biped_begin_limp_death, {
    constexpr uint32_t kLow = 0x8203AA78, kIsLimp = 3;
    const uint32_t object = ctx.r3.u32, who = ctx.r4.u32, place = ctx.r5.u32, sixth = ctx.r6.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t point = frame.Address(0), request = frame.Address(16);
    uint32_t result = object;
    // Not if it is limp already, or sits in something
    if (Load8(data + 1218) != kIsLimp && Load32(data + 16) == kNone)
    {
        result = Call(ctx, base, unit_state_ask_at_28, object);
        if (True(result))
        {
            // Does it move upward?
            result = Call(ctx, base, object_get_velocities, object, point, 0u);
            const double sum = Single(Real(point + 4) + Real(point));
            const double up = Single(sum * Real(kZero) + Real(point + 8));
            if (up > Real(kLow))
            {
                // Lifts it by the difference between standing and crouching, but only a bit
                const uint32_t tag = TagData(Load32(data));
                const double part = Real(kTwo), lift = Single(-(Real(tag + 920) * part - Real(tag + 916)));
                if (lift > Real(kZero))
                {
                    const double most = Single(Real(kHalfSize) * part);
                    Call(ctx, base, object_get_origin, object, point);
                    StoreFloat(point + 8, Single(Real(point + 8) + (lift < most ? lift : most)));
                    result = Call(ctx, base, object_move_and_tell, object, point, 0u, 0u, 0u, 0u);
                }
            }
        }
    }
    // Ask for the change, unless it is dead already
    const uint32_t now = Data(ctx, object);
    if (Load32(now + uint32_t(Short(now + 358))) != motor_states::kDead)
    {
        Store8(request + 12, sixth);
        Store8(request + 1, 0);
        Store32(request + 8, kNone);
        Store32(request + 4, motor_tasks::kUnitDie);
        Store8(request, 1);
        result = Call(ctx, base, motor_submit_task, object, request);
    }
    // Did that make it limp? Then note who hit it, where and when, for the push that its body gets
    if (Load8(data + 1218) == kIsLimp && place != 0 && who != kNone)
    {
        const uint32_t limp = data + 1224;
        Store32(limp + 52, who);
        Store32(limp + 48, Load32(TlsSlot(ctx, kGameTime) + 12));
        Copy(limp + 56, place, 12);
    }
    StoreFloat(Data(ctx, object) + 1704, Real(kOne));  // whether it could begin or not
    return result;
})

// Fills a list of numbers with a bell curve that adds up to 1, for making a picture unsharp.
//   In:  f1 where its middle is; f2 how wide it is; r3 the list; r4 how many numbers
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824560D8, bell_curve_fill, {
    constexpr uint32_t kSquare = 0x820586D0, kFactor = 0x82000C88;
    const double middle = ctx.f1.f64, width = ctx.f2.f64;
    const uint32_t list = ctx.r3.u32;
    const int32_t count = ctx.r4.s32;
    const double one = Real(kOne);
    if (width < Real(kAlmostNothing))
    {
        // As good as no width: everything in one place
        const uint32_t result = Call(ctx, base, memory_fill, list, 0u, uint32_t(count) * 4);
        const int32_t place = TruncateToInt32(middle);
        StoreFloat(list + uint32_t(std::max(place, 0) >= count - 1 ? count - 1 : std::max(place, 0)) * 4, one);
        return result;
    }
    ppc::FlushModeOff flushModeOff(ctx);
    // factor * e^(-(distance to the middle)^2 / (2 * width^2))
    const double below = Single(one / Single(Single(width * width) * Real(kTwo)));
    const double factor = Single(Double(kFactor) / (std::sqrt(Double(kSquare)) * width));
    // The height of the curve at each place
    double sum = Real(kZero);
    uint32_t result = list;
    for (int32_t i = 0; i < count; ++i)
    {
        const double apart = Single(Float(i) - middle);
        ctx.f1.f64 = -Single(Single(apart * apart) * below);
        result = Call(ctx, base, game_exp);
        const double value = Single(Single(ctx.f1.f64) * factor);
        StoreFloat(list + uint32_t(i) * 4, value);
        sum = Single(value + sum);
    }
    // Together they must be exactly 1, or the picture would get lighter or darker
    const double part = Single(one / sum);
    for (int32_t i = 0; i < count; ++i)
        StoreFloat(list + uint32_t(i) * 4, Single(Real(list + uint32_t(i) * 4) * part));
    return result;
})

// Stops the animations of the weapon that a player sees, or lets them go on.
//   In:  r3 which of the four views; r4 less than 0: stop them; else how many ticks until they are over
//   Out: r3 (byte) 1 if there was something to do
// (name unconfirmed)
H3_REPLACE_INT(82477E90, view_weapon_pause_animations, {
    constexpr uint32_t kViewSize = 9264, kHandSize = 4540, kStopped = 0x20;
    const uint32_t which = ctx.r3.u32;
    const int32_t ticks = ctx.r4.s32;
    if (which > 3)
        return 0;
    const uint32_t view = TlsSlot(ctx, tls::kFirstPersonWeapons) + which * kViewSize, flags = Load32(view);
    const bool stop = ticks < 0;
    // Nothing plays that could be stopped, or it is stopped already, or something else goes on
    if ((flags & 0x50) == 0 || (!stop && (flags & kStopped) != 0) || (flags & 0x380) != 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    Store32(view, flags & ~0x70u);
    Call(ctx, base, first_person_set_body, which, Load32(view + 4), 1u);
    const double one = Real(kOne);
    bool any = false;
    for (uint32_t hand = 0; hand < 2; ++hand)
    {
        const uint32_t animation = view + 92 + hand * kHandSize, now = Load32(animation - 44);
        if ((now & 2) == 0 || (now & 1) == 0)
            continue;  // no weapon in it, or it can't be seen
        Call(ctx, base, first_person_start_weapon, which, hand, 0u);
        if (!True(Call(ctx, base, first_person_try_to_start_movement, which, hand, names::kReady, 0u)))
            continue;
        any = true;
        if (stop)
        {
            if (AnimationIsPlaying(animation))
            {
                ctx.f1.f64 = one;
                Call(ctx, base, animation_channel_set_fraction, animation);
            }
        }
        else if (ticks > 0)
        {
            // As fast as needed to be over in time
            Call(ctx, base, animation_channel_get_frames_remaining, animation);
            double left = one;
            if (ctx.f1.f64 > one)
            {
                Call(ctx, base, animation_channel_get_frames_remaining, animation);
                left = ctx.f1.f64;
            }
            ctx.f1.f64 = Single(left / Float(ticks));
            Call(ctx, base, animation_channel_set_speed, animation);
        }
    }
    // Remember that they stand still
    if (any)
        Store32(view, Load32(view) | kStopped);
    return 1;
})

// Takes an AI character out of its squad.
//   In:  r3 the AI character; r4 (byte) 1 if it only changes to another one, so that nobody has to react
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254DA78, actor_leave_squad, {
    constexpr uint32_t kSquadSize = 176, kChanged = 256;
    const uint32_t actor = ctx.r3.u32;
    const bool silent = (ctx.r4.u32 & 0xFF) != 0;
    // The AI is switched off
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return actor;
    const uint32_t data = Actor(ctx, actor), squad = Load32(data + 48);
    if (squad == kNone)
        return actor;
    const uint32_t entry = TlsElement(ctx, tls::kSquads, squad, kSquadSize);
    const uint32_t rank = Call(ctx, base, actor_get_general_properties_word_6, actor);
    uint32_t result = rank;
    // Its members are a chain: the one before this one gets the one after it
    uint32_t link = entry + 108;
    while (Load32(link) != actor)
        link = Actor(ctx, Load32(link)) + 28;
    Store32(link, Load32(data + 28));
    if (!silent)
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // Its strength doesn't count for the squad any more, if it had any
        if (Load32(data + 20) != kNone && Real(data + 16) > Real(kZero))
            StoreFloat(entry + 8, Single(Real(entry + 8) - Real(data + 16)));
        StoreFloat(entry + 12, Single(Real(entry + 12) - Real(kOne)));
    }
    // Has the squad a task? Then that counts one character less, too
    result = Call(ctx, base, objective_task_reference_valid, entry);
    if (True(result))
        result = Call(ctx, base, ai_task_choose_leader, uint32_t(Load16(entry + 96)), uint32_t(Load16(entry + 98)), silent ? 2u : 1u,
            actor);
    Store32(data + 28, kNone);
    Store32(data + 48, kNone);
    Store16(entry + 2, Load16(entry + 2) | kChanged);
    // Others of the same squad have a higher rank: nothing more to do
    if (Half16(rank) < Short(entry + 172))
        return result;

    // It had the highest rank: who has it now?
    GuestFrame frame(ctx, base, 80);
    const uint32_t members = frame.Address(0), number = uint32_t(Half16(squad));
    const uint32_t same = TlsElement(ctx, tls::kSquads, number, kSquadSize);
    Store16(same + 172, 0);
    Call(ctx, base, squad_actor_iterator_new, members, number, 1u);
    while (Call(ctx, base, squad_actor_iterator_next, members) != 0)
    {
        const uint32_t kind = Call(ctx, base, character_get_general_properties, Load32(Actor(ctx, Load32(members + 4)) + 92));
        const uint32_t other = kind != 0 ? Load16(kind + 6) : 0;
        if (Half16(other) > Short(same + 172))
            Store16(same + 172, other);
    }
    return 0;
})

// Draws the emitters of one particle system (such as the smoke of an explosion), if it may be seen now.
//   In:  r3 the particle system {.., +8 bits, +10 (short) which, +12 its tag, +16 (byte) which event, .., +32 (byte) for which player only,
//        .., +64 the first of its places, .., +86 (short) how many}; r4 the camera; r5 (byte) 1 = those of the weapon in a player's hands,
//        0 = all others; r6 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82180980, particle_system_draw, {
    const uint32_t system = ctx.r3.u32, passed = ctx.r4.u32, kind = ctx.r5.u32 & 0xFF, when = ctx.r6.u32;
    const uint32_t tag = TagData(Load32(system + 12));
    const uint32_t group = Load32(tag + 48) + uint32_t(Load8(system + 16)) * 68;
    const uint32_t settings = Load32(group + 60) + uint32_t(Load16(system + 10)) * 92;
    if ((Load16(system + 8) & 0x40) == 0 || Short(system + 86) <= 0 || (Load16(settings + 34) & 0x80) != 0)
        return settings;
    if (Load8(system + 32) == 255)
    {
        // Only during a cinematic
        const uint32_t cinematic = TlsSlot(ctx, tls::kCinematics);
        if (cinematic == 0 || Load8(cinematic + 5) == 0)
            return settings;
    }
    uint32_t result = settings;
    // These settings must be prepared first
    if ((Load16(settings + 34) & 0x2000) != 0)
        result = Call(ctx, base, particle_draw_globals_reset, settings);
    const double none = Real(kZero);
    for (uint32_t handle = Load32(system + 64); handle != kNone;)
    {
        const uint32_t place = TlsElement(ctx, tls::kParticleLocations, handle, 96);
        // Only the places of the wanted kind, and only those near enough to be seen
        if (kind == (Load32(place + 4) & 1))
        {
            result = Call(ctx, base, particle_get_distance_fade, place, passed);
            if (ctx.f1.f64 > none)
            {
                // Draw each emitter there, and note what became of it
                for (uint32_t emitterHandle = Load32(place + 8); emitterHandle != kNone;)
                {
                    const uint32_t emitter = TlsElement(ctx, tls::kParticleEmitters, emitterHandle, 144);
                    result = Call(ctx, base, light_glow_draw_or_list, emitter, when);
                    if ((Load16(emitter + 4) & 1) != 0)
                        Store32(place + 4, Load32(place + 4) | 4);
                    if ((Load16(emitter + 4) & 2) != 0)
                        Store32(place + 4, Load32(place + 4) | 8);
                    emitterHandle = Load32(emitter + 12);
                }
            }
        }
        handle = Load32(place + 16);
    }
    return result;
})

// Prepares the dots of a motion tracker (the radar) for drawing: how bright and how large each of them is.
//   In:  r3 the tracker {.., +240 four lists of dots: how many, then 16 bytes each, .., +3260 its reach}; r4 which list; f1 how far
//        its wave has come, 0 to 1; r6 where they go, 96 bytes each
//   Out: r3 how many were made, 100 at most
// (name unconfirmed)
H3_REPLACE_INT(8218BE78, motion_tracker_make_dots, {
    constexpr uint32_t kTo255 = 0x82000A2C, kOther = 0x82000CE0;
    constexpr uint32_t kMost = 100, kBright = 7;
    constexpr uint32_t kToMeters = 0x82000B44, kNear = 0x82022850, kFar = 0x82000A5C, kFarthest = 0x82000A58;
    constexpr uint32_t kFarthestPart = 0x820340AC;  // 0.33
    const uint32_t display = ctx.r3.u32, list = display + ctx.r4.u32 * 260 + 240, made = ctx.r6.u32;
    const double visible = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // How large the screen is, and where the tracker is on it
    const uint32_t place = frame.Address(8), screen = Load32(kDisplayNow + 144);
    const double width = Real(screen + 32), height = Real(screen + 36);
    ctx.f2.f64 = Real(Load32(kDisplaySettings) + 172);
    Copy(place, kDisplayNow + 148, 8);
    // How visible they are, for each of three curves; as a whole number from 0 to 255 for two of them
    const auto Curve = [&] {
        Call(ctx, base, game_pow);
        return Single(ctx.f1.f64);
    };
    const uint32_t usual = uint32_t(int64_t(Single(Curve() * Real(kTo255))));
    // The bright ones fade by another curve than the usual ones
    ctx.f1.f64 = visible;
    ctx.f2.f64 = Double(kOther);
    const uint32_t bright = uint32_t(int64_t(Single(Curve() * Real(kTo255))));
    ctx.f1.f64 = visible;
    ctx.f2.f64 = Real(Load32(kDisplaySettings) + 168);
    // The third curve is for the size: a dot begins small or large, and gets its usual size as the wave goes on
    const double part = Curve(), one = Real(kOne), rest = Single(one - part);
    const double usualSize = Single(Single(rest * Real(Load32(kDisplaySettings) + 164)) + part);
    const double brightSize = Single(Single(rest * Real(0x820242D4)) + part);
    // The dots are made larger or smaller to suit the reach: 10, 75 or 150 meters. 25 is the usual one
    const double meters = Single(Real(display + 3260) * Real(kToMeters));
    double high = one;
    if (std::fabs(Single(meters - Real(kNear))) < one)
        high = Real(kTwo);
    if (std::fabs(Single(meters - Real(kFar))) < one)
        high = Real(kHalf);
    if (std::fabs(Single(meters - Real(kFarthest))) < one)
        high = Real(kFarthestPart);
    // Now each dot. Those of kind 7 are bright
    uint32_t count = 0;
    for (int32_t i = 0; i < int32_t(Load32(list)) && count < kMost; ++i)
    {
        const uint32_t mark = list + 4 + uint32_t(i) * 16;
        const bool isBright = Load8(mark + 12) == kBright;
        ctx.f1.f64 = isBright ? brightSize : usualSize;
        ctx.f3.f64 = width;
        ctx.f2.f64 = Single(high * height);
        ctx.r9.u64 = place;
        Call(ctx, base, display_mark_corners, display, made + count * 96, mark, isBright ? bright : usual);
        ++count;
    }
    return count;
})

// Hands sound to whoever wants it: reads it out of a buffer, or adds it to what is in the buffer.
//   In:  r3 {.., +12 the other side, +16 which way: 0 give it, 1 take it}; r4 the buffer
//   Out: r3 0
// (name unconfirmed)
H3_REPLACE_INT(8228A348, sound_tap_process, {
    constexpr uint32_t kSamples = 256, kBytes = kSamples * 4;
    const uint32_t tap = ctx.r3.u32, buffer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // {.., +1 (byte) how many channels, .., +8 the samples, 256 for each}
    const uint32_t part = frame.Address(0), view = frame.Address(8);
    Call(ctx, base, sub_826C07E0, buffer, view);
    // Nobody is on the other side
    if (Load32(tap + 12) == 0)
        return 0;
    // Give each channel's samples to the other side
    if (Load32(tap + 16) == 0)
    {
        for (uint32_t channel = 0; channel < Load8(view + 1); ++channel)
        {
            Store32(part, kSamples);
            Store32(part + 4, Load32(view + 8) + channel * kBytes);
            Call(ctx, base, sample_block_add, Load32(tap + 12), channel, Whole{Load64(part)});
        }
        Call(ctx, base, sub_826C0818, buffer);
        return 0;
    }
    if (Load32(tap + 16) != 1)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    // Add the other side's samples to each channel
    const double factor = Single(Real(kSoundFilterLevel) + Real(kOne));
    for (uint32_t channel = 0; channel < Load8(view + 1); ++channel)
    {
        // {how many channels, their samples}
        const uint32_t source = Load32(Load32(tap + 12) + 24), to = Load32(view + 8) + channel * kBytes;
        const uint32_t from = source != 0 && channel < Load32(source) ? Load32(source + 4) + channel * kBytes : 0;
        for (uint32_t i = 0; i < kBytes; i += 4)
        {
            // Without another sound the original only adds a number; that is how it was written
            if (from == 0)
                StoreFloat(to + i, Single(factor + Real(to + i)));
            else
                StoreFloat(to + i, Single(factor * Real(to + i) + Real(from + i)));
        }
    }
    return 0;
})

// An AI character has just seen or heard its target: notes when, wakes its squad, and says something if it was long ago.
//   In:  r3 the AI character; r4 what it knows about the target; r5 (byte) 1 if it is something new
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82513DD8, actor_note_target_seen, {
    constexpr uint32_t kLong = 0x820242D8, kVolume = 0x82022518, kSurprised = 12;
    const uint32_t actor = ctx.r3.u32, prop = ctx.r4.u32, entry = TlsElement(ctx, kProps, prop, 60), data = Actor(ctx, actor);
    bool isNew = (ctx.r5.u32 & 0xFF) != 0;
    const uint32_t tracking = TrackingOf(ctx, entry), target = TlsElement(ctx, kTargets, Load32(entry + 12), 196);
    if (tracking != 0 && Load32(tracking + 20) == kNone)
    {
        // The first time
        isNew = true;
        Store32(tracking + 20, Load32(TlsSlot(ctx, kGameTime) + 12));
    }
    // Every time: its squad now knows of such a target, too
    if (Load32(data + 48) != kNone)
    {
        const uint32_t squad = TlsElement(ctx, tls::kSquads, Load32(data + 48), 176);
        if (Load16(target + 2) == 1)
            Store16(squad + 2, Load16(squad + 2) | 16);
        if (Load8(target + 45) != 0)
            Store16(squad + 2, Load16(squad + 2) | 8);
    }
    if (tracking != 0)
        Call(ctx, base, actor_prop_set_next_look, actor, prop, 0u, 1u);
    if (isNew && Load8(entry + 2) == 7)
        Call(ctx, base, actor_notice_enemy, actor, prop);
    // It is surprised if it hadn't seen its own target for a while
    uint32_t mood = kNone;
    if (tracking != 0 && prop == Load32(data + 1196))
    {
        ppc::FlushModeOff flushModeOff(ctx);
        const uint32_t time = TlsSlot(ctx, kGameTime);
        const double seconds = Single(Float(int32_t(Load32(time + 12) - Load32(tracking + 124))) * Real(time + 8));
        if (seconds > Real(kLong) && ((Load16(tracking) & 0x10) != 0 || Load16(tracking + 76) == 1))
            mood = kSurprised;
    }
    ctx.f1.f64 = Real(kVolume);
    return Call(ctx, base, actor_prop_raise_awareness, actor, prop, 5u, mood);
})

// Finds what an AI character knows about an object, or asks the others in its group whether one of them knows something.
//   In:  r3 the AI character; r4 the object; r5 (byte) 1 to ask the others too; r6 passed on
//   Out: r3 the entry, or kNone
// (name unconfirmed)
H3_REPLACE_INT(825538A0, actor_find_prop_of_object, {
    const uint32_t actor = ctx.r3.u32, object = ctx.r4.u32, value = ctx.r6.u32;
    const bool askOthers = (ctx.r5.u32 & 0xFF) != 0;
    if (object == kNone)
        return kNone;
    const uint32_t data = Actor(ctx, actor), other = Call(ctx, base, object_get_actor, object);
    if (other == actor)
        return kNone;  // itself
    // What it knows itself: a chain
    for (uint32_t handle = Load32(data + 100); handle != kNone;)
    {
        const uint32_t prop = TlsElement(ctx, kProps, handle, 60), target = TlsElement(ctx, kTargets, Load32(prop + 12), 196);
        if (Load32(prop + 16) == object)
            return handle;
        if (Load8(target + 42) != 0 && Load32(target + 36) != kNone && Load32(target + 36) == other)
            return handle;  // the AI character that sits in it, or on it
        handle = Load32(prop + 36);
    }
    // It knows nothing itself. Ask the others, if that is wanted
    if (!askOthers || Load8(data + 9) == 0)
        return kNone;
    const uint32_t group = Load32(data + 108);
    if (group == kNone)
        return kNone;
    // Does one of the group know the object?
    uint32_t known = Call(ctx, base, clump_find_target_of_object, group, object);
    if (known == kNone)
        known = Call(ctx, base, actor_group_force_target, group, object, value);
    if (known == kNone)
        return kNone;
    // Who knows about this target: a chain too. Is this one among them?
    for (uint32_t handle = Load32(TlsElement(ctx, kTargets, known, 196) + 32); handle != kNone;)
    {
        const uint32_t prop = TlsElement(ctx, kProps, handle, 60);
        if (Load32(prop + 8) == actor)
        {
            // It is needed for another minute
            const uint32_t time = TlsSlot(ctx, kGameTime), target = TlsElement(ctx, kTargets, Load32(prop + 12), 196);
            Store32(target + 24, uint32_t(Short(time + 4)) * 60 + Load32(time + 12));
            return handle;
        }
        handle = Load32(prop + 44);
    }
    return kNone;
})

// Reads the next step of a match that is played with others (or of a film): what everybody pressed, and what happened.
//   In:  r3 where from; r4 where it goes (5288 bytes); r5 {three numbers} what came with it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A4098, match_read_step, {
    constexpr uint32_t kStepSize = 5288, kAgain = 4;
    const uint32_t from = ctx.r3.u32, step = ctx.r4.u32, extra = ctx.r5.u32;
    // Begin with an empty step
    Call(ctx, base, memory_fill, step, 0u, kStepSize);
    uint32_t waits = 0;
    Store32(extra, 0);
    Store32(extra + 4, 0);
    Store32(extra + 8, 0);
    if (True(Call(ctx, base, film_is_watched)) && Call(ctx, base, film_clip_get_state) != 0)
        waits = 1;
    Call(ctx, base, film_save_state, waits);
    Call(ctx, base, simulation_build_update, Load32(kSimulationWorld), from, step, extra);
    // Only when somebody else decides about the state of the match
    uint32_t match = Load32(kSimulationWorld);
    const uint32_t kind = Load32(match + 8);
    if ((kind == 2 || (kind >= 4 && kind <= 6)) && !True(Call(ctx, base, simulation_world_flag_get, match)))
    {
        bool differs = false;
        if ((Load16(step + 4) & kAgain) != 0)
        {
            // It starts from the beginning
            if (Load8(match + 55) == 0)
            {
                Call(ctx, base, game_memory_before_saving, 256u);
                Call(ctx, base, game_state_change_tell_first, 256u);
            }
            Store8(match + 55, 0);
            match = Load32(kSimulationWorld);
        }
        // Are both at the same tick, with the same random numbers?
        if (Load32(step) != Load32(match + 40) || Load32(step + 5184) != Load32(TlsSlot(ctx, kGameTime) + 12) ||
            Load32(step + 5188) != Load32(TlsSlot(ctx, kRandomSeed)))
            differs = true;
        // No: this console has gone another way than the others ("out of sync")
        if (differs)
            Call(ctx, base, simulation_tell_ready, match, 1u);
    }
    // Hand the step on to the game
    return Call(ctx, base, tick_update_accept, step, extra);
})

// The script functions `and` and `or`. The arguments are worked out one after the other, and as soon as the answer is certain, the
// others are left out: `and` ends at the first "no", `or` at the first "yes". Working out an argument may take the thread some
// time, so this is called again after each one; what must be kept until then lies on the thread's own stack.
//   In:  r3 (short) which function: 5 = `and`, otherwise `or`; r4 the script's thread; r5 (byte) 1 when it is called for the first
//        time
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820D4A60, script_and_or_evaluate, {
    constexpr uint32_t kAnd = 5;
    const uint32_t threadId = ctx.r4.u32, isAnd = Half16(ctx.r3.u32) == int32_t(kAnd) ? 1 : 0;
    const bool isFirstTime = (ctx.r5.u32 & 0xFF) != 0;
    const uint32_t thread = TlsElement(ctx, tls::kScriptThreads, threadId, 1316);
    GuestFrame frame(ctx, base, 64);
    const uint32_t numberAt = frame.Address(0), value = frame.Address(4);
    // Three places on the thread's stack: the next argument, what the last one came out as, and the answer so far
    const uint32_t nextAt = Call(ctx, base, script_thread_stack_allocate, threadId, 4u, 2u, 0u);
    const uint32_t lastAt = Call(ctx, base, script_thread_stack_allocate, threadId, 4u, 2u, numberAt);
    const uint32_t answerAt = Call(ctx, base, script_thread_stack_allocate, threadId, 1u, 0u, 0u);
    // The stack is full
    if (nextAt == 0 || lastAt == 0 || answerAt == 0)
        return answerAt;
    // The scripts are a table of parts: each says what comes after it (+8), and a call where its first argument is (+16)
    const auto Part = [&](uint32_t which) { return EntryOf(Load32(kScriptNodes), which, 24); };
    if (isFirstTime)
    {
        // Begin with the first argument. Without any, `and` is "yes" and `or` is "no"
        const uint32_t own = Part(Load32(thread + uint32_t(Short(thread + 16)) + 36));
        Store32(nextAt, Load32(Part(Load32(own + 16)) + 8));
        Store8(answerAt, isAnd);
    }
    else
    {
        // Put the last argument together with the answer so far
        const bool last = Load8(lastAt) != 0, answer = Load8(answerAt) != 0;
        Store8(answerAt, isAnd != 0 ? (answer && last ? 1u : 0u) : (answer || last ? 1u : 0u));
    }
    // Is there another argument, and can it still change the answer?
    const uint32_t next = Load32(nextAt);
    if (next != kNone && Load8(answerAt) == isAnd)
    {
        // Let the thread work it out, and say where on its stack the result goes
        Store32(value, 0);
        Store16(value, 1);
        Store16(value + 2, Load16(numberAt));
        const uint32_t result = Call(ctx, base, script_thread_evaluate, threadId, next, Load32(value), 0u);
        Store32(nextAt, Load32(Part(Load32(nextAt)) + 8));
        return result;
    }
    // The answer is certain
    Store32(value, 0);
    Store8(value, Load8(answerAt));
    return Call(ctx, base, hs_thread_return, threadId, Load32(value));
})

// Sets how far a player's motion tracker (the radar) reaches and what it shows. The rules of a match can change both.
//   In:  r3 the tracker {.., +3240 bits: what it shows, .., +3248 which player, .., +3256 the reach as a whole number, +3260 the
//        reach, +3264 1 / that}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82133470, motion_tracker_update_rules, {
    constexpr uint32_t kMetersToWorld = 0x82058758;
    const uint32_t display = ctx.r3.u32, which = Load32(display + 3248);
    // Only matches have such rules
    if (Load32(TlsSlot(ctx, kGame) + 16) != 2 || which >= 4)
        return display;
    const uint32_t handle = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (which + 46) * 4);
    if (handle == kNone)
        return display;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t rules = TlsElement(ctx, kPlayers, handle, 880) + 744;
    Call(ctx, base, motion_sensor_get_range, rules);
    const double reach = Single(ctx.f1.f64 * Real(kMetersToWorld));
    StoreFloat(display + 3260, reach);
    // Its reciprocal is needed for every dot, so it is kept
    const double none = Real(kZero);
    StoreFloat(display + 3264, reach > none ? Single(Real(kOne) / reach) : none);
    ctx.f1.f64 = reach;
    const uint32_t result = Call(ctx, base, game_ceil);
    StoreFloat(display + 3256, Float(TruncateToInt32(Single(Single(ctx.f1.f64) + Real(kHalf)))));
    // What it shows: 2 = only the own side, 3 = everybody who moves, 4 = more than that. If the rules say nothing, it is 3
    const uint32_t kind = Load16(rules) != 0 ? Load16(rules) : 3;
    uint32_t parts = 0;
    switch (kind)
    {
    case 2:
        parts = 1 | 16;
        break;
    case 3:
        parts = 1 | 2 | 16;
        break;
    case 4:
        parts = 1 | 2 | 4 | 8 | 16;
        break;
    }
    Store32(display + 3240, parts);
    return result;
})

// Puts an object on the list of those that are drawn in this picture, with how far away it is.
//   In:  r3 the object; r4 where from; r6 passed on; r7, r8, r9 (bytes) three facts about it; f1 a factor for its size; on the stack
//        a number to keep, a byte, passed on, and another number, passed on
//   Out: r3 which entry of the list, or kNone if it is full
// (name unconfirmed)
H3_REPLACE_INT(82159F78, draw_list_add_object, {
    constexpr uint32_t kSizeOfEntry = 16;
    constexpr uint32_t kChainsSize = 16392;
    constexpr uint32_t kUsualSize = 0x82000B84, kKind = 4;
    const uint32_t object = ctx.r3.u32, eye = ctx.r4.u32, how = ctx.r6.u32, caller = ctx.r1.u32, index = object & 0xFFFF;
    const bool first = (ctx.r7.u32 & 0xFF) != 0, second = (ctx.r8.u32 & 0xFF) != 0, third = (ctx.r9.u32 & 0xFF) != 0;
    const double factor = ctx.f1.f64;
    const uint32_t used = Load16(kRenderObjects + 2);
    // The list is full
    if (used >= Load16(kRenderObjects))
        return kNone;
    ppc::FlushModeOff flushModeOff(ctx);
    Store16(kRenderObjects + 2, used + 1);
    // Each object remembers the last entry that it got for this picture
    const uint32_t entry = kRenderObjects + 4 + used * kSizeOfEntry, thread = TlsSlot(ctx, tls::kThreadIndex);
    const uint32_t chains = kObjectSearches + (thread - 1) * kChainsSize, seenAt = chains + (index + 2) * 4;
    const uint32_t seen = Load32(seenAt), now = Load32(chains + 4);
    Store32(seenAt, now);
    if (seen != now)
        Store32(kObjectSearches + (thread * 4098 + index - 2048) * 4, used);
    // Fill the new entry
    Store32(entry + 10, Load32(caller + 84));
    Store16(entry + 2, 0xFFFF);
    Store16(entry, (first ? 1u : 0u) | (second ? 2u : 0u) | (third ? 4u : 0u));
    Store16(entry + 8, 0);
    const uint32_t data = Data(ctx, object), isKind = Byte(data + 155) == int32_t(kKind) ? 1 : 0;
    const uint32_t view = Load32(kViewNow);
    double apart = Real(kZero);
    ctx.f2.f64 = Real(kUsualSize);
    if (Load8(caller + 95) != 0 && view != 0)
    {
        // How large does it look from there, and how far away is it?
        ctx.f1.f64 = Single(Real(data + 144) * factor);
        Call(ctx, base, render_get_projected_size, view + 468, eye);
        ctx.f2.f64 = ctx.f1.f64;
        // From the eye to the place that the view keeps at +332
        const uint32_t place = view + 332;
        if (place != 0)
        {
            const double x = Single(Real(place) - Real(eye)), y = Single(Real(place + 4) - Real(eye + 4)),
                         z = Single(Real(place + 8) - Real(eye + 8));
            apart = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
        }
    }
    ctx.f1.f64 = apart;
    // How detailed it is drawn depends on its size on the screen
    Store32(entry + 4, Call(ctx, base, object_collect_for_drawing, object, how, ctx.r5.u32, ctx.r6.u32, entry + 8, isKind,
                            uint32_t(Load8(caller + 103)), Load32(caller + 108)));
    return used;
})

// Draws the pieces of one group that belong to this pass, and marks for each whether something else may cover it.
//   In:  r3 which group; r4 how to draw; r5 bits: which pieces; r6 (byte) without mixing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82170AA8, draw_group_pieces, {
    constexpr uint32_t kPieces = 16388, kPieceSize = 28;
    const uint32_t how = ctx.r4.u32, wanted = ctx.r5.u32;
    const bool plain = (ctx.r6.u32 & 0xFF) != 0;
    // {(short) the first piece, .. (15 bits) how many, bit 0 a special way to mix, +4 (byte) its mark, +8 its settings}
    const uint32_t groups = TlsSlot(ctx, tls::kRenderObject), group = groups + ctx.r3.u32 * 16;
    // Set the material, unless the caller has done so
    if (int32_t(how) >= 5)
        Call(ctx, base, object_set_ambient_light, Load32(group + 8), 0u, how);
    if (Load8(kKeepsBlending) != 0 && (Load32(group) & 1) != 0 && Load32(kBlendWay) != 12)
    {
        Store32(kBlendWay, 12);
        Call(ctx, base, device_set_blend_color, Load32(kDevice), kNone);
        Call(ctx, base, device_set_blend_control, Load32(kDevice), 0u, 0xE0001u);
    }
    // Go through the pieces, and change the chip's settings only when they really change
    const uint32_t mark = Load8(group + 4), special = wanted >> 10 & 1, first = Load16(group);
    const auto End = [&] { return (Load32(group) >> 1 & 0x7FFF) + first; };
    uint32_t covers = 0;
    bool isFirst = true;
    uint32_t result = Call(ctx, base, stencil_set_marks, mark, 0u, 1u, special);
    for (uint32_t i = first; i < End(); ++i)
    {
        const uint32_t piece = groups + kPieces + i * kPieceSize;
        if (plain)
            result = ChooseMix(ctx, base, 0, result);
        const uint32_t now = Load32(piece) >> 4 & 1;
        if (now != covers)
        {
            covers = now;
            result = Call(ctx, base, stencil_set_marks, mark, now, 1u, special);
        }
        if ((Load32(piece) & wanted) == 0)
            continue;
        if ((Load32(piece) & 8) == 0)
        {
            result = Call(ctx, base, level_part_draw, piece, how, wanted, isFirst ? 0u : 1u);
            isFirst = false;
        }
        else
            result = Call(ctx, base, model_draw_instances, piece, how, Load32(piece + 8));
    }
    if (Load8(kKeepsBlending) != 0 && (Load32(group) & 1) != 0)
    {
        // Back to the usual way
        return ChooseMix(ctx, base, 11, result);
    }
    return result;
})

// Prepares the graphics chip for drawing one of the pictures of the menu with its own color, if it is loaded.
//   Out: r3 (byte) 1 if it can be drawn
// (name unconfirmed)
H3_REPLACE_INT(82191C80, menu_picture_prepare, {
    const bool on = Load8(kLetterStore) != 0;
    const uint32_t size = on ? Load32(kLetterStore + 24) : 0, handle = on ? Load32(kLetterStore + 28) : kNone;
    // It isn't loaded
    if (size == 0 || Short(size + 4) <= 0 || Short(size + 6) <= 0 || handle == 0 || handle == kNone)
        return 0;
    GuestFrame frame(ctx, base, 64);
    const uint32_t handleAt = frame.Address(4);
    // Set the shaders, the picture, and how it is read
    Call(ctx, base, device_set_pixel_shader, Load32(kDevice), Load32(kMenuPixelShaders));
    Call(ctx, base, device_set_vertex_shader, Load32(kDevice), Load32(kMenuPixelShaders + 32));
    Store32(handleAt, handle);
    Call(ctx, base, device_choose_texture, 0u, handleAt);
    Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
    if (Load32(kSamplerSettings) != 2)
    {
        Store32(kSamplerSettings, 2);
        Call(ctx, base, texture_set_filter_mode, Load32(kDevice), 0u, 2u, 2u);
    }
    // White, and the usual transparency
    const double one = Real(kOne);
    Call(ctx, base, render_target_get_scale, 0u);
    const double last = ctx.f1.f64;
    const uint32_t device = Load32(kDevice);
    StoreFloat(device + 6032, one);
    StoreFloat(device + 6036, one);
    StoreFloat(device + 6040, one);
    StoreFloat(device + 6044, last);
    NoteChanged(device + 8, 1ull << 63);
    MixByTransparency(ctx, base);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    const uint32_t layout = Call(ctx, base, drawing_kind_get_number, vertex_types::kScreen, 0u, 0u);
    Call(ctx, base, device_set_vertex_declaration, Load32(kDevice), layout);
    return 1;
})

// Lets time pass for an event of an effect (an effect is a list of events, such as "delay, then flash, then smoke"): from one event to
// the next, as many as fit into the time.
//   In:  r3 the effect; r4 which event is running; f1 how much time
//   Out: r3 (byte) 1 if the effect has come to its end
// (name unconfirmed)
H3_REPLACE_INT(82238B20, effect_advance_event, {
    constexpr uint32_t kNoTime = 0x82032938;  // -1.0
    const uint32_t handle = ctx.r3.u32, eventHandle = ctx.r4.u32;
    const uint32_t effect = TlsElement(ctx, tls::kEffects, handle, 156), tag = TagData(Load32(effect + 8));
    // {.., +2 (byte) bits: 1 runs, 2 at its end, .., +12 for how long this phase goes on, +16 how long it takes}
    uint32_t event = TlsElement(ctx, tls::kEffectEvents, eventHandle, 20);
    const bool ended = (Load8(event + 2) & 2) != 0;
    double left = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    while (!ended && !(left < Real(kZero)))
    {
        const double end = Real(event + 16), passed = Real(event + 12), missing = Single(end - passed);
        const bool over = !(left < missing);
        ctx.f1.f64 = left;
        if (over)
        {
            StoreFloat(event + 12, end);
            left = Single(left - missing);
            ctx.f1.f64 = missing;
        }
        else
        {
            StoreFloat(event + 12, Single(passed + left));
            left = Real(kNoTime);
        }
        if ((Load8(event + 2) & 1) == 0)
        {
            // It waited, and begins now
            if (over)
                Call(ctx, base, effect_part_next_phase, handle, eventHandle);
            continue;
        }
        if ((Load32(effect + 4) & 4) == 0)
        {
            Call(ctx, base, effect_push_object, effect, eventHandle);
            Call(ctx, base, effect_make_parts, handle, eventHandle, 0u);
        }
        if (!over)
            continue;
        if ((Load32(tag) & 2) != 0)
        {
            // This effect stays at its event
            Store8(event + 2, Load8(event + 2) | 2);
            return 1;
        }
        // On to the next event
        const uint32_t next = Call(ctx, base, effect_choose_next_event, effect);
        if (int32_t(next) >= int32_t(Load32(tag + 44)))
            return 1;  // that was the last one
        Call(ctx, base, effect_set_event, handle, uint32_t(Half16(next)));
        event = TlsElement(ctx, tls::kEffectEvents, Load32(effect + 72), 20);
    }
    return ended ? 1 : 0;
})

// Each tick of a giant (the Scarab): lets the time pass for which its knees stay bent after they gave way, and begins or ends that
// ("buckle").
//   In:  r3 the giant
//   Out: r3 (byte) 1
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(8235E1A0, giant_update, {
    constexpr uint32_t kFlags = 13756, kTimeLeft = 13784, kIsDown = 0x400000;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    // Every way through this function ends here: it forgets the last steps of its feet, and notes where its middle is
    const auto Finish = [&]() -> uint32_t {
        Store16(data + 13868, 0xFFFF);
        Store32(data + 13872, kNone);
        Store32(data + 13880, kNone);
        Store32(data + 13884, kNone);
        Store32(data + 13888, kNone);
        Store16(data + 13876, 0xFFFF);
        Store16(data + 13878, 0xFFFF);
        Call(ctx, base, object_get_center_of_mass, object, data + 13892);
        return 1;
    };
    if (Load32(data + uint32_t(Short(data + 358))) == motor_states::kCustomAnimation)
    {
        // It plays an animation that was asked for: the time begins again
        const uint32_t flags = Load32(data + kFlags);
        StoreFloat(data + kTimeLeft, Real(kOne));
        if ((flags & 0x20) == 0)
        {
            Store32(data + kFlags, flags | 0x10);
            Store32(data + kFlags, flags | 0x10 | 0x20);
        }
        return Finish();
    }
    // The special state has just ended
    if ((Load32(data + kFlags) & 0x20) != 0)
    {
        Store32(data + kFlags, Load32(data + kFlags) & ~0x20u);
        ctx.f1.f64 = Real(data + kTimeLeft);
        Call(ctx, base, object_update_node_functions, object);
    }
    // One tick less, but never below zero
    const double none = Real(kZero);
    const double left = Single(Real(data + kTimeLeft) - Real(TlsSlot(ctx, kGameTime) + 8));
    StoreFloat(data + kTimeLeft, left);
    if (left < none)
        StoreFloat(data + kTimeLeft, none);
    if (Real(data + kTimeLeft) > none)
        return Finish();
    // The time is over
    const uint32_t bits = Load32(data + 172);
    if ((bits & 0x2000) != 0 && Load32(data + 160) != kNone)
        Call(ctx, base, object_update_phantoms, BodyOf(data), bits >> 12 & 1);
    // Is it down although it should stand, or the other way around? Then begin the change
    const uint32_t now = Data(ctx, object);
    const bool wanted = (Load32(now + 392) & 1) != 0, is = (Load32(now + 372) & kIsDown) != 0;
    if (wanted != is)
    {
        Store32(now + kFlags, wanted ? Load32(now + kFlags) | 1 : Load32(now + kFlags) & ~1u);
        Store32(now + kFlags, Load32(now + kFlags) | 4);
        Store32(now + 372, wanted ? Load32(now + 372) | kIsDown : Load32(now + 372) & ~kIsDown);
    }
    return Finish();
})

// A character landed after a fall: plays the sound for how hard it was, and remembers for how long it must bend its knees.
//   In:  f1 how fast it fell; r3 the character
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82385230, biped_begin_landing, {
    constexpr uint32_t kUpright = 0x82029720, kFellFar = 2;
    const double speed = ctx.f1.f64, none = Real(kZero), one = Real(kOne);
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), tag = TagData(Load32(data));
    const uint32_t part = data + uint32_t(Short(data + 358)), sounds = Load32(Load32(kGameGlobalsTag) + 372);
    const bool fellFar = (Load16(data + 1096) & kFellFar) != 0;
    // The speeds from which on it is a soft landing, a hard one, and the hardest
    const double soft = Real(tag + 804), hard = Real(tag + 808), hardest = Real(tag + 812);
    // Too soft to notice
    if (!fellFar && speed < soft)
        return object;
    ppc::FlushModeOff flushModeOff(ctx);
    // How long it can take to stand up straight, and how far into its range the speed is
    double seconds, over, range;
    uint32_t sound, isHard = 1;
    if (fellFar)
    {
        seconds = Real(tag + 800);
        sound = Load32(sounds + 68);
        over = hardest;
        Store16(data + 1096, Load16(data + 1096) & 65533);
        range = Single(hardest - hard);
    }
    else
    {
        if (!(speed > none))
            return object;
        if (speed < hard)
        {
            seconds = Real(tag + 796);
            sound = Load32(sounds + 52);
            over = Single(speed - soft);
            isHard = 0;
            range = Single(hard - soft);
        }
        else
        {
            seconds = Real(tag + 800);
            sound = Load32(sounds + 68);
            over = speed;
            range = Single(hardest - hard);
        }
    }
    uint32_t result = object;
    // Play the sound at the character, away from where it looks
    if (sound != kNone)
    {
        GuestFrame frame(ctx, base, 128);
        const uint32_t away = frame.Address(16);
        StoreFloat(away, -Real(data + 424));
        StoreFloat(away + 4, -Real(data + 428));
        StoreFloat(away + 8, -Real(data + 432));
        ctx.f2.f64 = one;
        ctx.f1.f64 = one;
        Store8(frame.Address(7), 0);
        result = Call(ctx, base, damage_response_start_for_users, object, kNone, sound, kUpright, away, ctx.r8.u32, ctx.r9.u32, 0u);
    }
    // The tag has no range for this: it doesn't bend its knees
    if (!(range > none))
        return result;
    // How long it bends its knees: the harder the fall, the longer
    const double much = ClampToUnit(Single(over / range));
    const uint32_t time = TlsSlot(ctx, kGameTime);
    const double longest = Single(Float(Short(time + 4)) * seconds);
    Store16(part + 32, isHard);
    Store8(part + 34, 0);
    const int32_t ticks = TruncateToInt32(Single(longest * much + Real(kHalf)));
    Store8(part + 35, uint32_t(ticks > 127 ? 127 : ticks));
    StoreFloat(part + 52, Single(Real(time + 8) * speed));
    return result;
})

// Each tick behind cover: the character stays behind a corner or a low wall, or comes out of it to shoot. Chooses the animation.
//   In:  r3 the character
//   Out: r3 (byte) 1 if it began something
// (name unconfirmed)
H3_REPLACE_INT(8238BE48, motor_bunker_move, {
    constexpr uint32_t kOnGround = 4;
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 592);
    const uint32_t doing = frame.Address(kDoing), motion = frame.Address(kMotion), physics = frame.Address(kPhysics);
    // Start with an empty description of what it does
    Call(ctx, base, record36_initialize, doing);
    const uint32_t data = Data(ctx, object);
    uint32_t begun = 0;
    // Only on its own feet: with a body, and nobody holds it
    if (Load32(data + 160) != kNone && !IsHeld(ctx, data))
    {
        // Where do the physics want it to be? Two numbers of the answer begin with -1
        ctx.f1.f64 = Real(kZero);
        Store16(physics + 80, 0xFFFF);
        Store16(physics + 82, 0xFFFF);
        if (True(Call(ctx, base, biped_plan_and_move, object, physics, motion, 0u, 0u, ctx.r8.u32, 0u, 0u)))
        {
            // Which animation: by the kind of cover, and whether it hides or comes out
            const uint32_t part = data + uint32_t(Short(data + 358));
            const int32_t kind = Byte(part + 10);
            const bool hides = Byte(part + 9) != 0;
            // It stands still ("idle") in one of these ways:
            Store8(frame.Address(kDoingFlag), 0);
            Store32(doing + 4, names::kIdle);
            switch (kind)
            {
            case 1:
                Store32(doing, hides ? names::kCornerCoverLeft : names::kCornerOpenLeft);
                break;
            case 2:
                Store32(doing, hides ? names::kCornerCoverRight : names::kCornerOpenRight);
                break;
            case 3:
                Store32(doing, hides ? names::kBunkerCover : names::kBunkerOpen);
                break;
            }
            // Note that it touches the ground (it has landed), and move it there
            if ((Load32(motion) & kOnGround) != 0)
                Store8(part + 8, 1);
            begun = 1;
            Call(ctx, base, biped_move, object, physics, motion, frame.Address(kDoingMore));
        }
    }
    // Begin it. Nothing has to be changed before
    return DoChosen(ctx, base, frame, object, begun, [] {});
})

// Did the group of players that this console is in change the version of what they share? If so, everything that was sent to the
// others for it is forgotten.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823C5C58, session_check_shared_version, {
    constexpr uint32_t kState = 0x679F8, kGiven = 0x66BB0;
    constexpr uint32_t kLeaving = 10;
    const uint32_t before = ctx.r3.u32;
    const bool on = Load8(kLifeCycle) != 0;
    const uint32_t last = on ? Load32(kLifeCycle + 92) : 0;
    if (Load32(last + kState) != 0 && Load32(last + 20) == 1)
        return before;  // it is still busy with the last group
    uint32_t number = kNone, first = kNone, second = kNone;
    const uint32_t group = on ? Load32(kLifeCycle + 88) : 0;
    if (on && Load32(group + kState) != 0 && Load32(group + 24) == 2)
    {
        const uint32_t state = Load32(group + kState);
        if (state == kLeaving)
            return before;
        const uint32_t version = group + kGiven;  // {bit 0: there is one, +4 (short) its number, +6, +7 (bytes) which one}
        if (state >= 4 && state < kLeaving && (Load32(version) & 1) != 0 && Load16(version + 4) != 0xFFFF)
        {
            const uint32_t which = Load8(version + 6);
            number = Load16(version + 4);
            first = (which + 1) * 3;
            second = which * 3 + (Load8(version + 7) != 0 ? 4 : 5);
        }
    }
    // Nothing has changed
    if ((number & 0xFFFF) == Load16(kNetworkSaves + 20) && first == Load32(kNetworkSaves + 28) && second == Load32(kNetworkSaves + 24))
        return before;
    uint32_t result = before;
    // Forget what was sent to each of the four
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t entry = kNetworkSaves + 32 + i * 2336;
        if (Load8(entry) == 0)
            continue;
        result = Call(ctx, base, player_report_clear_part, i, 0u);
        Store32(entry + 48, 0);
    }
    // And note the new version
    Store16(kNetworkSaves + 20, number);
    Store32(kNetworkSaves + 28, first);
    Store32(kNetworkSaves + 24, second);
    return result;
})
