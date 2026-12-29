// Larger functions from many places: what a player sees of a hit, the camera that keeps out of walls, trails, beams and marks on surfaces,
// how light and air are given to the shaders, the pieces in which the picture is drawn, how characters of the AI hear about enemies and
// find a place to fight, and how bodies and vehicles turn and bend.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "hooks/random_seed.h"
#include "objects/call_helpers.h"
#include "objects/shared_lock.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/motor_names.h"
#include "types/speech_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace motor_states = h3::native::motor_states;

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82082F00, crt_data_block_get);
H3_GAME_FUNCTION(82082F10, crt_flush_buffer);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209B150, transition_function_evaluate);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209E468, breakable_surface_set_get);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A15C0, multiplayer_object_get_owner_player);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820A9DD0, ai_task_update_mood);
H3_GAME_FUNCTION(820AA188, ai_task_actor_iterator_new);
H3_GAME_FUNCTION(820AA338, ai_task_actor_iterator_next);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AAF90, script_thread_evaluate);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B1CB0, object_get_ground);
H3_GAME_FUNCTION(820B24B8, reference_frame_locate_point);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820B7EB8, actor_get_destination_radius);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820BBCF0, basis_from_forward_with_up_fallback);
H3_GAME_FUNCTION(820BF368, unit_get_head_position);
H3_GAME_FUNCTION(820C88E0, weapon_barrel_get_projectile_travel_time);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D1468, arc_cosine_clamped);
H3_GAME_FUNCTION(820D2188, object_get_ground_below);
H3_GAME_FUNCTION(820D8188, unit_channel_is_blocked);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820DB5A8, matrix4x3_to_orientation);
H3_GAME_FUNCTION(820DF668, physics_any_body_is_active);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820ED2D8, direction_turn_smoothly);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820F0608, real_approach);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F4F78, actor_scale_damage);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(820FAF30, object_tell_groups_nearby);
H3_GAME_FUNCTION(820FC2E0, object_type_call_at_136);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82104E90, havok_body_get_property_2004);
H3_GAME_FUNCTION(82106610, hit_get_material_type);
H3_GAME_FUNCTION(821066C8, lightmap_sample_for_surface);
H3_GAME_FUNCTION(821067C0, surface_get_material);
H3_GAME_FUNCTION(82107060, record_64_initialize);
H3_GAME_FUNCTION(82107118, impact_array_find);
H3_GAME_FUNCTION(8210B4E0, biped_get_airborne_change);
H3_GAME_FUNCTION(8210B880, character_find_support);
H3_GAME_FUNCTION(8210D7C8, biped_remember_ground_contact);
H3_GAME_FUNCTION(8210DA18, character_note_bump);
H3_GAME_FUNCTION(8210FCB0, quaternion_interpolate);
H3_GAME_FUNCTION(8210FD50, quaternion_normalize);
H3_GAME_FUNCTION(82115740, place_get_nearest_camera_distance);
H3_GAME_FUNCTION(82115880, constraint_update_points);
H3_GAME_FUNCTION(8211AC08, actor_choose_position_or_keep);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(82120980, animation_graph_find_transition);
H3_GAME_FUNCTION(82127C50, disc_distance);
H3_GAME_FUNCTION(8212B340, camera_observer_repair);
H3_GAME_FUNCTION(82132478, sphere_list_find);
H3_GAME_FUNCTION(82136F08, direction_limit_turn);
H3_GAME_FUNCTION(82142B98, effect_parameters_set_real_source);
H3_GAME_FUNCTION(82142CD8, effect_parameters_refresh);
H3_GAME_FUNCTION(82142F48, particle_system_add_place);
H3_GAME_FUNCTION(82143438, effect_parameters_set_byte_source);
H3_GAME_FUNCTION(821434A0, particle_place_update);
H3_GAME_FUNCTION(82143780, particle_emitter_make_particles);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(821478D8, device_get_constant_room);
H3_GAME_FUNCTION(8214A9F8, particle_list_delete);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214CEC0, vertex_buffer_use);
H3_GAME_FUNCTION(8214D8E0, shader_set_numbers);
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(8214E9B8, draw_shapes);
H3_GAME_FUNCTION(8215BEB0, object_note_colors);
H3_GAME_FUNCTION(8215F9B0, material_read_texture);
H3_GAME_FUNCTION(82161F78, weighted_vector_combine_normalize);
H3_GAME_FUNCTION(82162240, sh_basis_weights);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82168500, device_set_view_area);
H3_GAME_FUNCTION(8216CA48, shader_set_atmosphere);
H3_GAME_FUNCTION(8216D1C0, renderer_draws_in_pieces);
H3_GAME_FUNCTION(82170020, render_globals_reset);
H3_GAME_FUNCTION(821710C8, device_begin_corners);
H3_GAME_FUNCTION(821713F0, part_draw_if_visible);
H3_GAME_FUNCTION(82174830, material_choose);
H3_GAME_FUNCTION(82175948, shader_set_known_value);
H3_GAME_FUNCTION(82175F40, cluster_get_cubemap_bitmap_index);
H3_GAME_FUNCTION(821761E8, light_find_main_direction);
H3_GAME_FUNCTION(82179550, device_set_loop_constants);
H3_GAME_FUNCTION(8217A188, device_set_pixel_constants);
H3_GAME_FUNCTION(82180618, shader_constants_reset_fog);
H3_GAME_FUNCTION(82192C50, device_set_visible_parts);
H3_GAME_FUNCTION(8219CDE0, quaternion_mix);
H3_GAME_FUNCTION(821B9E60, value_list_append);
H3_GAME_FUNCTION(821C0D78, physics_model_joint_get);
H3_GAME_FUNCTION(8220A038, players_get_damage_scale);
H3_GAME_FUNCTION(8221A048, game_difficulty_get_real_value);
H3_GAME_FUNCTION(8222C618, wall_sparks_draw);
H3_GAME_FUNCTION(82230B68, corner_pack_directions);
H3_GAME_FUNCTION(82236150, effect_location_get_matrix);
H3_GAME_FUNCTION(8223AEB0, effect_location_next);
H3_GAME_FUNCTION(8223EA30, player_motion_blur_scales_get);
H3_GAME_FUNCTION(82247E50, property_lists_get_pair);
H3_GAME_FUNCTION(822481A0, impact_begin);
H3_GAME_FUNCTION(822494B0, impact_lose_contact);
H3_GAME_FUNCTION(8224D840, script_thread_stack_allocate);
H3_GAME_FUNCTION(8224DC70, script_find_thread);
H3_GAME_FUNCTION(82255B00, decal_make_room);
H3_GAME_FUNCTION(8228C3C0, ball_move_until_hit);
H3_GAME_FUNCTION(8228C500, world_point_before_wall);
H3_GAME_FUNCTION(822B4148, particle_list_cut);
H3_GAME_FUNCTION(822B8EE0, object_light_find_or_add);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(823174D0, object_forget_note);
H3_GAME_FUNCTION(82327BB0, unit_find_driver_and_gunner);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82360D68, unit_get_ground);
H3_GAME_FUNCTION(8236E6F8, biped_describe_movement);
H3_GAME_FUNCTION(8236E968, biped_crouch_step_get);
H3_GAME_FUNCTION(8238D6B0, bent_part_get_fraction);
H3_GAME_FUNCTION(8244A218, object_light_state_reset);
H3_GAME_FUNCTION(8245C1F0, menu_character_set_light);
H3_GAME_FUNCTION(824624E8, particle_render_state_get_vertex_shader_constants);
H3_GAME_FUNCTION(82462568, trail_shader_find_numbers);
H3_GAME_FUNCTION(82462F90, trail_set_shader_numbers);
H3_GAME_FUNCTION(824632B0, shader_send_function_scalars);
H3_GAME_FUNCTION(82471CB0, restless_mark_shake_player);
H3_GAME_FUNCTION(824A0958, player_view_aim_point_get);
H3_GAME_FUNCTION(82502E70, actor_end_waiting);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82515F70, actor_stay_here);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(82518400, actor_path_get_length);
H3_GAME_FUNCTION(82519E98, vehicle_update_actors_inside);
H3_GAME_FUNCTION(8251B658, ground_find_along);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(825530F0, actor_learn_about_object);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(825650C0, actor_go_to_script_point);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825944F0, game_fileno);
H3_GAME_FUNCTION(82594798, game_wctomb_s);
H3_GAME_FUNCTION(825947A0, game_flwbuf);
H3_GAME_FUNCTION(825A0410, OutputDebugStringW);
H3_GAME_FUNCTION(825A3DF0, D3DDevice_BlockUntilIdle);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A4EA8, D3D_GetRenderState3bit);
H3_GAME_FUNCTION(825A9A60, D3DDevice_BeginTiling);

namespace
{
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::LookAtVector;
    namespace wishes = h3::native::ai::wishes;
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

// Shows a player from where they were hit: up to four marks around the middle of the screen, which fade.
//   In:  r3 the marks {whether it is shown, +4 where it came from, .., +44 the way of the shot, +56 until when, +60 since when, +64 how it
//        fades, .., +72 how strong, .., +100 where on the ring (an angle), .., +108 how strong it is drawn}, 112 bytes each; r4 which
//        player
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821321A8, player_hit_marks_update, {
    constexpr uint32_t kAimSize = 108;
    constexpr uint32_t kLimit = 0x82000A44, kWideAngle = 0x82000D18, kMarkSize = 112, kMarks = 4;
    const uint32_t marks = ctx.r3.u32, player = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t head = frame.Address(48), way = frame.Address(32), towards = head;
    if (player != kNone)
        if (const uint32_t unit = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (player + 50) * 4); unit != kNone)
        {
            // Is the player inside of a field of force? Then that has marks of its own
            Call(ctx, base, object_get_head_position, unit, head);
            const uint32_t fields = TlsSlot(ctx, tls::kChudGlobalData);
            if (const uint32_t field = Call(ctx, base, sphere_list_find, fields, head, 1u); field != kNone)
                Call(ctx, base, restless_mark_shake_player, fields, player, field);
        }
    const double zero = Real(kZero), one = Real(kOne);
    for (uint32_t mark = marks; mark < marks + kMarks * kMarkSize; mark += kMarkSize)
    {
        const uint32_t now = Now(ctx), end = Load32(mark + 56), start = Load32(mark + 60);
        // This mark is over, or was never used
        if (int32_t(end) <= int32_t(now))
            continue;
        const uint32_t view = Observer(ctx, player) + 272;  // {where, .., +40 forward, +52 up}
        const double part = Single(Float(int32_t(now - start)) / Float(int32_t(end - start)));
        Fractions(ctx, Single(one - part));
        // How strong it still is, by the curve that it was given
        Call(ctx, base, transition_function_evaluate, uint32_t(Load16(mark + 64)));
        const double strong = ctx.f1.f64;
        StoreFloat(mark + 72, strong);
        const Vector shot = ReadVector(mark + 44), eye = ReadVector(view);
        Store8(mark, 1);
        StoreFloat(mark + 108, strong);
        WriteVector(mark + 4, {Single(eye.x - shot.x), Single(eye.y - shot.y), Single(eye.z - shot.z)});
        // Weaker, the less the player sees of it: a shot that comes from ahead needs no mark
        ctx.f1.f64 = std::bit_cast<double>(Load64(kWideAngle));
        Call(ctx, base, math_cosine);
        const Vector ahead = ReadVector(view + 40);
        const double limit = -Single(ctx.f1.f64);
        double same = Single(ahead.x * shot.x + Single(ahead.y * shot.y + Single(ahead.z * shot.z)));
        if (same < limit)
            same = zero;
        else
        {
            same = Single(same + one);
            if (!(same < one))
                same = one;
        }
        const double drawn = Single(Real(mark + 108) * same);
        StoreFloat(mark + 108, drawn);
        if (!(drawn > zero))
            continue;
        // Turn it slowly to where the shooter is, and work out the angle on the ring
        WriteVector(way, {-shot.x, -shot.y, -shot.z});
        Fractions(ctx, Real(kLimit));
        Call(ctx, base, direction_limit_turn, way, view + 40, TlsSlot(ctx, tls::kPlayerControlGlobals) + (player + 9) * kAimSize, 0u, towards,
            mark + 104);
        const Vector up = ReadVector(view + 52), to = ReadVector(towards), side = Cross(ReadVector(view + 40), up);
        const double high = Single(up.x * to.x + Single(up.y * to.y + Single(up.z * to.z)));
        const double aside = Single(to.x * side.x + Single(to.z * side.z + Single(to.y * side.y)));
        Fractions(ctx, -aside, high);
        Call(ctx, base, game_atan2);
        // The angle of a direction from how far it goes to the side and up
        StoreFloat(mark + 100, -Single(ctx.f1.f64));
    }
    return ctx.r3.u32;
})

// A body comes to stand on the ground, or stays there: ends the jump or the fall, and works out how it goes on from here.
//   In:  r3 the body; r4 to r6 for the step that works out where it goes; r7 whether it is certain that it can stand; r8 what it touches
//        {.., +4 bits, .., +12 the object below}
//   Out: r3 = 1 if it is on the ground now
// (name unconfirmed)
H3_REPLACE_INT(8210B210, biped_update_on_ground, {
    constexpr uint32_t kFell = 8, kJumped = 4, kSlides = 1024;  // bits at +1096
    const uint32_t handle = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, third = ctx.r6.u32, contact = ctx.r8.u32;
    const bool certain = (ctx.r7.u32 & 0xFF) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t change = frame.Address(0), velocity = frame.Address(8), move = frame.Address(32);
    const uint32_t body = Data(ctx, handle);
    const auto Bit = [&](uint32_t bit) { return (Load32(body + 172) >> bit & 1) != 0; };
    // The work itself; it can stop early
    const auto Update = [&]() -> uint32_t {
        if (Load32(body + 160) == kNone)
            return 0;
        const uint32_t physics = Body(Load32(body + 160));
        // It goes on crouching or standing up
        Call(ctx, base, biped_crouch_step_get, handle);
        const double crouch = ctx.f1.f64;
        if (True(Call(ctx, base, biped_get_airborne_change, handle, change)))
        {
            // What it got while it was in the air is taken away again
            Call(ctx, base, object_get_velocities, handle, velocity, 0u);
            StoreFloat(velocity + 8, Single(Real(velocity + 8) - Real(change)));
            Call(ctx, base, object_set_velocities_and_wake, handle, velocity, 0u);
        }
        StoreFloat(body + 880, ClampToUnit(Single(Real(body + 880) + crouch)));  // how far it crouches
        const uint32_t movement = body + uint32_t(Short(body + 358));
        Store16(movement + 4, Load16(movement + 4) & ~1u);
        if (!True(Call(ctx, base, physics_any_body_is_active, physics)) && Bit(7))
            return 0;
        Store16(body + 1096, Load16(body + 1096) & ~kFell);
        Call(ctx, base, object_get_origin, handle, body + 1124);  // where it stood last
        if (const uint32_t now = Data(ctx, handle); (Load32(now + 172) >> 9 & 1) == 0)
        {
            // Forget what it was standing on before
            for (const uint32_t at : {1098u, 1108u, 1110u})
                Store16(now + at, kNone);
            for (const uint32_t at : {1104u, 1112u, 1116u, 1120u})
                Store32(now + at, kNone);
        }
        // Not for one that sits in something
        if (!(Load32(body + 16) == kNone && Bit(7)) && !Bit(4))
            return 0;
        const bool stands = certain || (Load32(TagData(Load32(body)) + 908) >> 3 & 1) != 0;
        // Work out where it goes from here, and note what it stands on
        Call(ctx, base, biped_describe_movement, handle, move, 0u, first, second, third, stands ? 1u : 0u);
        Call(ctx, base, character_find_support, body + 1216, contact, move);
        if (Load8(body + 1218) == 1)
        {
            const uint32_t bits = Load32(body + 172);
            Store32(body + 172, (Load32(contact + 4) >> 2 & 1) != 0 ? bits | 8 : bits & ~8u);
        }
        const uint32_t bits = Load16(body + 1096);
        Store16(body + 1096, (Load32(contact + 4) & 1) == 0 ? bits | kSlides : bits & ~kSlides);
        // Remember what it stands on, and let an AI character notice when somebody bumps into it for long
        Call(ctx, base, biped_remember_ground_contact, handle, contact);
        Call(ctx, base, character_note_bump, handle, Load32(contact + 12));
        return 1;
    };
    const uint32_t result = Update();
    Store16(body + 1096, Load16(body + 1096) & ~kJumped);
    return result;
})

// Works out which part of a circle around somebody lies behind a flat piece of glass or a wall: as two angles, and how much it covers.
//   In:  r3 how they stand {.., +16 forward, +28 left, +40 up}; r4 where; r5 the piece's owner; f1 the circle's size; r7 which piece, or
//        -1; r9 whether they are on the other side; r10 where the result goes {from, +4 to, +8 how much stays, +12 how much is covered}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821FEC60, circle_part_behind_disc, {
    constexpr uint32_t kFullTurn = 0x820249C8, kStart = 0x82000A30, kDiscSize = 40;
    const uint32_t view = ctx.r3.u32, place = ctx.r4.u32, owner = ctx.r5.u32, which = ctx.r7.u32, out = ctx.r10.u32;
    const bool behind = (ctx.r9.u32 & 0xFF) != 0;
    const double size = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const double zero = Real(kZero), one = Real(kOne), turn = Real(kFullTurn);
    ctx.r3.u64 = owner;  // the original leaves that
    const auto WorkOut = [&] {
        if (which == kNone)
            return false;
        const uint32_t disc = Load32(owner + 112) + which * kDiscSize, offset = frame.Address(0);  // {.., +8 the middle, +20 how large}
        const Vector here = ReadVector(place), middle = ReadVector(disc + 8);
        // From the piece's middle to the place, and how far in front of the piece that is
        WriteVector(offset, {Single(here.x - middle.x), Single(here.y - middle.y), Single(here.z - middle.z)});
        Call(ctx, base, disc_distance, owner, disc, place);
        double distance = ctx.f1.f64;
        Call(ctx, base, vector3d_normalize, offset);
        if (!(distance < size))
            return false;  // too far away
        const Vector to = ReadVector(offset), ahead = ReadVector(view + 16), left = ReadVector(view + 28), up = ReadVector(view + 40);
        // The same way as seen from them: ahead, to the left, up
        double toAhead = Single(ahead.x * to.x + Single(ahead.z * to.z + Single(ahead.y * to.y)));
        double toLeft = Single(left.y * to.y + Single(left.x * to.x + Single(left.z * to.z)));
        double toUp = Single(up.z * to.z + Single(up.y * to.y + Single(up.x * to.x)));
        if (behind)
            distance = -distance;
        else
        {
            toAhead = -toAhead;
            toLeft = -toLeft;
            toUp = -toUp;
        }
        const double tiny = Real(kTiny), part = Between(Single(distance / (size > tiny ? size : tiny)), Real(kMinusOne), one);
        // Half of the angle that it takes, as far as it is wide enough
        Fractions(ctx, part);
        Call(ctx, base, arc_cosine_clamped);
        const double cut = ctx.f1.f64;
        Fractions(ctx, Real(disc + 20), distance);
        Call(ctx, base, game_atan2);
        const double wide = Single(ctx.f1.f64);
        Fractions(ctx, toLeft, toAhead);
        Call(ctx, base, game_atan2);
        const double angle = Single(ctx.f1.f64);
        const double half = behind ? cut : Single((wide > cut ? wide : cut) * Between(Single(one - std::fabs(part)), zero, one));
        // The two ends, kept within one turn
        double from = Single(angle - half), until = Single(half + angle);
        if (from < Real(kStart))
        {
            from = Single(from + turn);
            until = Single(until + turn);
        }
        else if (until > turn)
        {
            from = Single(from - turn);
            until = Single(until - turn);
        }
        StoreFloat(out, from);
        StoreFloat(out + 4, until);
        // How much is covered. Straight above or below, the angle means nothing, so less of it counts
        const double covers = behind ? Single(std::fabs(part) + one) : Single(one - std::fabs(part));
        StoreFloat(out + 12, Single(std::fabs(toUp) * Single(covers * Real(kHalf))));
        StoreFloat(out + 8, Single(one - std::fabs(toUp)));
        return true;
    };
    if (!WorkOut())
    {
        // Nothing or everything of the full circle
        StoreFloat(out, zero);
        StoreFloat(out + 4, turn);
        StoreFloat(out + 8, behind ? one : zero);
        StoreFloat(out + 12, zero);
    }
    return ctx.r3.u32;
})

