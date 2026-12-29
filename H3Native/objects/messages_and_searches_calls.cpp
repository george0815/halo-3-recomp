// Larger functions from many places: messages on the screen, texts and pictures of the menus, what an AI character looks for,
// contacts between objects, the camera for the graphics chip, and what another console has sent about the players.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/motor_names.h"
#include "types/mixing_boards.h"
#include "types/simulation_kinds.h"
#include "types/speech_names.h"
#include "types/variables_ai.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/string_names.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace motor_states = h3::native::motor_states;
namespace mixing_boards = h3::native::mixing_boards;
namespace simulation = h3::native::simulation;  // how this console works together with others

PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82088B10, resource_loader_hold_for_thread);
H3_GAME_FUNCTION(82088D50, thread_scratch_release);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209E400, real_rectangle3d_contains_point);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820A6A28, network_events_handle);
H3_GAME_FUNCTION(820A8828, unit_control_apply);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFAF0, prop_reference_get_visibility_record);
H3_GAME_FUNCTION(820B19D8, object_get_ai_place);
H3_GAME_FUNCTION(820B35E0, object_stands_still_allowed);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B8070, object_get_aim_point);
H3_GAME_FUNCTION(820BEFB0, actor_get_current_grenade_properties);
H3_GAME_FUNCTION(820C1188, target_find_way_place);
H3_GAME_FUNCTION(820C3EC0, actor_get_grenade_delay);
H3_GAME_FUNCTION(820C4370, tick_part_of_second);
H3_GAME_FUNCTION(820C4510, actor_squad_task_recently_started);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820DC250, record36_initialize);
H3_GAME_FUNCTION(820DC840, object_write_down_animation);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820DF668, physics_any_body_is_active);
H3_GAME_FUNCTION(820E2080, animation_state_movement_open);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E3F98, object_refresh_contacts);
H3_GAME_FUNCTION(820E4140, object_get_function_value);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820EA558, tag_function_evaluate);
H3_GAME_FUNCTION(820EAA18, function_interpolate_linear);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F26B0, quaternion_get_axis_angle);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820F6478, object_definition_sample_count);
H3_GAME_FUNCTION(820F6D30, effect_new_data_initialize);
H3_GAME_FUNCTION(820F6DD8, effect_make);
H3_GAME_FUNCTION(820F8140, effect_mark_stopping);
H3_GAME_FUNCTION(820FBB18, object_count_stuck_on_carrier);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(8210AC98, model_bend_limb_to_target);
H3_GAME_FUNCTION(8210F2F8, animation_event_cursor_next);
H3_GAME_FUNCTION(8210F950, animation_search_next);
H3_GAME_FUNCTION(821109A0, objects_remove_forge_parts);
H3_GAME_FUNCTION(821131B8, object_begin_contact_effects);
H3_GAME_FUNCTION(82119EA0, player_get_representation);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(8212BB80, weapon_get_next_zoom_level);
H3_GAME_FUNCTION(82133868, motion_tracker_shows_object);
H3_GAME_FUNCTION(82133A60, motion_tracker_update_object);
H3_GAME_FUNCTION(821370D8, motion_tracker_add_object);
H3_GAME_FUNCTION(82147BC8, device_wait_for_place);
H3_GAME_FUNCTION(82149D40, particle_system_step);
H3_GAME_FUNCTION(82149ED8, effect_update_systems);
H3_GAME_FUNCTION(82149FF0, particle_system_step_places);
H3_GAME_FUNCTION(8214B438, particle_system_end_places);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214CEC0, vertex_buffer_use);
H3_GAME_FUNCTION(8214D770, device_wait_and_set_texture);
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(8214DAB8, device_end_writing_memory);
H3_GAME_FUNCTION(8214E7F0, vertex_shader_set_rows);
H3_GAME_FUNCTION(8214E9B8, draw_shapes);
H3_GAME_FUNCTION(82152520, matrix4x4_multiply_matrix4x3);
H3_GAME_FUNCTION(82152D40, texture_camera_get);
H3_GAME_FUNCTION(8215DF78, surface_get_light);
H3_GAME_FUNCTION(82162240, sh_basis_weights);
H3_GAME_FUNCTION(8216CA48, shader_set_atmosphere);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(82170020, render_globals_reset);
H3_GAME_FUNCTION(82174830, material_choose);
H3_GAME_FUNCTION(821822D0, light_volume_set_numbers);
H3_GAME_FUNCTION(82182520, light_volume_send_draw_counts);
H3_GAME_FUNCTION(82189420, text_writer_create);
H3_GAME_FUNCTION(82189688, font_get);
H3_GAME_FUNCTION(821898A0, scissor_set_rectangle);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(82189A10, text_draw);
H3_GAME_FUNCTION(8218A350, text_get_size);
H3_GAME_FUNCTION(8218B400, text_draw_all);
H3_GAME_FUNCTION(8218B750, quad_list_add);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821D67A0, game_memory_before_saving);
H3_GAME_FUNCTION(821D6890, game_state_change_tell_first);
H3_GAME_FUNCTION(821D8BC0, game_consoles_change);
H3_GAME_FUNCTION(821FC968, object_play_sound_at_marker);
H3_GAME_FUNCTION(8221A048, game_difficulty_get_real_value);
H3_GAME_FUNCTION(8221A520, bits_count_set);
H3_GAME_FUNCTION(82233C90, vector_pair_set_with_axes);
H3_GAME_FUNCTION(8223E4B8, damage_response_start_for_users);
H3_GAME_FUNCTION(822488C8, body_note_contact);
H3_GAME_FUNCTION(822605B0, named_lock_take);
H3_GAME_FUNCTION(8228AD38, line_test_with_result);
H3_GAME_FUNCTION(822B42B0, effect_inputs_refresh);
H3_GAME_FUNCTION(822B5990, contrail_add_profiles_split);
H3_GAME_FUNCTION(822B6018, effect_property_evaluate);
H3_GAME_FUNCTION(822FBCB0, animation_get_movement_at_frame);
H3_GAME_FUNCTION(8231A950, object_connect_to_map);
H3_GAME_FUNCTION(8231ABC8, object_disconnect_from_map);
H3_GAME_FUNCTION(8231E8C0, object_include_in_sphere);
H3_GAME_FUNCTION(8232FA38, partner_get_box);
H3_GAME_FUNCTION(82347760, unit_begin_usual_movement);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82358270, unit_begin_task);
H3_GAME_FUNCTION(823607B0, unit_update_moving_animation);
H3_GAME_FUNCTION(8236D508, unit_state_change);
H3_GAME_FUNCTION(823944E8, giant_choose_animation);
H3_GAME_FUNCTION(823D4260, player_apply_motion);
H3_GAME_FUNCTION(8240A4D8, simulation_event_send);
H3_GAME_FUNCTION(82454F20, resource_table_get);
H3_GAME_FUNCTION(8245A200, vertex_buffer_lock);
H3_GAME_FUNCTION(8245A268, vertex_buffer_unlock);
H3_GAME_FUNCTION(82463F88, second_render_state_get_vertex_shader_constants);
H3_GAME_FUNCTION(82464008, light_volume_shader_find_numbers);
H3_GAME_FUNCTION(82518400, actor_path_get_length);
H3_GAME_FUNCTION(82525488, creature_step);
H3_GAME_FUNCTION(82526458, actor_flight_sway_update);
H3_GAME_FUNCTION(825267D8, creature_impulse_record_set);
H3_GAME_FUNCTION(8252A740, behavior_scarab_search_decide);
H3_GAME_FUNCTION(825530F0, actor_learn_about_object);
H3_GAME_FUNCTION(825598B8, moving_cover_make);
H3_GAME_FUNCTION(82559E90, table_408_find);
H3_GAME_FUNCTION(82559F28, actor_use_moving_cover);
H3_GAME_FUNCTION(82559FA0, actor_leave_moving_cover);
H3_GAME_FUNCTION(8255A020, place_is_still_good);
H3_GAME_FUNCTION(8255A1B8, actor_set_conversation_target);
H3_GAME_FUNCTION(8255A230, actor_is_beside_slow_object);
H3_GAME_FUNCTION(82564ED8, actor_say_for_clump);
H3_GAME_FUNCTION(82569818, object_get_way_place);
H3_GAME_FUNCTION(8256FF70, actor_try_throwing_grenade);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(825A3DF0, D3DDevice_BlockUntilIdle);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);

namespace
{
    namespace vertex_types = h3::native::vertex_types;  // what is known about each corner
    namespace shaders = h3::native::shaders;  // the game's own shaders
    namespace entry_points = h3::native::entry_points;  // ways of drawing
    using namespace h3::native::objects::call_helpers;
    namespace speech = h3::native::speech;
    using h3::native::ai::wishes::LookAt;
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
    using objects::TruncateToInt32;

    constexpr uint32_t kAlmostZero = 0x8203AA78;  // 0.001: smaller numbers count as 0
    constexpr uint32_t kIteratorReady = 0x86868686;  // marks a search that was prepared

    // Whole numbers with the nearest float
    double Float(int64_t value) { return Single(double(value)); }

    // Three numbers to their place in memory
    void StoreVector(uint32_t to, double x, double y, double z)
    {
        StoreFloat(to, x);
        StoreFloat(to + 4, y);
        StoreFloat(to + 8, z);
    }

    // x * x + y * y + z * z, added in the order of the original: every step is rounded, so the order matters
    double SquaredLength(double x, double y, double z)
    {
        return Single(y * y + Single(x * x + Single(z * z)));
    }

    // Which body of the physics an object has
    uint32_t BodyOf(uint32_t data) { return Element(Load32(kPhysicsBodies), Load32(data + 160), 144); }

    // An AI character notes what it is about to do in one of eight records. Gives the one with this number, or 0
    uint32_t PlanOf(uint32_t actor, uint32_t which)
    {
        const int32_t index = int16_t(which);
        if (index < 0 || index >= 8)
            return 0;
        return actor + Short(actor + (index + 314) * 2) + 116;
    }

    // -1, 0 or 1
    int32_t Sign(double value) { return value == 0.0 ? 0 : value < 0.0 ? -1 : 1; }
}

// Writes a line of text to one of the 32 named places for texts that are shown while the game is being made.
//   In:  r3 its name; r4 the text with places for values, or 0 for an empty one; r5.. the values
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A3EA0, status_line_print, {
    // Each entry: a name of 256 characters, then the text, of 512
    constexpr uint32_t kCount = 32, kSize = 768, kNameSize = 256, kTextSize = 512, kEmpty = 0x820009C0;
    const uint32_t name = ctx.r3.u32, form = ctx.r4.u32, list = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 608);
    const uint32_t text = frame.Address(16);
    // Put the values into the text
    if (form == 0)
        Call(ctx, base, csstrncpy, text, kEmpty, kTextSize);
    else
        Call(ctx, base, text_format_values, text, kTextSize - 1, form, list);
    Store8(text + kTextSize - 1, 0);  // the end, also if it was too long
    // Is there a line with this name?
    uint32_t line = 0;
    uint32_t result = 0;
    for (uint32_t i = 0; i < kCount && line == 0; ++i)
    {
        result = Call(ctx, base, game_strncmp, kStatusLines + i * kSize, name, kNameSize);
        if (result == 0)
            line = kStatusLines + i * kSize;
    }
    if (line == 0)
    {
        if (form == 0)
            return result;  // nothing to make empty
        // No: take the first one without a name
        for (uint32_t i = 0; i < kCount && line == 0; ++i)
            if (Load8(kStatusLines + i * kSize) == 0)
                line = kStatusLines + i * kSize;
        if (line == 0)
            return result;  // all are in use
        Call(ctx, base, csstrncpy, line, name, kNameSize);
        Store8(line + kNameSize - 1, 0);
    }
    if (form == 0)
    {
        // No text: the line is free again
        Call(ctx, base, csstrncpy, line, kEmpty, kNameSize);
        Store8(line + kNameSize - 1, 0);
    }
    result = Call(ctx, base, csstrncpy, line + kNameSize, form != 0 ? text : kEmpty, kTextSize);
    Store8(line + kNameSize + kTextSize - 1, 0);
    return result;
})

// Adds a picture of a character of the text (or another small picture) to a list of rectangles, cut off at the edges of the
// area where drawing is allowed.
//   In:  r3 the list {.., +256 who draws it, +260 passed on, +264 the left, right, top and bottom edge}; r4 to r6 which picture;
//        f1, f2 where it goes; f3, f4 where it begins in the picture; f5, f6 its size
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218B558, quad_list_add_picture, {
    const uint32_t list = ctx.r3.u32;
    const double x = ctx.f1.f64, y = ctx.f2.f64, fromX = ctx.f3.f64, fromY = ctx.f4.f64, wide = ctx.f5.f64, high = ctx.f6.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t which = frame.Address(0), source = frame.Address(16), place = frame.Address(32);
    const uint32_t found = Call(ctx, base, resource_table_get, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, 1u, 0u, which);
    if (!True(found))
        return found;
    // Where it goes: left, right, top, bottom
    const double right = Single(x + wide), bottom = Single(y + high), width = Single(right - x), height = Single(bottom - y);
    const uint32_t picture = kLetters + Load32(which) * 20;
    // Where it comes from
    const double sourceX = Single(Float(Short(picture + 16)) + fromX), sourceY = Single(Float(Short(picture + 18)) + fromY);
    const double sourceBottom = Single(sourceY + high), sourceRight = Single(sourceX + wide);
    if (ppc::Fctiwz(width) <= 0)
        return found;
    // Nothing to do if all of it is outside
    const double leftEdge = Real(list + 264), rightEdge = Real(list + 268), topEdge = Real(list + 272), bottomEdge = Real(list + 276);
    if (right < leftEdge || x > rightEdge || bottom < topEdge || y > bottomEdge)
        return found;
    // Which part of it is inside, from 0 to 1 in both directions
    double firstX = Real(kZero), lastX = Real(kOne), firstY = firstX, lastY = lastX;
    if (x < leftEdge)
        firstX = Single(Single(leftEdge - x) / width);
    if (right > rightEdge)
        lastX = Single(Single(rightEdge - x) / width);
    if (y < topEdge)
        firstY = Single(Single(topEdge - y) / height);
    if (bottom > bottomEdge)
        lastY = Single(Single(bottomEdge - y) / height);
    // Cut off the same part of the place and of the picture
    const double sourceHeight = Single(sourceBottom - sourceY), sourceWidth = Single(sourceRight - sourceX);
    StoreFloat(place, Single(width * firstX + x));
    StoreFloat(place + 4, Single(width * lastX + x));
    StoreFloat(place + 8, Single(height * firstY + y));
    StoreFloat(place + 12, Single(height * lastY + y));
    StoreFloat(source, Single(sourceWidth * firstX + sourceX));
    StoreFloat(source + 4, Single(sourceWidth * lastX + sourceX));
    StoreFloat(source + 8, Single(sourceHeight * firstY + sourceY));
    StoreFloat(source + 12, Single(sourceHeight * lastY + sourceY));
    ctx.f1.f64 = Real(list + 260);
    return Call(ctx, base, quad_list_add, Load32(list + 256), source, place);
})