// Takes over what a player's camera wants for the next tick. The camera moves smoothly; if it is fastened to something else now than
// before (such as a vehicle), everything that it remembers has to be counted from there.
//   In:  r3 which player
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82203438, observer_take_command, {
    // The camera's own data, from +4 on {.., +4 the wish, +8 the last one, .., +200 six times, .., +380 where, .., +444 what it is fastened
    // to (a matrix), .., +246 whether it is, +247}; the wish {bits, .., +80 the matrix, +132 a number for it, .., +148 a time for all,
    // .., +184 bits for each of the six, +192 their times}
    constexpr uint32_t kMatrixSize = 52, kWishSize = 236, kUnmoved = 0x8203AAC8, kValues = 6;
    constexpr uint32_t kIsNew = 1, kAtOnce = 8, kFastened = 0x100;
    const uint32_t observer = Observer(ctx, ctx.r3.u32) + 4;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t wish = Load32(observer + 4), matrix = frame.Address(0);
    // Repair numbers that can't be right
    Call(ctx, base, camera_observer_repair, wish);
    // Nobody asked for a new view: the camera goes on with what it was doing
    if ((Load32(Load32(observer + 4)) & kIsNew) == 0)
        return ctx.r3.u32;
    // How long each of the six values may take to get there: not shorter than what is left of the last wish, but at most 2 seconds
    const double most = Real(kTwo);
    for (uint32_t i = 0; i < kValues; ++i)
    {
        const uint32_t bits = Load8(wish + 184 + i), time = wish + 192 + i * 4, now = Load32(observer + 4);
        const double left = Real(observer + 200 + i * 4), limited = left > most ? most : left;
        if ((bits & 1) == 0)
        {
            const double forAll = Real(now + 148);
            StoreFloat(time, forAll < left && (Load32(now) & kAtOnce) == 0 ? limited : forAll);
        }
        else if ((bits & 2) == 0 && Real(time) < left)
            StoreFloat(time, limited);
    }
    const uint32_t was = Load8(observer + 246);
    if (was != 0 || (Load32(Load32(observer + 4)) & kFastened) != 0)
    {
        const uint32_t now = Load32(observer + 4), bits = Load32(now);
        if ((bits >> 8 & 1) != was || Load32(now + 132) != Load32(observer + 140))
        {
            // From the old one into the level, and from there into the new one
            if ((bits & kFastened) == 0)
                Call(ctx, base, memory_copy, matrix, kUnmoved, kMatrixSize);
            else
                Call(ctx, base, matrix4x3_inverse, now + 80, matrix);
            if (was != 0)
                Call(ctx, base, matrix4x3_multiply, matrix, observer + 444, matrix);
            // The place is moved and turned
            const double scale = Real(matrix), y = Single(Real(observer + 384) * scale), z = Single(Real(observer + 388) * scale);
            const double x = Single(Real(observer + 380) * scale);
            double moved[3];
            for (uint32_t i = 0; i < 3; ++i)
            {
                const uint32_t row = matrix + 4 + i * 4;
                moved[i] = Single(Single(x * Real(row) + Single(Real(row + 24) * z + Single(Real(row + 12) * y))) + Real(row + 36));
            }
            for (uint32_t i = 0; i < 3; ++i)
                StoreFloat(observer + 380 + i * 4, moved[i]);
            // Speeds and directions are only turned
            for (const uint32_t at : {420u, 432u, 496u, 536u, 548u, 588u, 912u, 952u})
                Call(ctx, base, matrix4x3_transform_vector, matrix, observer + at, observer + at);
        }
        const uint32_t fastened = Load32(Load32(observer + 4)) >> 8 & 1;
        // Note to what it is fastened from now on
        Store8(observer + 246, fastened);
        if (fastened != 0)
            Call(ctx, base, memory_copy, observer + 444, Load32(observer + 4) + 80, kMatrixSize);
    }
    // Remember it as the last one
    const uint32_t last = Load32(observer + 4);
    Store8(observer + 247, Load32(last) >> 9 & 1);
    Call(ctx, base, memory_copy, observer + 8, last, kWishSize);
    return ctx.r3.u32;
})

// Finds out who drives a vehicle and who shoots with it: looks at everybody who sits in it, first at those who sit in the seat
// itself, and then at those who are only on their way in.
//   In:  r3 the vehicle (or another unit) {.., +664 the driver, +668 the gunner}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82327BB0, unit_find_driver_and_gunner, {
    constexpr uint32_t kUnitTypes = 0x1003, kAway = 0x10, kSeatSize = 228;
    namespace actions = h3::native::actions;
    const uint32_t handle = ctx.r3.u32, unit = Data(ctx, handle), tag = TagData(Load32(unit)), before = Load32(unit + 664);
    GuestFrame frame(ctx, base, 128);
    const uint32_t driver = unit + 664, gunner = unit + 668;
    const auto IsUnit = [&](uint32_t which) {
        const uint32_t entry = ObjectEntry(ctx, which);
        return (ShiftBit(Load8(entry + 3)) & kUnitTypes) != 0 && (Load8(entry + 2) & kAway) == 0;
    };
    // Start with nobody
    Store32(driver, kNone);
    Store32(gunner, kNone);
    // A turret on a vehicle, without anybody of its own: the vehicle shoots with it
    if (const uint32_t parent = Load32(unit + 16);
        (Load32(tag + 248) >> 26 & 1) != 0 && parent != kNone && Load32(unit + 364) == kNone && IsUnit(parent))
        Store32(gunner, parent);
    const auto MayTakeGun = [&] { return Load32(gunner) == kNone || Load32(gunner) == Load32(driver); };
    const auto Look = [&](uint32_t child, uint32_t pass) {
        const uint32_t data = Data(ctx, child);
        const int32_t seat = Short(data + 582);
        if (seat == -1)
        {
            // It doesn't sit, but is fastened to it: some things can shoot like that
            if ((Load32(TagData(Load32(data)) + 248) >> 25 & 1) != 0 && MayTakeGun())
                Store32(gunner, child);
            return;
        }
        const uint32_t seats = Load32(tag + 676), its = seats + uint32_t(seat) * kSeatSize, bits = Load32(its);
        const bool onlyOnTheWay = (bits >> 11 & 1) != 0;  // from here one gets into another seat
        if (onlyOnTheWay && (bits >> 13 & 1) == 0)
            return;
        bool drives = (bits >> 2 & 1) != 0, shoots = (bits >> 3 & 1) != 0;
        if ((bits >> 18 & 1) != 0 && Load32(data + 380) != kNone)
            shoots = true;  // only a player shoots from there
        bool counts;
        if (pass == 0)
            counts = !onlyOnTheWay && !True(Call(ctx, base, unit_does_action, child, uint32_t(actions::kVehicleEjection)));
        else
            counts = onlyOnTheWay && True(Call(ctx, base, unit_does_action, child, uint32_t(actions::kVehicleBoard)));
        if (onlyOnTheWay)
            if (const int32_t next = Short(its + 66); next != -1)
            {
                const uint32_t nextBits = Load32(seats + uint32_t(next) * kSeatSize);
                drives = drives || (nextBits >> 2 & 1) != 0;
                shoots = shoots || (nextBits >> 3 & 1) != 0;
            }
        if (!counts)
            return;
        if (drives && (Load32(unit + 372) >> 1 & 1) == 0 && Load32(driver) == kNone)
        {
            Store32(driver, child);
            if (shoots && Load32(gunner) == kNone)
                Store32(gunner, child);
        }
        else if (shoots && MayTakeGun())
            Store32(gunner, child);
    };
    for (uint32_t pass = 0; pass < 2; ++pass)
        for (uint32_t child = Load32(unit + 12); child != kNone;)
        {
            const uint32_t entry = ObjectEntry(ctx, child), data = Load32(entry + 12);
            if ((Load8(entry + 2) & kAway) == 0 && (ShiftBit(uint32_t(Byte(data + 154))) & kUnitTypes) != 0)
            {
                Look(child, pass);
                Call(ctx, base, unit_find_driver_and_gunner, child);  // the same for those who sit in something that is fastened here
            }
            child = Load32(data + 8);
        }
    if (before != Load32(driver))
        Call(ctx, base, vehicle_update_actors_inside, handle);
    return ctx.r3.u32;
})

// Tells where an object is for the AI: a point, and in which part of the walkable ground, or on which moving thing that is.
//   In:  r3 the object; r4 where the ground goes, or 0; r5 where the point goes, or 0 {the point, +12 and +14 what it is counted from}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B19D8, object_get_ai_place, {
    constexpr uint32_t kUnitTypes = 0x1003, kUp = 0x8203AAE4;
    constexpr uint32_t kGiant = 12;  // a type of object
    const uint32_t handle = ctx.r3.u32, groundTo = ctx.r4.u32, pointTo = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t ground = frame.Address(0), second = frame.Address(4), first = frame.Address(8), point = frame.Address(16);
    // What everything hangs on: a rider is where the vehicle is
    uint32_t root = kNone;
    for (uint32_t next = handle; next != kNone; next = Load32(Data(ctx, next) + 16))
        root = next;
    Store32(ground, kNone);
    const uint32_t data = Data(ctx, root), type = uint32_t(Byte(data + 154));
    const auto NoteGround = [&] {
        if (groundTo != 0)
            Store32(groundTo, Load32(ground));
        return ctx.r3.u32;
    };
    // The point as it is, counted from nothing
    const auto NotePoint = [&] {
        Copy(pointTo, point, 12);
        Store16(pointTo + 12, kNone);
        Store16(pointTo + 14, kNone);
    };
    if ((ShiftBit(type) & kUnitTypes) != 0 && (Load32(data + 1024) & 1) != 0)
    {
        // It has a place that somebody has worked out already
        if (pointTo != 0)
        {
            Call(ctx, base, object_get_origin, root, point);
            NotePoint();
        }
        const uint32_t now = Data(ctx, root);
        Store32(ground, (Load32(now + 1024) & 1) != 0 ? Load32(now + 1028) : kNone);
        return NoteGround();
    }
    Store32(first, kNone);
    Store32(second, kNone);
    uint32_t object = root, kind = type, its = data;
    if (type == kGiant)
    {
        const uint32_t entry = ObjectEntry(ctx, handle);
        object = handle;
        kind = Load8(entry + 3);
        its = Load32(entry + 12);
    }
    // Each type of object has its own way to find the ground under it
    switch (kind)
    {
    case 0:
        Call(ctx, base, object_get_ground, object, 0u, 0u, ground, point, first, second);
        break;
    case 1:
        Call(ctx, base, object_get_ground_below, object, 0u, 0u, ground, point, first, second);
        break;
    case 12:
        if (groundTo != 0)
        {
            Call(ctx, base, unit_get_ground, object, 0u, 0u, ground, point, first, second);
            return NoteGround();
        }
        // On something that moves (such as an elevator), the point is counted from there
        if (pointTo != 0)
        {
            Call(ctx, base, object_get_origin, object, point);
            NotePoint();
        }
        return ctx.r3.u32;
    default:
    {
        // Anything else: look below its middle
        const uint32_t scratch = frame.Address(32);
        Copy(point, its + 32, 12);
        Store16(scratch + 32, kNone);
        Fractions(ctx, Real(kHalf));
        Store32(ground, Call(ctx, base, ground_find_along, point, kUp, pointTo, scratch));
        return NoteGround();
    }
    }
    if (pointTo != 0)
    {
        if (Load32(ground) == kNone)
            NotePoint();
        else
            Call(ctx, base, reference_frame_locate_point, point, Load32(first), Load32(second), pointTo);
    }
    return NoteGround();
})

// Draws one piece of the level's own surfaces (walls, ground), if one of the wanted views sees it.
//   In:  r3 which one in the order of drawing; r4 which kind of picture is drawn: 3 = the usual one, 5 = glowing things; r5 the views, one
//        bit each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82175C68, level_surface_draw, {
    constexpr uint32_t kSurfaces = 0x8281DCEC;  // {which views, +4 which part of the level, +6 which model, +8 which piece}
    constexpr uint32_t kFlowing = 0x726D666C;  // "rmfl"
    constexpr uint32_t kPictures = 0x82025088, kPictureCount = 49, kGlow = 5, kNoSurface = 255;
    const uint32_t views = ctx.r5.u32;
    uint32_t pass = ctx.r4.u32;
    const uint32_t surface = kSurfaces + Load16(kSortedParts + ctx.r3.u32 * 2) * 12;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Every way out ends here, also when nothing is drawn: the drawing state goes back to what it is normally
    const auto Finish = [&] {
        Store8(kShaderObjectIsKnown, 0);
        Call(ctx, base, render_globals_reset);
        return ctx.r3.u32;
    };
    // This view does not see the surface
    if ((Load32(surface) & views) == 0)
        return Finish();
    const uint32_t part = uint32_t(Byte(surface + 4)), cluster = Load16(surface + 4);
    const uint32_t level = TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12)), materials = Load32(level + 196);
    const uint32_t mirror = Call(ctx, base, cluster_get_cubemap_bitmap_index, cluster);
    const uint32_t model = Load32(kPartModels + part * 4), mesh = Load32(model + 8) + Load16(surface + 6) * 76;
    const uint32_t piece = Load32(mesh + 4) + Load16(surface + 8) * 16;
    // This piece is never drawn
    if ((Load8(piece + 13) & 8) != 0)
        return Finish();
    const auto Material = [&] { return materials + uint32_t(Short(piece)) * 36; };
    // Glass that can break has a state of its own
    uint32_t broken = 0;
    if (const uint32_t which = Load8(Material() + 32); which != kNoSurface)
        if (const uint32_t states = Call(ctx, base, breakable_surface_set_get, part, kNone); states != 0 && states + which * 56 != 0)
            broken = states + which * 56 + 8;
    // Without a picture of its light, or with flowing water: draw it as if it glowed by itself
    if (pass == 3 && (Load32(kPartLights + part * 4) == 0 || Load32(Material()) == kFlowing))
    {
        pass = kGlow;
        Call(ctx, base, menu_character_set_light);
    }
    // Note for the shaders what is drawn now
    const uint32_t number = Load16(surface + 8);
    Store8(kShaderObjectIsKnown, 1);
    Store32(kShaderPieceNow, part);
    Store32(0x82737704, kNone);
    for (const uint32_t at : {kShaderRoomNow, 0x827BBAA8u, 0x827BBAACu})
        Store16(at, Load16(surface + 4));
    Store32(kReflectionPictures, mirror);
    Store32(0x8273A154, mirror);
    StoreFloat(kShaderFade, Real(kOne));
    Store32(kShaderFade + 4, 0);
    Store32(kShaderObjectNow, (Load8(surface + 5) * 16 + part) * 16 + number * 255);
    if (part != kNone && Load8(kShaderRoomNow) != 255 && part != Load32(kShaderPieceLast))
    {
        // Another part of the level has other pictures for its light
        for (uint32_t i = 0; i < kPictureCount; ++i)
            if (Load32(kPictures + i * 20) == 2)
                Call(ctx, base, shader_set_known_value, i);
        Store32(kShaderPieceLast, part);
    }
    // A number that says what this is, of 64 bits: piece, model, and which part of the level
    const int64_t what = int64_t(Short(surface + 8)) * 0x10000 + Short(surface + 6);
    const uint64_t key = (uint64_t(what) << 32) + uint64_t(int64_t(int32_t(model)));
    Call(ctx, base, part_draw_if_visible, Whole{key}, model, mesh, piece, pass, broken, materials);
    if (const uint32_t which = Load8(Material() + 32); which != kNoSurface)
        Call(ctx, base, wall_sparks_draw, part, kNone, which);  // the pieces that have fallen out
    return Finish();
})

// Begins the effects of a contact (an impact): an object touches, scrapes along or hits something, which makes sounds, dust and sparks.
// Takes a free entry and fills it in.
//   In:  r3 the description {.., +1 what kind, +4 the object, +8 and +20 for its points, +12 where on it, +16 the other object, or -1, +24,
//        +28 and +40 two directions, +52 for how long, or -1, +56, +60}
//   Out: r3 = its handle
// (name unconfirmed)
H3_REPLACE_INT(822481A0, impact_begin, {
    constexpr uint32_t kImpactSize = 180, kUp = 0x8203AAE4;
    constexpr uint32_t kOtherIsFaster = 2;
    const uint32_t from = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t handle = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kImpacts));
    const uint32_t entry = TlsElement(ctx, tls::kImpacts, handle, kImpactSize);
    const double zero = Real(kZero);
    const auto Bytes = [&](std::initializer_list<uint32_t> places, uint32_t value) {
        for (const uint32_t at : places)
            Store8(entry + at, value);
    };
    const auto Zeros = [&](std::initializer_list<uint32_t> places) {
        for (const uint32_t at : places)
            StoreFloat(entry + at, zero);
    };
    // How large it sounds: like the smaller one of the two objects (their tags say how large they sound)
    const auto Size = [&](uint32_t object) { return uint32_t(Load8(TagData(Load32(Data(ctx, object))) + 26)); };
    const uint32_t other = Load32(from + 16), own = Size(Load32(from + 4));
    Store8(entry + 15, other != kNone ? std::min(own, Size(other)) : own);
    Store8(entry + 2, 0);
    // What kind, and how hard the two hit each other
    Store32(entry + 4, Load8(from + 1));
    Call(ctx, base, place_get_nearest_camera_distance, from + 28);
    StoreFloat(entry + 8, ctx.f1.f64);
    Store16(entry + 12, 0);
    // Nothing plays yet: no sound, no effect, and none of the numbers for them
    Bytes({14, 19, 24, 25}, 0);
    Store8(entry + 16, 1);
    Bytes({36, 38, 40}, 127);
    Bytes({37, 39}, kNone);
    // The two objects, and where on them
    Store32(entry + 44, Load32(from + 4));
    Store32(entry + 48, Load32(from + 16));
    Store8(entry + 17, Load32(from + 52));
    Store8(entry + 18, Load8(from + 56));
    Store16(entry + 52, Load16(from + 12));
    Store16(entry + 54, Load16(from + 24));
    Zeros({28, 32});
    for (uint32_t at = 56; at <= 80; at += 4)
        Store32(entry + at, kNone);
    Store32(entry + 20, 0);
    // The direction away from the surface, and the speed
    Copy(entry + 112, from + 40, 12);
    Call(ctx, base, vector3d_normalize_with_fallback, entry + 112, kUp);
    Copy(entry + 124, from + 28, 12);
    Zeros({92, 96, 160, 172});
    Store8(entry + 3, kNone);
    Bytes({164, 165}, 0);
    Store16(entry + 176, Load16(from + 60));
    Store16(entry + 178, Load16(from + 62));
    Store32(entry + 168, kNone);
    // Which of the two moves faster?
    bool faster = false;
    if (const uint32_t second = Load32(from + 16); second != kNone)
    {
        const auto Speed = [&](uint32_t object) {
            const Vector v = ReadVector(Data(ctx, object) + 120);
            return Single(v.z * v.z + Single(v.x * v.x + Single(v.y * v.y)));
        };
        faster = Speed(second) > Speed(Load32(from + 4));
    }
    const uint32_t bits = Load8(entry + 2);
    Store8(entry + 2, faster ? bits | kOtherIsFaster : bits & ~kOtherIsFaster);
    // Without a time, it goes on for as long as the two touch: start it now
    if (Load32(from + 52) != kNone)
        return handle;
    Store16(entry + 12, Load16(entry + 12) + 1);
    Call(ctx, base, constraint_update_points, entry, 0u, Load32(from + 8), Load32(from + 20));
    Call(ctx, base, impact_lose_contact, entry, handle, 1u);
    return handle;
})

// Keeps the light on an object as it is now for a cut scene, and changes it as the scene wants: each color of it is multiplied, and gets
// something for the time that has passed. Then finds the direction from which most of it comes.
//   In:  r3 for whom the light is kept; r4 the light {.., +532 where it is kept}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8257F068, cinematic_light_keep, {
    constexpr uint32_t kEntrySize = 708, kLightSize = 536;
    constexpr uint32_t kValues = 9;  // light from all sides, as nine numbers for each color (spherical harmonics)
    const uint32_t light = ctx.r4.u32, kept = TlsSlot(ctx, tls::kCinematicLights);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // An entry of the table for this scene, if one is free
    const uint32_t which = Call(ctx, base, object_light_find_or_add, kept, ctx.r3.u32, 0u);
    if (which == kNone)
        return which;
    Store32(light + 532, which);
    const uint32_t entry = kept + which * kEntrySize + 136, own = entry + 4;
    // Copy the light there
    Call(ctx, base, memory_copy, own, light, kLightSize);
    // Then change the nine numbers of each color
    const double factor = Real(entry + 540), time = Real(TlsSlot(ctx, tls::kScriptedExposure) + 4);
    const uint32_t colors = entry + 28, changes = entry + 544;
    for (uint32_t color = 0; color < 3; ++color)
        for (uint32_t i = 0; i < kValues; ++i)
        {
            const uint32_t value = colors + color * 144 + i * 4;
            StoreFloat(value, Single(Real(changes + (color * kValues + i) * 4) * time + Single(Real(value) * factor)));
        }
    const uint32_t direction = entry + 484;
    // Where does most of it come from now?
    Call(ctx, base, light_find_main_direction, colors, colors + 144, colors + 288, direction, entry + 496, entry + 508);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(own + i, -Real(direction + i));
    return ctx.r3.u32;
})

// Chooses the picture for the depth: it holds how far away each point is, so that near things hide what is behind them.
//   In:  r3 the chip's state {.., +12432 four pictures for colors, +12448 the one for the depth}; r4 the depth picture {.., +28
//        and +32 two words for the chip}, or 0 for none
//   Out: r3 is a leftover, which nobody uses
// (name after what it does)
H3_REPLACE_INT(82168710, device_set_depth_surface, {
    constexpr uint64_t kChanged = 0x100, kChangedDepth = uint64_t(1) << 55 | 0x20000, kChangedParts = 0x20800;
    const uint32_t device = ctx.r3.u32, depth = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const auto NoteChange = [&](uint64_t bits) { Store64(device + 16, Load64(device + 16) | bits); };
    // Are the four pictures and the depth the same as in the step before?
    const auto AreSame = [&] {
        const uint32_t bits = Load8(device + 10940);
        if ((bits & 0x10) != 0)
            return true;
        if ((bits & 0x20) == 0)
            return false;
        for (uint32_t i = 0; i < 20; i += 4)
            if (const uint32_t now = Load32(device + 12432 + i); Load32(device + 12720 + i) != now && now != 0)
                return false;
        return true;
    };
    // Remember it, with the words that the chip needs for it: where it is in its memory, and how it is stored
    Store32(device + 12448, depth);
    if (depth == 0)
    {
        Store32(device + 10560, Load32(device + 10560) & ~0xFu);
        Store8(device + 10942, Load8(device + 10942) & ~0x20u);
        NoteChange(kChanged);
    }
    else
    {
        // Without a picture for colors, the depth alone says how large the area to draw is
        if (Load32(device + 12432) == 0)
            Call(ctx, base, device_set_view_area, device, depth);
        Store32(device + 10376, Load32(depth + 28));
        const uint32_t settings = Load32(depth + 32);
        Store32(device + 10560, settings);
        const uint32_t with = Load8(device + 10943);
        Store8(device + 10942, (Load8(device + 10942) & ~0x20u) | (settings & 1) << 5);
        if ((with & 0x20) != 0 && AreSame())
            Store32(device + 10368, (Load32(device + 10368) & 0x3FFFF) | Load32(device + 13164) << 18);
        NoteChange(kChanged | kChangedDepth);
    }
    // Bit 0: this step and the next one can be drawn in one go. (device_set_render_target does the same)
    const uint32_t bits = Load8(device + 10940);
    const bool stays = Load32(device + 12708) == 0 && (bits & 0x0C) == 0 && Load8(device + 12179) == 0 && AreSame();
    Store8(device + 10940, (bits & 0xFE) | (stays ? 1 : 0));
    // Is depth compared, and is it written? Both are off when there is none
    const uint32_t first = depth != 0 ? Load32(device + 11868) & 1 : 0, second = depth != 0 ? Load32(device + 11872) & 1 : 0;
    Store32(device + 10548, (Load32(device + 10548) & ~3u) | first << 1 | second);
    NoteChange(kChangedParts);
    return ctx.r3.u32;
})

// Gives the shaders the numbers with which they draw the air of a level: how the sun shines through it, and how things that are far away
// fade into it.
//   In:  r3 the air's settings {whether there is any, +4 the light of the sun, three colors, +16 where it comes from, +28, +32, +36 how
//        much large drops scatter, +48 the same for small ones, .., +84 how much of it goes straight on, ..}, or 0; r5 whether they are for
//        the shader that places the corners, not for the one that colors the points
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216CA48, shader_set_atmosphere, {
    constexpr uint32_t kUp = 0x8203AB18, kNearNothing = 0x8202490C, kLeast = 0x82022DBC, kScale = 0x82000A20;
    constexpr uint32_t kFirstRow = 233, kRowCount = 6;
    const uint32_t air = ctx.r3.u32;
    const bool forCorners = (ctx.r5.u32 & 0xFF) != 0;
    // No air at all: then the shaders get numbers that change nothing
    if (air == 0 || Load8(TlsSlot(ctx, tls::kRasterizerGameStates) + 1) == 0 || Load8(air) == 0)
    {
        Call(ctx, base, shader_constants_reset_fog);
        return ctx.r3.u32;
    }
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t sun = frame.Address(0), rows = frame.Address(16), last = frame.Address(112);
    // Where the sun is, turned so that the shader can use it
    Copy(sun, air + 16, 12);
    Call(ctx, base, vector3d_normalize_with_fallback, sun, kUp);
    // Short names for what comes now: a number of the rows, and how much large and small drops scatter of each color
    const auto Put = [&](uint32_t at, double value) { StoreFloat(rows + at, value); };
    const auto Large = [&](uint32_t i) { return Real(air + 36 + i * 4); };
    const auto Small = [&](uint32_t i) { return Real(air + 48 + i * 4); };
    const double one = Real(kOne), straight = Real(air + 84), rest = Single(ppc::Fnmsub(straight, straight, one));
    // Six rows of four numbers, in the order in which the shader wants them
    Copy(rows, sun, 12);
    Put(12, Real(air + 28));
    // The sun's light, divided by all that scatters it. Without that, there is nothing to see
    const double least = Real(kNearNothing);
    double both[3];
    bool scatters = true;
    for (uint32_t i = 0; i < 3; ++i)
    {
        both[i] = Single(Large(i) + Small(i));
        scatters = scatters && both[i] > least;
    }
    for (uint32_t i = 0; i < 3; ++i)
        Put(16 + i * 4, scatters ? Single(Real(air + 4 + i * 4) / both[i]) : Real(kZero));
    // (not less than a small number, because the shader divides by it)
    Put(28, Real(air + 32) < Real(kLeast) ? Real(kLeast) : Real(air + 32));
    const double scale = Real(kScale);
    for (uint32_t i = 0; i < 3; ++i)
    {
        Put(32 + i * 4, Single(Large(i) * scale));
        Put(48 + i * 4, Single(Small(i) * scale));
    }
    // The other numbers are kept in a form that saves the shader some work
    Put(44, Single(straight + one));
    Put(60, Real(air + 88));
    for (uint32_t i = 0; i < 3; ++i)
    {
        Put(64 + i * 4, Real(air + 60 + i * 4));
        Put(80 + i * 4, Single(Real(air + 72 + i * 4) * rest));
    }
    Put(76, Real(air + 92));
    Put(92, Real(air + 96));
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(last + i, Single(straight * Real(kTwo)));
    // Two kinds of shaders, two places for their numbers
    if (forCorners)
    {
        Call(ctx, base, device_set_constants, Load32(kDevice), kFirstRow, rows, kRowCount, 48u);
        StoreShaderRow(2160, last, 0, 60);
    }
    else
    {
        Call(ctx, base, device_set_pixel_constants, Load32(kDevice), kFirstRow, rows, kRowCount, 48u);
        StoreShaderRow(9840, last, 8, 4);
    }
    return ctx.r3.u32;
})

// Moves all places of one particle system (such as the smoke behind a rocket) to where the thing is now that makes the particles, and lets
// new particles come. An effect can be in several places at once; each has an entry of its own. Those that aren't needed any more are
// given back.
//   In:  r3 the effect; r4 the particle system {.., +10 and +16 which part of the tag, +12 the tag, .., +64 its first place, .., +86 how
//        many particles}; r5 the place (a matrix), or 0 if the effect knows it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822369A0, particle_system_update_places, {
    constexpr uint32_t kPieceSize = 96, kMatrixSize = 52;
    constexpr uint32_t kStepSize = 56;
    constexpr uint32_t kOfPlace = 0x10800;                    // those that come from the place
    const uint32_t effect = ctx.r3.u32, system = ctx.r4.u32, matrixGiven = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    // Where the numbers of the particles come from {.., +108 bits, +112 which are known, .., +124 the place}
    const uint32_t inputs = frame.Address(0), matrix = frame.Address(144);
    const double zero = Real(kZero);
    for (uint32_t at = 116; at <= 128; at += 4)
        Store32(inputs + at, 0);
    StoreFloat(inputs + 80, zero);
    Store32(inputs + 108, Load32(kEffectSources));
    Store32(inputs + 112, 0x100000);
    const uint32_t group = Load32(TagData(Load32(system + 12)) + 48) + Load8(system + 16) * 68;
    const uint32_t definition = Load32(group + 60) + Load16(system + 10) * 92;
    const uint32_t onlyFirst = Load16(definition + 24) != 0 ? 1 : 0, which = Load16(definition + 30);
    Call(ctx, base, effect_parameters_set_real_source, inputs, system);
    const uint32_t list = Load32(definition + 20);
    if (list == kNone)
        return ctx.r3.u32;
    const auto MakeParticles = [&](uint32_t piece) {
        Fractions(ctx, zero);
        const uint32_t count = Call(ctx, base, particle_place_update, piece, 0u, inputs);
        Store16(system + 86, Load16(system + 86) + count);
    };
    // Go through the effect's places and the system's entries side by side
    uint32_t piece = Load32(system + 64), last = kNone;
    uint32_t place = Call(ctx, base, effect_location_next, effect, Load32(effect + (list + 23) * 4), which);
    while (place != kNone)
    {
        const uint32_t entry = TlsElement(ctx, tls::kEffectLocations, place, 64);
        if (piece == kNone)
            piece = Call(ctx, base, particle_system_add_place, system);  // a new one
        if (piece != kNone)
        {
            const uint32_t data = TlsElement(ctx, tls::kParticleLocations, piece, kPieceSize);
            // First the steps in between, so that something fast leaves an even curve instead of clouds with gaps
            for (int32_t i = int32_t(Load32(entry + 4)); i != -1;)
            {
                const uint32_t step = kEffectSteps + uint32_t(i) * kStepSize;
                if ((Load16(step + 2) & 1) != 0)
                {
                    Store32(data + 4, Load32(data + 4) & ~0x10u);
                    Call(ctx, base, memory_copy, data + 24, step + 4, kMatrixSize);
                    if (data != Load32(inputs + 124))
                    {
                        const uint32_t known = Load32(inputs + 112) & ~kOfPlace, missing = Load32(inputs + 108) & ~known & kOfPlace;
                        Store32(inputs + 124, data);
                        Store32(inputs + 112, known);
                        if (missing != 0)
                        {
                            Call(ctx, base, effect_parameters_refresh, inputs, missing);
                            Store32(inputs + 112, Load32(inputs + 112) | missing);
                        }
                    }
                    MakeParticles(data);
                }
                i = Short(step);
            }
            // Then where it is now
            const uint32_t now =
                matrixGiven != 0 ? matrixGiven : Call(ctx, base, effect_location_get_matrix, effect, entry, matrix, onlyFirst);
            Call(ctx, base, memory_copy, data + 24, now, kMatrixSize);
            const uint32_t object = Load16(entry + 2), bits = Load32(data + 4);
            const uint32_t newBits = object != 0xFFFF && (object & 0x8000) != 0 ? bits | 1 : bits & ~1u;
            Store32(data + 4, newBits);
            if ((newBits >> 4 & 1) == 0)
            {
                Call(ctx, base, effect_parameters_set_byte_source, inputs, data);
                MakeParticles(data);
            }
            last = piece;
            piece = Load32(data + 16);
        }
        place = Call(ctx, base, effect_location_next, effect, Load32(entry + 8), which);
    }
    if (piece != kNone)
        Call(ctx, base, particle_list_cut, system, last);  // the places are fewer than before: give back the rest
    return ctx.r3.u32;
})

// An AI character carries out one step of an order of the map's script: "go there and look at this". Tells how far it is.
//   In:  r3 the character; r4 its body; r5 the step {what kind, ..}; r6 its state {.., +6 bits: 1 = it has arrived, +8 where it began};
//        r7 the order
//   Out: r3 = 0 done, 1 it can't, 2 still on it
// (name unconfirmed)
H3_REPLACE_INT(825656D8, actor_order_step_go, {
    constexpr uint32_t kOrderSize = 392, kEnough = 0x82058C24;
    constexpr uint32_t kDone = 0, kCannot = 1, kGoesOn = 2;
    const uint32_t handle = ctx.r3.u32, body = ctx.r4.u32, step = ctx.r5.u32, state = ctx.r6.u32, order = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t data = TlsElement(ctx, tls::kCommandScripts, order, kOrderSize), actor = Actor(ctx, handle);
    const uint32_t failed = frame.Address(0), place = frame.Address(8);
    if (Load32(actor + 24) != kNone)
    {
        // It belongs to a whole flock of small ones: they are there if they are near enough
        if (Load8(step) != 1)
            return kCannot;
        Call(ctx, base, object_get_origin, body, place);
        Call(ctx, base, ai_point_distance_squared_to_position, state + 8, place);
        return ctx.f1.f64 < Real(kOne) ? kDone : kGoesOn;
    }
    // On the way there, as long as it can move
    uint32_t result = kGoesOn;
    if ((Load16(state + 6) & 1) == 0 && Load8(actor + 60) != 0)
    {
        Store8(failed, 0);
        if (True(Call(ctx, base, actor_go_to_script_point, handle, step, order, failed)))
            Store16(state + 6, Load16(state + 6) | 1);
        else if (Load8(data + 330) == 0 && Load8(failed) == 0)
            result = kCannot;
    }
    if ((Load16(state + 6) & 1) == 0)
        return result;
    // It has arrived. Does it stand still, and look where it should?
    const uint32_t now = Actor(ctx, handle);
    const int32_t moves = Short(now + 1828);
    bool stands = moves == 2 || (moves == 3 && Load8(data + 330) == 0);
    if (stands && (Load16(actor + 1726) >> 1 & 1) != 0 && Load16(actor + 908) == 0)
    {
        Copy(place, actor + 1768, 8);
        Call(ctx, base, vector2d_normalize, place);
        if (ctx.f1.f64 > Real(kZero))
        {
            const double same = Single(Real(actor + 944) * Real(place + 4) + Single(Real(actor + 940) * Real(place)));
            if (same < Real(kEnough))
            {
                // Not yet: turn the head and the weapon there
                Store16(actor + 1536, 2);
                Store32(actor + 1540, 5);
                Copy(actor + 1544, actor + 1768, 12);
                LookAtVector(actor, wishes::kAimsAndTurns, wishes::kDirection, actor + 1768);
                Store8(actor + 1567, 1);
                stands = false;
            }
        }
    }
    if (stands)
    {
        Call(ctx, base, actor_stay_here, handle);
        return kDone;
    }
    const uint32_t again = Actor(ctx, handle);
    const int32_t movesNow = Short(again + 1828);
    if (movesNow == 2 || movesNow == 3 || (Load8(again + 1836) != 0 && movesNow == 1))
        return result;
    Store16(state + 6, Load16(state + 6) & ~1u);  // it was pushed away: go there again
    return result;
})