// Makes the new parts of a trail (smoke, a contrail) for this step: as many as its rate says, spread evenly over the way that
// its source has moved.
//   In:  r3 the source {.., +16 which kind, +20 (short) its place, +24 bits, .., +40 what is left over from the last step,
//        +44 where it was, .., +60 the rate}; f1 the time; r5 (byte) 1 to fix the last point,
//        0 to let it move along; r6 the state for calculating its numbers
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B5B08, contrail_emitter_step, {
    const uint32_t emitter = ctx.r3.u32, isFixed = ctx.r5.u32, state = ctx.r6.u32;
    const double time = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t way = frame.Address(0);
    const uint32_t place = TlsElement(ctx, tls::kContrails, Load32(emitter + 20), 96);
    const auto Effect = [&] { return TlsElement(ctx, tls::kContrailSystems, Load32(place + 8), 48); };
    // What this kind of trail looks like
    const uint32_t definition = Load32(TagData(Load32(Effect() + 16)) + 4) + Load32(emitter + 16) * 620;
    // How far it has moved, and in which direction
    StoreVector(way, Single(Real(place + 60) - Real(emitter + 44)), Single(Real(place + 64) - Real(emitter + 48)),
                Single(Real(place + 68) - Real(emitter + 52)));
    Call(ctx, base, vector3d_normalize, way);
    double left = ctx.f1.f64;
    const auto MustMove = [&] { return (Load32(emitter + 24) >> 1 & 1) != 0; };
    if (MustMove() && !(left > Real(kAlmostNothing)))
        return ctx.r3.u32;
    const uint32_t kind = Load8(Effect() + 9);
    // The state may still have the numbers of another source: forget them
    if (Load32(state + 8) != emitter)
    {
        const uint32_t known = Load32(state + 80);
        Store32(state + 8, emitter);
        Store32(state + 80, known & ~0x600u);
        Call(ctx, base, effect_inputs_refresh, state, 1536u);
    }
    // How many parts the time is worth, with what was left over
    Call(ctx, base, effect_property_evaluate, definition + 36, state);
    const double rate = ctx.f1.f64, one = Real(kOne);
    double parts = Single(rate * time + Real(emitter + 40));
    StoreFloat(emitter + 60, rate);
    StoreFloat(emitter + 40, parts);
    // Each gets the same share of the way. It is worked out once: again for each part, it would be rounded differently, and the
    // trail's points would lie a tiny bit off
    const double share = Single(left / parts);
    while (!(parts < one))
    {
        ctx.f1.f64 = share;
        Call(ctx, base, contrail_add_profiles_split, emitter, kind, state, 0u, way);
        parts = Single(Real(emitter + 40) - one);
        StoreFloat(emitter + 40, parts);
        left = Single(left - share);
    }
    // The rest of the way
    if (MustMove() && !(left > Real(kAlmostNothing)))
        return ctx.r3.u32;
    ctx.f1.f64 = left;
    return Call(ctx, base, contrail_add_profiles_split, emitter, kind, state, True(isFixed) ? 0u : 1u, way);
})

// Lets an object feel an effect that isn't at one place, for example while it lies in something hot: it takes the damage, or
// the player only sees and feels it.
//   In:  r3 object; r4 the effect's tag (damage, or how the player's screen reacts); f1 how strong it is
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8232CFE0, object_feel_damage_effect, {
    constexpr uint32_t kDamage = 0x6A707421, kReaction = 0x64726466;  // 'jpt!' and 'drdf', which kind of tag it is
    const uint32_t object = ctx.r3.u32, tag = ctx.r4.u32;
    const double strength = ctx.f1.f64;
    const uint32_t group = Load32(Load32(Load32(kTagTable) + 4) + uint32_t(Short(Load32(kTagAddresses) + uint32_t(int16_t(tag)) * 8)) * 16);
    const bool isNetworkClient = Byte(TlsSlot(ctx, kGame) + 20) == 4;  // another console decides who is hurt
    const uint32_t data = Data(ctx, object);
    GuestFrame frame(ctx, base, 240);
    if (isNetworkClient || group == kReaction)
    {
        // Only what the player sees. It comes from the front, and nobody did it
        const uint32_t direction = frame.Address(16), who = frame.Address(32);
        Store32(who, kNone);
        Store32(who + 4, kNone);
        Store8(who + 8, 0xFF);
        for (uint32_t i = 9; i < 12; ++i)
            Store8(who + i, 0);
        Store8(frame.Address(7), 0);
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(direction + i, Load32(data + 424 + i) ^ 0x80000000);
        ctx.f1.f64 = strength;
        ctx.f2.f64 = strength;
        return Call(ctx, base, damage_response_start_for_users, object, kNone, tag, who, direction, direction + 4, 0u, 0u);
    }
    if (group != kDamage)
        return h3::native::game::tls::kObjects;  // a leftover
    // Damage from the front, at the object's middle
    const uint32_t damage = frame.Address(48);
    Store16(frame.Address(176), 0xFFFF);
    Call(ctx, base, object_placement_data_initialize, damage, tag);
    Store32(damage + 4, Load32(damage + 4) | 8);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(damage + 60 + i, Load32(data + 424 + i) ^ 0x80000000);
    StoreFloat(damage + 84, strength);
    Copy(damage + 48, data + 32, 12);
    Copy(damage + 36, data + 32, 12);
    return Call(ctx, base, object_cause_damage, damage, object, kNone, kNone, kNone, 0u);
})

// Finds out how much room a text needs on the screen, by going through it as if it were drawn.
//   In:  r3 where the result goes {.., +44 the kind of letters, +48 how it is placed, +52 the left, right, top and bottom edge, ..,
//        +84 (what was drawn before)}; r4 the text; r5 the number of the letters; r6 (byte) 1 for a shadow; r8 0, or four numbers
//        for its color; f1 passed on
//   Out: r3 1 if anything can be seen
// (name unconfirmed)
H3_REPLACE_INT(8249DE08, interface_text_measure, {
    constexpr uint32_t kNoDrawing = 0x820010B0;     // the functions of something that doesn't draw
    const uint32_t result = ctx.r3.u32, text = ctx.r4.u32, letters = ctx.r5.u32, shadow = ctx.r6.u32, color = ctx.r8.u32;
    const double passedOn = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    const uint32_t edges = frame.Address(0), way = frame.Address(8), writer = frame.Address(48);
    Store32(result + 84, 0);
    Call(ctx, base, text_writer_create, writer);
    Call(ctx, base, font_lock_holder_create, way);
    // An area that is large enough for everything: {bottom, right.., top, left}
    Store16(edges + 2, 0);
    Store16(edges, 0);
    Store16(edges + 6, 1000);
    Store16(edges + 4, 1000);
    // There are only so many kinds of letters
    const int32_t wanted = int32_t(letters);
    const uint32_t kind = wanted <= 0 ? 0 : wanted >= 10 ? 10 : letters;
    Store32(writer + 8, kind);
    Store32(writer + 12, Call(ctx, base, font_get, kind));
    Store32(writer + 256, result);
    Store32(writer + 16, kNone);
    Store32(writer + 20, True(shadow) ? 2 : 0);
    Call(ctx, base, scissor_set_rectangle, writer, edges);
    StoreFloat(writer + 260, passedOn);
    if (color != 0)
        Copy(writer + 264, color, 16);
    uint32_t seen = 0;
    if (True(Call(ctx, base, text_draw, writer, way, text, letters)))
    {
        // Go through it. `edges` then has the room it needs
        Call(ctx, base, text_get_size, writer, way, text, edges, frame.Address(16));
        Call(ctx, base, text_draw_all, writer, way, text);
        StoreFloat(result + 52, Float(Short(edges + 2)));
        StoreFloat(result + 56, Float(Short(edges + 6)));
        StoreFloat(result + 60, Float(Short(edges)));
        StoreFloat(result + 64, Float(Short(edges + 4)));
        const uint32_t usual = Load8(kLetterStore) != 0 ? Load32(kLetterStore + 28) : kNone;
        Store32(result + 48, 3);
        Store32(result + 44, usual);
        seen = 1;
    }
    Store32(way, kNoDrawing);
    Call(ctx, base, font_lock_release, way + 4);
    return seen;
})

// Applies what came from another console about the players and the game: how each player's character moves, what each player
// does, and the game's own changes.
//   In:  r3 the update {.., +4 (short) bits, .., +1872 one bit for each of 16 characters, +1876 the characters,
//        +1940 how each moves (124 bytes), .., +3924 (byte) 1 if there is a change of the game at +3928, .., +4028 one bit for
//        each of 16 players, +4032 what each does (72 bytes), .., +5232 and +5260 two lists of changes}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A6830, simulation_update_apply, {
    constexpr uint32_t kMoving = 4099;         // the types of objects that can be a player's character
    const uint32_t update = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    // How the characters move, as far as they still exist
    for (uint32_t i = 0; i < 16; ++i)
    {
        if ((Load32(update + 1872) & ShiftBit(i)) == 0)
            continue;
        const uint32_t object = Load32(update + 1876 + i * 4);
        if (Call(ctx, base, object_try_and_get_and_verify_type, object, kMoving) != 0)
            Call(ctx, base, unit_control_apply, object, update + 1940 + i * 124);
    }
    if (Load8(update + 3924) != 0)
        Call(ctx, base, game_consoles_change, Load32(update + 3928), update + 3932);
    // What the players do
    const uint32_t search = frame.Address(20);
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    while (true)
    {
        const uint32_t found = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(16), found);
        if (found == 0)
            break;
        const uint32_t player = Load32(search + 4), index = player & 0xFFFF;
        if ((ShiftBit(index) & Load32(update + 4028)) != 0)
            Call(ctx, base, player_apply_motion, player, update + (index + 56) * 72);
    }
    // The changes of the game. What it allocates for the second list is given back
    const uint32_t changes = update + 5260, memory = frame.Address(0);
    Call(ctx, base, network_events_handle, update + 5232);
    Store32(memory, 0);
    if (Load8(changes) != 0 && int32_t(Load32(changes + 12)) > 0)
    {
        const auto IsQuiet = [&] { return (Load16(update + 4) & 1) != 0; };
        if (!IsQuiet() && !True(Call(ctx, base, game_is_playback)))
            Store32(memory, Call(ctx, base, resource_loader_hold_for_thread));
        Call(ctx, base, network_events_handle, changes);
        if (!IsQuiet())
        {
            Call(ctx, base, objects_remove_forge_parts);
            if (!True(Call(ctx, base, game_is_playback)))
                Call(ctx, base, thread_scratch_release, memory);
        }
    }
    // The last update of a map: the session may go on, unless it is in one of the states where it waits
    if ((Load16(update + 4) >> 1 & 1) == 0)
        return ctx.r3.u32;
    const uint32_t session = Load32(kSimulationWorld), state = Load32(session + 8);
    if (state != 4 && state != 6 && state != 8)
        return ctx.r3.u32;
    if (Load8(session + 55) == 0)
    {
        Call(ctx, base, game_memory_before_saving, 256u);
        Call(ctx, base, game_state_change_tell_first, 256u);
    }
    Store8(session + 55, 0);
    return ctx.r3.u32;
})

// Tells the graphics chip where the camera is: how to get from a place in the world to one on the screen, and the camera's
// own directions, for the effects that need them.
//   In:  r3 the camera {its place, forward, up}; r4 {how the world is turned, .., +120 how it becomes flat}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82152328, device_set_camera, {
    // The chip has groups of four numbers. Where the device keeps those that will be sent
    constexpr uint32_t kForward = 1984, kLeft = 2000, kUp = 2016, kPlace = 2032, kPixelPlace = 6272;
    constexpr uint64_t kVertexChanged = 1ull << 62, kPixelChanged = 1ull << 59;
    const uint32_t camera = ctx.r3.u32, view = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t both = frame.Address(64), left = frame.Address(16);
    Call(ctx, base, matrix4x4_multiply_matrix4x3, view, view + 120, both);
    Call(ctx, base, device_set_constants, Load32(kDevice), 0u, both, 4u, Whole{ 1ull << 63 });
    // Left is across forward and up
    const double forwardX = Real(camera + 12), forwardY = Real(camera + 16), forwardZ = Real(camera + 20);
    const double upX = Real(camera + 24), upY = Real(camera + 28), upZ = Real(camera + 32), zero = Real(kZero);
    StoreVector(left, Single(upY * forwardZ - Single(upZ * forwardY)), Single(upZ * forwardX - Single(forwardZ * upX)),
                Single(forwardY * upX - Single(upY * forwardX)));
    // The original reads the camera only once, before the calls that follow
    const uint32_t position[3] = { Load32(camera), Load32(camera + 4), Load32(camera + 8) };
    const uint32_t forward[3] = { Load32(camera + 12), Load32(camera + 16), Load32(camera + 20) };
    const uint32_t up[3] = { Load32(camera + 24), Load32(camera + 28), Load32(camera + 32) };
    Call(ctx, base, vector3d_normalize, left);
    const uint32_t device = Load32(kDevice);
    const auto Send = [&](uint32_t group, uint32_t first, uint32_t second, uint32_t third) {
        Store32(device + group, first);
        Store32(device + group + 4, second);
        Store32(device + group + 8, third);
        StoreFloat(device + group + 12, zero);
    };
    Send(kForward, forward[0], forward[1], forward[2]);
    Send(kLeft, Load32(left), Load32(left + 4), Load32(left + 8));
    Send(kUp, up[0], up[1], up[2]);
    Send(kPlace, position[0], position[1], position[2]);
    Store64(device, Load64(device) | kVertexChanged);
    // The last step of drawing (the color of each point) needs the place, too
    Send(kPixelPlace, position[0], position[1], position[2]);
    Store64(device + 8, Load64(device + 8) | kPixelChanged);
    return ctx.r3.u32;
})