// Lets new particles come at one place of a particle system, or lets the old ones go when nothing makes them any more. Also keeps the ball
// up to date in which all particles of the place are.
//   In:  r3 the place {.., +4 bits, +8 its first emitter, .., +20 its particle system, .., +64 where it is, +76 how strong, +80 the ball's
//        middle, +92 its size}; f1 the time that has passed; r5 where the numbers come from
//   Out: r3 = how many particles there are more than before
// (name unconfirmed)
H3_REPLACE_INT(821434A0, particle_place_update, {
    constexpr uint32_t kSystemSize = 88, kEmitterSize = 144;
    constexpr uint32_t kHasBall = 2, kWasUpdated = 16;
    const uint32_t place = ctx.r3.u32, inputs = ctx.r5.u32;
    const double time = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t system = TlsElement(ctx, tls::kParticleSystems, Load32(place + 20), kSystemSize), bits = Load32(place + 4);
    // Down through the effect's tag to the part about these particles
    const uint32_t group = Load32(TagData(Load32(system + 12)) + 48) + Load8(system + 16) * 68;
    const uint32_t definition = Load32(group + 60) + Load16(system + 10) * 92;
    const bool counts = (bits >> 2 & 1) != 0 || (bits >> 3 & 1) == 0;
    const double strong = Real(place + 76), zero = Real(kZero);
    // Do new ones come, or do the old ones go? The tag says what happens while nobody sees it
    const bool grows = strong > zero && (counts || (Load16(definition + 34) >> 1 & 1) != 0);
    const bool shrinks = strong == zero || !(counts || (Load16(definition + 34) & 1) != 0);
    uint32_t more = 0;
    // Each emitter makes its own
    for (uint32_t emitter = Load32(place + 8); emitter != kNone;)
    {
        const uint32_t data = TlsElement(ctx, tls::kParticleEmitters, emitter, kEmitterSize);
        if (grows)
        {
            Fractions(ctx, time);
            more += Call(ctx, base, particle_emitter_make_particles, data, 0u, inputs);
        }
        else if (shrinks)
            more -= Call(ctx, base, particle_list_delete, data);
        emitter = Load32(data + 12);
    }
    const uint32_t bitsNow = Load32(place + 4) | kWasUpdated;
    Store32(place + 4, bitsNow);
    if (!grows)
        return more;
    if ((bitsNow & kHasBall) == 0)
    {
        // The first time: the ball is only this one point
        Store32(place + 4, bitsNow | kHasBall);
        Copy(place + 80, place + 64, 12);
        return more;
    }
    if (Load16(definition + 24) == 1)
        return more;
    const Vector here = ReadVector(place + 64), middle = ReadVector(place + 80);
    const double x = Single(middle.x - here.x), y = Single(middle.y - here.y), z = Single(middle.z - here.z), size = Real(place + 92);
    if (!(Single(y * y + Single(z * z + Single(x * x))) > Single(size * size)))
        return more;  // it is inside
    // Move the middle half of the way that is missing, and make the ball larger by as much: then both ends are just inside
    const uint32_t way = frame.Address(0);
    WriteVector(way, {Single(here.x - middle.x), Single(here.y - middle.y), Single(here.z - middle.z)});
    Call(ctx, base, vector3d_normalize, way);
    const double half = Single(Single(ctx.f1.f64 - size) * Real(kHalf));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(place + 80 + i, Single(Real(way + i) * half + Real(place + 80 + i)));
    StoreFloat(place + 92, Single(Real(place + 92) + half));
    return more;
})

// Chooses the animation with which a body changes from one way of moving to another. There is one for each moment of a step (left foot
// down, right foot up, ..); takes the one whose moment is the nearest.
//   In:  r3 where the animation goes; r4 the body's animation {which tag, .., +8 which animation, .., +24 where in it, .., +124 the tag,
//        +136, +140}; r5 to r8 what is searched; r9 where it goes how many frames it takes until then
//   Out: r3 = as it came
// (name unconfirmed)
H3_REPLACE_INT(821206A0, animation_choose_transition, {
    constexpr uint32_t kFirstMoment = 5, kMoments = 4;  // their numbers among the events of an animation
    const uint32_t out = ctx.r3.u32, animation = ctx.r4.u32, first = ctx.r5.u32, state = ctx.r6.u32, third = ctx.r7.u32;
    const uint32_t fourth = ctx.r8.u32, framesTo = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t found = frame.Address(52), usual = frame.Address(56);
    const auto Find = [&](uint32_t to, uint32_t moment) {
        Store32(frame.Address(4), third);
        Store32(frame.Address(12), fourth);
        Store8(frame.Address(39), moment);
        Store8(frame.Address(31), kNone);
        Store8(frame.Address(23), kNone);
        Call(ctx, base, animation_graph_find_transition, to, TagData(Load32(animation + 124)), first, Load32(animation + 136),
            Load32(animation + 140), state);
    };
    const auto IsAny = [](uint32_t which) { return int16_t(which) >= 0; };
    // Nothing found yet
    Store16(out, kNone);
    Store16(out + 2, kNone);
    Store32(framesTo, 0);
    Find(usual, 0);  // the one that fits every moment
    uint32_t playing = 0;
    // The animation that plays now, to see where in its step it is
    if (Load16(animation + 10) < 0x8000)
        playing = Call(ctx, base, animation_graph_get_animation, TagData(Load32(animation)), Load32(animation + 8));
    const uint32_t usualOne = Load32(usual);
    uint32_t best = usualOne, wait = 0;
    if (playing != 0)
    {
        const int32_t now = ppc::Fctiwz(Real(animation + 24));
        Store32(found, uint32_t(now));
        int32_t nearest = Short(playing + 16);
        for (uint32_t moment = 1; moment <= kMoments; ++moment)
        {
            Find(found, moment);
            if (!IsAny(Load32(found)))
                continue;
            // All events of the animation that plays {what, +2 at which frame}. They come in the order of time
            const auto NextEvent = [&](int32_t after) -> int32_t {
                const int32_t count = int32_t(Load32(playing + 44));
                for (int32_t i = 0; i < count; ++i)
                {
                    const uint32_t event = Load32(playing + 48) + uint32_t(i) * 4;
                    if (Short(event) == int32_t(kFirstMoment + moment - 1) && Short(event + 2) > after)
                        return Short(event + 2);
                }
                return -1;
            };
            for (int32_t at = NextEvent(-1); at != -1; at = NextEvent(at))
            {
                // One that is over already counts as much farther away
                const uint32_t ahead = uint32_t(at - now);
                const bool over = int32_t(ahead) < 0;
                const uint32_t cube = ahead * ahead * ahead;
                const int32_t distance = int32_t(over ? (int32_t(cube) < 0 ? 0u - cube : cube) : ahead);
                if (IsAny(best) && distance >= nearest)
                    continue;
                best = Load32(found);
                nearest = distance;
                wait = over ? 0 : ahead;
            }
        }
    }
    // Give the answer: the usual one at once, or the best one when its moment comes
    if (IsAny(usualOne) && !IsAny(best))
    {
        Store32(out, usualOne);
        Store32(framesTo, 0);
    }
    else if (IsAny(best))
    {
        Store32(out, best);
        Store32(framesTo, wait);
    }
    return out;
})

// Gives an object an entry for what is only needed to draw it (which parts are seen, which light it has). If all are in use, the one that
// wasn't drawn for the longest time has to give up its entry.
//   In:  r3 the object
//   Out: r3 = the entry's handle, or -1
// (name unconfirmed)
H3_REPLACE_INT(82149720, object_get_render_state, {
    constexpr uint32_t kStateSize = 1228;
    constexpr uint32_t kIfNegative = 0x82058B30, kLongEnough = 1000, kFunctions = 0x820DE710;
    const uint32_t handle = ctx.r3.u32;
    if (TlsSlot(ctx, tls::kObjectRenderStates) == 0)
        return kNone;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t place = TlsSlot(ctx, tls::kObjectRenderData) + (handle & 0xFFFF) * 4;
    const auto State = [&](uint32_t which) { return TlsElement(ctx, tls::kObjectRenderStates, which, kStateSize); };
    if (const uint32_t own = Load32(place); own != kNone && Load32(State(own) + 8) == handle)
        return own;  // it has one
    uint32_t state = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kObjectRenderStates));
    // All are in use
    if (state == kNone)
    {
        // Begin somewhere, and look for one that is old
        const uint32_t table = TlsSlot(ctx, tls::kObjectRenderStates);
        // Threads other than the main one get a random seed of their own while a film is tested. With the shared seed, the
        // order in which the threads happen to run would decide which number each of them gets
        const double unit = NextRandomUnit(h3::hooks::LocalRandomSeedAddress());
        const uint32_t start = ToWhole(Single(unit * Float(int32_t(Load32(table + 32) - 32))));
        const uint32_t frameNow = Load32(kPictureNumber);
        int32_t oldest = INT32_MIN;
        for (uint32_t next = Call(ctx, base, data_next_handle, table, start); next != kNone;
             next = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kObjectRenderStates), next))
        {
            const double age = double(int32_t(frameNow - Load32(State(next) + 16)));
            const int32_t limited = ppc::Fctiwz(ppc::Fsel(age, age, std::bit_cast<double>(Load64(kIfNegative))));
            if (limited <= oldest)
                continue;
            oldest = limited;
            state = next;
            if (limited > int32_t(kLongEnough))
                break;
        }
        if (state == kNone)
            return kNone;
        if (const uint32_t owner = Load32(State(state) + 8); owner != kNone)
            Call(ctx, base, object_forget_note, owner);
    }
    // Fill it in as new
    const uint32_t data = State(state);
    Store32(data + 8, handle);
    Store32(data + 12, kNone);
    Store32(data + 16, kNone);
    Store8(data + 2, 0);
    Store8(data + 3, 0);
    Call(ctx, base, object_light_state_reset, data + 568);
    Store32(data + 568, handle);
    Store32(data + 572, kFunctions);
    StoreFloat(data + 560, Real(kOne));
    for (uint32_t at = 548; at <= 558; at += 2)
        Store16(data + at, kNone);
    Store8(data + 1160, kNone);
    // Which parts of the model it has now, four times
    const uint32_t object = Data(ctx, handle), from = object + uint32_t(Short(object + 320));
    int32_t bytes = Short(object + 318);
    if ((Load32(object + 4) >> 11 & 1) != 0)
        bytes -= 16;
    const int32_t parts = bytes / 10;
    for (uint32_t i = 0; i < 4; ++i)
        Call(ctx, base, memory_copy, data + 1161 + i * 16, from + uint32_t(parts) * 8, uint32_t(parts));
    Store32(place, state);
    Call(ctx, base, object_note_colors, handle, 1u);
    return state;
})

// Tells the graphics chip in which part of the picture it may draw. If the picture is drawn in several pieces, it needs that for each of
// them.
//   In:  r3 the chip's state; r4 left, r5 top, r6 right, r7 bottom
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214C5C8, device_set_draw_area, {
    constexpr uint32_t kSetArea = 0x00022080;                      // the chip's commands
    constexpr uint32_t kSetPieces = 0xC0006000, kSetVisible = 0xC0006100, kSetForPiece = 0xC0032D01, kSetForAll = 0xC0022D01;
    const uint32_t device = ctx.r3.u32;
    const int32_t left = ctx.r4.s32, top = ctx.r5.s32, right = ctx.r6.s32, bottom = ctx.r7.s32;
    GuestFrame frame(ctx, base, 112);
    uint32_t place = CommandPlace(ctx, base, device);
    const auto Send = [&](std::initializer_list<uint32_t> words) {
        for (const uint32_t word : words)
            Store32(place += 4, word);
    };
    // Two numbers in one word
    const auto Corner = [](int32_t x, int32_t y) { return (uint32_t(y) << 16 & 0x3FFF0000) | (uint32_t(x) & 0x3FFF); };
    // Is the picture drawn in pieces? Either surely (16), or if what is drawn into hasn't changed (32)
    const uint32_t bits = Load8(device + 10940);
    const auto InPieces = [&] {
        if ((bits & 0x10) != 0)
            return true;
        if ((bits & 0x20) == 0)
            return false;
        for (uint32_t i = 0; i < 20; i += 4)
            if (const uint32_t now = Load32(device + 12432 + i); Load32(device + 12720 + i) != now && now != 0)
                return false;
        return true;
    };
    // In one piece: a single command
    if (InPieces())
    {
        Send({kSetVisible, 0});
        for (uint32_t i = 0; i < Load32(device + 12740); ++i)
        {
            // Only what is in this piece, and counted from its corner
            const uint32_t piece = device + 12744 + i * 16, offset = device + 12984 + i * 8;
            int32_t x0 = std::max(left, int32_t(Load32(piece))), y0 = std::max(top, int32_t(Load32(piece + 4)));
            int32_t x1 = std::min(right, int32_t(Load32(piece + 8))), y1 = std::min(bottom, int32_t(Load32(piece + 12)));
            if (x0 >= x1 || y0 >= y1)
                x0 = y0 = x1 = y1 = 0;
            const uint32_t back = ((0u - Load32(offset + 4)) << 16 & 0x7FFF0000) | ((0u - Load32(offset)) & 0x7FFF);
            Send({kSetPieces, i * 2 > 31 ? 0 : 3u << i * 2, kSetForPiece, 0x00040080, back, Corner(x0, y0), Corner(x1, y1)});
            // (+48 where the next command goes, +56 where the room for commands ends: then get new room)
            Store32(device + 48, place);
            if (place > Load32(device + 56))
                place = Call(ctx, base, device_begin_command_part, device);
        }
        if ((Load8(device + 10943) & 0x20) != 0 && (Load8(device + 10940) & 0x40) != 0)
            Send({kSetPieces, 1, kSetForAll, 0x00040081, Corner(left, top), Corner(right, bottom)});
        Send({kSetPieces, Load32(device + 12700), kSetVisible, Load32(device + 12704)});
    }
    else
        Send({kSetArea, 0, Corner(left, top), Corner(right, bottom)});
    Store32(device + 48, place);
    return ctx.r3.u32;
})

// Tells of what something is that a body touches (stone, metal, ..), and how much it brakes and how much it bounces.
//   In:  r3 what is touched {.., +12 which kind, ..}; r4 its body in the physics, or 0; r5 and r6 where on it exactly, or 0 and -1; r7 and
//        r8 where the two numbers go; r9 where the material goes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820EF7D8, contact_get_material, {
    constexpr uint32_t kInside = 13, kInsideToo = 12, kOfLevel = 30;  // kinds of shapes; the first two only hold another one
    constexpr uint32_t kBiped = 0, kCreature = 11;                       // types of objects
    uint32_t shape = ctx.r3.u32;
    const uint32_t body = ctx.r4.u32, where = ctx.r5.u32, key = ctx.r6.u32;
    const uint32_t brakesTo = ctx.r7.u32, bouncesTo = ctx.r8.u32, materialTo = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t first = frame.Address(0), second = frame.Address(2);
    if (const uint32_t kind = Load32(shape + 12); kind == kInside || kind == kInsideToo)
        shape = Load32(shape + 24);
    // The level's own ground and walls
    if (Load32(shape + 12) == kOfLevel)
    {
        const int32_t number = Short(Call(ctx, base, hit_get_material_type, first, shape));
        uint32_t material = 0;
        if (const uint32_t globals = Load32(kGameGlobalsTag); number >= 0 && number < int32_t(Load32(globals + 380)))
            material = Load32(globals + 384) + uint32_t(number) * 368;
        Store16(materialTo, Load16(Call(ctx, base, hit_get_material_type, second, shape)));
        StoreFloat(brakesTo, material != 0 ? Real(material + 24) : Real(kOne));
        StoreFloat(bouncesTo, material != 0 ? Real(material + 28) : Real(kZero));
        if (where == 0 || key == kNone)
            return ctx.r3.u32;
        // The level itself: look at the exact place
        const uint32_t level = Call(ctx, base, havok_body_get_property_2004, body), surface = key & 0xFFFF;
        if (key >> 29 == 1)
        {
            const uint32_t surfaces = Load32(kStructureTable + (TlsSlot(ctx, tls::kThreadIndex) * 64 + level) * 4);
            Call(ctx, base, surface_get_material, first, level, surfaces, where, surface, kNone);
            Store16(materialTo, Load16(first));
        }
        else if (key >> 29 == 3)
            Store16(materialTo, Load16(Call(ctx, base, lightmap_sample_for_surface, second, level, where, key >> 16 & 0x1FFF, surface)));
        return ctx.r3.u32;
    }
    if (const uint32_t own = Load32(shape + 8); own > 16)
    {
        // The shape knows it
        Store16(materialTo, Load16(own + 6));
        StoreFloat(brakesTo, Real(own + 12));
        StoreFloat(bouncesTo, Real(own + 16));
        return ctx.r3.u32;
    }
    if (body != 0)
        if (const uint32_t which = Call(ctx, base, havok_body_get_object, body); which != kNone)
        {
            const uint32_t entry = ObjectEntry(ctx, Load32(Body(which) + 8)), type = Load8(entry + 3);
            if (type == kBiped || type == kCreature)
            {
                // Those that live are of another material when they are dead
                const uint32_t object = Load32(entry + 12), tag = TagData(Load32(object)), alive = tag + (type == kBiped ? 936 : 300);
                const bool dead = (Load32(object + 276) >> 2 & 1) != 0;
                StoreFloat(brakesTo, Real(body + 92));
                StoreFloat(bouncesTo, Real(body + 96));
                Store16(materialTo, Load16(dead ? alive + 2 : alive));
                return ctx.r3.u32;
            }
        }
    // Nothing is known: the usual material
    Store16(materialTo, Load16(kUsualMaterial));
    StoreFloat(brakesTo, Real(kOne));
    StoreFloat(bouncesTo, Real(kZero));
    return ctx.r3.u32;
})

// The function "sleep" of the map's scripts: lets a script wait for a time. With a second value, it is another script that has to wait.
//   In:  r4 the script that called it; r5 whether it is called for the first time
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8224C510, script_function_sleep, {
    constexpr uint32_t kThreadSize = 1316, kNodeSize = 24;
    constexpr uint32_t kPerSecond = 0x8202AED4;  // 1/30: the scripts count in ticks of the old speed
    constexpr uint32_t kWasMoved = 2;
    const uint32_t handle = ctx.r4.u32;
    const bool begins = (ctx.r5.u32 & 0xFF) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const auto Thread = [&](uint32_t which) { return TlsElement(ctx, tls::kScriptThreads, which, kThreadSize); };
    const uint32_t thread = Thread(handle), firstAt = frame.Address(0), secondAt = frame.Address(8);
    // Places on the script's own stack that stay until the function is done: the time, the other script, and which step this is
    const uint32_t ticksAt = Call(ctx, base, script_thread_stack_allocate, handle, 4u, 2u, firstAt);
    const uint32_t otherAt = Call(ctx, base, script_thread_stack_allocate, handle, 4u, 2u, secondAt);
    const uint32_t stepAt = Call(ctx, base, script_thread_stack_allocate, handle, 2u, 1u, 0u);
    if (ticksAt == 0 || otherAt == 0 || stepAt == 0)
        return ctx.r3.u32;
    // The script's text as a tree {.., +8 the next one beside it, .., +16 the first one below it}
    const auto Node = [&](uint32_t which) { return Element(Load32(kScriptNodes), which, kNodeSize); };
    const auto FirstValue = [&] {
        const uint32_t call = Load32(thread + uint32_t(Short(thread + 16)) + 36), name = Load32(Node(call) + 16);
        return Load32(Node(name) + 8);
    };
    // Has a value worked out, and put to a place on the stack
    const auto WorkOut = [&](uint32_t value, uint32_t to, uint32_t scratch) {
        Store32(scratch, 0);
        const uint32_t offset = Load16(to);
        Store16(scratch, 1);
        Store16(scratch + 2, offset);
        Call(ctx, base, script_thread_evaluate, handle, value, Load32(scratch), 0u);
    };
    // First call: have the time worked out. That can take a while, since it can be a function again
    if (begins)
    {
        WorkOut(FirstValue(), firstAt, secondAt);
        Store16(stepAt, 0);
        return ctx.r3.u32;
    }
    // Next: is there a second value? Then have that worked out, too
    if (Load16(stepAt) == 0)
    {
        const uint32_t second = Load32(Node(FirstValue()) + 8);
        Store16(stepAt, 1);
        if (second != kNone)
        {
            WorkOut(second, secondAt, firstAt);
            return ctx.r3.u32;
        }
        Store32(otherAt, kNone);
        if (Load16(stepAt) == 0)
            return ctx.r3.u32;
    }
    // Both are known. Without a name, it is the script itself
    const uint32_t name = Load16(otherAt), sleeper = name != 0xFFFF ? Call(ctx, base, script_find_thread, name) : handle;
    const int32_t ticks = Short(ticksAt);
    if (sleeper != kNone && ticks >= 0)
    {
        const double seconds = Single(Float(ticks) * Real(kPerSecond));
        const int32_t wait = ppc::Fctiwz(Single(seconds * Float(TicksPerSecond(ctx)) + Real(kHalf)));
        if (wait > 0)
        {
            const uint32_t until = Now(ctx) + uint32_t(wait), other = Thread(sleeper), before = Load32(other + 8);
            if (before != kNone)
            {
                if (const uint32_t bits = Load8(other + 29); sleeper != handle && (bits & kWasMoved) == 0)
                {
                    // It was waiting for something already: remember until when
                    Store32(other + 12, before);
                    Store8(other + 29, bits | kWasMoved);
                }
                Store32(Thread(sleeper) + 8, until);
            }
        }
    }
    // The function is done
    Call(ctx, base, hs_thread_return, handle, 0u);
    return ctx.r3.u32;
})

// The leader of a task gives orders. Before a fight all others wait; when the enemy has been noticed for two seconds, the leader orders
// them to attack, and when the enemy is lost, to search. When all is calm again, they wait again.
//   In:  r3 plan: the objective (2 bytes)
//        r4 which: which of its tasks
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8250D5A8, ai_task_update_leader, {
    constexpr uint32_t kTaskSize = 56;
    // The task: {its leader, .., +10 bits, .., +20 since when the enemy is known, .., +28 how many are alive, .., +48 its stage}
    constexpr uint32_t kMayAttack = 0x800, kSearches = 0x200, kMaySearch = 0x400;
    constexpr uint32_t kOrderAttack = 48, kOrderSearch = 47;  // the names of the gestures
    const uint32_t plan = ctx.r3.u32 & 0xFFFF, which = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t first = Load16(TlsElement(ctx, tls::kObjectives, plan, 10) + 2);
    const uint32_t task = TlsSlot(ctx, tls::kTaskRecords) + uint32_t(int32_t(int16_t(first + which))) * kTaskSize;
    const auto SetBit = [&](uint32_t bit, bool on) {
        const uint32_t bits = Load16(task + 10);
        Store16(task + 10, on ? bits | bit : bits & ~bit);
    };
    // Lets the leader make a gesture, if their body isn't busy
    const auto Act = [&](uint32_t leader, uint32_t body, uint32_t what) {
        if (!True(Call(ctx, base, unit_has_active_stimulus, body)))
            Call(ctx, base, actor_make_gesture, leader, what, 0u, 0u);
    };
    if (const uint32_t leader = Load32(task); leader != kNone)
    {
        if ((Load16(task + 10) & kMayAttack) == 0)
        {
            if (const uint32_t since = Load32(task + 20); since != kNone)
            {
                const int32_t limit = ppc::Fctiwz(Single(Float(TicksPerSecond(ctx)) * Real(kTwo) + Real(kHalf)));
                if (int32_t(Now(ctx) - since) > limit)
                {
                    // Two seconds are over: now they may attack. "Open fire!"
                    SetBit(kMayAttack, true);
                    Store32(task + 20, kNone);
                    const uint32_t actor = Actor(ctx, leader);
                    if (const uint32_t body = Load32(actor + 20); Load16(task + 48) == 3 && body != kNone)
                    {
                        const uint32_t speech = frame.Address(48);
                        Call(ctx, base, speech_event_begin, speech, h3::native::speech::kOpenFire, body, kNone, kNone, kNone, 0u);
                        Store32(speech + 12, 0);
                        Call(ctx, base, ai_dialogue_say_fitting, speech);
                        Act(leader, Load32(actor + 20), kOrderAttack);
                    }
                }
            }
        }
        else if (Short(task + 48) <= 1)
        {
            // All is calm: everybody waits for the next order
            const uint32_t search = frame.Address(16);
            SetBit(kMayAttack, false);
            Store32(task + 20, kNone);
            Call(ctx, base, ai_task_actor_iterator_new, plan, which, search);
            while (Call(ctx, base, ai_task_actor_iterator_next, search) != 0)
                Store8(Actor(ctx, Load32(search)) + 832, 1);
        }
        if ((Load16(task + 10) & kSearches) == 0)
        {
            if ((Load16(task + 10) & kMaySearch) != 0 && Short(task + 48) <= 2)
            {
                SetBit(kSearches, true);
                SetBit(kMaySearch, false);
                const uint32_t now = Load32(task);
                if (const uint32_t body = Load32(Actor(ctx, now) + 20); body != kNone)
                    Act(now, body, kOrderSearch);
            }
        }
        else if (Load16(task + 48) != 2)
        {
            SetBit(kSearches, false);
            SetBit(kMaySearch, false);
        }
    }
    // As long as anybody is left, look how things stand
    if (Short(task + 28) > 0 || Short(task + 48) > 0)
        Call(ctx, base, ai_task_update_mood, plan, which);
    return ctx.r3.u32;
})

// An AI character looks for a place from which to fight. Drops the old place if things have changed, and tries to find a way to a better
// one.
//   In:  r3 the character; r4 what this behavior keeps {.., +36 whether what it fights is its target's own}
//   Out: r3 = whether it has a place
// (name from the game's own list of behaviors: "vehicle_fight")
H3_REPLACE_INT(825404E8, behavior_vehicle_fight_decide, {
    constexpr uint32_t kNoPlace = 0x8272D274, kSearchSize = 5924;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    if (Load8(actor + 60) == 0)
        return 1;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6048);
    const uint32_t reached = frame.Address(0), length = frame.Address(4), memory = frame.Address(8), search = frame.Address(16);
    // Is the thing that it sees also the one that it is on?
    bool own = false;
    if (const uint32_t prop = Load32(actor + 1196); prop != kNone)
        if (const uint32_t target = Load32(TlsElement(ctx, kProps, prop, kPropSize) + 20); target != kNone)
            own = Load32(TlsElement(ctx, kTrackings, target, kTrackingSize) + 72) == Load32(actor + 904);
    // The place that it has now
    const auto Place = [&] { return Load32(actor + 1488); };
    const auto Forget = [&](uint32_t place) { Call(ctx, base, actor_recent_value_add, handle, place, 0u); };
    Call(ctx, base, memory_fill, search, 0u, kSearchSize);
    // That has changed: the old place is no good any more
    if (Load8(state + 36) != uint32_t(own) && Place() != Load32(kNoPlace))
        Forget(Place());
    Store8(state + 36, own);
    Store16(search, own ? 6 : 0);
    // In some seats it must be able to shoot from there
    if (const uint32_t kind = Load16(actor + 908); kind == 4 || kind == 5)
        Store8(search + 96, 1);
    if (Place() != Load32(kNoPlace))
    {
        // It has a place. Does it stay there?
        const uint32_t body = Data(ctx, Load32(actor + 904));
        const uint32_t weapon = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(body));
        const bool keeps = weapon != 0 && (Load32(weapon + 32) & 8) != 0;
        bool near = false;
        if (Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1)
        {
            Call(ctx, base, actor_path_get_length, handle, kNone);
            const double far = ctx.f1.f64;
            Call(ctx, base, actor_get_destination_radius, handle);
            near = !(far < Single(ctx.f1.f64 * Real(kTwo)));
        }
        if (near)
        {
            Store8(search + 1932, 1);
            Store32(search + 1934, Place());
        }
        else if (!keeps || own)
            Forget(Place());
    }
    // Look for the way there. That needs much memory, which is only borrowed
    const uint32_t paths = Call(ctx, base, shared_buffer_take);
    Store32(memory, paths);
    const uint32_t place = Call(ctx, base, actor_choose_position_or_keep, handle, search, 0u, length, paths, reached);
    const bool found = place != Load32(kNoPlace);
    if (found)
    {
        const uint32_t way = Load8(reached) != 0 ? paths : 0;
        if (Call(ctx, base, actor_set_firing_position, handle, place, 0u, Load32(length), way, 1u) == Load32(kNoPlace))
            Forget(place);
    }
    else
        Store8(Actor(ctx, handle) + 60, 0);
    Call(ctx, base, shared_buffer_release, memory);
    return found;
})

// Draws rectangles of one color, such as those that clear a part of the picture.
//   In:  r3 the graphics chip's state; r4 how many; r5 the rectangles {left, top, right, bottom}; r6 their color; f1 how far away they are;
//        r8 to r10 and one on the stack: how they are mixed with what is there
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8216A688, device_draw_rectangles, {
    constexpr uint32_t kNumbersEach = 21, kHalfPoint = 0x82001918, kNothing = 0x82000AF8;  // three corners with 7 numbers each
    const uint32_t device = ctx.r3.u32, count = ctx.r4.u32, rectangles = ctx.r5.u32, color = ctx.r6.u32;
    const uint32_t surface = ctx.r8.u32, colors = ctx.r9.u32, depth = ctx.r10.u32, mixing = Load32(ctx.r1.u32 + 84);
    const double away = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // The chip counts from the middle of a point, unless it was told otherwise
    const double half = Real((Load32(device + 10688) & 1) != 0 ? kNothing : kHalfPoint);
    uint32_t place = CommandPlace(ctx, base, device);
    const uint32_t numbers = count * kNumbersEach, corners = Call(ctx, base, device_get_constant_room, device, numbers, 4u);
    // No memory left for the corners: draw nothing
    if (corners == 0)
    {
        Store32(device + 48, place);
        return 0;
    }
    uint32_t to = corners;
    const auto Corner = [&](double x, double y) {
        StoreFloat(to, x);
        StoreFloat(to + 4, y);
        StoreFloat(to + 8, away);
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(to + 12 + i, Real(color + i));
        to += 28;
    };
    for (uint32_t i = 0; i < count; ++i)
    {
        const auto Side = [&](uint32_t which) {
            return Single(Float(int32_t(Load32(rectangles + i * 16 + which * 4))) - half);
        };
        const double left = Side(0), top = Side(1), right = Side(2), bottom = Side(3);
        Corner(left, top);
        Corner(right, top);
        Corner(right, bottom);
    }
    // The commands. The numbers are those that the chip's own documentation gives
    const uint32_t size = 0x10000002 | (numbers << 2 & 0x03FFFFFC), mode = surface >> 16 & 3;
    const uint32_t words[] = {0x00054800, ChipPlace(corners) | 3, size, 0, 0, 0, 0, 0x00025000, 0, 0, 0,  // where the corners are
                              0x00012000, surface, colors,                                                // what is drawn on
                              0x00002301, mode == 0 ? 0u : mode == 1 ? 0x8001u : 0xC003u,                 // how smooth
                              0x00002200, depth, 0x00002208, mixing,                                      // how it is mixed
                              0xC0003601, (count * 0x30000 & 0xFFFF0000) | 0x88};                         // draw
    for (const uint32_t word : words)
        Store32(place += 4, word);
    Store32(device + 48, place);
    // The chip's own numbers were changed: they have to be sent again before the next thing is drawn
    Store64(device + 24, Load64(device + 24) | 0x80000000);
    Store64(device + 16, Load64(device + 16) | uint64_t(3) << 56 | 0x808);
    Store64(device + 32, Load64(device + 32) | uint64_t(1) << 36);
    return 0;
})

// Moves the camera nearer if there is a wall between it and what it looks at, and slowly back when the wall is gone.
//   In:  r3 the player; f2 the time that has passed; r4 what it looks at; r5 the direction in which it looks; r7 how far away it wants to
//        be (is changed); r8 where the way from there to the camera goes; r9 where the camera's place goes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82204C40, observer_avoid_walls, {
    constexpr uint32_t kBallSize = 0x820271BC, kMargin = 0x82058B80;
    constexpr uint32_t kAvoidsWalls = 0x1000;
    // {.., +8 where its orders are, .., +252 how much of the distance it has now, 0 to 1, +256 how fast that changes}
    const uint32_t observer = Observer(ctx, ctx.r3.u32), target = ctx.r4.u32, given = ctx.r5.u32, distanceAt = ctx.r7.u32;
    const uint32_t wayTo = ctx.r8.u32, placeTo = ctx.r9.u32;
    const double time = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 976);
    const uint32_t start = frame.Address(32), way = frame.Address(48), third = frame.Address(64), fourth = frame.Address(80);
    const uint32_t hit = frame.Address(96);  // {.., +16 how far, 0 to 1, .., +32 which way the wall faces}
    const uint32_t shareAt = observer + 252, speedAt = observer + 256;
    Copy(start, given, 12);
    Call(ctx, base, vector3d_normalize, start);
    const Vector ahead = ReadVector(start);
    const double zero = Real(kZero), one = Real(kOne), two = Real(kTwo), back = Real(kMinusOne);
    if ((Load32(Load32(observer + 8)) & kAvoidsWalls) == 0)
    {
        StoreFloat(speedAt, zero);
        StoreFloat(shareAt, one);
    }
    else
    {
        const double wanted = Real(distanceAt), size = Real(kBallSize);
        int32_t hits = 0;
        if (Single(Real(shareAt) * wanted) > size)
        {
            // Roll a ball from what it looks at to where the camera wants to be
            const Vector from = ReadVector(target);
            const double length = Single(Single(wanted - size) * back);
            WriteVector(start, {Single(ppc::Fnmsub(ahead.x, size, from.x)), Single(ppc::Fnmsub(ahead.y, size, from.y)),
                                Single(ppc::Fnmsub(ahead.z, size, from.z))});
            WriteVector(way, {Single(ahead.x * length), Single(ahead.y * length), Single(ahead.z * length)});
            Store32(frame.Address(4), third);
            Store16(frame.Address(14), 16);
            Store32(frame.Address(20), hit);
            Fractions(ctx, zero, size);
            hits = int16_t(Call(ctx, base, ball_move_until_hit, Whole{Load64(kLineTestLevelOnly) & ~(uint64_t(2) << 32)}, start, way, 0u,
                0u, kNone, kNone, fourth));
        }
        const double before = Real(shareAt);
        if (hits > 0)
        {
            // A wall: come nearer, the faster the more it stands across the way
            const double margin = Real(distanceAt) > zero ? Single(Real(kMargin) / Real(distanceAt)) : zero;
            const Vector faces = ReadVector(hit + 32);
            const double across = Single(faces.x * ahead.x + Single(faces.z * ahead.z + Single(faces.y * ahead.y)));
            const double free = ClampToUnit(Single(Real(hit + 16) + margin)), slow = Single(one - std::fabs(across));
            const double now = Single(Single(Single(Single(free - before) * slow) * time) * two + before);
            StoreFloat(shareAt, now);
            StoreFloat(speedAt, Single(now - before));
            StoreFloat(distanceAt, Single(now * Real(distanceAt)));
        }
        else if (before < one)
        {
            // Nothing in the way: go back, faster and faster
            const double speed = Real(speedAt), next = Single(Single(time * two - speed) * time + speed);
            StoreFloat(speedAt, next);
            const double now = ClampToUnit(Single(next + before));
            StoreFloat(shareAt, now);
            StoreFloat(distanceAt, Single(now * Real(distanceAt)));
        }
        else
        {
            StoreFloat(speedAt, zero);
            StoreFloat(shareAt, one);
            StoreFloat(distanceAt, Single(one * Real(distanceAt)));
        }
    }
    // Where that puts the camera
    const double length = Single(Real(distanceAt) * back);
    WriteVector(wayTo, {Single(length * ahead.x), Single(length * ahead.y), Single(ahead.z * length)});
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(placeTo + i, Single(Real(target + i) + Real(wayTo + i)));
    return ctx.r3.u32;
})