// Wakes the objects around one that moves: things that lie still begin to move by themselves again. Those that are inside it
// as a device (a lift, a door) remember that it moves them.
//   In:  r3 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8232EC90, object_wake_surrounding, {
    constexpr uint32_t kMostObjects = 1024, kAllButDevices = 5231;
    constexpr uint32_t kExists = 0x01, kIsAwake = 0x08, kIsHidden = 0x10, kMovedByIt = 0x08, kIsNear = 0x04;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4288);
    const uint32_t list = frame.Address(112), box = frame.Address(32);
    ctx.f1.f64 = Real(data + 44);  // how large it is
    const int32_t found = int16_t(Call(ctx, base, objects_find_near, 0u, kAllButDevices, data + 28, data + 32, 0u, list, kMostObjects));
    // Is it one of those with a box of their own?
    const uint32_t boxes = TlsSlot(ctx, tls::kEarlyMovers) + 9728;  // {the objects .., +128 how many}
    uint32_t hasBox = 0;
    for (int32_t i = 0; i < int32_t(Load32(boxes + 128)); ++i)
    {
        if (Load32(boxes + uint32_t(i) * 4) != object)
            continue;
        hasBox = Call(ctx, base, partner_get_box, uint32_t(i), box);
        break;
    }
    for (int32_t i = 0; i < found; ++i)
    {
        const uint32_t other = Load32(list + uint32_t(i) * 4), entry = ObjectEntry(ctx, other), bits = Load8(entry + 2);
        if ((bits & kExists) == 0 || (bits & kIsHidden) != 0 || (bits & kIsAwake) != 0)
            continue;
        const uint32_t otherData = Load32(entry + 12), motion = otherData + 172;
        if ((Load32(motion) >> 2 & 1) != 0)
            continue;  // was already found for this object
        const uint32_t place = frame.Address(0), placeInBox = frame.Address(16);
        Copy(place, otherData + 32, 12);
        if (True(hasBox))
        {
            // Only what is really in the box
            Call(ctx, base, matrix4x3_inverse_transform_point, frame.Address(56), place, placeInBox);
            if (!True(Call(ctx, base, real_rectangle3d_contains_point, placeInBox, box)))
                continue;
        }
        // Moved by it only if that was so before, too
        const uint32_t before = Load32(motion);
        const bool stillMoved = (before & kMovedByIt) != 0 && Load32(otherData + 164) == object;
        Store32(motion, (stillMoved ? before | kMovedByIt : before & ~kMovedByIt) | kIsNear);
        Store32(otherData + 164, object);
        Call(ctx, base, object_wake, other);
        if ((ShiftBit(Load8(entry + 3)) & 0x20) != 0)
        {
            Call(ctx, base, object_family_wake, other);
            Store8(entry + 2, Load8(entry + 2) | kIsAwake);
        }
    }
    return ctx.r3.u32;
})

// Each tick for a Scarab: how fast its legs move depends on how fast it wants to walk. Then its animation goes on, or the next one begins.
//   In:  r3 object
//   Out: r3 1 if an animation began
// (name unconfirmed)
H3_REPLACE_INT(82394980, motor_giant_move, {
    constexpr uint32_t kSettings = mixing_boards::kBoards, kSettingsSize = mixing_boards::kBoardSize, kSettingsCount = 3;
    constexpr uint32_t kSizes = mixing_boards::kEntrySizes;
    constexpr uint32_t kScaleValue = 0x82000A04;  // 0.00012207031
    constexpr uint32_t kNoPose = 226;
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t doing = frame.Address(16), moves = frame.Address(64);
    Call(ctx, base, record36_initialize, doing);
    const uint32_t data = Data(ctx, object), definition = TagData(Load32(data));
    Call(ctx, base, giant_choose_animation, object, doing);
    const uint32_t animation = data + uint32_t(Short(data + 336)), way = Load32(animation + 116);
    // The weight "giant_speed" of its mixing board: how fast it wants to walk. (With an unknown board the original reads near address 0,
    // too)
    const uint32_t settings = way < kSettingsCount ? kSettings + way * kSettingsSize : 0;
    const uint32_t fast = Load16(Load32(kSizes) * mixing_boards::kGiantSpeed + Load32(settings + 20) + animation + 176);
    if ((Load32(kShortScaleGuard) & 1) == 0)
    {
        Store32(kShortScaleGuard, Load32(kShortScaleGuard) | 1);
        StoreFloat(kShortScale, Real(kScaleValue));
    }
    // How fast the animation plays: between the slowest and the full speed
    const double slowest = Real(definition + 792);
    double speed = Single(Single(Float(int16_t(fast)) * Real(kShortScale)) * Single(Real(kOne) - slowest) + slowest);
    if (AnimationIsPlaying(animation))
    {
        if (!(speed > Real(kAlmostNothing)))
            speed = Real(kAlmostNothing);  // it never stands still
        StoreFloat(animation + 20, speed);
    }
    const uint32_t begun = Call(ctx, base, unit_update_moving_animation, object, 1u);
    if (Load32(doing) == kNoPose && Load32(doing + 4) == kNoPose)
        return begun;
    // Something new is to be done: choose the poses, and begin
    Call(ctx, base, record44_reset, frame.Address(80));
    Call(ctx, base, record44_reset, frame.Address(124));
    Store16(frame.Address(168), 0);
    const uint32_t flags = frame.Address(0);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(flags + i, 0);
    Call(ctx, base, object_write_down_animation, object, doing, flags, moves);
    const uint32_t done = Call(ctx, base, unit_begin_task, object, 0u, kNone, moves, 1u, uint32_t(Load8(doing + 8)));
    return (done != 0 ? 1u : 0u) | begun;
})

// Is an object near enough to one of the players to be drawn? And how much of it is seen?
//   In:  r3 object; f1 the distance where it begins to fade; f2 the one where it is gone; r6 0, or where to put how much of
//        it is seen, from 0 to 1
//   Out: r3 (byte) 1 if it can be seen
// (name unconfirmed)
H3_REPLACE_INT(82449550, object_visible_by_distance, {
    const uint32_t object = ctx.r3.u32, shareAt = ctx.r6.u32, data = Data(ctx, object);
    const double beginAt = ctx.f1.f64, endAt = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 464);
    // All distances are squared: that saves a square root. The object's own size counts, too
    const double begin = Single(Real(data + 44) + beginAt), end = Single(Real(data + 44) + endAt);
    const double beginSquared = Single(begin * begin), endSquared = Single(end * end);
    double nearest = Real(kLargest);
    for (uint32_t user = 0; user < 4; ++user)
    {
        if (Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + user * 4) == kNone)
            continue;  // nobody plays there
        const uint32_t camera = TlsSlot(ctx, tls::kObservers) + user * 968;
        double distance = SquaredLength(Single(Real(data + 32) - Real(camera + 272)), Single(Real(data + 36) - Real(camera + 276)),
                                        Single(Real(data + 40) - Real(camera + 280)));
        distance = Single(distance * Real(camera + 380));  // a scope brings everything nearer
        if (distance < nearest)
            nearest = distance;
    }
    // There may be one more camera
    const uint32_t place = frame.Address(0);
    if (True(Call(ctx, base, texture_camera_get, 1u, place)))
    {
        const double x = Single(Real(data + 32) - Real(place)), y = Single(Real(data + 36) - Real(place + 4)),
                     z = Single(Real(data + 40) - Real(place + 8));
        const double distance = Single(y * y + Single(z * z + Single(x * x)));
        if (nearest > distance)
            nearest = distance;
    }
    const bool isSeen = !(nearest > endSquared);
    if (shareAt == 0)
        return isSeen ? 1u : 0u;
    StoreFloat(shareAt, Real(isSeen ? kOne : kZero));
    const double range = Single(endSquared - beginSquared);
    if (nearest < beginSquared || !(range > Real(kAlmostNothing)))
        return isSeen ? 1u : 0u;
    StoreFloat(shareAt, ClampToUnit(Single(Real(kOne) - Single(Single(nearest - beginSquared) / range))));
    return isSeen ? 1u : 0u;
})

// An AI character is about to do something with a target: takes over what it knows from its orders, if that is newer than what
// it has seen itself, and begins.
//   In:  r3 actor; r4 which of its plans; r5 passed on; r6 its orders {.., +152 the target they are about}
//   Out: r3 what it does now, or -1 if the plan is about another target
// (name unconfirmed)
H3_REPLACE_INT(8253A0C0, actor_begin_plan_for_target, {
    constexpr uint32_t kPropSize = 60, kWantsToKnow = 4;
    const uint32_t actor = ctx.r3.u32, which = ctx.r4.u32, passedOn = ctx.r5.u32, orders = ctx.r6.u32;
    const uint32_t self = Actor(ctx, actor), plan = PlanOf(self, which), target = Load32(self + 1196);
    GuestFrame frame(ctx, base, 80);
    LookAt(self, wishes::kAimsAndTurns, wishes::kEnemy);
    if (target == kNone || target != Load32(plan + 52))
        return kNone;
    const uint32_t props = TlsSlot(ctx, kProps), prop = Element(props, target, kPropSize);
    const uint32_t seen = Call(ctx, base, prop_reference_position, prop);  // {when, where..}
    const uint32_t ordered = Load32(orders + 152);
    if (ordered == kNone)
    {
        // The orders don't have a target yet: this one
        if (seen != 0 && int32_t(Load32(seen)) > 0)
            Store32(orders + 152, target);
    }
    else if (const uint32_t other = Element(props, ordered, kPropSize);
             int32_t(Load32(Call(ctx, base, prop_reference_position, other))) > int32_t(Load32(seen)))
    {
        // They know something newer
        Call(ctx, base, actor_learn_about_object, actor, Load32(prop + 16), kNone, kNone, 0u, target, Load32(other + 8), ordered);
        const uint32_t known = Call(ctx, base, prop_reference_get_visibility_record, Load32(self + 1196)), handle = Load32(other + 20);
        const uint32_t tracking = handle != kNone ? TlsElement(ctx, kTrackings, handle, 256) : 0;
        if (tracking != 0 && known != 0)
            Copy(known + 24, tracking + 116 + 24, 16);
    }
    const uint32_t known = Call(ctx, base, prop_reference_get_visibility_record, Load32(self + 1196));
    if (known != 0 && (Load16(known) & kWantsToKnow) != 0)
    {
        // It wanted to find out where the target is. That is done
        Store16(known, Load16(known) & ~kWantsToKnow);
        Store16(plan + 4, 3);
        Store16(plan + 2, 0xFFFF);
    }
    return Call(ctx, base, behavior_scarab_search_decide, actor, which, passedOn);
})

// An AI character chooses whom it speaks with or looks at while it waits, and stops when it takes too long.
//   In:  r3 actor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B4A98, actor_update_conversation_target, {
    constexpr uint32_t kLongest = 0x82024264;  // 5.0: in seconds
    const uint32_t actor = ctx.r3.u32, self = Actor(ctx, actor);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Somebody new to turn to, if it doesn't sit in something
    const uint32_t wanted = Load32(self + 1360);
    if (Load32(self + 904) == kNone && wanted != kNone && Short(self + 1376) >= 2 && Load32(self + 1456) != wanted)
        Call(ctx, base, actor_set_conversation_target, actor, wanted);
    const uint32_t target = Load32(self + 1456);
    if (target == kNone)
        return ctx.r3.u32;
    if (Load32(self + 904) != kNone)
        return Call(ctx, base, actor_set_conversation_target, actor, kNone);
    uint32_t isGood = Call(ctx, base, actor_is_beside_slow_object, actor, target, Load32(self + 1452) != kNone ? 1u : 0u);
    if (True(isGood))
    {
        const uint32_t conversation = Load32(self + 1452);
        Store16(self + 1460, 0);
        if (conversation == kNone)
        {
            // Join the one that the other is in, or begin a new one
            uint32_t joined = Call(ctx, base, table_408_find, Load32(self + 1456), 0u);
            if (joined == kNone)
                joined = Call(ctx, base, moving_cover_make, Load32(self + 1456));
            if (joined == kNone)
                isGood = 0;
            else
            {
                // It waits five seconds longer now, but never more than eight
                Call(ctx, base, actor_use_moving_cover, actor, joined);
                const int32_t second = Short(TlsSlot(ctx, kGameTime) + 4), most = second * 8;
                const int32_t waits = Short(self + 40) + second * 5, atLeast = waits > 0 ? waits : 0;
                Store16(self + 40, uint32_t(atLeast < most ? atLeast : most));
            }
        }
        else
            isGood = Call(ctx, base, place_is_still_good, conversation);
    }
    if (True(isGood))
        return ctx.r3.u32;
    // It can't speak with the other one now
    if (Load32(self + 1452) != kNone)
        Call(ctx, base, actor_leave_moving_cover, actor);
    if (Load32(self + 1456) == Load32(self + 1360))
        return ctx.r3.u32;
    const int32_t ticks = int16_t(Load16(self + 1460) + 1);
    Store16(self + 1460, uint32_t(ticks));
    if (!(Single(Real(TlsSlot(ctx, kGameTime) + 8) * Float(ticks)) > Real(kLongest)))
        return ctx.r3.u32;
    // It has tried for long enough
    const uint32_t result = Call(ctx, base, actor_set_conversation_target, actor, kNone);
    Store16(self + 40, 0);
    return result;
})