// Finds out the color of the light at one point of a surface, from the pictures in which the light of the level is kept.
//   In:  r3 the point {.., +24 where in the picture, .., +52 the part of the level, .., +336 which piece of it}; r4 where the color goes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B8310, surface_get_light_color, {
    constexpr uint32_t kPartSize = 108, kPieceSize = 36;
    constexpr uint32_t kWeights = 3;  // the picture that tells how much there is of each of the others
    const uint32_t point = ctx.r3.u32, to = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t color = frame.Address(0), weights = frame.Address(16);  // {how strong, red, green, blue}, and four shares
    // From the point to the part of the level, to its material, to the pictures of its light
    const uint32_t level = TagData(Load32(Load32(Load32(kScenario) + 24) + Load32(point + 52) * kPartSize + 12));
    const uint32_t tag = Load32(Load32(level + 196) + Load32(point + 336) * kPieceSize + 12);
    if (tag == kNone)
        return ctx.r3.u32;
    const uint32_t pictures = Load32(TagData(tag) + 44);
    const auto ReadPicture = [&](uint32_t which, uint32_t how, uint32_t result) {
        return True(Call(ctx, base, material_read_texture, pictures, which, Whole{Load64(point + 24)}, how, result));
    };
    if (ReadPicture(0, kWeights, weights))
    {
        // Several pictures are mixed. Add them all up
        struct Part
        {
            uint32_t weight, picture;
        };
        constexpr Part kParts[] = {{4, 1}, {8, 2}, {12, 3}, {0, 5}};
        double sum = Real(kZero);
        Vector mixed = {sum, sum, sum};
        bool first = true;
        for (const Part& part : kParts)
        {
            const double weight = Real(weights + part.weight);
            if (weight > Real(kZero) && ReadPicture(part.picture, 0, color))
            {
                const Vector one = ReadVector(color + 4);
                if (first)
                {
                    sum = weight;
                    mixed = {Single(one.x * weight), Single(one.y * weight), Single(one.z * weight)};
                }
                else
                {
                    sum = Single(weight + sum);
                    mixed = {Single(weight * one.x + mixed.x), Single(weight * one.y + mixed.y), Single(weight * one.z + mixed.z)};
                }
            }
            first = false;
        }
        // Divide by all shares together
        const double least = Real(kAlmostNothing), scale = Single(Real(kOne) / (sum > least ? sum : least));
        WriteVector(to, {Single(scale * mixed.x), Single(scale * mixed.y), Single(scale * mixed.z)});
        return ctx.r3.u32;
    }
    // Only one picture, and perhaps one color for all of it
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(color + i, Real(kOne));
    ReadPicture(1, 0, color);
    Vector light = ReadVector(color + 4);
    if (const int32_t tint = Short(pictures + 124); tint != -1)
    {
        Copy(weights, Load32(pictures + 32) + uint32_t(tint) * 16, 16);
        const Vector by = ReadVector(weights);
        light = {Single(by.x * light.x), Single(by.y * light.y), Single(by.z * light.z)};
    }
    WriteVector(to, light);
    return ctx.r3.u32;
})

// Works out from where a shot of a unit really starts, so that it never starts behind a wall that the unit stands at.
//   In:  r3 the unit; r4 the place (is changed); r5 the direction; r6 where the part of the level goes in which it is; r7 how far ahead, to
//        the side and up it is moved, or 0; r8 whether it is put on the line through the middle first; r9 whether the unit's own direction
//        is taken
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82324588, unit_adjust_shot_start, {
    constexpr uint32_t kSomeSide = 0x8203AAD8;
    const uint32_t unit = ctx.r3.u32, place = ctx.r4.u32, direction = ctx.r5.u32, locationTo = ctx.r6.u32, offset = ctx.r7.u32;
    const bool ontoLine = (ctx.r8.u32 & 0xFF) != 0, ownDirection = (ctx.r9.u32 & 0xFF) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t side = frame.Address(0), middleAt = frame.Address(16), object = Data(ctx, unit);
    // From here a shot is always free: another place when it is behind cover, because it leans out to shoot
    if (Load32(object + uint32_t(Short(object + 358))) == motor_states::kBunker)
        Call(ctx, base, object_get_head_position, unit, middleAt);
    else
        Call(ctx, base, unit_get_eye_place, unit, middleAt);
    if (ownDirection)
        Copy(direction, object + 424, 12);
    // The point on the line of sight that is as far ahead as the weapon's end
    if (ontoLine)
    {
        const Vector from = ReadVector(place), middle = ReadVector(middleAt), ahead = ReadVector(direction);
        const double x = Single(from.x - middle.x), y = Single(from.y - middle.y), z = Single(from.z - middle.z);
        const double along = Single(ahead.x * x + Single(ahead.z * z + Single(ahead.y * y)));
        WriteVector(place, {Single(ahead.x * along + middle.x), Single(ahead.y * along + middle.y), Single(ahead.z * along + middle.z)});
    }
    if (offset != 0)
    {
        // Two more directions: one to the side, and one up
        const Vector ahead = ReadVector(direction);
        const double zero = Real(kZero), flat = Single(ahead.z * zero);
        WriteVector(side, {Single(flat - ahead.y), Single(ahead.x - flat), Single(ahead.y * zero - Single(ahead.x * zero))});
        Call(ctx, base, vector3d_normalize, side);
        if (ctx.f1.f64 == zero)
            Copy(side, kSomeSide, 12);  // it looks straight up or down: any side will do
        const Vector aside = ReadVector(side);
        WriteVector(side, Cross(ahead, aside));
        Call(ctx, base, vector3d_normalize, side);
        const auto Move = [&](const Vector& by, double much) {
            const Vector now = ReadVector(place);
            WriteVector(place, {Single(by.x * much + now.x), Single(by.y * much + now.y), Single(by.z * much + now.z)});
        };
        Move(ahead, Real(offset));
        Move(aside, Real(offset + 4));
        Move(ReadVector(side), Real(offset + 8));
    }
    // Who carries it? That one can't be in the way
    uint32_t carrier = unit;
    while (carrier != kNone)
    {
        const uint32_t data = Data(ctx, carrier);
        if ((Load32(data + 4) >> 26 & 1) == 0)
            break;
        carrier = Load32(data + 16);  // this can be nothing: then no object is left out of the test below
    }
    if (True(Call(ctx, base, world_point_before_wall, middleAt, place, side, carrier)))
        Copy(place, side, 12);  // there is a wall between
    uint32_t top = kNone;
    // Which part of the level is it in? The outermost carrier knows
    for (uint32_t next = unit; next != kNone; next = Load32(Data(ctx, next) + 16))
        top = next;
    Call(ctx, base, object_get_velocities, top, locationTo, 0u);
    return ctx.r3.u32;
})

// Gives the shaders the numbers for motion blur: how far the picture is smeared where things move fast, and around which point it stays
// sharp.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824592C0, shader_set_motion_blur, {
    // The settings, read from a tag the first time {the time of a picture that they are made for, the most blur to the side and up, how
    // much to the side and up, how much less in the middle}
    constexpr uint32_t kIsRead = 0x8319A4E8, kTaps = 0x827372FC, kSettings = 0x827374E0;
    constexpr int32_t kFewest = 2, kMost = 20;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t many = frame.Address(0), result = frame.Address(8), blur = frame.Address(32), numbers = frame.Address(48);
    const uint32_t middle = frame.Address(64), loop = frame.Address(80);
    if (Load8(kIsRead) == 0)
    {
        const uint32_t tag = Load32(Load32(kGameGlobalsTag) + 1272), data = tag != kNone ? TagData(tag) : 0;
        Store32(kTaps, Load32(data + 136));
        StoreFloat(kSettings, Real(data + 160));
        for (uint32_t i = 0; i < 20; i += 4)
            StoreFloat(kSettings + 4 + i, Real(data + 140 + i));
        Store8(kIsRead, 1);
    }
    // The shader reads the picture several times along the movement. Its loop: {how often, where it begins, how far each step goes, 0}
    int32_t taps = int32_t(Load32(kTaps));
    if (taps <= kFewest || taps >= kMost)
        Store32(kTaps, taps = taps <= kFewest ? kFewest : kMost);
    Store32(loop, uint32_t(taps));
    Store32(loop + 4, 0);
    Store32(loop + 8, 1);
    Store32(loop + 12, 0);
    const double expected = Real(kSettings), up = -Real(kSettings + 16), falloff = Real(kSettings + 20);
    const double took = Real(TlsSlot(ctx, tls::kRenderTiming) + 8), one = Real(kOne), two = Real(kTwo), zero = Real(kZero);
    const Vector settings = ReadVector(kSettings + 4);
    // Something can make the blur stronger for a time, such as when the player is hurt
    Call(ctx, base, player_motion_blur_scales_get, Load32(Load32(kViewNow) + 10688), result);
    const Vector now = ReadVector(result);  // for the limits, for the amounts, and for the middle
    // Pictures that take longer have more movement in them. This makes the blur the same for all
    const double slower = took > Real(kAlmostNothing) ? Single(expected / took) : one;
    StoreFloat(blur, Single(now.x * settings.x));
    StoreFloat(blur + 4, Single(now.x * settings.y));
    StoreFloat(blur + 8, Single(Single(now.y * settings.z) * slower));
    StoreFloat(blur + 12, Single(Single(now.y * up) * slower));
    StoreFloat(numbers, Float(taps));
    StoreFloat(numbers + 4, slower);
    StoreFloat(numbers + 8, expected);
    StoreFloat(numbers + 12, Single(now.z * falloff));
    // The point straight ahead of the player, from -1 to 1: there it stays sharp
    Call(ctx, base, player_view_aim_point_get, Load32(Load32(kViewNow) + 10688), result);
    StoreFloat(middle, Single(Real(result) * two - one));
    StoreFloat(middle + 4, Single(ppc::Fnmsub(Real(result + 4), two, one)));
    StoreFloat(middle + 8, zero);
    StoreFloat(middle + 12, zero);
    Call(ctx, base, device_set_loop_constants, Load32(kDevice), 2u, loop, 1u);
    StoreShaderRow(8768, numbers, 8, 20);
    StoreShaderRow(8784, blur, 8, 20);
    StoreShaderRow(8800, middle, 8, 20);
    Store32(many, Load8(kDrawnOnTop));
    Call(ctx, base, device_set_bool_constants, Load32(kDevice), 2u, many, 1u);
    return ctx.r3.u32;
})

// Draws one trail, as a band of triangles.
//   In:  r3 the piece of the trail {.., +4 its trail, +8 its first point, +12 how many points}; r4 is passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82461CA8, trail_draw, {
    constexpr uint32_t kTrailSize = 76, kEffectSize = 96, kPlaceSize = 48;
    constexpr uint32_t kShaderNumbers = 0x827BE978, kFade = 0x827BF860;
    constexpr uint32_t kBand = 5, kNoFog = 0xFFFFFFFE;
    const uint32_t piece = ctx.r3.u32, passed = ctx.r4.u32;
    if (Load32(piece + 8) == kNone || Load16(piece + 12) <= 1)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    // From the piece to its trail, to the effect, to the place whose tag says how it looks
    const uint32_t trail = TlsElement(ctx, tls::kContrailsSecond, Load32(piece + 4), kTrailSize);
    const auto Tag = [&] {
        const uint32_t effect = TlsElement(ctx, tls::kContrails, Load32(trail + 20), kEffectSize);
        return Load32(TlsElement(ctx, tls::kContrailSystems, Load32(effect + 8), kPlaceSize) + 16);
    };
    const uint32_t definition = Load32(TagData(Tag()) + 4) + Load32(trail + 16) * 620, shader = definition + 304;
    Call(ctx, base, vertex_buffer_use, kShaderNumbers);
    StoreShaderRow(2432, Load32(kFade), 0, 55);
    // Two corners for each point. A trail can be one band, two that cross, or as many as the tag says
    const uint32_t corners = uint32_t(Load16(piece + 12)) * 2, kind = Load8(definition + 302);
    const uint32_t bands = kind == 0 ? 1 : kind == 1 ? 2 : Load8(definition + 303);
    // Some trails aren't hidden by fog
    if ((Load16(definition + 300) >> 7 & 1) != 0 && Load32(kAirNow) != kNoFog)
    {
        Store32(kAirNow, kNoFog);
        Call(ctx, base, shader_set_atmosphere, kAirSettings, 1u, 1u);
    }
    const auto BothSides = [&] { return (Load16(definition + 300) >> 1 & 1) != 0; };
    uint32_t hiddenBefore = 0;
    // Some can be seen from both sides
    if (BothSides())
    {
        hiddenBefore = Call(ctx, base, D3D_GetRenderState3bit, Load32(kDevice));
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    }
    // The first one of a kind: find out which numbers its shader wants
    if (Load32(kTrailInputs) == 0)
    {
        Store32(kTrailInputs, shader);
        Call(ctx, base, trail_shader_find_numbers, kTrailInputs + 4, Call(ctx, base, particle_render_state_get_vertex_shader_constants));
    }
    Call(ctx, base, trail_set_shader_numbers, piece, kTrailInputs + 4, passed);
    Call(ctx, base, shader_send_function_scalars, piece, kTrailInputs + 4);
    // Draw it, if its material can be used
    Store8(kShaderObjectIsKnown, 1);
    if (True(Call(ctx, base, material_choose, Tag(), shader, 11u, 0u, 0u, 0u)))
    {
        for (uint32_t i = 0; i < bands; ++i)
            Call(ctx, base, draw_shapes, kBand, i * corners, corners - 2);
        if (Load8(kTrailsSendAtOnce) != 0)
            Call(ctx, base, D3DDevice_BlockUntilIdle, Load32(kDevice));
    }
    // And put everything back
    if (BothSides())
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), hiddenBefore);
    Store8(kShaderObjectIsKnown, 0);
    Call(ctx, base, render_globals_reset);
    return ctx.r3.u32;
})

// Writes one wide character (two bytes) to an open file. What it becomes there depends on how the file was opened.
//   In:  r3 the character; r4 the file {where the next byte goes, +4 how much room is left, .., +12 bits}
//   Out: r3 = the character, or -1 if it didn't work
// (name unconfirmed)
H3_REPLACE_INT(82189130, file_put_wide_character, {
    constexpr uint32_t kIsText = 0x40, kNoFile = 0x82721264;
    constexpr uint32_t kKindMask = 0xFE, kWide = 4, kNarrow = 2, kTranslates = 0x80;
    const uint32_t character = ctx.r3.u32, file = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t count = frame.Address(0), bytes = frame.Address(4);
    // The two files that go to the screen
    if (file == Call(ctx, base, crt_data_block_get) + 32 || file == Call(ctx, base, crt_data_block_get) + 64)
    {
        Store16(count, character);
        Store16(count + 2, 0);
        Call(ctx, base, OutputDebugStringW, count);
        return character;
    }
    // What the system knows about the file {.., +4 bits, .., +40 the kind of text}
    const auto Info = [&]() -> uint32_t {
        const auto Number = [&] { return Call(ctx, base, game_fileno, file); };
        if (Number() == 0xFFFFFFFF || Number() == 0xFFFFFFFE)
            return kNoFile;
        const uint32_t block = uint32_t(int32_t(Number()) >> 5), inBlock = Number() & 31;
        return Load32(kLibraryFiles + block * 4) + inBlock * 44;
    };
    const auto TakeRoom = [&](uint32_t size) {
        const uint32_t left = Load32(file + 4) - size;
        Store32(file + 4, left);
        return int32_t(left) >= 0;
    };
    // Writes one byte. When there is no more room, all that waits is written to the disk first
    const auto PutByte = [&](uint32_t byte) {
        if (!TakeRoom(1))
            return Call(ctx, base, crt_flush_buffer, uint32_t(int32_t(int8_t(byte))), file) != kNone;
        const uint32_t place = Load32(file);
        Store8(place, byte);
        Store32(file, place + 1);
        return true;
    };
    // Not every file keeps two bytes for each letter: ask how it was opened
    if ((Load32(file + 12) & kIsText) == 0 && (Load8(Info() + 40) & kKindMask) != kWide)
    {
        if ((Load8(Info() + 40) & kKindMask) == kNarrow)
            return PutByte(character >> 8 & 0xFF) && PutByte(character & 0xFF) ? character : kNone;
        if ((Load8(Info() + 4) & kTranslates) != 0)
        {
            // As many bytes as the language needs for it
            if (Call(ctx, base, game_wctomb_s, count, bytes, 5u, character) != 0)
                return kNone;
            for (int32_t i = 0; i < int32_t(Load32(count)); ++i)
                if (!PutByte(Load8(bytes + uint32_t(i))))
                    return kNone;
            return character;
        }
    }
    // Both bytes as they are
    if (!TakeRoom(2))
        return Call(ctx, base, game_flwbuf, character & 0xFFFF, file) & 0xFFFF;
    Store16(Load32(file), character);
    Store32(file, Load32(file) + 2);
    return character;
})

// Works out how much a hit hurts an object: a number between the two of the weapon, by how near the explosion was, how hard the game is,
// and which side both are on.
//   In:  r3 the hit {.., +4 bits, +8 and +12 who did it, +16 for which side, .., +84 how much of the full amount, .., +92 how much, ..,
//        +104 whether it is a special one, +105}; r4 the damage's settings; r5 the amounts {.., +12 the least, +16 and +20 the full one,
//        from and to}; r6 the object; r7 where it goes whether the side counted
//   Out: f1 = how much
// (name unconfirmed)
H3_REPLACE_FLOAT(8233A1F0, damage_get_amount, {
    constexpr uint32_t kUnits = 4099;  // the types of objects that are units, one bit each
    constexpr uint32_t kIgnoresAll = 0x100;
    const uint32_t hit = ctx.r3.u32, settings = ctx.r4.u32, amounts = ctx.r5.u32, object = ctx.r6.u32, sideCountedTo = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t amountAt = frame.Address(0);
    const double zero = Real(kZero), from = Real(amounts + 16), to = Real(amounts + 20);
    Store8(sideCountedTo, 0);
    // By chance between the least and the most of the full amount
    double amount = from;
    if (from != to)
        amount = Single(NextRandomUnit(TlsSlot(ctx, tls::kRandomState)) * Single(to - from) + from);
    // Near the edge of an explosion it is less
    const double share = Real(hit + 84);
    amount = Single(Single(Real(kOne) - share) * Real(amounts + 12) + Single(share * amount));
    if (Load8(hit + 104) != 0)
        amount = Single(Real(settings + 116) + amount);
    // Times what the hit itself says
    amount = Single(Real(hit + 92) * amount);
    StoreFloat(amountAt, amount);
    if ((Load32(hit + 4) & kIgnoresAll) == 0)
    {
        const auto IsCampaign = [&] { return Load32(TlsSlot(ctx, kGame) + 16) == 1; };
        const auto Unit = [&](uint32_t which) { return Call(ctx, base, object_try_and_get_and_verify_type, which, kUnits); };
        // Hits by characters of the AI can count for more or less
        Call(ctx, base, actor_scale_damage, Load32(hit + 12), object, hit, amountAt);
        amount = Real(amountAt);
        if (const uint32_t giver = Load32(hit + 12); amount > zero && giver != kNone && IsCampaign())
        {
            if (uint32_t unit = Unit(giver); unit != 0)
            {
                // Some units can only be hurt by a player
                if (const uint32_t driver = Load32(unit + 668); driver != kNone)
                    unit = Data(ctx, driver);
                const uint32_t data = Data(ctx, object);
                if ((ShiftBit(uint32_t(Byte(data + 154))) & kUnits) != 0 && (Load32(data + 372) >> 29 & 1) != 0 && Load32(unit + 376) != 1)
                    amount = zero;
            }
        }
        if (True(Call(ctx, base, game_engine_is_running)))
        {
            // It depends on who both are. Something that is carried belongs to the unit that carries it
            uint32_t owner = kNone;
            for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
            {
                if (Unit(next) == 0)
                    continue;
                const uint32_t unit = Unit(next);
                owner = unit != 0 ? Load32(unit + 380) : kNone;
                break;
            }
            Call(ctx, base, players_get_damage_scale, Load32(hit + 8), owner);
            amount = Single(ctx.f1.f64 * amount);
            if (ctx.f1.f64 == zero)
                Store8(hit + 105, 0);
        }
        else if (const int32_t side = Byte(hit + 16); side != -1 && IsCampaign()
            && True(Call(ctx, base, teams_are_enemies, uint32_t(side), 1u)))
        {
            // The enemies of the players hurt more when the game is harder
            const int32_t difficulty = IsCampaign() ? Short(TlsSlot(ctx, kGame) + 332) : 1;
            Call(ctx, base, game_difficulty_get_real_value, 0u, uint32_t(difficulty));
            Store8(sideCountedTo, 1);
            amount = Single(ctx.f1.f64 * amount);
        }
    }
    // In one kind of multiplayer game, things that belong to a player can't be hurt
    return True(Call(ctx, base, multiplayer_object_get_owner_player, object, 0u)) ? zero : amount;
})

// Works out the four corners of a picture that is put on a surface (a bullet hole, a burnt spot), so that it lies flat on it.
//   In:  r3 the picture {.., +4 which kind in the tag, +8 its effect, .., +44 how wide and high, .., +68 four corners of 32 bytes {place,
//        +12 where in the picture}}; r4 the surface as a plane; r5 where the object is to which it belongs (a matrix), or 0; r6 where the
//        picture is (a matrix)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82230D40, decal_make_corners, {
    constexpr uint32_t kEffectSize = 80, kKindSize = 116, kCorners = 68, kCornerSize = 32, kAbove = 0x8203AA78;
    const uint32_t decal = ctx.r3.u32, plane = ctx.r4.u32, objectMatrix = ctx.r5.u32, matrix = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t tag = Load32(TlsElement(ctx, tls::kDecalSystems, Load32(decal + 8), kEffectSize) + 4);
    const uint32_t kind = Load32(TagData(tag) + 24) + Load32(decal + 4) * kKindSize;
    const double half = Real(kHalf), two = Real(kTwo), zero = Real(kZero), above = Real(kAbove);
    // A matrix is {scale, +4 ahead, +16 to the left, +28 up, +40 place}
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t corner = decal + kCorners + i * kCornerSize;
        ctx.r3.u64 = corner;  // the original leaves that
        // Which of the four corners: 0 or 1 to the right, 0 or 1 down
        const double right = Float(i & 1), down = Float(i >> 1);
        StoreFloat(corner + 16, right);
        StoreFloat(corner + 12, down);
        const double scale = Real(matrix), forward = Single(scale * zero);
        const double up = Single(scale * Single(Single(Single(right - half) * Real(decal + 48)) * two));
        const double left = Single(scale * Single(Single(Single(down - half) * Real(decal + 44)) * two));
        for (uint32_t k = 0; k < 12; k += 4)
        {
            const double first = Single(Real(matrix + 4 + k) * forward + Single(Real(matrix + 28 + k) * up));
            StoreFloat(corner + k, Single(Single(Real(matrix + 16 + k) * left + first) + Real(matrix + 40 + k)));
        }
        // Move it along the direction from which it was shot until it touches the surface
        const Vector normal = ReadVector(plane), ahead = ReadVector(matrix + 4);
        const double slope = Single(normal.x * ahead.x + Single(ahead.y * normal.y + Single(ahead.z * normal.z)));
        double way = zero;
        if (slope != zero)
        {
            const Vector now = ReadVector(corner);
            const double high = Single(normal.x * now.x + Single(normal.z * now.z + Single(normal.y * now.y)));
            way = -Single(Single(high - Real(plane + 12)) / slope);
        }
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(corner + k, Single(Real(matrix + 4 + k) * way + Real(corner + k)));
        // A tiny bit above it, or both would flicker
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(corner + k, Single(Real(plane + k) * above + Real(corner + k)));
        // On an object, it is kept as seen from there, so that it moves along
        if (objectMatrix != 0)
        {
            const double size = Real(objectMatrix);
            const double x = Single(size * Real(corner)), y = Single(size * Real(corner + 4)), z = Single(Real(corner + 8) * size);
            for (uint32_t k = 0; k < 12; k += 4)
            {
                const double turned = Single(Real(objectMatrix + 28 + k) * z + Single(Real(objectMatrix + 16 + k) * y));
                StoreFloat(corner + k, Single(Single(Real(objectMatrix + 4 + k) * x + turned) + Real(objectMatrix + 40 + k)));
            }
        }
        // Some are bent around the edges of the surface
        if ((Load32(kind + 4) >> 1 & 1) != 0)
            Call(ctx, base, corner_pack_directions, corner, objectMatrix, plane, matrix + 28, 0u);
    }
    return ctx.r3.u32;
})

// Turns the body of a creature (such as an infection form) toward where it wants to look, a bit each tick, and keeps it upright.
//   In:  r3 the creature
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823926B0, creature_update_turning, {
    constexpr uint32_t kSame = 0x82000910;  // two directions are the same if their product is larger
    const uint32_t handle = ctx.r3.u32, creature = Data(ctx, handle), tag = TagData(Load32(creature));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t up = frame.Address(0), ahead = frame.Address(16), newAhead = frame.Address(32), speed = frame.Address(48);
    const uint32_t upSpeed = frame.Address(64), unused = frame.Address(80), side = frame.Address(96);
    // An animation holds it: it can't turn
    if (True(Call(ctx, base, unit_channel_is_blocked, handle, 0u)))
        return ctx.r3.u32;
    // From its tag: how fast it can turn, and how quickly it gets that fast. Less when nothing hurries it
    double fastest = Real(tag + 256), quickest = Real(tag + 260);
    if (Load8(creature + 386) == 1)
    {
        const double casual = Real(tag + 264);
        fastest = Single(casual * fastest);
        quickest = Single(casual * quickest);
    }
    const double zero = Real(kZero);
    const uint32_t wanted = creature + 400, speedAt = creature + 424;
    uint32_t turning[3];
    if (fastest == zero && quickest == zero)
    {
        // No limit: it looks there at once
        Copy(ahead, wanted, 12);
        for (uint32_t i = 0; i < 3; ++i)
            turning[i] = Load32(kZeroVector + i * 4);
    }
    else
    {
        Call(ctx, base, object_get_orientation, handle, ahead, 0u);
        Copy(speed, speedAt, 12);
        Fractions(ctx, SecondsPerTick(ctx), fastest, quickest);
        Call(ctx, base, direction_turn_smoothly, ahead, wanted, 0u, speed);
        for (uint32_t i = 0; i < 3; ++i)
            turning[i] = Load32(speed + i * 4);
    }
    // Which way is up then? Turn that only as fast as allowed, too
    Copy(upSpeed, kZeroVector, 12);
    Call(ctx, base, object_get_orientation, handle, 0u, up);
    Call(ctx, base, basis_from_forward_with_up_fallback, ahead, creature + 412, newAhead, side, speed);
    Call(ctx, base, basis_from_forward_with_up_fallback, ahead, up, side, unused, up);
    const double step = SecondsPerTick(ctx);
    Call(ctx, base, vector3d_angle_between_any, speed, up);
    if (ctx.f1.f64 > Single(step * fastest))
    {
        Fractions(ctx, SecondsPerTick(ctx), fastest, Single(quickest * Real(kTwo)));
        Call(ctx, base, direction_turn_smoothly, up, speed, 0u, upSpeed);
        Call(ctx, base, basis_from_forward_with_up_fallback, ahead, up, side, unused, up);
    }
    else
        Copy(up, speed, 12);
    Copy(upSpeed, creature + 84, 12);
    Call(ctx, base, object_type_call_at_136, handle, upSpeed, newAhead, up);
    // Only if it really turned, those that touch it have to know
    const auto Product = [](uint32_t a, uint32_t b) {
        return Single(Real(a) * Real(b) + Single(Real(a + 4) * Real(b + 4) + Single(Real(a + 8) * Real(b + 8))));
    };
    if (Product(creature + 108, up) < Real(kSame) || Product(creature + 96, newAhead) < Real(kSame))
    {
        Copy(creature + 108, up, 12);
        Copy(creature + 96, newAhead, 12);
        Call(ctx, base, object_family_wake, handle);
    }
    for (uint32_t i = 0; i < 3; ++i)
        Store32(speedAt + i * 4, turning[i]);
    return ctx.r3.u32;
})

// Brings one vector nearer to another: turns it by a share of the angle between them, and changes its length by at most as much. If one of
// them is too short, or both point the same way, each of the three numbers is moved instead.
//   In:  r3 the vector (is changed); r4 the wanted one; f1 how much
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244F448, vector3d_approach, {
    constexpr uint32_t kLongest = 0x82022850, kSame = 0x82000910;
    const uint32_t vector = ctx.r3.u32, wanted = ctx.r4.u32;
    const double much = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t lengthAt = frame.Address(0), direction = frame.Address(8), axis = frame.Address(24);
    const double least = Real(kAlmostNothing), most = Real(kLongest), one = Real(kOne);
    const auto Root = [](double value) { return Single(std::sqrt(value)); };
    const Vector from = ReadVector(vector), to = ReadVector(wanted);
    // How long are both? Neither too short nor too long to work with
    const double length = Between(Root(Single(from.z * from.z + Single(from.x * from.x + Single(from.y * from.y)))), least, most);
    StoreFloat(lengthAt, length);
    // The same sum in two orders, as in the original: the last digit can differ
    const double xx = Single(to.x * to.x);
    const double first = Root(Single(Single(to.y * to.y + Single(to.z * to.z)) + xx));
    const double second = Root(Single(Single(to.z * to.z + Single(to.y * to.y)) + xx));
    double wantedLength = least;
    if (first > least)
        wantedLength = second < most ? first : most;
    // Make both one long. The product then says how much they point the same way (1 = exactly)
    const double scaleTo = Single(one / wantedLength), scaleFrom = Single(one / length);
    const Vector b = {Single(to.x * scaleTo), Single(to.y * scaleTo), Single(to.z * scaleTo)};
    const Vector a = {Single(from.x * scaleFrom), Single(from.y * scaleFrom), Single(from.z * scaleFrom)};
    WriteVector(direction, a);
    const double product = Single(b.x * a.x + Single(b.z * a.z + Single(b.y * a.y)));
    // Different directions: turn it
    if (std::fabs(product) < Real(kSame) && length > least && wantedLength > least)
    {
        Fractions(ctx, product);
        Call(ctx, base, arc_cosine_clamped);
        // By which angle does it turn, around the axis at right angles to both?
        const double angle = Single(ctx.f1.f64 * much);
        WriteVector(axis, Cross(a, b));
        Call(ctx, base, vector3d_normalize, axis);
        Fractions(ctx, angle);
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        Fractions(ctx, angle);
        Call(ctx, base, math_sine);
        const double sine = Single(ctx.f1.f64);
        Fractions(ctx, sine, cosine);
        Call(ctx, base, vector3d_rotate_about_axis, direction, axis);
        // Now the length: nearer to the wanted one, by at most that much
        Fractions(ctx, wantedLength, much);
        Call(ctx, base, real_approach, lengthAt);
        const Vector turned = ReadVector(direction);
        const double longNow = Real(lengthAt);
        WriteVector(vector, {Single(turned.x * longNow), Single(turned.y * longNow), Single(turned.z * longNow)});
        return ctx.r3.u32;
    }
    // Otherwise move each number by itself
    for (uint32_t i = 0; i < 12; i += 4)
    {
        const double way = Single(Real(wanted + i) - Real(vector + i)), low = -much, limited = way > low ? way : low;
        StoreFloat(vector + i, Single(Real(vector + i) + (limited < much ? limited : much)));
    }
    return ctx.r3.u32;
})

// Notes that something happened at a place, such as a noise, for the AI. The same thing near by is only counted; the note then moves to the
// middle of all of them. Old notes are dropped.
//   In:  r3 who did it; r4 where; r5 what; r6 how much of it (none: nothing happens)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820FAC38, ai_note_event_at, {
    // A ring of 32 notes {.., +60 the first, +62 the place after the last, +64 notes of 28 bytes {what, +2 how much, +4 how often, +8
    // where, +20 when}}
    constexpr uint32_t kNoteSize = 28, kFirst = 60, kEnd = 62, kList = 64, kMask = 31, kOldAfter = 0x820242D4;
    const uint32_t who = ctx.r3.u32, where = ctx.r4.u32, what = ctx.r5.u32 & 0xFFFF, much = ctx.r6.u32;
    if (int16_t(much) <= 0)
        return who;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t now = Now(ctx), ring = TlsSlot(ctx, tls::kAiGlobals);
    const double second = Float(TicksPerSecond(ctx)), half = Real(kHalf), one = Real(kOne);
    const int32_t aSecondAgo = int32_t(now - ToWhole(Single(second + half)));
    const int32_t old = int32_t(uint32_t(aSecondAgo) - ToWhole(Single(second * Real(kOldAfter) + half)));
    const auto Note = [&](uint32_t i) { return ring + kList + i * kNoteSize; };
    uint32_t note = 0, unused = kNone;
    // Is there a note for this already? On the way, drop what is too old
    for (uint32_t i = Load16(ring + kFirst); i != Load16(ring + kEnd); i = (i + 1) & kMask)
    {
        const uint32_t at = Note(i);
        bool same = false;
        if (Load16(at) == what)
        {
            const double x = Single(Real(where) - Real(at + 8)), y = Single(Real(where + 4) - Real(at + 12));
            const double z = Single(Real(where + 8) - Real(at + 16));
            same = Single(y * y + Single(x * x + Single(z * z))) < one;
        }
        if (int32_t(Load32(at + 20)) <= old)
        {
            Store16(at, kNone);
            if (i == Load16(ring + kFirst))
                Store16(ring + kFirst, (i + 1) & kMask);
            else
                unused = i;
        }
        else if (same)
        {
            note = at;
            break;
        }
    }
    bool tells = true;
    // Yes: count it. If the last one is less than a second ago, the AI knows enough already
    if (note == 0)
    {
        if (unused == kNone)
        {
            // Put it at the end. If the ring is full, the first one is lost
            unused = Load16(ring + kEnd);
            const uint32_t end = (unused + 1) & kMask;
            Store16(ring + kEnd, end);
            if (end == Load16(ring + kFirst))
                Store16(ring + kFirst, (end + 1) & kMask);
        }
        note = Note(unused);
        Store16(note, what);
        Store16(note + 2, much);
        Store16(note + 4, 1);
        Copy(note + 8, where, 12);
        Store32(note + 20, now);
    }
    else
    {
        const int32_t count = int16_t(Load16(note + 4) + 1), when = int32_t(Load32(note + 20));
        Store16(note + 4, uint32_t(count));
        tells = when < aSecondAgo;
        // Tell all groups near by, once for each second
        if (tells)
            Copy(note + 8, where, 12);
        else
        {
            const double share = Single(one / Float(count)), rest = Single(one - share);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(note + 8 + i, Single(Real(where + i) * share + Single(Real(note + 8 + i) * rest)));
        }
    }
    if (tells)
        Call(ctx, base, object_tell_groups_nearby, kNone, who, 2u, 1u, note);
    return ctx.r3.u32;
})

// Starts the effects (dust, sparks) at all places where an object touches others, if it has none there yet.
//   In:  r3 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821131B8, object_begin_contact_effects, {
    constexpr uint32_t kEffectSize = 180, kNotThese = 6, kNeverHere = 2, kRoomPerSize = 0x820224F4;
    const uint32_t handle = ctx.r3.u32, object = Data(ctx, handle);
    if (Load32(object + 160) == kNone)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t materials = frame.Address(48), key = frame.Address(52), other = frame.Address(56), matrix = frame.Address(64);
    const uint32_t request = frame.Address(128);  // {.., +28 a place, ..}
    const uint32_t body = Body(Load32(object + 160));
    // Only for things that touch something, and only while they move
    if ((Load32(body + 4) >> 8 & 1) == 0 || !True(Call(ctx, base, physics_any_body_is_active, body)))
        return ctx.r3.u32;
    const uint32_t model = TagData(Load32(TagData(Load32(object)) + 64)), effects = TagData(Load32(model + 60));
    // Each contact {.., +1 and +2 which materials, +4 its effect}
    for (int32_t i = 0; i < int32_t(Load32(body + 120)); ++i)
    {
        const uint32_t contact = Load32(body + 116) + uint32_t(i) * 12;
        const int32_t first = Byte(contact + 1), second = Byte(contact + 2);
        Store16(materials, uint32_t(first));
        Store16(materials + 2, uint32_t(second));
        if (first == int32_t(kNotThese) || Load32(contact + 4) != kNone)
            continue;
        const int32_t which = Short(Call(ctx, base, physics_model_joint_get, effects, materials) + 112);
        if (which == -1)
            continue;
        // The tag can say that this pair has no effect
        const uint32_t kind = Load32(effects + 80) + uint32_t(which) * 28;
        bool allowed = true;
        for (int32_t k = 0; k < int32_t(Load32(kind + 8)); ++k)
        {
            const uint32_t pair = Load32(kind + 12) + uint32_t(k) * 36;
            if (Short(pair) != first || Short(pair + 2) != second)
                continue;
            allowed = (Load32(pair + 4) & kNeverHere) == 0;
            break;
        }
        if (!allowed)
            continue;
        const uint32_t own = Body(Load32(object + 160));
        Store16(request + 12, kNone);
        Store16(request + 24, kNone);
        // Which part of it touches what, and where?
        Call(ctx, base, property_lists_get_pair, body, uint32_t(i), key, other);
        const uint32_t part = Load32(key);
        Call(ctx, base, body_part_get_place, body, part, matrix);
        const uint32_t touched = Load32(other);
        Store16(frame.Address(6), Load16(kind + 2));
        Store32(frame.Address(12), matrix + 40);
        Store32(frame.Address(20), matrix + 4);
        Store32(frame.Address(28), kNone);
        Store32(frame.Address(36), materials);
        Call(ctx, base, record_64_initialize, request, 2u, 0u, handle, part, uint32_t(Load16(kind)), touched != kNone ? handle : kNone,
            touched);
        // One that is there already near by can be used for this, too
        uint32_t effect = Call(ctx, base, impact_array_find, body, request, 0u);
        if (effect == kNone)
        {
            Call(ctx, base, place_get_nearest_camera_distance, request + 28);
            Fractions(ctx, Single(ctx.f1.f64 * Real(kRoomPerSize)));
            if (!True(Call(ctx, base, decal_make_room, own, 0u, kNone)))
                continue;  // no room for one more
            effect = Call(ctx, base, impact_begin, request);
            Call(ctx, base, value_list_append, own, effect);
            if (effect == kNone)
                continue;
        }
        Store32(Load32(own + 116) + uint32_t(i) * 12 + 4, effect);
        const uint32_t data = TlsElement(ctx, tls::kImpacts, effect, kEffectSize);
        Store16(data + 12, Load16(data + 12) + 1);  // one more that uses it
    }
    return ctx.r3.u32;
})