// Finds what a line from a place hits first, and which part of the map or of an object that is.
//   In:  r3 where from; r4 how far, in each direction; r5 (byte) 1 to leave out small things; r6 an object that is left out, or
//        kNone; r10 the result {where, .., +56 three handles, +68 three bytes, .., +340 (short) a material}
//   Out: r3 0 a part of the map with a light map, 1 another part of the map, 2 or 3 an object, 4 nothing
// (name unconfirmed)
H3_REPLACE_INT(8215DD78, find_surface_on_line, {
    constexpr uint32_t kNothing = 4;
    // What the line can hit, and how: one bit each
    constexpr uint64_t kEverything = uint64_t(18457) << 32, kNoSmallThings = 8577;
    const uint32_t from = ctx.r3.u32, way = ctx.r4.u32, object = ctx.r6.u32, result = ctx.r10.u32;
    const uint64_t wanted = kEverything | (True(ctx.r5.u32) ? 0 : kNoSmallThings);
    GuestFrame frame(ctx, base, 320);
    const uint32_t start = frame.Address(24), direction = frame.Address(40), hit = frame.Address(64), place = frame.Address(72);
    // Nothing is found yet
    for (uint32_t i = 0; i < 3; ++i)
        Store8(result + 68 + i, 0);
    Copy(start, from, 12);
    Copy(direction, way, 12);
    Store16(hit + 32, 0xFFFF);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(result + 56 + i, kNone);
    // What the object carries is left out, too
    uint32_t alsoLeftOut = kNone;
    if (object != kNone)
    {
        const uint32_t data = Data(ctx, object);
        if (Load16(data + 24) != 0xFFFF)
        {
            const uint32_t record = frame.Address(160);
            Call(ctx, base, map_placement_construct, record);
            Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, uint32_t(Short(data + 24)), record);
            alsoLeftOut = Load32(record + 8);
        }
    }
    // Go along the line. Without a hit there is nothing more to find out
    if (!True(Call(ctx, base, collision_test_vector, Whole{ wanted }, 0u, start, direction, object, alsoLeftOut, kNone, hit)))
        return kNothing;
    // What was hit?
    const uint32_t mapPart = hit + 60, objectPart = hit + 72, side = hit + 56;
    const uint32_t hasLight = frame.Address(16);
    Store32(frame.Address(4), result);  // the ninth argument
    Store8(hasLight, 0);
    // First ask whether that part of the map has a light map, and then where in it. If not, tell what else it is
    uint32_t kind = kNothing;
    if (True(Call(ctx, base, surface_get_light, Load32(objectPart), Load32(mapPart), Load32(side), Load32(hit + 80), place, 0u, 1u,
        hasLight))) kind = 0;
    else if (Load32(mapPart) != kNone)
        kind = 1;
    else if (Load32(objectPart) != kNone)
        kind = Load32(side) != kNone ? 3 : 2;
    // Where it is, and what it is made of
    Copy(result, place, 12);
    Store16(result + 340, Load16(hit + 32));
    return kind;
})

// Mixes two colors for something of the menus that changes slowly, by how far it is.
//   In:  r3 what is drawn {.., +32 its color: four numbers from 0 to 1}; f1 the time; r5 (byte) 1 to multiply with the color it
//        has; r6 the first color {.., +4 four numbers, +20 1 if it brings its own curve, +24 that curve}; r7 the second one;
//        r8 how it goes from one to the other: a curve
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248CC38, widget_mix_colors, {
    const uint32_t widget = ctx.r3.u32, multiply = ctx.r5.u32, first = ctx.r6.u32, second = ctx.r7.u32;
    const double time = ctx.f1.f64;
    // The first color may bring its own curve, and that one counts then
    const uint32_t curve = Load32(first + 20) == 1 ? Load32(first + 24) : ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // How far it is. Without a curve it stays at the first color
    double part = Real(kZero);
    // The curve's function first changes how the time runs, then the keys say how far it is at that time
    if (Load32(curve + 12) != 0 && int32_t(Load32(curve)) > 0)
    {
        ctx.f1.f64 = time;
        ctx.f2.f64 = Real(kOne);
        Call(ctx, base, tag_function_evaluate, curve);
        Call(ctx, base, function_interpolate_linear, curve);
        part = ctx.f1.f64;
    }
    // Mix each of the four numbers of the two colors, and keep the result between 0 and 1
    for (uint32_t i = 0; i < 16; i += 4)
    {
        const double before = True(multiply) ? Real(widget + 32 + i) : Real(kOne), from = Real(first + 4 + i);
        const double mixed = Single(Single(Single(Real(second + 4 + i) - from) * part + from) * before);
        StoreFloat(widget + 32 + i, ClampToUnit(mixed));
    }
    return ctx.r3.u32;
})

// Has an actor go to a dead enemy and shoot at it. The first time it says something.
//   In:  r3 actor; r4 at which level of its behaviors this one is; r5 the next one's state {.., +12, +13 (bytes), +16 the target}
//   Out: r3 what it does now, or -1 when it is done
// (name from the game's own list of behaviors: "shoot_corpse")
H3_REPLACE_INT(82538748, behavior_shoot_corpse_decide, {
    constexpr uint32_t kNearPath = 0x82026480, kNearSquared = 0x82000A10, kDone = 3;
    const uint32_t actor = ctx.r3.u32, which = ctx.r4.u32, wants = ctx.r5.u32, self = Actor(ctx, actor), plan = PlanOf(self, which);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    if (Load16(plan + 4) == kDone)
        return kNone;
    const uint32_t prop = TlsElement(ctx, kProps, Load32(plan + 36), 60);
    const uint32_t seen = Call(ctx, base, prop_reference_position, prop);  // {when, +4 where}
    Store8(wants + 12, 1);
    Store8(wants + 13, 1);
    Store32(wants + 16, Load32(plan + 36));
    const uint32_t doing = Call(ctx, base, behavior_scarab_search_decide, actor, which, wants);
    if (int16_t(doing) == -1)
        return doing;
    if (Load8(self + 1836) != 0 && Load16(self + 1828) == 1)
    {
        // It is on its way
        Call(ctx, base, actor_path_get_length, actor, kNone);
        if (!(ctx.f1.f64 > Real(kNearPath)))
            return doing;
        // The way has become too long: forget it
        Store8(self + 1836, 0);
        Store16(self + 1896, 0);
        Store16(self + 2012, 0);
        Store16(self + 2014, 0);
        Store32(self + 1892, kNone);
        Store16(self + 1828, 0);
        Call(ctx, base, destination_initialize, self + 1724);
        return kNone;
    }
    // It has arrived, or can't get there: look around, and aim at where the target was
    LookAt(self, wishes::kAimsAndTurns, wishes::kSomebody, Load32(plan + 36));
    Store16(self + 1536, 2);
    Store32(self + 1540, 1);
    Store32(self + 1544, Load32(plan + 36));
    const double distance = SquaredLength(Single(Real(self + 856) - Real(seen + 4)), Single(Real(self + 860) - Real(seen + 8)),
                                          Single(Real(self + 864) - Real(seen + 12)));
    if (!(distance < Real(kNearSquared)))
        return doing;
    // It stands right there: shoot at the body, and say something once
    Store8(self + 1636, 1);
    Store8(self + 1663, 1);
    Store32(self + 1640, 1);
    Store32(self + 1644, Load32(plan + 36));
    if (prop != 0 && Load8(plan + 44) == 0)
    {
        Call(ctx, base, actor_say_for_clump, actor, speech::kShootsDeadEnemy, Load32(prop + 16), 1u);
        Store8(plan + 44, 1);
    }
    return doing;
})

// Decides whether the graphics chip may already leave out hidden points before it calculates their colors, and tells it so.
//   In:  r3 device; r4 which groups of its numbers have changed
//   Out: r3 those groups, and the one that this function changes
// (name unconfirmed)
H3_REPLACE_INT64(8214F818, device_update_early_depth_test, {
    // Bits of the word at +10560. The last two are what this function decides
    constexpr uint32_t kLastUse = 1, kUse = 2, kDepthFromSmall = 0x10;
    constexpr uint32_t kMustFlush = 4;  // (byte at +10941) the chip must finish what it has begun before the next change
    // The groups are 64 bits: with only 32, the chip would never hear of the changes in the upper half (the picture was dark)
    const uint64_t changed = ctx.r4.u64;
    const uint32_t device = ctx.r3.u32, shader = Load32(device + 12684);
    // Does the program for the points calculate their depth itself?
    const bool ownDepth = shader != 0 && (Load32(shader + Load32(shader + 64) + 48) >> 27 & 1) != 0;
    const uint32_t control = Load32(device + 11844) >> 20, depth = Load32(device + 10548);
    const bool testsDepth = (depth >> 1 & 1) != 0;
    const uint32_t allowed = Load8(device + 10942) >> 5 & depth >> 1 & kLastUse;
    const uint32_t before = (Load32(device + 10560) & ~kLastUse) | allowed;
    Store32(device + 10560, before);
    const uint32_t compare = depth >> 4 & 7;  // how the depth is compared: 1 less, 2 the same, 3 not more, 4 more, 6 not less ..
    bool use;
    if ((control & 2) == 0)
        use = (control & 1) != 0;  // somebody has decided that already
    else
    {
        // Only if the comparison goes in the direction for which the chip keeps its coarse picture of the depth
        const bool fits = (before & kDepthFromSmall) == 0 ? compare == 1 || compare == 3 || compare == 2
                                                          : compare == 4 || compare == 6 || compare == 2;
        use = !ownDepth && allowed != 0 && testsDepth && fits;
        if ((depth & 1) != 0)
        {
            // Points are also marked (stencil): only if a hidden point changes no mark. The same for the back of a surface
            use = use && (depth & 0x3800) == 0 && (depth & 0xE0000) == 0;
            if ((depth & 0x80) != 0)
                use = use && (depth & 0xE0000000) == 0 && (depth & 0x03800000) == 0;
        }
    }
    const uint32_t now = (Load32(device + 10560) & ~kUse) | (use ? kUse : 0);
    Store32(device + 10560, now);
    if (use)
    {
        const uint32_t bits = Load8(device + 10941);
        if ((bits & kMustFlush) != 0 && (Load32(device + 13488) == 0 || Load32(device + 13496) == 1))
        {
            Store8(device + 10941, bits & ~kMustFlush);
            const uint32_t place = CommandPlace(ctx, base, device);
            Store32(place + 4, 0xC0004600);  // "an event has happened": write the coarse picture of the depth
            Store32(place + 8, 15);
            Store32(device + 48, place + 8);
        }
    }
    else if (testsDepth && (depth & 4) != 0)
    {
        // The depth is written against that direction: the coarse picture will be wrong
        const bool other = (now & kDepthFromSmall) == 0 ? compare == 4 || compare == 6 : compare == 1 || compare == 3;
        if (compare == 7 || compare == 5 || other)
            Store8(device + 10941, Load8(device + 10941) | kMustFlush);
    }
    return changed | uint64_t(256);
})

// Lets the objects that have touched something feel it, but only so many in one step. The next step goes on where this one
// stopped.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822486C8, objects_handle_contacts, {
    constexpr uint32_t kMostObjects = 32, kMostInGroup = 32, kTypes = 7391;
    GuestFrame frame(ctx, base, 128);
    // Go through all objects of these types, from the one after the last
    const uint32_t physics = TlsSlot(ctx, tls::kImpactGlobals), search = frame.Address(16), last = Load32(physics + 136);
    Store32(search + 24, kIteratorReady);
    Store32(search, 0);
    Store32(search + 8, 0);
    Store32(search + 12, 0);
    Store32(search + 4, kTypes);
    Store32(search + 16, int32_t(last) > 0 ? last : 0);
    Store32(search + 20, kNone);
    Store32(physics + 136, kNone);
    uint32_t handled = 0;
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        if (Load32(Load32(search) + 160) == kNone)
            continue;  // has no body
        const uint32_t body = BodyOf(Load32(search));
        const uint32_t moves = Call(ctx, base, physics_any_body_is_active, body), object = Load32(search + 20);
        // Large heaps of objects are left alone: that would take too long
        const uint32_t group = Load32(body + 16);
        if (True(moves) && (group == kNone || Short(TlsElement(ctx, tls::kImpactLists, group, 136) + 2) < int32_t(kMostInGroup)))
        {
            // Go through what it touches
            const uint32_t touching = frame.Address(0);  // {(byte), .., +4 object, +8 (short) which shape, +10 (short) which of its contacts}
            Store16(touching + 8, 0);
            Store16(touching + 10, 0xFFFF);
            Store32(touching + 4, object);
            Store8(touching, 0);
            Call(ctx, base, object_contact_iterator_next, touching);
            while (True(Call(ctx, base, object_contact_iterator_is_valid, touching)))
            {
                const uint32_t shapes = Load32(BodyOf(Data(ctx, Load32(touching + 4))) + 32);
                const uint32_t contact = Load32(shapes + uint32_t(Short(touching + 8)) * 72) + uint32_t(Short(touching + 10)) * 68;
                if (Load32(contact + 4) == kNone)
                    Call(ctx, base, body_note_contact, object, contact);
                Call(ctx, base, object_contact_iterator_next, touching);
            }
        }
        Call(ctx, base, object_begin_contact_effects, object);
        if (++handled > kMostObjects)
        {
            // Enough for this step
            Store32(TlsSlot(ctx, tls::kImpactGlobals) + 136, (object & 0xFFFF) + 1);
            break;
        }
    }
    return ctx.r3.u32;
})

// Takes a piece out of a store of memory. The list of the pieces in use grows down from the end of the store, sorted by where
// they begin.
//   In:  r3 the store {.., +2608 where its memory is, +2612 how much, +2616 the number of pieces, .., +2624 a lock,
//        +2636 (part of it), .., +2664}; r5 how many bytes
//   Out: r3 the piece, or 0 if there is no room
// (name unconfirmed)
H3_REPLACE_INT(822DFE08, memory_store_take, {
    const uint32_t store = ctx.r3.u32, size = ctx.r5.u32, lock = store + 2624, countAt = store + 2616;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, named_lock_take, lock);
    const uint32_t memory = Load32(store + 2608), all = Load32(store + 2612), count = Load32(countAt);
    // An entry of the list: {where it begins, its size}, both counted from the beginning of the store
    const auto Entry = [&](uint32_t which) { return memory + all - (which + 1) * 8; };
    const auto Rounded = [](uint32_t place) { return (place + 15) & ~15u; };
    uint32_t piece = 0;
    // Is there room for one more entry behind the last piece?
    const uint32_t end = int32_t(count) > 0 ? Load32(Entry(count - 1)) + Load32(Entry(count - 1) + 4) : 0;
    if (int32_t(end) < int32_t(all - (count + 1) * 8))
    {
        uint32_t free = 0;  // where the piece before ends
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        {
            // Is the gap before this one large enough?
            const uint32_t begins = Load32(Entry(i)), place = Rounded(free);
            if (int32_t(begins) >= int32_t(free + size) && int32_t(begins) >= int32_t(free) && int32_t(begins) >= int32_t(place + size)
                && memory + place != 0)
            {
                piece = memory + place;
                // Make room in the list
                Store32(countAt, count + 1);
                for (uint32_t k = count; int32_t(k) > int32_t(i); --k)
                    Copy(Entry(k), Entry(k - 1), 8);
                Store32(Entry(i), place);
                Store32(Entry(i) + 4, size);
                break;
            }
            free = Load32(Entry(i) + 4) + begins;
        }
        if (piece == 0)
        {
            // No gap: behind the last one, if it doesn't run into the list
            const uint32_t limit = all - (count + 1) * 8, place = Rounded(free);
            if (int32_t(limit) >= int32_t(free) && int32_t(limit) >= int32_t(place + size) && memory + place != 0)
            {
                piece = memory + place;
                Store32(countAt, count + 1);
                Store32(Entry(count), place);
                Store32(Entry(count) + 4, size);
            }
        }
    }
    Store64(store + 2664, ~uint64_t(0));  // nobody has the lock now
    Call(ctx, base, __imp__RtlLeaveCriticalSection, store + 2636);
    return piece;
})

// How fast something should turn (or move) towards its goal, so that it slows down in time and stops there.
//   In:  f1 how far it still is, with its direction; f2 how fast it can be; f3 how fast it can slow down; f4 how fast it is now;
//        f6 how much slower it is when it is near; r9 where to put how many seconds it needs to stop
//   Out: f1 the speed
// (name unconfirmed)
H3_REPLACE_FLOAT(82377618, speed_towards_goal, {
    constexpr uint32_t kTwo = 0x820242D8;
    const double distance = ctx.f1.f64, fastest = ctx.f2.f64, braking = ctx.f3.f64, now = ctx.f4.f64;
    const uint32_t timeAt = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const auto Size = [](double value) { return value < 0.0 ? ppc::Neg(value) : value; };
    const double zero = Real(kZero), tiny = Real(kAlmostZero);
    // The nearer, the slower. In one tick it can move this far
    ctx.f1.f64 = Size(distance);
    ctx.f2.f64 = ctx.f6.f64;
    Call(ctx, base, game_pow);
    const double tick = Real(TlsSlot(ctx, kGameTime) + 8);
    const double most = Single(tick * Single(Single(ctx.f1.f64) * fastest)), limit = Size(most);
    double speed = zero;
    if (most > tiny)
    {
        // How far it goes until it stands still, if it brakes from the limit on
        const double perTick = Single(tick * braking), steps = Single(ppc::Abs(braking) / limit);
        const double way = ppc::Abs(Single(Single(Single(steps + Real(kOne)) * perTick) * Real(kHalf)));
        const double direction = Float(-Sign(distance));
        if (way < ppc::Abs(distance))
            speed = Single(direction * limit);  // still far away: as fast as possible
        else
            speed = Single(Single(std::sqrt(Single(Single(ppc::Abs(distance) * limit) * Real(kTwo)))) * direction);
    }
    // How long it needs to stop, from the speed it has now
    double time = zero;
    if (Size(now) > tiny)
        time = Size(Single(braking / now));
    StoreFloat(timeAt, time);
    // Never faster than the limit, in both directions
    const double least = ppc::Neg(limit), atLeast = speed > least ? speed : least;
    return float(atLeast < limit ? atLeast : limit);
})

// Moves the ripples on the water by one step, for example those around somebody who walks through it. The graphics chip
// calculates them, and writes the result back into the memory (water_ripples_apply draws them).
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244B5C0, water_ripples_update, {
      constexpr uint32_t kLeast = 0x82033B94, kPart = 0x820589D4;
    constexpr uint32_t kBufferData = 0x8319A49C;        // where its data is, once it is made
    constexpr uint32_t kColorNumbers = 0x827BBA54;       // where the address of the color's numbers is
    constexpr uint32_t kShader = shaders::kWaterRipple, kCorners = vertex_types::kRipple;
    const double seconds = Real(TlsSlot(ctx, tls::kRenderTiming) + 12);
    if (seconds < Real(kLeast))
        return ctx.r3.u32;  // nothing to do
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t secondsAt = frame.Address(8), fetch = frame.Address(16);
    StoreFloat(secondsAt, Single(seconds * Real(kPart)));
    DrawCloser(ctx, base);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);  // all colors
    if (Load32(kBufferData) == 0)
    {
        // The first time: make the buffer
        Store32(kBufferData, Call(ctx, base, vertex_buffer_lock, kRippleCorners));
        Call(ctx, base, vertex_buffer_unlock, kRippleCorners);
    }
    Call(ctx, base, vertex_buffer_use, kRippleCorners);
    Call(ctx, base, device_choose_own_shader, kShader, kCorners, 0u, entry_points::kDefault);
    const uint32_t device = Load32(kDevice);
    Call(ctx, base, device_wait_and_set_texture, device, 0u, Load32(kRippleCorners + 4), 0u);
    // Tell the chip where the ripples are, and what it looks like. The third word keeps some bits that nobody has set
    const uint32_t data = Load32(kBufferData), leftover = Load32(fetch + 8) & 0xC0F8;
    Store32(fetch, ((((data >> 20) + 512) & 0x1000) + (data & 0x1FFFFFFC)) >> 2 | 0x40000000);
    Store32(fetch + 4, 0x4B000000);
    Store32(fetch + 8, leftover | 0x4B072602);
    Store32(fetch + 12, 0x4B004000);
    Call(ctx, base, vertex_shader_set_rows, 130u, 1u, fetch);
    Call(ctx, base, vertex_shader_set_rows, 135u, 1u, Load32(kColorNumbers));
    Call(ctx, base, vertex_shader_set_rows, 133u, 1u, secondsAt);
    Call(ctx, base, draw_shapes, 0u, 0u, 2048u);
    return Call(ctx, base, device_end_writing_memory, device, 0u, Load32(kRippleCorners + 4), 0u);
})

// Finds out what an AI character aims at or looks at (the middle of what it is, or of what it sits in), and in which part of the
// map that is. Does nothing if that is known already.
//   In:  r3 actor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B33D8, actor_update_own_location, {
    constexpr uint32_t kGiant = 12;             // a type of object
    const uint32_t actor = ctx.r3.u32, self = Actor(ctx, actor);
    // What this finds: {a place, two shorts}, and the part of the map {two shorts}. And the last good ones, four bytes apart
    const uint32_t place = self + 920, part = self + 936, lastPart = self + 1120, lastPlace = self + 1124;
    if (Load8(self + 917) != 0)
        return actor;
    Store8(self + 917, 1);
    Copy(place, self + 856, 12);
    Store16(place + 12, 0xFFFF);
    Store16(place + 14, 0xFFFF);
    Store16(part, 0xFFFF);
    Store16(part + 2, 0xFFFF);
    const uint32_t vehicle = Load32(self + 904), unit = Load32(self + 20);
    if (Load8(self + 825) == 0)
    {
        if (vehicle == kNone)
        {
            if (unit != kNone)
            {
                if (actor == Load32(kActorNow) && Load8(ObjectEntry(ctx, unit) + 3) == kGiant)
                {
                    Call(ctx, base, object_get_way_place, unit, part, place);
                    // Is it nowhere now? Then where it was last
                    if (!True(Call(ctx, base, pathfinding_sector_reference_valid, part)) && Load32(self + 2692) != kNone
                        && True(Call(ctx, base, pathfinding_sector_reference_valid, lastPart)))
                    {
                        Copy(part, lastPart, 4);
                        Copy(place, lastPlace, 16);
                    }
                }
                else if (True(Call(ctx, base, object_stands_still_allowed, unit)))
                    Call(ctx, base, object_get_ai_place, unit, part, place);
            }
        }
        else
            Call(ctx, base, object_get_ai_place, vehicle, part, place);
    }
    else
        Call(ctx, base, object_get_aim_point, vehicle != kNone ? vehicle : unit, place);
    // Remember it, or that it isn't known
    const uint32_t isKnown = Call(ctx, base, pathfinding_sector_reference_valid, part);
    if (!True(isKnown))
    {
        Store8(self + 1140, 1);
        return isKnown;
    }
    Store8(self + 1140, 0);
    Copy(lastPart, part, 4);
    Copy(lastPlace, place, 16);
    return isKnown;
})

// One step of what the game shows to its players apart from the picture: the messages, and how strongly the controllers shake.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8211A8C0, player_feedback_step, {
    constexpr uint32_t kSize = 164, kShakingSize = 136;
    // {when it began, +4 (short) how long, +6 (byte) 1 if it stays, .., +36 (short) ticks left, .., +40 bits, .., +52 four users}
    const uint32_t feedback = TlsSlot(ctx, tls::kPlayerEffects);
    const int32_t length = Short(feedback + 4);
    if (length != -1 && int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(feedback)) > length && Load8(feedback + 6) == 0)
        Store16(feedback + 4, 0xFFFF);  // it is over
    if (const uint32_t bits = Load32(feedback + 40); (bits & 1) != 0)
    {
        const uint32_t left = Load16(feedback + 36);
        if (int16_t(left) > 0)
            Store16(feedback + 36, left - 1);
        else if ((bits & 2) != 0)
        {
            // The shaking that all feel ends
            const uint32_t all = TlsSlot(ctx, tls::kRumble) + 4 * kShakingSize;
            Store32(feedback + 40, bits & ~1u);
            StoreFloat(all + 8, Real(kZero));
            StoreFloat(all, Real(kZero));
            StoreFloat(all + 4, Real(kZero));
        }
    }
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t user = feedback + 52 + i * kSize;
        if (Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + i * 4) != kNone)
        {
            // Four times that run down. A bit for each says that it was changed: not any more
            for (uint32_t k = 0; k < 4; ++k)
            {
                Store8(user + 140, Load8(user + 140) & ~(1u << k));
                const uint32_t left = Load16(user + 128 + k * 2);
                if (int16_t(left) > 0)
                    Store16(user + 128 + k * 2, left - 1);
            }
            continue;
        }
        // Nobody plays there: nothing is left
        Call(ctx, base, memory_fill, user, 0u, kSize);
        const uint32_t shaking = TlsSlot(ctx, tls::kRumble) + i * kShakingSize;
        Call(ctx, base, memory_fill, shaking, 0u, kShakingSize);
        for (uint32_t k = 0; k < 8; ++k)
        {
            Store32(shaking + k * 12, kNone);
            Store32(shaking + k * 12 + 4, kNone);
            StoreFloat(shaking + k * 12 + 8, Real(kOne));
        }
    }
    return ctx.r3.u32;
})

// Keeps the list of what a player's motion tracker (the radar) shows: the 20 objects nearest to the player. Leaves out those that
// are gone or too far away, and adds new ones.
//   In:  r3 the list {20 times 12 bytes: object, how far, .., .., +3248 which user}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82133660, motion_tracker_update_objects, {
    constexpr uint32_t kCount = 20, kTypes = 6155;
    // Notes which objects were already seen in a round, for each thread: {(byte) 1 while it is used, +4 which round,
    // +8 the last round for every object}
    constexpr uint32_t kSeenSize = 16392;
    const uint32_t list = ctx.r3.u32, user = Load32(list + 3248);
    const uint32_t player = user != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 50) * 4) : kNone;
    if (player == kNone)
        return kNone;
    GuestFrame frame(ctx, base, 144);
    const uint32_t head = frame.Address(0), search = frame.Address(16);
    Call(ctx, base, object_get_head_position, player, head);
    const auto Seen = [&] { return kObjectSearches + (TlsSlot(ctx, tls::kThreadIndex) - 1) * kSeenSize; };
    const auto SeenAt = [&](uint32_t object) { return Seen() + ((object & 0xFFFF) + 2) * 4; };
    // Begin a new round
    Store8(Seen(), 1);
    Store32(Seen() + 4, Load32(Seen() + 4) + 1);
    // First those that are in the list
    for (uint32_t i = 0; i < kCount; ++i)
    {
        const uint32_t entry = list + i * 12, object = Load32(entry);
        if (object == kNone)
            continue;
        if (Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) != 0
            && True(Call(ctx, base, motion_tracker_shows_object, list, object, head)))
        {
            Store32(SeenAt(Load32(entry)), Load32(Seen() + 4));
            Call(ctx, base, motion_tracker_update_object, list, i, head);
        }
        else
            Store32(entry, kNone);
    }
    // Then all others
    Store32(search, 0);
    Store32(search + 8, 1);
    Store32(search + 12, 0);
    Store32(search + 16, 0);
    Store32(search + 20, kNone);
    Store32(search + 24, kIteratorReady);
    Store32(search + 4, kTypes);
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        const uint32_t object = Load32(search + 20);
        if (Load32(SeenAt(object)) == Load32(Seen() + 4) || !True(Call(ctx, base, motion_tracker_shows_object, list, object, head)))
            continue;
        // A free entry, or the one of an object that is farther away
        const uint32_t which = Call(ctx, base, motion_tracker_add_object, list, object);
        if (which != kNone)
            Call(ctx, base, motion_tracker_update_object, list, which, head);
    }
    Store8(Seen(), 0);
    return ctx.r3.u32;
})