// Light that comes from everywhere is kept as nine numbers for each color. Finds the one direction from which most of it comes, the color
// of a lamp there that is most like it, and how much of all the light such a lamp would explain.
//   In:  r3, r4, r5 the nine numbers of red, green and blue; r6 where the direction goes; r7 where the lamp's color goes; r8 where the
//        share goes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821761E8, light_find_main_direction, {
    constexpr uint32_t kFull = 0x82022850;  // 10.0
    const uint32_t red = ctx.r3.u32, green = ctx.r4.u32, blue = ctx.r5.u32, directionTo = ctx.r6.u32, colorTo = ctx.r7.u32;
    const uint32_t shareTo = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t lampAt = frame.Address(0);
    // The direction first, from all three colors
    Call(ctx, base, weighted_vector_combine_normalize, red, green, blue, directionTo);
    Call(ctx, base, sh_basis_weights, lampAt, 3u, directionTo);  // the nine numbers of a white lamp there
    double lamp[9];
    for (uint32_t i = 0; i < 9; ++i)
        lamp[i] = Real(lampAt + i * 4);
    const double zero = Real(kZero), one = Real(kOne), two = Real(kTwo), least = Real(kAlmostNothing);
    // How much of a color is like the lamp
    const auto Like = [&](uint32_t color) {
        double sum = Single(Real(color) * lamp[0]);
        for (uint32_t i = 1; i < 9; ++i)
            sum = Single(Real(color + i * 4) * lamp[i] + sum);
        return sum > zero ? sum : zero;
    };
    // How large the lamp's own numbers are, to divide by that; never by almost 0
    double size = Single(lamp[0] * lamp[0]);
    for (uint32_t i = 1; i < 9; ++i)
        size = Single(lamp[i] * lamp[i] + size);
    const double scale = Single(one / (size > least ? size : least));
    const double redLike = Like(red), greenLike = Like(green), blueLike = Like(blue), bright = Single(scale * greenLike);
    // The lamp's color
    StoreFloat(colorTo, Single(scale * redLike));
    StoreFloat(colorTo + 4, bright);
    StoreFloat(colorTo + 8, Single(scale * blueLike));
    // What the lamp leaves over, and all there is; looks only at green, which the eye sees best
    double g[9], squares[9];
    for (uint32_t i = 0; i < 9; ++i)
    {
        g[i] = Real(green + i * 4);
        squares[i] = Single(g[i] * g[i]);
    }
    double left = 0, all = Single(squares[1] * two);
    for (uint32_t i = 0; i < 9; ++i)
    {
        const double wrong = Single(bright * lamp[i] - g[i]);
        left = i == 0 ? Single(wrong * wrong) : Single(wrong * wrong + left);
        if (i != 1)
            all = Single(squares[i] * two + all);
    }
    // The share that is explained, 0 to 1. Four times by itself makes small ones much smaller
    double share = Real(kFull);
    if (all > least)
    {
        const double explained = Single(one - Single(left / all));
        share = Single(Single(Single(Single(explained * explained) * explained) * explained) * share);
    }
    StoreFloat(shareTo, share);
    return ctx.r3.u32;
})

// A unit looks at what it wants to hit: works out in which direction it has to aim so that the shot arrives where the target will be then,
// and pulls the triggers if it is near enough.
//   In:  r3 the target {which object, .., +8 since when it is too far away, .., +36 how far is too far, +40 from how far it shoots
//        differently, +44 after how many seconds}; r4 the unit
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820D7D58, unit_aim_at_target, {
    constexpr uint32_t kFirstTrigger = 0x100, kSecondTrigger = 0x200, kNarrow = 0x82058AF0;
    const uint32_t target = ctx.r3.u32, handle = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t direction = frame.Address(16), point = frame.Address(32);
    const uint32_t unit = Data(ctx, handle);
    bool first = false, second = false;
    // Without a target it only lets go of the triggers
    if (Load32(target) != kNone)
    {
        // From its eyes to the middle of the target: the direction, and how far it is
        const Vector there = ReadVector(Data(ctx, Load32(target)) + 32);
        Call(ctx, base, unit_get_head_position, handle, point);
        const Vector eyes = ReadVector(point);
        WriteVector(direction, {Single(there.x - eyes.x), Single(there.y - eyes.y), Single(there.z - eyes.z)});
        Call(ctx, base, vector3d_normalize, direction);
        const double far = ctx.f1.f64, limit = Real(target + 36), zero = Real(kZero);
        // Note since when it is too far away
        if (far < limit)
            Store32(target + 8, kNone);
        else if (Load32(target + 8) == kNone)
            Store32(target + 8, Now(ctx));
        // Which trigger?
        const double secondFrom = Real(target + 40), secondAfter = Real(target + 44);
        // The second one from a certain distance on, or if it was too far away for a certain time. Else the first
        if (secondFrom != zero && !(far < secondFrom))
            second = true;
        else if (const uint32_t since = Load32(target + 8); secondAfter != zero && since != kNone)
            second = int32_t(Now(ctx) - since) >
                     ppc::Fctiwz(Single(Float(TicksPerSecond(ctx)) * secondAfter + Real(kHalf)));
        if (!second)
            first = far > limit;
        if (far > zero)
        {
            const uint32_t now = Data(ctx, handle);
            // Which weapon does it hold? Without one it aims straight at the target
            if (const int32_t place = Byte(now + 602); place != -1)
                if (const uint32_t weapon = Load32(now + uint32_t(place + 152) * 4); weapon != kNone)
                {
                    // How long will the shot fly, and where is the target then?
                    Fractions(ctx, far);
                    Call(ctx, base, weapon_barrel_get_projectile_travel_time, weapon, uint32_t(second));
                    const double time = ctx.f1.f64;
                    // How fast the target moves, times that long, is where it will be
                    Call(ctx, base, object_get_velocities, Load32(target), point, 0u);
                    const Vector moves = ReadVector(point);
                    WriteVector(direction, {Single(Single(Single(moves.x * time) + there.x) - eyes.x),
                                            Single(Single(Single(moves.y * time) + there.y) - eyes.y),
                                            Single(Single(Single(moves.z * time) + there.z) - eyes.z)});
                    Call(ctx, base, vector3d_normalize, direction);
                }
            // Aim there. The other consoles must be told (0x8000 = that it aims in another direction)
            Copy(unit + 1896, direction, 12);
            Call(ctx, base, object_changed, handle, 0x8000u);
            // It doesn't shoot before it has turned there
            const Vector aim = ReadVector(direction);
            const double along = Single(aim.x * Real(unit + 424) + Single(Real(unit + 432) * aim.z + Single(Real(unit + 428) * aim.y)));
            Fractions(ctx, std::bit_cast<double>(Load64(kNarrow)));
            Call(ctx, base, math_cosine);
            if (along < Single(ctx.f1.f64))
                first = second = false;
        }
    }
    const auto SetTrigger = [&](uint32_t bit, bool on) {
        const uint32_t bits = Load16(unit + 1096);
        Store16(unit + 1096, on ? bits | bit : bits & ~bit);
    };
    // The two triggers, and that both have changed
    SetTrigger(kFirstTrigger, first);
    SetTrigger(kSecondTrigger, second);
    Call(ctx, base, object_changed, handle, 0x4000u);
    return ctx.r3.u32;
})

// Gets the graphics chip ready to draw the picture, which is so large that it is drawn in several pieces, one below the other. Tells the
// shaders how large a piece is, and where it begins.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216CEC0, renderer_begin_pieces, {
    constexpr uint32_t kLayouts = 0x82025508, kLayoutSize = 152;
    constexpr uint32_t kWholePicture = 0x82833078, kSurface = surfaces::kNormal;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t shares = frame.Address(16), zeros = frame.Address(32), background = frame.Address(48), pieceShares = frame.Address(64);
    const double one = Real(kOne), half = Real(kHalf), zero = Real(kZero);
    // How large one point is, and half of that
    const auto StoreShares = [&](uint32_t to, double width, double height) {
        const double x = Single(one / width), y = Single(one / height);
        StoreFloat(to, x);
        StoreFloat(to + 4, y);
        StoreFloat(to + 8, Single(x * half));
        StoreFloat(to + 12, Single(y * half));
    };
    if (!True(Call(ctx, base, renderer_draws_in_pieces)))
    {
        // In one piece
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(zeros + i, zero);
        StoreShaderRow(7744, zeros, 8, 36);
        const double width = Float(int32_t(Load32(Call(ctx, base, drawing_table_find_entry, kWholePicture, kSurface) + 68)));
        const double height = Float(int32_t(Load32(Call(ctx, base, drawing_table_find_entry, kWholePicture, kSurface) + 72)));
        StoreShares(shares, width, height);
        StoreShaderRow(7760, shares, 8, 36);
        return ctx.r3.u32;
    }
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(background + i, zero);
    // How it is cut {how many pieces, .., +8 four numbers for each: left, top, right, bottom}
    const uint32_t layout = kLayouts + (Load32(kSmoothingKind) * 6 + Load32(kPieceLayout)) * kLayoutSize, pieces = layout + 8;
    const int32_t count = int32_t(Load32(layout));
    Fractions(ctx, one);
    // Tell the chip about the pieces. It then draws everything once for each
    Call(ctx, base, D3DDevice_BeginTiling, Load32(kDevice), 1u, uint32_t(count), pieces, background, 0u, 0u);
    const uint32_t device = Load32(kDevice);
    Store64(device + 8, Load64(device + 8) & ~(uint64_t(1) << 36));
    StoreShares(pieceShares, Float(int32_t(Load32(pieces + 8) - Load32(pieces))), Float(int32_t(Load32(pieces + 12) - Load32(pieces + 4))));
    if (count > 0)
        for (uint32_t i = 0; i < uint32_t(count); ++i)
        {
            // These numbers are only for this one piece
            Call(ctx, base, device_set_visible_parts, Load32(kDevice), i < 16 ? 3u << i * 2 : 0u);
            const uint32_t numbers = Call(ctx, base, device_begin_corners, Load32(kDevice), 1u, 108u, 4u);
            Call(ctx, base, memory_fill, numbers, 0u, 64u);
            StoreFloat(numbers, Float(int32_t(Load32(pieces + i * 16))));
            StoreFloat(numbers + 4, Float(int32_t(Load32(pieces + i * 16 + 4))));
            Copy(numbers + 16, pieceShares, 16);
        }
    Call(ctx, base, device_set_visible_parts, Load32(kDevice), 0u);
    return ctx.r3.u32;
})

// An AI character is told by another one about an enemy, or about a player who shot at them, and remembers it.
//   In:  r3 the character; r4 what it is told about, among the things that the other one knows, or -1; r5 the other one, or -1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82514BD8, actor_hear_about_enemy, {
    constexpr uint32_t kTargetSize = 196, kPlayerSize = 880, kUnits = 4099, kLongAgo = 0x820242D4;
    constexpr int32_t kFighting = 6;
    const uint32_t handle = ctx.r3.u32, propHandle = ctx.r4.u32, other = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t prop = propHandle != kNone ? TlsElement(ctx, kProps, propHandle, kPropSize) : 0;
    // It hears of an enemy: so it no longer waits for the order to attack
    Call(ctx, base, actor_end_waiting, handle);
    if (prop != 0 && Load8(TlsElement(ctx, kTargets, Load32(prop + 12), kTargetSize) + 43) != 0)
    {
        // The other one sees it now
        const uint32_t ticks = uint32_t(int32_t(int16_t(ppc::Fctiwz(Single(Float(TicksPerSecond(ctx)) + Real(kHalf))))));
        Call(ctx, base, actor_learn_about_object, handle, Load32(prop + 16), 3u, 1u, ticks, propHandle, kNone, kNone);
        const uint32_t known = Call(ctx, base, prop_reference_position, TlsElement(ctx, kProps, propHandle, kPropSize));
        Store8(known + 104, 1);
        return ctx.r3.u32;
    }
    uint32_t teller = other != kNone ? Actor(ctx, other) : 0;
    if (prop == 0 && teller == 0)
        return ctx.r3.u32;
    const uint32_t object = Data(ctx, prop != 0 ? Load32(prop + 16) : Load32(teller + 20));
    if (object == 0)
        return ctx.r3.u32;
    if (const uint32_t player = Load32(object + 380); player != kNone)
    {
        // It is a player's body: whom did that player hurt last, and is that not too long ago?
        const uint32_t data = TlsElement(ctx, kPlayers, player, kPlayerSize), hurt = Load32(data + 656);
        if (hurt == kNone)
            return ctx.r3.u32;
        const uint32_t ticks = ToWhole(Single(Float(TicksPerSecond(ctx)) * Real(kLongAgo) + Real(kHalf)));
        if (int32_t(ticks + Load32(data + 660)) < int32_t(Now(ctx)))
            return ctx.r3.u32;
        if (Call(ctx, base, object_try_and_get_and_verify_type, hurt, kNone) == 0
            || (ShiftBit(Load8(ObjectEntry(ctx, hurt) + 3)) & kUnits) == 0) return ctx.r3.u32;
        const uint32_t side = uint32_t(Short(Actor(ctx, handle) + 32));
        if (True(Call(ctx, base, teams_are_enemies, side, Load32(Data(ctx, hurt) + 376))))
            Call(ctx, base, actor_learn_about_object, handle, Load32(data + 656), 1u, kNone, 0u, kNone, kNone, kNone);
        return ctx.r3.u32;
    }
    // It is another character: whom does that one fight?
    const uint32_t owner = Load32(object + 364);
    if (owner == kNone)
        return ctx.r3.u32;
    if (teller == 0)
        teller = Actor(ctx, owner);
    const uint32_t enemy = Load32(teller + 1196);
    if (Short(teller + 770) < kFighting || enemy == kNone)
        return ctx.r3.u32;
    // The last two are leftovers in the original, which are passed on
    Call(ctx, base, actor_learn_about_object, handle, Load32(TlsElement(ctx, kProps, enemy, kPropSize) + 16), 1u, kNone, 0u, kNone, owner,
        enemy);
    return ctx.r3.u32;
})

// Works out how a character is turned while it leaps from one surface to another (such as from the floor to a wall): it goes over from how
// it stood to how it will land, by how much of the way it has gone.
//   In:  r3 the character
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8238D7F8, biped_update_turn_in_leap, {
    constexpr uint32_t kBase = 0x82022514, kPowerOfMiddle = 0x82000C68, kPowerOfAll = 0x82000CE0, kNoTurn = 0x8203AAA8;
    // The leap {.., +8, +24, +40 and +56 four ways to be turned, +72 the result, .., +220 how much of the way is done,
    // +224, +228 and +232 how much of three of them, +236 whether it goes the long way around, +237 whether it leaps}
    const uint32_t handle = ctx.r3.u32, biped = Data(ctx, handle), leap = biped + uint32_t(Short(biped + 358));
    const uint32_t tag = TagData(Load32(biped));
    // It doesn't leap
    if (Load8(leap + 237) == 0)
        return 1;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t turn = frame.Address(0), matrix = frame.Address(16), bent = frame.Address(80), back = frame.Address(144);
    // Where is it now, and how much of its way has it done (0 to 1)?
    Call(ctx, base, object_get_world_matrix, handle, matrix);
    const double radius = Real(tag + 920), zero = Real(kZero), half = Real(kHalf), two = Real(kTwo);
    Fractions(ctx, radius);
    Call(ctx, base, bent_part_get_fraction, leap, matrix);
    const double done = ClampToUnit(ctx.f1.f64);
    StoreFloat(leap + 220, done);
    // How much of each turn counts: at first only the one for the beginning
    StoreFloat(leap + 228, zero);
    StoreFloat(leap + 232, zero);
    StoreFloat(leap + 224, Real(kBase));
    const auto Power = [&](double value, uint32_t power) {
        Fractions(ctx, value, std::bit_cast<double>(Load64(power)));
        Call(ctx, base, game_pow);
        return Single(ctx.f1.f64);
    };
    if (done > zero)
    {
        // How far from the middle of the way: one extra turn belongs to its first half, one to the second
        const double away = Power(ClampToUnit(std::fabs(Single(Single(done - half) * two))), kPowerOfMiddle);
        const bool less = done < half;
        StoreFloat(leap + 232, less ? zero : ClampToUnit(away));
        StoreFloat(leap + 224, less ? ClampToUnit(Single(away * Real(kBase))) : zero);
        StoreFloat(leap + 228, Power(done, kPowerOfAll));
    }
    // Goes from one way to be turned to another, by some part of it, and makes the result a clean turn again
    const auto Mix = [&](uint32_t from, uint32_t to, double much) {
        Fractions(ctx, much);
        Call(ctx, base, quaternion_interpolate, from, to, 0u, turn);
        Call(ctx, base, quaternion_normalize, turn);
    };
    // From how it stood to how it will land, the short or the long way around, then the two extra turns
    Copy(turn, kNoTurn, 16);
    if (Load8(leap + 236) == 0)
        Mix(leap + 24, leap + 40, Real(leap + 228));
    else
    {
        Fractions(ctx, Real(leap + 228));
        Call(ctx, base, quaternion_mix, leap + 24, leap + 40, 0u, turn);
    }
    if (Real(leap + 224) > zero)
        Mix(turn, leap + 8, Real(leap + 224));
    if (Real(leap + 232) > zero)
        Mix(turn, leap + 56, Real(leap + 232));
    // It turns around a point above its feet, at the height of its radius
    Call(ctx, base, matrix4x3_inverse, matrix, back);
    Call(ctx, base, matrix3x3_from_quaternion, bent + 4, turn);
    StoreFloat(bent, Real(matrix));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(bent + 40 + i, Single(Real(matrix + 28 + i) * radius + Real(matrix + 40 + i)));
    // Keep the result as the character itself sees it: a turn and a place
    Call(ctx, base, matrix4x3_multiply, back, bent, matrix);
    Call(ctx, base, matrix4x3_to_orientation, matrix, leap + 72);
    return 1;
})

// Gives the shaders all numbers that one band of a beam (a laser, lightning) needs: how it is cut, its size, how its pictures move.
//   In:  r3 the band {.., +4 its beam}; r4 the shader; r5 the band's own numbers; r6 how many points it has
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82465C48, beam_set_shader_numbers, {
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
    Call(ctx, base, shader_set_numbers, shader, Load32(shader + 4) + 24, rows);
    return ctx.r3.u32;
})