// Takes room for commands or data of the graphics chip from one of two rings of memory. If the chip still reads there, there is
// none for now.
//   In:  r3 device; r4 bit 0: from the ring for data; r5 where the number of bytes is, and where to put how many there are;
//        r6 (only for data) it begins at a multiple of this
//   Out: r3 the room, or 0
// (name unconfirmed)
H3_REPLACE_INT(821479C0, device_take_ring_room, {
    // The device's fields. "Round" counts how often the ring began again from the start
    constexpr uint32_t kStart = 14888, kEnd = 14892, kUsual = 14896, kUsed = 14900, kRound = 14904, kNext = 14908, kNextEnd = 14912;
    constexpr uint32_t kChipReads = 13216, kChipRound = 13220, kFewestWords = 54;
    const uint32_t device = ctx.r3.u32, sizeAt = ctx.r5.u32, align = ctx.r6.u32, words = Load32(sizeAt) >> 2;
    const bool forData = (ctx.r4.u32 & 1) != 0;
    const uint32_t used = Load32(device + kUsed), reads = Load32(device + kChipReads);
    // Would `end` run into what the chip reads now, in this round?
    const auto IsInUse = [&](uint32_t end, uint32_t round) {
        const int32_t ahead = int32_t(Load32(device + kChipRound) - round);
        return reads != 0 && (ahead == -1 || (ahead == 0 && reads < end));
    };
    if (forData)
    {
        const uint32_t round = Load32(device + kRound), mask = ~(align - 1);
        uint32_t begin = ((used != 0 ? used : Load32(device + 52) + 60) + align - 1) & mask, end = begin + words * 4;
        if (end <= Load32(device + kEnd))
        {
            if (IsInUse(end, round))
                return 0;
            Store32(device + kUsed, end);
            Call(ctx, base, device_wait_for_place, device, end, round);
            return begin;
        }
        // Not enough until the end of the ring: from its start, which is the next round
        begin = (Load32(device + kNext) + align - 1) & mask;
        end = begin + words * 4;
        if (IsInUse(end, round + 1) || end > Load32(device + kNextEnd))
            return 0;
        Store32(device + kNext, end);
        Call(ctx, base, device_wait_for_place, device, end, round + 1);
        return begin;
    }
    // Commands: at least as many as wanted, but better the usual number
    const uint32_t least = words != 0 ? words : kFewestWords, wanted = std::max(least, Load32(device + kUsual) >> 2);
    const auto Words = [](uint32_t begin, uint32_t end) { return int32_t(end - begin) >> 2; };
    uint32_t begin = ((used != 0 ? used : Load32(device + 48) + 4) + 31) & ~31u;
    uint32_t end = std::min(begin + wanted * 4, Load32(device + kEnd));
    if (Words(begin, end) < int32_t(least))
    {
        // Too little until the end of the ring: from its start
        const uint32_t round = Load32(device + kRound);
        begin = (Load32(device + kNext) + 31) & ~31u;
        Store8(device + 10942, Load8(device + 10942) | 4);
        end = begin + wanted * 4;
        Store32(device + kRound, round + 1);
        Store32(device + kNext, Load32(device + kStart));
    }
    if (IsInUse(end, Load32(device + kRound)))
    {
        // Only up to where the chip is now, if that is enough
        end = reads;
        if (Load32(device + kRound) != Load32(device + kChipRound) || Words(begin, end) < int32_t(least))
            return 0;
    }
    Call(ctx, base, device_wait_for_place, device, end, Load32(device + kRound));
    Store32(sizeAt, uint32_t(Words(begin, end)) * 4);
    return begin;
})

// One step of all particle systems (sparks, smoke, dust): moves them, ends those of which nothing is left, and notes whether
// some need the picture or the depths of the scene to be drawn.
//   In:  f1 how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82149B38, particle_systems_update, {
    constexpr uint32_t kSystemSize = 88;
    constexpr uint32_t kSpeed = 0x828368DC;  // how fast the game runs
    const double time = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const double speed = Real(kSpeed), least = Real(kAlmostZero);
    StoreFloat(kParticleDistanceScale, Single(Real(kOne) / (speed < least ? least : speed)));
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kParticleSystems));
    const bool goesOn = time > Real(kZero);
    while (true)
    {
        const uint32_t system = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), system);
        if (system == 0)
            break;
        // Its particle definition, or 0
        const uint32_t kinds = Load32(TagData(Load32(system + 12)) + 48) + Load8(system + 16) * 68;
        const uint32_t tag = Load32(Load32(kinds + 60) + Load16(system + 10) * 92 + 16), look = tag != kNone ? TagData(tag) : 0;
        const auto Bits = [&] { return Load16(system + 8); };
        Call(ctx, base, particle_system_step, system);
        if (goesOn)
        {
            ctx.f1.f64 = time;
            Call(ctx, base, effect_update_systems, system);
        }
        if ((Bits() >> 5 & 1) != 0)
        {
            // Its parts move by themselves. How many are left?
            ctx.f1.f64 = time;
            const uint32_t left = Call(ctx, base, particle_system_step_places, system);
            if (goesOn)
                Store16(system + 86, left);
        }
        if (goesOn && Load16(system + 86) == 0 && (Bits() >> 3 & 1) == 0)
        {
            // Nothing is left of it, and it makes nothing new
            const uint32_t handle = Load32(search + 4);
            Call(ctx, base, particle_system_end_places, TlsElement(ctx, tls::kParticleSystems, handle, kSystemSize));
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kParticleSystems), handle);
            continue;
        }
        if (Short(system + 86) <= 0)
            continue;
        if ((Load32(look + 16) >> 12 & 1) != 0)
            Store8(kNeedsColorPicture, 1);
        if ((Load32(look + 16) >> 13 & 1) != 0)
            Store8(kNeedsDepthPicture, 1);
    }
    return ctx.r3.u32;
})

// Draws the beams or slices of one visible ray of light.
//   In:  r3 {.., +4 (short) which light, +8 (short) its place, or -1}; r4 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821820C8, light_volume_draw, {
    constexpr uint32_t kCorners = 0x827BF2F4, kSpecial = 0xFFFFFFFE;
    constexpr uint32_t kMustReset = 0x828C4849;  // (byte)
    const uint32_t light = ctx.r3.u32, values = ctx.r4.u32;
    if (Load32(light + 8) == kNone)
        return light;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t volume = TlsElement(ctx, tls::kLightVolumesSecond, Load32(light + 4), 52);
    const auto Tag = [&] {
        const uint32_t system = TlsElement(ctx, tls::kLightVolumes, Load32(volume + 16), 44);
        return Load32(TlsElement(ctx, tls::kLightVolumeSystems, Load32(system + 8), 44) + 16);
    };
    const uint32_t look = Load32(TagData(Tag()) + 4) + Load32(volume + 12) * 380;
    Call(ctx, base, vertex_buffer_use, kCorners);
    // The longer it is, the more slices
    const int32_t slices = ppc::Fctiwz(Single(Real(volume + 32) * Real(volume + 24)));
    if (slices <= 0)
        return ctx.r3.u32;
    if ((Load16(look + 68) >> 1 & 1) != 0 && Load32(kAirNow) != kSpecial)
    {
        Store32(kAirNow, kSpecial);
        Call(ctx, base, shader_set_atmosphere, kAirSettings, 1u, 1u);
    }
    // Where the chip expects the numbers of this light. That is only looked up once
    const uint32_t shader = look + 4, numbers = kLightVolumeConstants + 4;
    if (Load32(kLightVolumeConstants) == 0)
    {
        Store32(kLightVolumeConstants, shader);
        Call(ctx, base, light_volume_shader_find_numbers, numbers, Call(ctx, base, second_render_state_get_vertex_shader_constants));
    }
    Call(ctx, base, light_volume_set_numbers, light, numbers, values);
    Call(ctx, base, light_volume_send_draw_counts, light, numbers, uint32_t(slices));
    // Draw
    Store8(kShaderObjectIsKnown, 1);
    if (True(Call(ctx, base, material_choose, Tag(), shader, 12u, 0u, 0u, 0u)))
    {
        Call(ctx, base, draw_shapes, 6u, 0u, uint32_t(slices));
        if (Load8(kMustReset) != 0)
            Call(ctx, base, D3DDevice_BlockUntilIdle, Load32(kDevice));
    }
    Store8(kShaderObjectIsKnown, 0);
    return Call(ctx, base, render_globals_reset);
})

// Calculates how one state of a camera differs from another: ten numbers (its place, how far it sees and so on) and how it is
// turned.
//   In:  r3 the first state {ten numbers, forward, up}; r4 the second one
//   Out: r5 the difference {ten numbers, a direction to turn around, as long as the angle}; r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822041E8, camera_state_get_difference, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, difference = ctx.r5.u32, turn = difference + 40;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 384);
    // The ten numbers are simply subtracted
    for (uint32_t i = 0; i < 40; i += 4)
        StoreFloat(difference + i, Single(Real(second + i) - Real(first + i)));
    // How each is turned, as a matrix {1, forward, left, up, 0, 0, 0}
    const auto MakeMatrix = [](uint32_t matrix, uint32_t directions) {
        const double forwardX = Real(directions), forwardY = Real(directions + 4), forwardZ = Real(directions + 8);
        const double upX = Real(directions + 12), upY = Real(directions + 16), upZ = Real(directions + 20);
        StoreFloat(matrix, Real(kOne));
        Copy(matrix + 4, directions, 12);
        StoreVector(matrix + 16, Single(forwardZ * upY - Single(forwardY * upZ)), Single(upZ * forwardX - Single(forwardZ * upX)),
                    Single(forwardY * upX - Single(upY * forwardX)));
        Copy(matrix + 28, directions + 12, 12);
        for (uint32_t i = 40; i < 52; i += 4)
            StoreFloat(matrix + i, Real(kZero));
    };
    const uint32_t firstMatrix = frame.Address(16), secondMatrix = frame.Address(80), inverse = frame.Address(160),
                   both = frame.Address(224), quaternion = frame.Address(144), angle = frame.Address(0);
    MakeMatrix(firstMatrix, first + 40);
    MakeMatrix(secondMatrix, second + 40);
    // From the first to the second: back from the first, then to the second
    Call(ctx, base, matrix4x3_inverse, firstMatrix, inverse);
    Call(ctx, base, matrix4x3_multiply, secondMatrix, inverse, both);
    // What is left is one turn: write it as a direction to turn around, and an angle
    Call(ctx, base, matrix3x3_to_quaternion, both + 4, quaternion);
    Call(ctx, base, quaternion_get_axis_angle, quaternion, angle, turn);
    // Both in one: the direction, as long as the angle
    const double size = Real(angle);
    StoreVector(turn, Single(Real(turn) * size), Single(size * Real(turn + 4)), Single(Real(turn + 8) * size));
    return ctx.r3.u32;
})

// A drone that climbs up or down a wall has come to the end of that animation: notes how far its body is from where the
// animation has it, so that it can move there smoothly.
//   In:  r3 object
//   Out: r3 always 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(8238AC40, motor_task_biped_perch_default_ended, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), animation = data + uint32_t(Short(data + 336));
    if (Load32(animation + 144) != names::kClimbUp && Load32(animation + 144) != names::kClimbDown)
        return 1;
    const int32_t bone = Short(TagData(Load32(data)) + 884);  // which part of the body is measured
    if (bone == -1)
        return 1;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t reader = frame.Address(0), matrix = frame.Address(32);  // {an offset, +4 the animation's data, +8 (byte) how many bones}
    Store32(reader, 0);
    Store32(reader + 4, 0);
    Store8(reader + 8, 0);
    Store8(reader + 9, 0);
    uint32_t offset[3] = { Load32(kZeroVector), Load32(kZeroVector + 4), Load32(kZeroVector + 8) };
    if (True(Call(ctx, base, animation_state_movement_open, animation, reader)))
    {
        // Does the animation move this bone? There is one bit for each, behind other rows of bits
        const uint32_t movement = Load32(reader + 4), row = ((Load8(reader + 8) + 31u) >> 3) & ~3u;
        const uint32_t bits = Load32(reader) + Load32(movement + 12) + uint32_t(Byte(movement)) + row + uint32_t(Short(movement + 6));
        if ((Load32(bits + uint32_t(bone >> 5) * 4) & ShiftBit(uint32_t(bone) & 31)) != 0)
        {
            // It is the last one of those up to here. Where does the animation have it?
            const uint32_t which = Call(ctx, base, bits_count_set, bits, uint32_t(bone) + 1) - 1;
            Call(ctx, base, object_get_world_matrix, object, matrix);
            ctx.f1.f64 = Real(kZero);
            Call(ctx, base, animation_get_movement_at_frame, animation, 0u, which & 0xFFFF, uint32_t(bone), reader);
            Call(ctx, base, matrix4x3_transform_point, matrix, reader, reader);
            // And where is it really?
            const uint32_t now = Data(ctx, object), body = now + uint32_t(Short(now + 316)) + uint32_t(bone) * 52 + 40;
            const uint32_t difference = frame.Address(16);
            StoreVector(difference, Single(Real(body) - Real(reader)), Single(Real(body + 4) - Real(reader + 4)),
                        Single(Real(body + 8) - Real(reader + 8)));
            for (uint32_t i = 0; i < 3; ++i)
                offset[i] = Load32(difference + i * 4);
        }
    }
    const uint32_t noted = data + uint32_t(Short(data + 358));
    Store8(noted + 12, 1);
    for (uint32_t i = 0; i < 3; ++i)
        Store32(noted + 16 + i * 4, offset[i]);
    return 1;
})

// Finds what a short line in some direction hits, for something that lies at or moves on a surface. First in one object, if there
// is one, then everywhere.
//   In:  r3 object; r4 the object to try first, or kNone; f1 how far; r7 where from, or 0 for the object's place; r8 the
//        direction; where to put what was found, each may be 0: r9 the point, r10 the direction out of the surface; on the stack
//        a short (a type), a word about the surface, one more, the object that was hit, and which part of it
//   Out: r3 (byte) 1 if it hits something
// (name unconfirmed)
H3_REPLACE_INT(820CA7F0, object_find_surface_along, {
    constexpr uint32_t kBackwards = 0x82022DB8;  // 0.4: it begins a bit before the place, so that it doesn't miss what touches it
    constexpr uint32_t kIsObject = 4;
    const uint32_t object = ctx.r3.u32, tryFirst = ctx.r4.u32, from = ctx.r7.u32, direction = ctx.r8.u32;
    const uint32_t pointAt = ctx.r9.u32, normalAt = ctx.r10.u32, caller = ctx.r1.u32;
    const uint32_t typeAt = Load32(caller + 84), surfaceAt = Load32(caller + 92), otherAt = Load32(caller + 100),
                   hitObjectAt = Load32(caller + 108), hitPartAt = Load32(caller + 116);
    const double length = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t start = frame.Address(0), way = frame.Address(16), hit = frame.Address(32);
    Store16(hit + 32, 0xFFFF);
    // Where does the line begin, and how far does it go?
    if (from == 0)
        Call(ctx, base, object_get_origin, object, start);
    else
        Copy(start, from, 12);
    const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8), back = Real(kBackwards);
    StoreVector(way, Single(x * length), Single(y * length), Single(z * length));
    StoreVector(start, Single(ppc::Fnmsub(x, back, Real(start))), Single(ppc::Fnmsub(y, back, Real(start + 4))),
                Single(ppc::Fnmsub(z, back, Real(start + 8))));
    const Whole what{ Load64(kLineTestSight) };
    uint32_t found = 1;
    // Look along it: in the one object, and if that isn't hit, everywhere
    if (tryFirst == kNone || !True(Call(ctx, base, line_test_with_result, tryFirst, what, start, way, kNone, kNone, hit)))
        found = Call(ctx, base, collision_test_vector, what, 0u, start, way, kNone, kNone, kNone, hit);
    if (!True(found))
        return found;
    // Tell the caller what it wants to know
    const uint32_t hitObject = Load32(hit + 60);
    if (typeAt != 0)
    {
        // The hit may already say which type it is (+72). If not, an object knows its own; otherwise it stays -1
        uint32_t type = Load32(hit + 72);
        if (type == kNone && Load32(hit) == kIsObject && hitObject != kNone)
            type = uint32_t(Byte(ObjectEntry(ctx, hitObject) + 4));
        Store16(typeAt, type);
    }
    if (surfaceAt != 0)
        Store32(surfaceAt, Load32(hit + 80));
    if (hitObjectAt != 0)
        Store32(hitObjectAt, hitObject);
    if (hitPartAt != 0)
        Store32(hitPartAt, hitObject != kNone ? Load32(hit + 68) : kNone);
    if (pointAt != 0)
        Copy(pointAt, hit + 8, 12);
    if (normalAt != 0)
        Copy(normalAt, hit + 36, 12);
    if (otherAt != 0)
        Store32(otherAt, Load32(hit + 56));
    return found;
})

// Begins and ends the effects that belong to an object as long as it is in a certain state (the fire of a jet, the light of a
// sword).
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231F860, object_update_attached_effects, {
    constexpr uint32_t kIsEffect = 2, kSetBits = 7, kFollows = 2, kTypesWithCount = 0x20;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), definition = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    const uint32_t entries = data + uint32_t(Short(data + 324));  // for each {(byte) which kind, .., +4 the effect, or kNone}
    for (int32_t i = 0; i < int32_t(Load32(definition + 188)); ++i)
    {
        const uint32_t entry = entries + uint32_t(i) * 8, effectAt = entry + 4;
        if (Load8(entry) != kIsEffect)
            continue;
        // {.., +12 which effect, +16, +20 (short), +24 the name of a number that says whether it is on (0: always), +28}
        const uint32_t attached = Load32(definition + 192) + uint32_t(i) * 32, switchName = Load32(attached + 24);
        const bool isOn = switchName == 0
            || True(Call(ctx, base, object_get_function_value, object, switchName, Load32(data), frame.Address(16), frame.Address(4)));
        // It plays already: only look whether it has to end
        const uint32_t effect = Load32(effectAt);
        if (effect != kNone)
        {
            if (!isOn)
            {
                Call(ctx, base, effect_mark_stopping, effect, 0u);
                Store32(effectAt, kNone);
            }
            continue;
        }
        if (!isOn)
            continue;
        // Whose object is it? Starting an effect may have moved the object's data, so look up where it is now
        const uint32_t owner = Data(ctx, object) + 192, ownerWords[3] = { Load32(owner), Load32(owner + 4), Load32(owner + 8) };
        // Some types of objects have a number that says how many there are
        const uint32_t many = (ShiftBit(uint32_t(Byte(data + 154))) & kTypesWithCount) != 0
            ? Call(ctx, base, object_definition_sample_count, object) : 0;
        const uint32_t request = frame.Address(48), place = frame.Address(24), directions = frame.Address(160);
        const uint32_t tag = Load32(attached + 12), first = Load32(attached + 16), marker = Load16(attached + 20), last = Load32(attached + 28);
        // It has to begin. Describe it: which effect, for which object, where, and what makes it stronger or weaker
        Store32(request, 0);
        Call(ctx, base, effect_new_data_initialize, request);
        Store32(request + 4, tag);
        Store32(request + 8, object);
        Store32(request + 60, first);
        Store32(request + 64, switchName);
        Store32(request + 68, last);
        Store16(request + 72, marker);
        Store32(request, Load32(request) | kSetBits);
        Store8(request + 24, many);
        // It begins at the object's place, and points up
        Call(ctx, base, object_get_origin, object, place);
        Call(ctx, base, vector_pair_set_with_axes, place, directions);
        Store32(request + 44, kFollows);
        for (uint32_t k = 0; k < 3; ++k)
            Store32(request + 12 + k * 4, ownerWords[k]);
        Store32(request + 40, directions);
        Store32(effectAt, Call(ctx, base, effect_make, request));
    }
    return ctx.r3.u32;
})

// Moves parts of a character towards those of another one while both play animations that belong together (a hand to the weapon
// that it takes, for example).
//   In:  r3 object; r4 the other one; f1 how much, from 0 to 1; r6 (byte) 1 to go through the events of the animation backwards;
//        r8 the animation that plays {.., +124 its tag, +132, +136 where it is}; r9 room for the search; r10 where the bones go;
//        on the stack one more, passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82347FC8, unit_align_bones_with_other, {
    const uint32_t object = ctx.r3.u32, other = ctx.r4.u32, backwards = ctx.r6.u32, playing = ctx.r8.u32, search = ctx.r9.u32,
                   bones = ctx.r10.u32, passedOn = Load32(ctx.r1.u32 + 84);
    const double share = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // Without two characters, or if nothing of it counts yet, all stays as it is
    if (object == kNone || other == kNone || !(share > Real(kZero)))
        return object;
    const uint32_t animation = TagData(Load32(playing + 124));
    if (animation == 0)
        return object;
    const int32_t count = int16_t(Load32(animation + 20));  // how many bones
    if (count == 0)
        return object;
    const uint32_t skeleton = TagData(Load32(TagData(Load32(Data(ctx, object))) + 64));
    GuestFrame frame(ctx, base, 400);
    // One bit for each bone that was moved already
    const uint32_t moved = frame.Address(0), marker = frame.Address(32), otherMarker = frame.Address(144);
    Call(ctx, base, memory_fill, moved, 0u, uint32_t((count + 31) >> 5) * 4);
    const auto IsName = [](uint32_t name) { return name != kNone && name != 0; };
    while (true)
    {
        // The next event of the animation. It names a marker of each of the two
        const uint32_t events = TagData(Load32(playing + 124));
        Store32(search + 12, Load32(playing + 132));
        Store32(search + 16, Load32(playing + 136));
        if (!True(Call(ctx, base, True(backwards) ? animation_search_next : animation_event_cursor_next, events, search)))
            break;
        // Both must be named
        if (!IsName(Load32(search + 4)) || !IsName(Load32(search)))
            continue;
        if (int16_t(Call(ctx, base, object_markers_get, object, Load32(search), marker, 1u, 0u)) == 0)
            continue;
        // Each bone is only moved once, by the first event that names it
        const int32_t bone = Short(marker);
        const uint32_t word = moved + uint32_t(bone >> 5) * 4, bit = ShiftBit(uint32_t(bone) & 31), before = Load32(word);
        if ((before & bit) != 0)
            continue;
        if (int16_t(Call(ctx, base, object_markers_get, other, Load32(search + 4), otherMarker, 1u, 0u)) == 0)
            continue;
        // Move the bone, so that its marker comes nearer to the one of the other character
        ctx.f1.f64 = share;
        Call(ctx, base, model_bend_limb_to_target, Load32(skeleton + 12), uint32_t(bone), marker + 4, otherMarker + 56, 0u, bones,
            passedOn);
        Store32(word, before | bit);
    }
    return ctx.r3.u32;
})

// Calculates how fast each number of a camera changes that moves on a smooth curve from one state to another.
//   In:  r3 which user's camera
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82203B00, camera_transition_update_speeds, {
    constexpr uint32_t kGroups = 6;
    constexpr uint32_t kOneDouble = 0x82000C88;  // 1.0
    constexpr uint32_t kFive = 0x82024264, kFour = 0x8202A1A4, kThree = 0x820242D4, kTwo = 0x820242D8;
    constexpr uint32_t kIsMoving = 1, kStandsStill = 8;
    const uint32_t cameras = TlsSlot(ctx, tls::kObservers), camera = cameras + ctx.r3.u32 * 968;
    ppc::FlushModeOff flushModeOff(ctx);
    // The first number is the time of one step
    const double perStep = Single(ppc::LoadDouble(kOneDouble) / Real(cameras));
    uint32_t begin = 0;  // where the numbers of the group begin
    for (uint32_t group = 0; group < kGroups; ++group)
    {
        const int32_t count = Short(kCameraGroupSizes + group * 2);
        const uint32_t speeds = camera + 500 + begin;
        const double t = Single(Real(camera + 204 + group * 4) - Real(cameras));  // how long it still moves
        const uint32_t bits = Load32(camera + 12);
        if (t > Real(kZero))
        {
            // The place is a5 t^5 + a4 t^4 + a3 t^3 + a2 t^2 + a1 t + a0. So the speed is 5 a5 t^4 + 4 a4 t^3 + ..
            const double t2 = Single(t * t), t3 = Single(t2 * t), t4 = Single(t3 * t);
            for (int32_t i = 0; i < count; ++i)
            {
                const uint32_t at = camera + begin + uint32_t(i) * 4;
                const double a5 = Real(at + 604), a4 = Real(at + 656), a3 = Real(at + 708), a2 = Real(at + 760), a1 = Real(at + 812);
                double speed = Single(Single(a4 * t3) * Real(kFour));
                speed = Single(Single(a5 * t4) * Real(kFive) + speed);
                speed = Single(Single(a3 * t2) * Real(kThree) + speed);
                speed = Single(Single(a2 * t) * Real(kTwo) + speed);
                StoreFloat(speeds + uint32_t(i) * 4, Single(speed + a1));
            }
        }
        else if ((bits & kIsMoving) != 0)
        {
            if ((Load8(camera + 196 + group) & 2) != 0 || (bits & kStandsStill) != 0)
                Call(ctx, base, memory_fill, speeds, 0u, uint32_t(count) * 4);
            else
                // From how far it has moved in the last step
                for (int32_t i = 0; i < count; ++i)
                    StoreFloat(speeds + uint32_t(i) * 4, ppc::Neg(Single(Real(camera + 916 + begin + uint32_t(i) * 4) * perStep)));
        }
        begin += uint32_t(count) * 4;
    }
    return ctx.r3.u32;
})

// Lets a character stop looking through its weapon's scope (or its own binoculars), with the sound for it.
//   In:  r3 unit; r4 (byte) 1: only if its weapon has no scope
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82324878, unit_stop_zoom, {
    constexpr uint32_t kControlsSize = 236;  // what each user of the console does
    const uint32_t unit = ctx.r3.u32, onlyWithoutScope = ctx.r4.u32, data = Data(ctx, unit);
    GuestFrame frame(ctx, base, 112);
    const int32_t inHand = Byte(data + 602);
    const uint32_t weapon = inHand != -1 ? Load32(data + uint32_t(inHand + 152) * 4) : kNone;
    const bool hasScope = weapon != kNone && int16_t(Call(ctx, base, weapon_get_next_zoom_level, weapon, kNone)) != -1;
    if (True(onlyWithoutScope) && hasScope)
        return ctx.r3.u32;
    // Not any more
    const int32_t before = Byte(data + 656);
    StoreFloat(data + 700, Real(kZero));
    Store8(data + 656, 0xFF);
    Store8(data + 657, 0xFF);
    // The same for all users that control it
    bool isUser = false;
    if (const uint32_t player = Load32(Data(ctx, unit) + 380); player != kNone)
        for (uint32_t user = kNone; (user = Call(ctx, base, player_next_user_get, player, user)) != kNone;)
        {
            const uint32_t controls = TlsSlot(ctx, tls::kPlayerControlGlobals) + user * kControlsSize;
            isUser = true;
            Store16(controls + 58, 0xFFFF);
            Store8(controls + 212, 0);
        }
    if (before == -1 || !isUser)
        return ctx.r3.u32;
    // The sound of its scope, or that of the character's own
    uint32_t sound;
    if (hasScope && !True(onlyWithoutScope))
        sound = Load32(TagData(Load32(Data(ctx, weapon))) + 1004);
    else
    {
        const uint32_t player = Load32(data + 380), kind = player != kNone ? Call(ctx, base, player_get_representation, player) : 0;
        const uint32_t globals = Load32(kGameGlobalsTag);
        ctx.r3.u64 = kind;  // stays there as a leftover
        if (int32_t(kind) < 0 || int32_t(kind) >= int32_t(Load32(globals + 356)))
            return kind;
        sound = Load32(Load32(globals + 360) + kind * 84 + 80);
    }
    if (sound == kNone)
        return ctx.r3.u32;
    const uint32_t request = frame.Address(0);
    Store32(request, kNone);
    Store32(request + 4, sound);
    StoreFloat(request + 8, Real(kOne));
    Store32(request + 12, 0);
    return Call(ctx, base, object_play_sound_at_marker, request, unit);
})

// Gives the middle of the areas where one task of an AI objective is to be done. It is calculated once in a tick at most.
//   In:  r3 objective: the objective (2 bytes)
//        r4 task: which of its tasks (2 bytes)
//   Out: r3 = where the middle is, or 0 if it has no areas
// (name unconfirmed)
H3_REPLACE_INT(82510C10, ai_task_get_middle, {
    const uint32_t objective = ctx.r3.u32, task = ctx.r4.u32, scenario = Load32(kScenario);
    const uint32_t description = Load32(Load32(scenario + 1824) + uint32_t(int16_t(objective)) * 20 + 12) + uint32_t(int16_t(task)) * 204;
    const uint32_t state = TlsSlot(ctx, tls::kTaskRecords) + uint32_t(int16_t(Load16(TlsElement(ctx, tls::kObjectives, objective,
        10) + 2) + task)) * 56;
    const int32_t count = int32_t(Load32(description + 180));
    if (count <= 0)
        return 0;
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    // Somebody has asked in this tick already
    if (Load32(state + 32) == now)
        return state + 36;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // Add the middles of all areas that exist
    double x = Real(kZeroVector), y = Real(kZeroVector + 4), z = Real(kZeroVector + 8);
    int32_t found = 0;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t reference = Load32(description + 184) + uint32_t(i) * 10;  // {.., +6 (short) which zone, +8 (short) which area}
        const int32_t zone = Short(reference + 6), area = Short(reference + 8);
        if (zone < 0 || zone >= int32_t(Load32(scenario + 920)))
            continue;
        const uint32_t zoneData = Load32(scenario + 924) + uint32_t(zone) * 64;
        if (area < 0 || area >= int32_t(Load32(zoneData + 52)))
            continue;
        const uint32_t position = frame.Address(0);
        Call(ctx, base, ai_point_get_world_position, Load32(zoneData + 56) + uint32_t(area) * 108 + 36, position);
        x = Single(x + Real(position));
        y = Single(y + Real(position + 4));
        z = Single(z + Real(position + 8));
        ++found;
    }
    if (found <= 0)
        return 0;
    // The average of them. Note it for the next one who asks
    const double share = Single(Real(kOne) / Float(found));
    StoreVector(state + 36, Single(x * share), Single(y * share), Single(z * share));
    Store32(state + 32, now);
    return state + 36;
})

// Decides whether an AI character throws a grenade at its target now. That depends on how it sees it, on how long ago the last
// one was, on the difficulty, and on chance.
//   In:  r3 actor
//   Out: r3 always -1: it goes on with what it does
// (name from the game's own list of behaviors: "grenade_impulse")
H3_REPLACE_INT(820C3CB0, impulse_grenade, {
    constexpr uint32_t kGrenadeChance = 23;  // which of the numbers that depend on the difficulty
    const uint32_t actor = ctx.r3.u32, self = Actor(ctx, actor), target = Load32(self + 1196);
    if (target == kNone || Load8(self + 834) != 0)
        return kNone;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // It must know quite well where the target is, but not see it all the time
    const uint32_t prop = TlsElement(ctx, kProps, target, 60), seen = Call(ctx, base, prop_reference_position, prop);
    const int32_t knows = Byte(prop + 28);
    if (knows < 1 || knows > 2 || Load32(seen + 68) != kNone)
        return kNone;
    if (True(Call(ctx, base, unit_has_active_stimulus, Load32(self + 20))))
        return kNone;
    // Does this kind of character throw grenades at all?
    const uint32_t grenades = Call(ctx, base, actor_get_current_grenade_properties, actor);
    if (grenades == 0 || Load16(grenades + 6) == 0xFFFF)
        return kNone;
    if (const uint32_t last = Load32(self + 2500); last != kNone)
    {
        // Not too soon after the last one
        const uint32_t time = TlsSlot(ctx, kGameTime);
        const double seconds = Single(Float(int32_t(Load32(time + 12) - last)) * Real(time + 8));
        Call(ctx, base, actor_get_grenade_delay, actor);
        if (seconds < ctx.f1.f64)
            return kNone;
    }
    const auto IsCampaign = [&] { return Load32(TlsSlot(ctx, kGame) + 16) == 1; };
    const uint32_t difficulty = IsCampaign() ? uint32_t(Short(TlsSlot(ctx, kGame) + 332)) : 1;
    Call(ctx, base, game_difficulty_get_real_value, kGrenadeChance, difficulty);
    ctx.f1.f64 = Single(Real(grenades + 36) * ctx.f1.f64);
    Call(ctx, base, tick_part_of_second);  // from the chance in a second to the one in a tick
    double chance = ctx.f1.f64;
    // With this skull they throw much more
    if (((IsCampaign() ? Load32(TlsSlot(ctx, kGame) + 340) : 0) >> 3 & 1) != 0)
        chance = Real(kHalf);
    const uint32_t wants = NextRandomUnit(TlsSlot(ctx, kRandomSeed)) < chance ? 1 : 0;
    if (!True(Call(ctx, base, actor_squad_task_recently_started, actor, wants)))
        return kNone;
    Call(ctx, base, target_find_way_place, actor, Load32(self + 1196));
    Call(ctx, base, actor_try_throwing_grenade, actor, seen + 76, Load32(self + 1196), 1u);
    return kNone;
})

// Describes light from one direction by nine numbers for each color ("spherical harmonics"): from those, the light on a surface
// can be calculated for any direction very quickly.
//   In:  r4 the direction; f1, f2, f3 how much red, green and blue; r8, r9, r10 where to put the nine numbers for each. The last
//        two may be 0
//   Out: r3 always 1
// (name unconfirmed)
H3_REPLACE_INT(821624A0, sh_eval_directional_light, {
    constexpr uint32_t kNormalize = 0x820587D8;  // 2.9567933: so that a surface that faces the light gets exactly its color
    constexpr uint32_t kNumbers = 9;
    const uint32_t direction = ctx.r4.u32, places[3] = { ctx.r8.u32, ctx.r9.u32, ctx.r10.u32 };
    const double colors[3] = { ctx.f1.f64, ctx.f2.f64, ctx.f3.f64 };
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t weights = frame.Address(0);
    // The direction decides how much each of the nine numbers gets. That is the same for all colors
    Call(ctx, base, sh_basis_weights, weights, 3u, direction);
    // Red, green, blue: the same nine weights, times how much there is of this color
    for (uint32_t color = 0; color < 3; ++color)
    {
        if (color != 0 && places[color] == 0)
            continue;
        const double scale = Single(colors[color] * Real(kNormalize));
        for (uint32_t i = 0; i < kNumbers * 4; i += 4)
            StoreFloat(places[color] + i, Single(Real(weights + i) * scale));
    }
    return 1;
})

// Calculates the sphere around an object again after it has moved, and puts it into the right part of the map if it has moved
// far enough.
//   In:  r3 object
//   Out: r3 1 if it was put somewhere else, 0 if the old place is still good enough
// (name unconfirmed)
H3_REPLACE_INT(8231E6B0, object_update_sphere_and_place, {
    constexpr uint32_t kRoom = 0x82022DBC;  // 0.1: the sphere is made this much larger, so that small moves don't matter
    constexpr uint32_t kLeast = 0x8273A1C0;   // if it is smaller than before by more than this, it is put again, too
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), definition = TagData(Load32(data));
    const bool isInMap = (Load32(data + 4) >> 8 & 1) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    Call(ctx, base, object_include_in_sphere, object, 0u, 0u);
    // Its sphere for the light: of its own kind, or the usual one
    if (Real(definition + 32) > Real(kZero))
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(data + 64 + i, Single(Real(data + 32 + i) + Real(definition + 36 + i)));
        StoreFloat(data + 76, Single(Real(data + 144) * Real(definition + 32)));
    }
    else
        Copy(data + 64, data + 32, 16);
    const uint32_t sphere = (Load16(definition + 2) >> 12 & 1) != 0 ? data + 64 : data + 32;
    const double room = Real(kRoom), radius = Single(Real(sphere + 12) + room);
    const uint32_t middle[3] = { Load32(sphere), Load32(sphere + 4), Load32(sphere + 8) };
    const uint32_t put = data + 48;  // the sphere that it was put into the map with
    if (isInMap)
    {
        // Is the new sphere still inside of the old one, and not much smaller?
        const double distance = Single(std::sqrt(SquaredLength(Single(Real(sphere) - Real(put)), Single(Real(sphere + 4) - Real(put + 4)),
                                                               Single(Real(sphere + 8) - Real(put + 8)))));
        const double more = Single(Single(radius - Real(put + 12)) + distance);
        if (!(more < Real(kLeast)) && !(more > room))
            return 0;
        Call(ctx, base, object_disconnect_from_map, object, 0u);  // take it out
    }
    StoreFloat(put + 12, radius);
    for (uint32_t i = 0; i < 3; ++i)
        Store32(put + i * 4, middle[i]);
    if (!isInMap)
        return 1;
    Call(ctx, base, object_connect_to_map, object, 0u, 0u);
    if ((Load32(data + 4) >> 9 & 1) != 0)
        Call(ctx, base, object_refresh_contacts, object);
    return 1;
})

// The time is over in which others can join a needle that sticks somewhere. If more than enough of the same kind stick in the same
// character now, it goes off, and the others with it, in one big explosion. A console that doesn't lead the game asks the leading one.
//   In:  r3 projectile: the needle
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82342EA0, projectile_try_to_combine, {
    constexpr uint32_t kWaitOfRequest = 0x82808E8C, kCombineRequest = 31;  // the kind of message to the leading console
    constexpr uint32_t kIsChecked = 0x8000, kCombines = 0x10000;           // bits of its state
    constexpr uint32_t kCharacter = 0, kCampaign = 1;
    const uint32_t projectile = ctx.r3.u32, data = Data(ctx, projectile), definition = TagData(Load32(data)), bitsAt = data + 352;
    // Whatever comes out of it, this one isn't looked at again: each way out of here goes through this
    const auto Done = [&](uint32_t leftover) {
        Store32(bitsAt, Load32(bitsAt) | kIsChecked);
        return leftover;
    };
    // Only a kind that combines at all, and only if it sticks in something
    if ((Load32(definition + 248) >> 3 & 1) == 0 || (Load32(bitsAt) & kIsChecked) != 0)
        return Done(projectile);
    const uint32_t carrier = Load32(data + 16);
    if (carrier == kNone)
        return Done(kNone);
    // How many of this kind are there, and who carries them inside? (The place for the answer is later the beginning of the message)
    GuestFrame frame(ctx, base, 80);
    const uint32_t message = frame.Address(0);
    Store32(message, kNone);
    const uint32_t count = Call(ctx, base, object_count_stuck_on_carrier, carrier, Load32(data), 0u, message), victim = Load32(message);
    if (victim == kNone)
        return Done(count);
    const uint32_t entry = ObjectEntry(ctx, victim);
    const int32_t enough = Short(definition + 290);
    if (Load8(entry + 3) != kCharacter || enough == 0 || int32_t(count) <= enough)
        return Done(count);
    // In the campaign it doesn't happen to players
    if (Load32(Load32(entry + 12) + 380) != kNone && Load32(TlsSlot(ctx, kGame) + 16) == kCampaign)
        return Done(count);
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
    {
        // This console leads the game: the needle goes off at the end of the tick
        Store32(bitsAt, Load32(bitsAt) | kCombines);
        if (Byte(data + 356) < 1)
            Store8(data + 356, 1);
        return Done(count);
    }
    // Else ask for it, if a player at this console has shot it (+192), and if the leading console knows the thing that it sticks in (+208)
    const uint32_t shooter = Load32(data + 192);
    Store32(message + 12, Load32(data + 196));
    Store32(message + 16, Load32(data + 200));
    if (shooter == kNone)
        return Done(count);
    const uint32_t found = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), shooter);
    if (found == 0 || Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((shooter & 0xFFFF) + 29) * 4) == kNone
        || Load32(Data(ctx, Load32(data + 16)) + 208) == kNone)
        return Done(found);
    Store32(message, Load32(data));
    return Done(Call(ctx, base, simulation_event_send, kCombineRequest, 1u, data + 16, kNone, 4u, message, Load32(kWaitOfRequest)));
})

// One step of a swarm of small creatures that one AI character controls: each finds out what is around it, decides where it goes,
// and goes there.
//   In:  r3 actor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825268F0, swarm_step, {
    constexpr uint32_t kLongAgo = 0x820242D8;  // 2.0
    const uint32_t actor = ctx.r3.u32, self = Actor(ctx, actor), time = TlsSlot(ctx, kGameTime);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const auto Swarm = [&] { return TlsElement(ctx, tls::kSwarms, Load32(self + 24), 52); };
    // Two seconds after it was hurt it has forgotten that
    const double seconds = Single(Float(int32_t(Load32(time + 12) - Load32(Swarm() + 32))) * Real(time + 8));
    if (seconds > Real(kLongAgo))
        Store16(Swarm() + 28, 0);
    // Goes through all creatures of the swarm. The next one is read first, because a creature may leave the swarm
    const auto ForEach = [&](auto step) {
        for (uint32_t creature = Load32(Swarm() + 24); creature != kNone;)
        {
            const uint32_t data = Data(ctx, creature), links = data + uint32_t(Short(data + 374));
            const uint32_t next = Load32(data + 368) == 0 && links != 0 ? Load32(links + 12) : kNone;
            step(creature);
            creature = next;
        }
    };
    ForEach([&](uint32_t creature) { Call(ctx, base, creature_step, actor, creature); });
    ForEach([&](uint32_t creature) { Call(ctx, base, actor_flight_sway_update, actor, creature); });
    ForEach([&](uint32_t creature) { Call(ctx, base, creature_impulse_record_set, creature); });
    return ctx.r3.u32;
})

// A biped begins anew: when it is made, or put somewhere else at once (a teleport). How it stands, walks and aims goes back to the
// start.
//   In:  r3 biped
//   Out: r3 is a leftover, which nobody uses
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(823454E0, biped_teleported, {
    constexpr uint32_t kUp = 0x8203AAE4;    // a direction
    constexpr uint32_t kMatrixSize = 52;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), definition = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // It does nothing, touches nothing, and follows nobody
    StoreFloat(data + 880, Real(kZero));
    StoreFloat(data + 1172, Real(kZero));
    Store16(data + 1096, 0);
    Store32(data + 1160, kNone);
    Store32(data + 1164, kNone);
    for (uint32_t i = 1168; i < 1171; ++i)
        Store8(data + i, 0);
    Store8(data + 1714, 0);
    Call(ctx, base, object_get_origin, object, data + 1124);
    const uint32_t dataNow = Data(ctx, object);
    for (const uint32_t at : { 1098u, 1108u, 1110u })
        Store16(dataNow + at, 0xFFFF);
    for (const uint32_t at : { 1100u, 1104u, 1112u, 1116u, 1120u })
        Store32(dataNow + at, kNone);
    Store32(data + 1220, object);
    Store8(data + 1218, 0);
    Store16(data + 1216, 0);
    // What its tag says for the beginning, and unless it is dead, its body for the physics
    Call(ctx, base, unit_begin_usual_movement, object);
    if ((Load32(data + 276) >> 2 & 1) == 0)
        Call(ctx, base, unit_state_change, data + uint32_t(Short(data + 358)), object,
             (Load32(definition + 908) >> 4 & 1) != 0 ? motor_states::kFlying : motor_states::kGround);
    // It stands on level ground
    Copy(data + 1348, kZeroVector, 12);
    Copy(data + 1360, kUp, 12);
    StoreFloat(data + 1372, Real(kOne));
    StoreFloat(data + 1376, Real(kZero));
    Copy(data + 1380, kZeroVector, 12);
    Copy(data + 1392, kZeroVector, 8);
    // Everything that remembers where it was begins with where it is now
    const uint32_t matrix = frame.Address(0);
    Call(ctx, base, object_get_world_matrix, object, matrix);
    for (const uint32_t place : { 1528u, 1580u, 1632u, 1400u, 1452u })
        Call(ctx, base, memory_copy, data + place, matrix, kMatrixSize);
    StoreFloat(data + 1684, Real(kZero));
    StoreFloat(Data(ctx, object) + 1704, Real(kOne));
    return ctx.r3.u32;
})
