// Medium-sized functions from many places: queues that draw things together, effects that are updated in rows, what a character
// aims at, the cameras' settings, and how the physics keep a contact.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "objects/depth_drawing.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/motor_names.h"
#include "types/variables_ai.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82089640, users_update);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209BB88, level_find_leaf_of_point);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209D590, collision_test_between);
H3_GAME_FUNCTION(8209E788, structure_bsp_leaf_get_cluster_reference);
H3_GAME_FUNCTION(820B2C90, aim_record_update);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820B7EB8, actor_get_destination_radius);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C4E80, marker_points_vector);
H3_GAME_FUNCTION(820C4F50, actor_squad_area_contains_firing_position);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820D61B0, data_iterator_next_with_flags);
H3_GAME_FUNCTION(820EA558, tag_function_evaluate);
H3_GAME_FUNCTION(820EAA18, function_interpolate_linear);
H3_GAME_FUNCTION(820F8688, sound_get_playback);
H3_GAME_FUNCTION(820F87D8, sound_play_if_heard);
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82106D08, block_cursor_advance);
H3_GAME_FUNCTION(82107350, shared_list_clear);
H3_GAME_FUNCTION(82110800, weapons_fire_marked_barrels);
H3_GAME_FUNCTION(8213BE28, vector3d_subtract);
H3_GAME_FUNCTION(8213BE60, magnitude3d);
H3_GAME_FUNCTION(8213BE80, x3daudio_calculate_distance_effects);
H3_GAME_FUNCTION(8213C338, sound_get_loudspeaker_volumes);  // X3DAudio: how loud on each loudspeaker
H3_GAME_FUNCTION(8213CF20, x3daudio_calculate_doppler);
H3_GAME_FUNCTION(82144000, game_asin);  // asin
H3_GAME_FUNCTION(821467F0, light_volume_system_update_place);
H3_GAME_FUNCTION(8214BB18, light_volume_system_update_volumes);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214D118, device_choose_vertex_shader);
H3_GAME_FUNCTION(8214D200, drawing_kind_get_number);
H3_GAME_FUNCTION(8214D2D0, device_set_vertex_declaration);
H3_GAME_FUNCTION(8214D4B8, device_choose_pixel_shader);
H3_GAME_FUNCTION(8214D5B0, device_set_pixel_shader);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82153E00, view_find_cluster);
H3_GAME_FUNCTION(82157A88, render_scratch_allocate);
H3_GAME_FUNCTION(82165350, sound_way_length);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(8216AE48, view_update_exposure);
H3_GAME_FUNCTION(8216BCE0, view_get_exposure);
H3_GAME_FUNCTION(8216DC58, device_set_low_precision_blend_all);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(8216EC10, picture_clear);
H3_GAME_FUNCTION(82173558, texture_set_known_picture);
H3_GAME_FUNCTION(8217E848, camera_make_matrices);
H3_GAME_FUNCTION(82196118, device_set_mixing);
H3_GAME_FUNCTION(821BC9C0, body_note_contacts);
H3_GAME_FUNCTION(821F7750, local_player_set_unit);
H3_GAME_FUNCTION(821FA1A8, sound_group_play_event);
H3_GAME_FUNCTION(821FA918, sound_source_attach);
H3_GAME_FUNCTION(821FA9F0, sound_instance_new);
H3_GAME_FUNCTION(821FAA70, looping_sound_delete);
H3_GAME_FUNCTION(821FAAD0, sound_get_reference_block);
H3_GAME_FUNCTION(8220AC98, player_choose_round_message);
H3_GAME_FUNCTION(82216D90, player_input_start);
H3_GAME_FUNCTION(82234D78, effects_player_mask_set);
H3_GAME_FUNCTION(82236068, thing_find_map_part);
H3_GAME_FUNCTION(8223AEB0, effect_location_next);
H3_GAME_FUNCTION(8223AFA0, effect_get_node_matrix);
H3_GAME_FUNCTION(8225A160, object_get_node_body_map);
H3_GAME_FUNCTION(82277890, engine_player_marker_set);
H3_GAME_FUNCTION(822B1610, character_movement_set_way);
H3_GAME_FUNCTION(822B6638, light_volume_free);
H3_GAME_FUNCTION(822B6D40, beam_system_update_place);
H3_GAME_FUNCTION(822B6DC0, beam_system_update_beams);
H3_GAME_FUNCTION(822B71B8, beam_systems_delete);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231D560, object_update_all);
H3_GAME_FUNCTION(8232EFC8, object_note_movement);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82340750, aim_with_gravity);
H3_GAME_FUNCTION(82346660, object_put_back_stuck_part);
H3_GAME_FUNCTION(82346BA8, object_visit_joined_parts);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(823895A0, unit_update_muscles);
H3_GAME_FUNCTION(82389770, unit_begin_after_physics);
H3_GAME_FUNCTION(82389930, biped_find_upper_side);
H3_GAME_FUNCTION(8244CCB8, exposure_scale_get);
H3_GAME_FUNCTION(8244E008, game_value_for_shader);
H3_GAME_FUNCTION(82455920, rasterizer_buffer_flush);
H3_GAME_FUNCTION(82470398, controllers_tell_menus);
H3_GAME_FUNCTION(82476988, first_person_set_body);
H3_GAME_FUNCTION(8247EC30, menus_take_button);
H3_GAME_FUNCTION(82504C30, actor_set_flag_2616_bit_11);
H3_GAME_FUNCTION(8250CE58, reference_frame_vector_to_local);
H3_GAME_FUNCTION(82519258, character_get_entry_for);
H3_GAME_FUNCTION(8251AE28, actor_forget_target_slot);
H3_GAME_FUNCTION(8251AEF8, vehicle_seat_get_next_user);
H3_GAME_FUNCTION(8254EFA0, actor_obey_order);
H3_GAME_FUNCTION(8254F7D0, actor_set_weapon_raised);
H3_GAME_FUNCTION(8256ED30, firing_position_can_be_flown_to);  // can one fly from one place to another? straight, or along a flight way
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(8260A298, havok_memory_allocate);
PPC_EXTERN_FUNC(sub_826119C8);
H3_GAME_FUNCTION(8263AC60, havok_reference_remove);
H3_GAME_FUNCTION(8263B5A0, havok_body_is_awake);
PPC_EXTERN_FUNC(sub_8264C5B0);
PPC_EXTERN_FUNC(sub_8264C6D8);
PPC_EXTERN_FUNC(sub_826E1C70);  // X3DAudio: the angle between the source and the listener
PPC_EXTERN_FUNC(sub_826E1D08);  // X3DAudio: the cone of the source
PPC_EXTERN_FUNC(sub_826E2018);  // X3DAudio: the cone of the listener
PPC_EXTERN_FUNC(sub_826E23D0);  // X3DAudio: how late it reaches each ear

namespace
{
    namespace entry_points = h3::native::entry_points;  // ways of drawing
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::ai::wishes::LookAt;
    namespace wishes = h3::native::ai::wishes;
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    namespace vertex_types = h3::native::vertex_types;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;
    using h3::native::Whole;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
    using h3::native::objects::TruncateToInt32;

    constexpr uint32_t kNoArea = 0x8273A160;  // stands for: nothing was drawn
    constexpr uint32_t kPlayerIsMeant = 0x8272D278;  // a target that stands for "the player", whoever that is

    // A mark for each cluster and thread, one page per thread: +1 it is in use, +4 the number of the search
    uint32_t ClusterMarks(const PPCContext& ctx)
    {
        constexpr uint32_t kPageSize = 50196;
        return kSearchNotes + (TlsSlot(ctx, tls::kThreadIndex) - 1) * kPageSize;
    }

    // The data of the level's part with this number
    uint32_t LevelPart(int32_t part) { return TagData(Load32(Load32(Load32(kScenario) + 24) + uint32_t(part) * 108 + 12)); }

    // A character or something else that can carry weapons: its data, or 0 when the handle isn't one any more.
    // A handle is {number that tells old from new, place in the table}
    uint32_t UnitData(const PPCContext& ctx, uint32_t object)
    {
        constexpr uint32_t kUnits = 0x1003;  // the types 0, 1 and 12
        const uint32_t table = TlsSlot(ctx, tls::kObjects), place = object & 0xFFFF;
        if (object == kNone || int32_t(place) >= int32_t(Load32(table + 56)))
            return 0;
        const uint32_t entry = Load32(table + 68) + place * Load32(table + 36);
        const int32_t salt = Short(entry);
        if (salt == 0 || salt != int32_t(object) >> 16 || (ShiftBit(Load8(entry + 3)) & kUnits) == 0)
            return 0;
        return Load32(entry + 12);
    }

    // Goes on with everything in a table of things that live for a while. First all of them grow older; then those that are over
    // give back what they hold and leave the table, and those that begin only now do their first step.
    //   slot: the table's, 44 bytes for each thing {.., +20 what it holds, +24 bit 0 = it lives, bit 1 = it is new}
    //   Gives 0
    uint32_t UpdateLivingThings(PPCContext& ctx, uint8_t* base, uint32_t slot, GuestFunction update, GuestFunction giveBack,
                                GuestFunction begin)
    {
        constexpr uint32_t kLives = 1, kSize = 44;
        const double seconds = ctx.f1.f64;
        ppc::FlushModeOff flushModeOff(ctx);
        GuestFrame frame(ctx, base, 64);
        const uint32_t search = frame.Address(4);  // {table, handle, place}
        if (seconds > Real(kZero))
        {
            BeginTableSearch(search, TlsSlot(ctx, slot));
            while (const uint32_t thing = Call(ctx, base, data_iterator_next, search))
            {
                ctx.f1.f64 = seconds;
                Call(ctx, base, update, thing);
            }
        }
        BeginTableSearch(search, TlsSlot(ctx, slot));
        while (const uint32_t thing = Call(ctx, base, data_iterator_next, search))
        {
            const uint32_t flags = Load16(thing + 24);
            if ((flags & kLives) != 0)
            {
                if ((flags >> 1 & 1) != 0)
                {
                    ctx.f1.f64 = seconds;
                    Call(ctx, base, begin, thing);
                }
                continue;
            }
            const uint32_t handle = Load32(search + 4);
            if (handle == kNone)
                continue;
            const uint32_t holds = TlsElement(ctx, slot, handle, kSize) + 20, held = Load32(holds);
            Store32(holds, kNone);
            if (held != kNone)
                Call(ctx, base, giveBack, held);
            Call(ctx, base, datum_delete, TlsSlot(ctx, slot), handle);
        }
        return 0;
    }

    // Lets the graphics chip know how four corners are to be drawn, and draws them
    //   kind: what each corner consists of; size: how many bytes that is
    uint32_t DrawCorners(PPCContext& ctx, uint8_t* base, uint32_t kind, uint32_t corners, uint32_t size)
    {
        Call(ctx, base, device_change_block, Load32(kDevice), 0u);
        return Call(ctx, base, device_draw_corners_now, Load32(kDevice), kind, 4u, corners, size);
    }

    // Multiplies and adds, rounded once at the end
    double MultiplyAdd(double a, double b, double c) { return Single(a * b + c); }
}

// Lets a moving thing hit one of the surfaces that it touches: works out how strongly, and then does it.
//   In:  r3 object; r4 and r5 are passed on; f1 how strongly
//   Out: r3 is what the last function leaves, or 0
// (name unconfirmed)
H3_REPLACE_INT(82346538, object_hit_touched_surface, {
    const uint32_t object = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    const double strength = ctx.f1.f64;
    GuestFrame frame(ctx, base, 352);
    const uint32_t bits = frame.Address(0), touched = frame.Address(16);  // {how many, which is the best, ...}
    Call(ctx, base, object_get_node_body_map, touched, object);
    // How many surfaces the thing has. One bit for each says which were hit
    const int32_t count = int32_t(Load32(Element(Load32(kPhysicsBodies), Load32(Data(ctx, object) + 160), 144) + 36));
    Store32(bits, 0);
    // Nothing is touched, or there are more surfaces than bits
    if (count < 1 || count > 32 || int32_t(Load32(touched)) <= 0)
        return 0;
    const int32_t which = Byte(touched + 4);
    if (which < 0 || which >= count)
        return 0;
    constexpr uint32_t kUnused = 168;  // a leftover in r6, which nobody reads
    ctx.f1.f64 = strength;
    const uint32_t result = Call(ctx, base, object_put_back_stuck_part, object, a, b, kUnused, uint32_t(which), kNone, kNone);
    // Mark this surface as hit. The others get their share of the hit in the last function
    const uint32_t word = bits + uint32_t(which >> 5) * 4;
    Store32(word, Load32(word) | 1u << (which & 31));
    ctx.f1.f64 = strength;
    return Call(ctx, base, object_visit_joined_parts, object, a, b, bits, touched, bits, uint32_t(which), result);
})

// Puts something into a queue of things that are drawn together. A thing of another kind can't join: then the queue is drawn first.
//   In:  r3 queue {.., +280 kind, +284 and +288 two more numbers that must be the same, +292 the things, 28 bytes each, .., +2084
//        how many}; r5 kind; r6 thing; r7 and r8 the two numbers; f1 to f6 what belongs to the thing
//   Out: r3 = queue, or what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(824557F8, draw_queue_add, {
    constexpr uint32_t kPlaces = 64;
    const uint32_t queue = ctx.r3.u32, kind = ctx.r5.u32, thing = ctx.r6.u32, first = ctx.r7.u32, second = ctx.r8.u32;
    const uint32_t count = queue + 2084;
    const double values[] = {ctx.f1.f64, ctx.f2.f64, ctx.f3.f64, ctx.f4.f64, ctx.f5.f64, ctx.f6.f64};
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t result = queue;
    const bool fits = Load32(queue + 280) == kind && Load32(queue + 284) == first && Load32(queue + 288) == second;
    // Full, or another kind: draw what is in it, which empties it
    if (Load32(count) == kPlaces || !fits)
        result = Call(ctx, base, rasterizer_buffer_flush, queue, ctx.r4.u32);
    Store32(queue + 280, kind);
    Store32(queue + 284, first);
    Store32(queue + 288, second);
    // Put it at the end
    const uint32_t place = queue + 292 + Load32(count) * 28;
    Store32(place, thing);
    for (uint32_t i = 0; i < 6; ++i)
        StoreFloat(place + 4 + i * 4, values[i]);
    Store32(count, Load32(count) + 1);
    return result;
})

// Looks whether an AI character has reached what it runs to, or can't get there any more. Then it needs a new target.
//   In:  r3 character: +856 where it wants to go, +1724 the target {kind, .., +4 which, +6 bits, .., +56 its path}; r4 = 1 also
//        look at the path
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(825182D8, actor_check_target_reached, {
    constexpr uint32_t kIsPlace = 3, kIsShared = 0x8000, kTolerance = 0x82058BA0;
    const uint32_t handle = ctx.r3.u32, lookAtPath = ctx.r4.u32 & 0xFF;
    const uint32_t actor = Actor(ctx, handle), target = actor + 1724;
    ppc::FlushModeOff flushModeOff(ctx);
    Store8(actor + 1836, 1);
    Store16(actor + 1828, 2);
    uint32_t result = handle;
    bool isOver = false;
    // It wasn't there yet
    if (Load8(actor + 822) == 0)
    {
        bool near = Load16(target) == kIsPlace;
        if (!near)
        {
            result = Call(ctx, base, actor_squad_area_contains_firing_position, handle, Load32(target + 4), 0u);
            near = True(result);
        }
        if (near)
        {
            // How far away is it, and how close must the character come?
            const uint32_t place = Call(ctx, base, firing_position_get, Load32(target + 4));
            Call(ctx, base, ai_point_distance_squared_to_position, place, actor + 856);
            const double distance = Single(std::sqrt(ctx.f1.f64));
            result = Call(ctx, base, actor_get_destination_radius, handle);
            const double enough = ctx.f1.f64 + h3::GuestRef<double>(kTolerance);
            isOver = !(distance > enough);
        }
    }
    // 1 = there is no way any more
    if (lookAtPath != 0)
    {
        result = target + 56;
        if (Load32(target + 56) != 0)
        {
            result = Call(ctx, base, actor_obey_order, target + 56, handle);
            if (result == 1)
                isOver = true;
        }
    }
    // A place that others know too isn't given up, unless it is the player's
    if (isOver && Load16(target) == kIsPlace)
        if ((Load16(target + 6) & kIsShared) == 0 || Load32(target + 4) == Load32(kPlayerIsMeant))
            Store8(actor + 822, 1);
    return result;
})

// Works out the speed that something thrown needs to arrive at a place. When the usual one is a little too slow, it tries again
// with a higher one.
//   In:  r3 and r4 which thing; r5 is passed on; r6 where to; r7 where to put the speed, three floats
//   Out: r3 whether there is one
// (name unconfirmed)
H3_REPLACE_INT(825276A0, throw_find_speed, {
    constexpr uint32_t kUsual = 0x820265BC, kFarthest = 0x82022DA8, kMore = 0x820334A8;
    const uint32_t to = ctx.r6.u32, out = ctx.r7.u32;
    GuestFrame frame(ctx, base, 144);
    // The called function wants these on the stack, each in the lower half of 8 bytes
    const uint32_t needed = frame.Address(48), length = frame.Address(52), direction = frame.Address(56), from = frame.Address(72);
    ppc::FlushModeOff flushModeOff(ctx);
    Call(ctx, base, object_get_origin, ctx.r3.u32, from);
    const auto Try = [&](double speed) {
        Store32(frame.Address(4), direction);
        Store32(frame.Address(12), length);
        for (uint32_t i = 20; i <= 44; i += 8)
            Store32(frame.Address(i), 0);
        ctx.f1.f64 = speed;
        ctx.f2.f64 = Real(kOne);
        return Call(ctx, base, aim_with_gravity, ctx.r3.u32, ctx.r4.u32, from, to, needed, 0u, 0u, 0u);
    };
    // At the usual speed. If that doesn't reach it, `needed` says which speed would
    uint32_t result = Try(Real(kUsual));
    if (!True(result))
        if (const double speed = Real(needed); speed > Real(kZero) && speed < Real(kFarthest))
            result = Try(Single(speed + Real(kMore)));
    if (!True(result))
        return result;
    // A direction times how fast makes the speed
    const double scale = Real(length), x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
    StoreFloat(out, Single(x * scale));
    StoreFloat(out + 4, Single(y * scale));
    StoreFloat(out + 8, Single(z * scale));
    return result;
})

// Makes a matrix that turns by three angles.
//   In:  r3 where to put it: {scale, forward, left, up, position}; f1 to the side, f2 up or down, f3 tilted
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82116558, matrix4x3_from_angles, {
    const uint32_t matrix = ctx.r3.u32;
    const double yaw = ctx.f1.f64, pitch = ctx.f2.f64, roll = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t result = matrix;
    const auto Cosine = [&](double angle) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    };
    const auto Sine = [&](double angle) {
        ctx.f1.f64 = angle;
        result = Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    };
    // The sine and cosine of each angle, in the original's order
    const double cr = Cosine(roll), sr = Sine(roll), cp = Cosine(pitch), sp = Sine(pitch), cy = Cosine(yaw), sy = Sine(yaw);
    // The three turns, one after the other
    const double spsr = Single(sp * sr), spcr = Single(sp * cr);
    StoreFloat(matrix + 4, Single(cy * cp));
    StoreFloat(matrix + 28, -sp);
    StoreFloat(matrix + 36, Single(cp * cr));
    // No change in size, and it stays where it is
    StoreFloat(matrix, Real(kOne));
    for (uint32_t i = 40; i <= 48; i += 4)
        StoreFloat(matrix + i, Real(kZero));
    StoreFloat(matrix + 32, -Single(cp * sr));
    StoreFloat(matrix + 8, Single(sy * cr - Single(spsr * cy)));
    StoreFloat(matrix + 20, MultiplyAdd(spsr, sy, Single(cy * cr)));
    StoreFloat(matrix + 12, MultiplyAdd(spcr, cy, Single(sy * sr)));
    StoreFloat(matrix + 16, -Single(sy * cp));
    StoreFloat(matrix + 24, Single(cy * sr - Single(spcr * sy)));
    return result;
})

// Goes on with all "light volumes" (beams of light that can be seen in the air).
//   In:  f1 how many seconds
//   Out: r3 = 0
// (names unconfirmed)
H3_REPLACE_INT(8214B6E8, light_volume_systems_update, {
    return UpdateLivingThings(ctx, base, tls::kLightVolumeSystems, light_volume_system_update_place, light_volume_free,
        light_volume_system_update_volumes);
})

// The same for the beams of weapons.
H3_REPLACE_INT(8214BF30, beam_systems_update, {
    return UpdateLivingThings(ctx, base, tls::kBeamSystems, beam_system_update_place, beam_systems_delete, beam_system_update_beams);
})

// Begins the map of a shadow: a picture that says how far away from the light everything is. Empties it, and chooses no other.
//   In:  r4 width; r5 height
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8217EAF8, shadow_map_begin, {
    constexpr uint32_t kTextures = 4;
    const uint32_t width = ctx.r4.u32, height = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t area = frame.Address(0);  // {top, left, bottom, right}, two bytes each
    ppc::FlushModeOff flushModeOff(ctx);
    Call(ctx, base, depth_target_choose, surfaces::kShadow1);
    // Take away the pictures that were drawn into, and forget where was drawn last
    for (uint32_t i = 0; i < kTextures; ++i)
        Call(ctx, base, render_target_choose, i, surfaces::kNone);
    Copy(kLastMaterial, kNoArea, 16);
    // No shader for the points: only depths are needed
    Call(ctx, base, device_set_pixel_shader, Load32(kDevice), 0u);
    Call(ctx, base, device_set_low_precision_blend_all);
    // All of the picture
    Store16(area + 6, width);
    Store16(area + 4, height);
    Store16(area, 0);
    Store16(area + 2, 0);
    // How bright: from 0 to 1
    const auto Brightness = [&](uint32_t where) {
        ctx.f2.f64 = Real(kOne);
        ctx.f1.f64 = Real(kZero);
        Call(ctx, base, render_set_view_part, where);
    };
    Brightness(area);
    ctx.f1.f64 = Real(kOne);
    Call(ctx, base, picture_clear, 16u, kNone);
    Brightness(kDrawnArea + 8);
    return Call(ctx, base, device_set_rectangle, kDrawnArea);
})

// Looks again where a marker of an object is, and moves everything along that was measured from it.
//   In:  r3 {.., +12 the object, +16 where the marker was, .., +28 and +56 two things that go with it}; r4 the address of the
//        marker's name; r5 where to put the part of the map; r6 where to put the place; r7 where to put the direction
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82367B00, marked_place_follow, {
    constexpr uint32_t kFar = kOne;  // smaller steps don't count
    const uint32_t state = ctx.r3.u32, name = Load32(ctx.r4.u32), part = ctx.r5.u32, place = ctx.r6.u32, direction = ctx.r7.u32;
    GuestFrame frame(ctx, base, 160);
    const uint32_t marker = frame.Address(0);  // {.., +60 its direction, .., +96 its place}
    ppc::FlushModeOff flushModeOff(ctx);
    // Where is the marker now?
    Call(ctx, base, object_markers_get, Load32(state + 12), name, marker, 1u, 0u);
    Copy(place, marker + 96, 12);
    Copy(direction, marker + 60, 12);
    const uint32_t result = Call(ctx, base, cluster_reference_from_point, part, marker + 96);
    double step[3];
    for (uint32_t i = 0; i < 3; ++i)
        step[i] = Single(Real(place + i * 4) - Real(state + 16 + i * 4));
    const double far = Real(kFar);
    // It jumped far: move the two things that follow it by the same amount, or they would trail behind
    if (std::fabs(step[0]) > far || std::fabs(step[1]) > far || std::fabs(step[2]) > far)
        for (uint32_t thing = state + 28; thing <= state + 56; thing += 28)
            for (uint32_t i = 0; i < 3; ++i)
                StoreFloat(thing + i * 4, Single(Real(thing + i * 4) + step[i]));
    // Remember where it is for the next time, also after a small step
    Copy(state + 16, place, 12);
    return result;
})

// An AI character begins to move along its path. When the next point lies far ahead and in front of it, it may run.
//   In:  r3 character: +904 its body, +920 where it is, +940 in which direction it goes, +1898 how many points, +1899 the next
//        one, +1900 the points, 28 bytes each; r4 {.., +36 = 1 it has a path}
//   Out: r3 is what the last function leaves, or the character
// (name from the game's own list of behaviors: "vehicle_cover")
H3_REPLACE_INT(82531CE8, behavior_vehicle_cover_act, {
    constexpr uint32_t kUsualDistance = 0x8202A1A4, kInFront = 0x820265BC;
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    LookAt(actor, wishes::kAims, wishes::kEnemy);
    Store8(actor + 1636, 1);
    const int32_t next = Byte(actor + 1899);
    // No path, or it is at its end
    if (Load8(ctx.r4.u32 + 36) == 0 || next >= Byte(actor + 1898))
        return handle;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t way = frame.Address(0);
    // From how far away does it run? Its kind may say that
    const uint32_t kind = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(Data(ctx, Load32(actor + 904))));
    const double own = Real(kind + 184), distance = own > Real(kZero) ? own : Real(kUsualDistance);
    // Bring up to date where it is, then look from there to the next point
    Call(ctx, base, actor_update_own_location, handle);
    Call(ctx, base, marker_points_vector, actor + 920, actor + 1900 + uint32_t(next) * 28 + 12, way);
    // Makes the way a direction, and gives how long it was
    const uint32_t result = Call(ctx, base, vector3d_normalize, way);
    // So close that it walks
    if (!(ctx.f1.f64 > distance))
        return result;
    // How much does the way agree with where the character is going? 1 = the same direction, 0 = to the side
    const double along = MultiplyAdd(Real(actor + 940), Real(way),
        MultiplyAdd(Real(actor + 944), Real(way + 4), Single(Real(actor + 948) * Real(way + 8))));
    return along > Real(kInFront) ? Call(ctx, base, actor_set_flag_2616_bit_11, handle, 1u) : result;
})

// Makes room for one bit for each piece of a model that belongs to the level: which of them are drawn. At first all are.
//   In:  r4 thing {bits: 8 = it has them, +2 which model of the level's part, +4 which part, .., +12 where the bits are}
//   Out: r3 is what the last function leaves, or how many pieces there are
// (name unconfirmed)
H3_REPLACE_INT(82158C30, level_model_make_visible_bits, {
    constexpr uint32_t kHasBits = 8;
    const uint32_t thing = ctx.r4.u32;
    const int32_t part = Short(thing + 4);
    // In the level's tag: which model is it? Each thread has a list of its own for each part
    const uint32_t number = uint32_t(Short(Load32(LevelPart(part) + 436) + uint32_t(Load16(thing + 2)) * 120 + 52));
    const uint32_t models = Load32(kStructurePieces + (TlsSlot(ctx, tls::kThreadIndex) << 8) + uint32_t(part) * 12);
    const uint32_t group = Load16(models + number * 184 + 176);
    const uint32_t count = Load32(Load32(kPartModels + uint32_t(part) * 4) + 8) + group * 76;
    uint32_t result = Load32(count);
    bool made = false;
    // One bit for each, rounded up to whole words. The memory is only for this picture
    if (int32_t(result) > 0)
    {
        result = Call(ctx, base, render_scratch_allocate, result);
        Store32(thing + 12, result);
        if (result != 0)
        {
            const uint32_t words = uint32_t(int32_t(Load32(count) + 31) >> 5);
            result = Call(ctx, base, memory_fill, result, kNone, words * 4);
            made = true;
        }
    }
    // Without memory, it is noted that there are no bits. Then all pieces are drawn
    Store16(thing, made ? Load16(thing) | kHasBits : Load16(thing) & ~kHasBits);
    return result;
})

// Gives a shader one of the numbers that the game itself works out, such as the time or where the light is.
//   In:  r3 which
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82175948, shader_set_known_value, {
    // For each: 20 bytes {.., +4 the register, +8 how many, +12 = 1 it is for the pixels, 0 for the corners}
    constexpr uint32_t kValues = 0x82025088;
    const uint32_t which = ctx.r3.u32, entry = kValues + which * 20;
    uint32_t kind = which;
    // Some of them have no register, because no shader needs them
    if (Load32(entry + 8) != 0)
    {
        GuestFrame frame(ctx, base, 48);
        const uint32_t value = frame.Address(0);  // four floats
        ppc::FlushModeOff flushModeOff(ctx);
        kind = Call(ctx, base, game_value_for_shader, which, value);
        const bool forPixels = Load8(entry + 12) != 0;
        const uint32_t device = Load32(kDevice), number = Load32(entry + 4), changed = device + (forPixels ? 8 : 0);
        Copy(device + (number + (forPixels ? 376 : 120)) * 16, value, 16);
        // The chip learns about it later: one bit for each four registers that have changed
        Store64(changed, Load64(changed) | (number < 256 ? uint64_t(1) << 63 >> (number >> 2) : 0));
    }
    return Call(ctx, base, texture_set_known_picture, 0u, 0u, kind, Load32(entry + 4));
})

// The AI, a script or the network wants a unit to play a certain animation: begins it.
//   In:  r3 unit; r4 request {animation, +4 how it begins, +5 = 1 it has a place, +8 a number, +12 the place, +24 a byte}
//   Out: r3 whether it plays
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(8237BCF0, action_ai_impulse_begin, {
    constexpr uint32_t kSlowly = 0x82022DBC, kFast = 0x8203385C, kIsPlayingRequest = 1;
    const uint32_t object = ctx.r3.u32, request = ctx.r4.u32;
    const int32_t how = Byte(request + 4);
    const uint32_t place = Load8(request + 5) != 0 ? request + 12 : 0;
    GuestFrame frame(ctx, base, 80);
    const uint32_t message = frame.Address(0);
    ppc::FlushModeOff flushModeOff(ctx);
    // Put the request into the form in which objects are told to do something
    Store8(message + 1, 0);
    StoreFloat(message + 20, Real(how == 1 ? kSlowly : how == 2 ? kFast : kZero));
    Store32(message + 8, Load32(request));
    Store32(message + 4, h3::native::motor_tasks::kBipedAnimation);
    Store32(message + 16, Load32(request + 8));
    Store32(message + 12, 226);
    Store8(message + 25, Load8(request + 24));
    Store8(message + 24, place != 0 ? 1 : 0);
    if (place != 0)
        Copy(message + 28, place, 12);
    Store8(message, 1);
    // 0 = it doesn't have this animation, or may not play it now
    if (Call(ctx, base, motor_submit_task, object, message) == 0)
        return 0;
    // Remember that it was asked to, so that it isn't replaced by its usual movements
    const uint32_t data = Data(ctx, object), bits = data + uint32_t(Short(data + 1018));
    Store16(bits, Load16(bits) | kIsPlayingRequest);
    return 1;
})

// Lets a part of the screen move from one place to another, as an animation says.
//   In:  r3 the part: +48 its place, two floats and one for the depth; r5 = 1 on top of where it is; r6 a scale, two floats;
//        r7 where from {.., +4 the place, +16 = 1 it has an animation of its own, +20 that}; r8 where to; r9 the animation;
//        f1 when
//   Out: r3 = the part, or what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8248CE38, widget_move_between, {
    const uint32_t widget = ctx.r3.u32, scale = ctx.r6.u32, from = ctx.r7.u32, to = ctx.r8.u32;
    const bool add = (ctx.r5.u32 & 0xFF) != 0;
    const uint32_t curve = Load32(from + 16) == 1 ? Load32(from + 20) : ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t result = widget;
    double part = Real(kZero);  // how much of the way
    if (Load32(curve + 12) != 0 && int32_t(Load32(curve)) > 0)
    {
        ctx.f2.f64 = Real(kOne);
        Call(ctx, base, tag_function_evaluate, curve);
        result = Call(ctx, base, function_interpolate_linear, curve);
        part = ctx.f1.f64;
    }
    // Start + way * part, and on top of where it is if that is wanted
    for (uint32_t i = 0; i < 12; i += 4)
    {
        const double start = Real(from + 4 + i), before = add ? Real(widget + 48 + i) : Real(kZero);
        const double way = Single(Real(to + 4 + i) - start);
        StoreFloat(widget + 48 + i, Single(MultiplyAdd(way, part, start) + before));
    }
    // The menus are made for one size of the screen: stretch the place for the others
    const double x = Real(widget + 48), y = Real(widget + 52);
    StoreFloat(widget + 48, Single(Real(scale) * x));
    StoreFloat(widget + 52, Single(Real(scale + 4) * y));
    return result;
})

// One of the last rules by which an AI character rates a place where it could go to shoot: 15 points when it can fly there,
// straight or along a flight way that the level's designers drew; else the place is out.
//   In:  r3 the character {+904 what it sits in}; r4 the choice {+20 keep places that are out, +88, +89, +95 for which places this
//        rule counts, +1804 where it begins, +1920 the most points possible, +2014 more for the flight ways}; r5 the place {what
//        it is, +4 which, +76 it is possible, +77 a rule speaks against it, +88 its points, +96 and +97 of which kind it is}, or
//        0: then add the most points that this rule can give to +1920
//   Out: r3 = 1 it stays possible, 0 it is out
// (name unconfirmed; it is in the list of last rules at 0x82022660)
H3_REPLACE_INT(82560EA0, firing_position_rule_reachable_flying, {
    constexpr uint32_t kFifteen = 0x82022BBC;  // 15.0
    const uint32_t actor = Actor(ctx, ctx.r3.u32), choice = ctx.r4.u32, place = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const auto AddPoints = [&](uint32_t points) { StoreFloat(points, Single(Real(points) + Real(kFifteen))); };
    // Does this rule count? The choice can want it for all places, or only for those of two kinds
    const auto Counts = [&] {
        if (Load8(choice + 88) != 0)
            return true;
        if (Load8(choice + 95) != 0 && (place == 0 || Load8(place + 96) != 0))
            return true;
        return Load8(choice + 89) != 0 && (place == 0 || Load8(place + 97) != 0);
    };
    if (Counts())
    {
        // No place: what is the most that this rule can give?
        if (place == 0)
            AddPoints(choice + 1920);
        else if (Load8(place + 76) != 0)
        {
            // Can it get there, straight or along a flight way? (+904: what it sits in)
            const uint32_t vehicle = Load32(actor + 904);
            if (True(Call(ctx, base, firing_position_can_be_flown_to, choice + 1804, Load32(place), vehicle, Load32(place + 4),
                choice + 2014))) AddPoints(place + 88);
            else
            {
                // It can't. Note it, and take the place out, unless the choice wants to keep such places
                Store8(place + 77, 1);
                if (Load8(choice + 20) == 0)
                    Store8(place + 76, 0);
            }
        }
    }
    return place == 0 ? 1 : Load8(place + 76);
})

// Draws four corners with the program that only looks at how far away things are.
//   In:  r3 the corners, 20 bytes each
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8218F648, draw_depth_corners, {
    constexpr uint32_t kProgram = vertex_types::kScreen;
    const uint32_t corners = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Prepare: only how far away things are counts
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    PrepareDepthDrawing(ctx, base);
    const uint32_t program = Call(ctx, base, drawing_kind_get_number, kProgram, 0u, 0u);
    Call(ctx, base, device_set_vertex_declaration, Load32(kDevice), program);
    DrawCorners(ctx, base, 5, corners, 20);
    // Back to the usual way
    Call(ctx, base, rasterizer_set_depth_mode, 1u);
    return Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 2u);
})

// An AI character begins an activity: some of them need a thing in its hand, which is created here.
//   In:  r3 character: +20 its unit, +92 its kind, +1352 which activity, +1354 which variant; r4 where to put what is known of it
//   Out: r3 = 1
// (name from the game's own list of behaviors: "activity")
H3_REPLACE_INT(825485D0, behavior_activity_begin, {
    // For each activity 16 bytes; here the number that says whether it holds a weapon: 0 yes, 1 no, 2 if it has only one
    constexpr uint32_t kHoldsWeapon = 0x820237BC, kIsReady = 0x08000000;
    const uint32_t handle = ctx.r3.u32, out = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 432);
    const uint32_t description = frame.Address(0);  // of an object to be created
    Store32(actor + 1720, Load32(actor + 1720) & ~kIsReady);
    // Note which activity it is, and that it hasn't begun yet
    Store16(out + 36, kNone);
    Store16(out + 38, Load16(actor + 1352));
    Store16(out + 40, Load16(actor + 1354));
    if (const uint32_t how = Load32(kHoldsWeapon + uint32_t(Short(actor + 1352)) * 16); how < 3)
    {
        const bool holds = how == 0 || (how == 2 && Short(actor + 770) <= 1);
        Call(ctx, base, actor_set_weapon_raised, handle, holds ? 1u : 0u, 0u);
    }
    // Without a body it can't hold anything
    const uint32_t unit = actor + 20;
    if (Load32(unit) == kNone)
        return 1;
    // {.., +16 the tag of the thing, +20 in which hand, +24 which marker}
    const uint32_t cell = Call(ctx, base, character_get_entry_for, Load32(actor + 92), Load16(actor + 1352), Load16(actor + 1354));
    if (cell == 0 || Load32(cell + 16) == kNone)
        return 1;
    // Create the thing, already in the hand
    Store16(description + 340, 0);
    Store8(description + 347, 0);
    Call(ctx, base, object_description_begin, description, Load32(cell + 16), Load32(unit), 0u);
    Store32(description + 324, Load32(unit));
    Store32(description + 328, Load32(cell + 24));
    Store32(description + 332, Load32(cell + 20));
    Call(ctx, base, object_new, description);
    return 1;
})

// Goes on with a game over the network by one step: takes the next bandwidth measurement, then sends what is waiting.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82089300, network_measure_and_send, {
    constexpr uint32_t kIsWaiting = 0xF820;  // in the game's state
    const uint32_t network = Load32(kMenuTime), game = TlsSlot(ctx, kGame);
    if (game != 0 && Load8(game + kIsWaiting) != 0 && Load8(game) == 0 && Load8(game + 1) != 0)
    {
        // The four last measurements, 16 bytes each, at +112; the oldest one goes
        const uint32_t oldest = kUserSettings + 112;
        if (Load32(oldest) == 0)
        {
            if (Load8(kUserSettings + 180) == 0)
                Call(ctx, base, controllers_tell_menus, network);
        }
        else
        {
            Call(ctx, base, menus_take_button, kMenus, oldest);
            for (uint32_t i = 0; i < 48; i += 8)
                Store64(oldest + i, Load64(oldest + 16 + i));
            for (uint32_t i = 0; i < 16; i += 4)
                Store32(oldest + 48 + i, 0);
        }
    }
    // Send in any case
    return Call(ctx, base, users_update, network);
})

// Finds out where the middle of a rigid body is, in the world.
//   In:  r3 a moving thing {.., +4 bits, +8 its object, .., +32 its bodies, 72 bytes each}; r4 which body; r5 where to put it
//   Out: r3 is what the called function leaves, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8209FDE0, body_get_center, {
    constexpr uint32_t kIsFixed = 7;  // a body that only follows the animation
    const uint32_t thing = ctx.r3.u32, body = Load32(thing + 32) + ctx.r4.u32 * 72, out = ctx.r5.u32;
    const uint32_t physics = Load32(body + 64);
    ppc::FlushModeOff flushModeOff(ctx);
    if ((Load32(thing + 4) >> 8 & 1) == 0 || Load8(physics + 168) != kIsFixed || int32_t(Load32(body + 16)) <= 0
        || Byte(Load32(body + 12)) == -1)
    {
        // The physics know it
        Copy(out, physics + 256, 12);
        return thing;
    }
    // From the object's kind over its model to its physics: where the middle is as long as the bone doesn't move
    const uint32_t bone = uint32_t(Byte(Load32(body + 12)));
    const uint32_t model = TagData(Load32(TagData(Load32(Data(ctx, Load32(thing + 8)))) + 64));
    const uint32_t shapes = Load32(TagData(Load32(model + 60)) + 92);
    GuestFrame frame(ctx, base, 32);
    const uint32_t middle = frame.Address(0);
    const uint32_t result = Call(ctx, base, sub_826119C8, middle, physics + 176, shapes + bone * 176 + 96);
    Copy(out, middle, 12);
    return result;
})

// Makes a sound that begins to play. Some sounds have more to them, which their definition says (see sound_get_reference_block):
// those also
// get a record of 20 bytes, which stays with them.
//   In:  r3 the sound's definition; r4 description {bits, +4 a number, .., +12 more bits, .., +160 whose it is}
//   Out: r3 = the new sound, or -1
// (name unconfirmed)
H3_REPLACE_INT(820F8550, sound_create, {
    constexpr uint32_t kHasOwner = 0x100, kIsShared = 0x100;
    const uint32_t sound = ctx.r3.u32, description = ctx.r4.u32;
    const uint32_t owner = (Load32(description) & kHasOwner) != 0 ? Load32(description + 160) : kNone;
    GuestFrame frame(ctx, base, 48);
    const uint32_t found = frame.Address(0);
    Store32(found, 0);
    // Does it need a record?
    uint32_t place = kNone;
    if (True(Call(ctx, base, sound_get_reference_block, sound, owner, found)))
        place = Call(ctx, base, sound_instance_new, Load32(found));
    // No, so just make the sound
    if (place == kNone)
        return Call(ctx, base, sound_play_if_heard, sound, description, 0u);
    if (const uint32_t settings = Call(ctx, base, sound_get_playback, sound, owner); settings != 0 && (Load32(settings + 12) & 1) != 0)
        Store16(description + 12, Load16(description + 12) | kIsShared);
    // The record comes first, because the new sound asks it for its settings
    Call(ctx, base, sound_source_attach, place, description);
    const uint32_t created = Call(ctx, base, sound_play_if_heard, sound, description, 0u);
    if (created == kNone)
    {
        Call(ctx, base, looping_sound_delete, place);
        return created;
    }
    // From now on, the record knows which sound it is
    const uint32_t entry = Element(Load32(kPendingSounds), place, 20);
    Store8(entry + 3, 1);
    Store32(entry + 12, created);
    Store16(entry + 6, Load32(description + 4));
    Call(ctx, base, sound_group_play_event, place, 0u);
    return created;
})

// Works out a number for each cluster (room) in a list: how much of a sound comes through. One that is in the list twice is worked
// out only once.
//   In:  r3 and r4 are passed on; r5 how many; r6 the list; r7 where to put the numbers
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82165218, clusters_get_values, {
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32, list = ctx.r6.u32, out = ctx.r7.u32;
    const int32_t count = int32_t(ctx.r5.u32);
    GuestFrame frame(ctx, base, 16480);
    const uint32_t places = frame.Address(16);  // for each cluster: where in the list it was first
    // A new count: all marks of the last time are out of date at once, without having to erase them
    const uint32_t marks = ClusterMarks(ctx);
    Store32(marks + 4, Load32(marks + 4) + 1);
    Store8(marks + 1, 1);
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t result = a;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t cluster = Load16(list + uint32_t(i) * 2), value = out + uint32_t(i) * 4;
        const uint32_t number = uint32_t(int32_t(int8_t(cluster >> 8)) * 256) + (cluster & 0xFF);  // {part of the level, cluster}
        const uint32_t place = places + number * 4;
        if (Load32(marks + 8 + number * 4) == Load32(marks + 4))
        {
            Copy(value, out + Load32(place) * 4, 4);
            continue;
        }
        // The called function also marks it as done
        Store32(place, uint32_t(i));
        result = Call(ctx, base, sound_way_length, a, b, places, cluster);
        StoreFloat(value, ctx.f1.f64);
    }
    Store8(marks + 1, 0);
    return result;
})

// Works out the three angles of a turn.
//   In:  r3 the turn as four numbers {x, y, z, w}; r4 where to put the angles
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8219E1F0, quaternion_to_angles, {
    constexpr uint32_t kTwo = 0x820242D8, kMinusTwo = 0x82000ABC, kMinusOne = 0x82032938;
    const uint32_t turn = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double two = Real(kTwo);
    // The angle of a direction with these two sides
    const auto Angle = [&](double up, double along) {
        ctx.f1.f64 = up;
        ctx.f2.f64 = along;
        return Call(ctx, base, game_atan2);
    };
    // The first angle
    double x = Real(turn), y = Real(turn + 4), z = Real(turn + 8), w = Real(turn + 12);
    const double xx = Single(x * x), yy = Single(y * y), zz = Single(z * z), ww = Single(w * w);
    Angle(Single(MultiplyAdd(y, x, Single(z * w)) * two), Single(Single(Single(xx - yy) - zz) + ww));
    const double first = Single(ctx.f1.f64);
    // (the four numbers are read again each time, as in the original: the result may be written over them)
    x = Real(turn), y = Real(turn + 4), z = Real(turn + 8), w = Real(turn + 12);
    StoreFloat(out, first);
    uint32_t result =
        // The second angle
        Angle(Single(MultiplyAdd(z, y, Single(x * w)) * two), Single(Single(zz - Single(yy + xx)) + ww));
    const double second = Single(ctx.f1.f64);
    x = Real(turn), y = Real(turn + 4), z = Real(turn + 8), w = Real(turn + 12);
    StoreFloat(out + 8, Real(kZero));
    StoreFloat(out + 4, second);
    // The last one from its sine, kept between -1 and 1
    const double length = Single(Single(Single(zz + yy) + xx) + ww);
    const double sine = Single(Single(z * x - Single(y * w)) * Real(kMinusTwo));
    // All four numbers are 0: that is no turn, and one can't divide by it
    if (length == Real(kZero))
        return result;
    double value = Single(sine / length);
    if (value > Real(kMinusOne))
    {
        if (!(value < Real(kOne)))
            value = Real(kOne);
    }
    else
        value = Real(kMinusOne);
    // From the sine back to the angle
    ctx.f1.f64 = value;
    result = Call(ctx, base, game_asin);
    StoreFloat(out + 8, Single(ctx.f1.f64));
    return result;
})

// Works out which parts of all moving things can touch each other, and then does the same for the bodies that wait.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821BC888, physics_update_all_filters, {
    GuestFrame frame(ctx, base, 80);
    const uint32_t answer = frame.Address(0), search = frame.Address(16);  // {begins, second list, group, body, world, ..}
    // Begin the search before the first body, and say that all are being worked on
    Store32(search + 16, 0);
    Store16(kPhysicsDepth, Load16(kPhysicsDepth) + 1);
    Store8(search + 1, 0);
    Store32(search + 12, Load32(kHavokWorld));
    Store32(search + 4, kNone);
    Store32(search + 8, kNone);
    Store8(search, 1);
    // The bodies of the world lie in groups: those that move, and those that rest
    while (True(Call(ctx, base, block_cursor_advance, search)))
    {
        const uint32_t groups = Load32(Load32(search + 12) + (Load8(search + 1) == 0 ? 40 : 52));
        const uint32_t bodies = Load32(Load32(groups + Load32(search + 4) * 4) + 76);
        Call(ctx, base, body_note_contacts, Load32(bodies + Load32(search + 8) * 4));
    }
    Store16(kPhysicsDepth, Load16(kPhysicsDepth) - 1);
    // Those that wait {.., +8 their list, +12 how many, .., +20 the last one that was done}
    while (true)
    {
        const uint32_t waiting = Load32(kPhysicsListener);
        const int32_t next = int32_t(Load32(waiting + 20) + 1);
        if (next >= int32_t(Load32(waiting + 12)))
            return Call(ctx, base, shared_list_clear, waiting);
        const uint32_t list = Load32(waiting + 8);
        Store32(waiting + 20, uint32_t(next));
        const uint32_t body = Load32(list + uint32_t(next) * 4);
        Call(ctx, base, havok_reference_remove, body);
        if (Load8(Call(ctx, base, havok_body_is_awake, answer, body)) == 0)
            Call(ctx, base, body_note_contacts, body);
    }
})

// Looks for each player who plays here which rank they have now, and which picture belongs to it.
//   In:  nothing
//   Out: r3 = -1, or as it came if nobody plays
// (name unconfirmed)
H3_REPLACE_INT(8220A588, players_update_emblems, {
    const auto Unit = [&](uint32_t player) { return Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (player + 46) * 4); };
    uint32_t player = 0, result = ctx.r3.u32;
    // The first one who has a character
    while (player < 4 && Unit(player) == kNone)
        ++player;
    if (player == 4)
        return result;
    while (player != kNone)
    {
        if (const uint32_t unit = Unit(player); unit != kNone)
        {
            const uint32_t number = Call(ctx, base, player_choose_round_message, unit),
                shown = TlsSlot(ctx, tls::kLocalGameEngineGlobals) + player * 12 + 20;
            // Only if the rank has changed: look for the picture that belongs to it
            if (number != Load32(shown))
            {
                // {.., +288 how many pictures, +292 those, 36 bytes each}
                const uint32_t pictures = Load32(TagData(Load32(Load32(kGameGlobalsTag) + 416)) + 16);
                Store32(shown, number);
                Store32(shown + 4, 0);
                Store32(shown + 8, kNone);
                const int32_t count = int32_t(Load32(pictures + 288));
                for (int32_t i = 0; i < count; ++i)
                    if (Short(Load32(pictures + 292) + 4 + uint32_t(i) * 36) == int32_t(number))
                    {
                        Store32(shown + 8, uint32_t(i));
                        break;
                    }
            }
        }
        result = player = Call(ctx, base, user_next_with_player, player);
    }
    return result;
})

// Makes a motor for a joint between two bodies: one that works like a spring with a brake, or one that holds a position.
//   In:  r3 {.., +72 the physics model}; r4 which {kind: 0 none, 1 a spring, else one that holds a position; +2 which of them}; r5 where
//        to put the angle that it turns to
//   Out: r3 = the motor, none = 0
// (name unconfirmed)
H3_REPLACE_INT(82253E90, joint_motor_create, {
    constexpr uint32_t kUse = 42;
    const uint32_t model = Load32(ctx.r3.u32 + 72), out = ctx.r5.u32, entry = ctx.r4.u32;
    const int32_t which = Short(entry + 2);
    ppc::FlushModeOff flushModeOff(ctx);
    StoreFloat(out, Real(kZero));
    const uint32_t kind = Load16(entry);
    // There is no motor
    if (which == -1 || kind == 0)
        return 0;
    // The memory comes from the thread's own store. Each motor knows its size
    const auto Take = [&](uint32_t size) {
        const uint32_t store = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        const uint32_t motor = Call(ctx, base, havok_memory_allocate, store, size, kUse);
        Store16(motor + 4, size);
        return motor;
    };
    // Its largest force, how stiff it is, and how much it brakes
    if (kind == 1)
    {
        const uint32_t spring = Load32(model + 32) + uint32_t(which) * 24, motor = Take(28);
        ctx.f3.f64 = Real(spring + 4);
        ctx.f2.f64 = Real(spring + 16);
        ctx.f1.f64 = Real(spring + 12);
        const uint32_t result = Call(ctx, base, sub_8264C5B0, motor);
        StoreFloat(out, Real(spring + 20));
        return result;
    }
    // The other kind: one number, then four more that belong together
    const uint32_t holder = Load32(model + 44) + uint32_t(which) * 32, memory = Take(36);
    ctx.f1.f64 = Real(kZero);
    const uint32_t motor = Call(ctx, base, sub_8264C6D8, memory);
    StoreFloat(motor + 16, Real(holder + 4));
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(motor + 20 + i, Real(holder + 12 + i));
    StoreFloat(out, Real(holder + 28));
    return motor;
})

// Draws four corners with the game's own two programs for it, if it has them.
//   In:  r3 the corners, 24 bytes each
//   Out: r3 is what the last function leaves, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82459E40, draw_corners_with_own_programs, {
    constexpr uint32_t kProgram = vertex_types::kTransparent, kSetUp = 3;
    const uint32_t corners = ctx.r3.u32, tag = Load32(Load32(kGameGlobalsTag) + 1272);
    const uint32_t programs = Load32((tag != kNone ? TagData(tag) : 0) + 60);
    const uint32_t forCorners = programs + 640 + 12, forPixels = programs + 656 + 12;  // two tags
    // The game doesn't have them
    if (Load32(forPixels) == kNone || Load32(forCorners) == kNone)
        return corners;
    // Tell the chip only when that isn't so yet
    if (Load32(kBlendWay) != kSetUp)
    {
        Store32(kBlendWay, kSetUp);
        Call(ctx, base, device_set_mixing, Load32(kDevice), kSetUp);
    }
    Call(ctx, base, rasterizer_set_depth_mode, 1u);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    const uint32_t layout = Call(ctx, base, drawing_kind_get_number, kProgram, 0u, 0u);
    Call(ctx, base, device_set_vertex_declaration, Load32(kDevice), layout);
    Call(ctx, base, device_choose_vertex_shader, TagData(Load32(forCorners)), kProgram, 0u, entry_points::kDefault);
    Call(ctx, base, device_choose_pixel_shader, TagData(Load32(forPixels)), entry_points::kDefault);
    DrawCorners(ctx, base, 6, corners, 24);
    return Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 2u);
})

// Looks how far an AI character can go straight on before something stops it.
//   In:  r3 character: +920 where it is, +932 its size, +936 its place on the map of ways; r4 where to; r7 where to say that it
//        would fall, or 0; r8 where to put how far, 1 = all the way, or 0; f1 how wide it is
//   Out: r3 = 1 something is in its way
// (name unconfirmed)
H3_REPLACE_INT(82516228, actor_test_way, {
    const uint32_t handle = ctx.r3.u32, to = ctx.r4.u32, falls = ctx.r7.u32, distance = ctx.r8.u32;
    const uint32_t actor = Actor(ctx, handle), place = actor + 936;
    const double width = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t point = frame.Address(0), hit = frame.Address(16);  // {.., +16 and +18 what is there, .., +24 how far}
    // At first: all the way is free
    if (distance != 0)
        StoreFloat(distance, Real(kOne));
    uint32_t result = 0;
    // Some characters aren't tested, for them the way is always free
    if (Load8(actor + 825) == 0)
    {
        // Where does it stand? If it isn't on walkable ground, nothing can be said
        Call(ctx, base, actor_update_own_location, handle);
        if (True(Call(ctx, base, pathfinding_sector_reference_valid, place)))
        {
            // Follow the walkable ground from there to the goal
            Call(ctx, base, reference_frame_vector_to_local, Load16(actor + 932), to, point);
            ctx.f1.f64 = width;
            if (True(Call(ctx, base, ai_sector_path_test, actor + 920, Load32(place), Load32(kUsualPathSettings), point, 0u, 0u, hit)))
            {
                if (distance != 0)
                    StoreFloat(distance, Real(hit + 24));
            }
            else if (Load16(hit + 16) != 0xFFFF || Load16(hit + 18) != 0xFFFF)
                result = 1;
            else if (distance != 0)
                StoreFloat(distance, Real(kZero));
        }
    }
    // (this function never finds out that it would fall)
    if (falls != 0)
        Store8(falls, 0);
    return result;
})

// Looks again how each character that a squad knows of can be seen: hidden by its equipment, or partly.
//   In:  r3 squad: +28 the first it knows of
//   Out: r3 is what the last function leaves, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82556788, squad_update_seen_units, {
    uint32_t result = ctx.r3.u32;
    for (uint32_t next = Load32(TlsElement(ctx, kActorSquads, ctx.r3.u32, 264) + 28); next != kNone;)
    {
        // {.., +2 the kind, +4 how it is seen, +8 whom, .., +28 the next one, .., +43 it is a player, +46 hidden, +192 partly}
        const uint32_t known = TlsElement(ctx, kTargets, next, 196), unit = Load32(known + 8);
        next = Load32(known + 28);
        if (const uint32_t data = UnitData(ctx, unit); data != 0)
        {
            const uint32_t isPlayer = Load8(known + 43);
            Store8(known + 46, Load32(data + 372) >> 7 & 1);
            if (isPlayer != 0)
                Store8(known + 192, Load32(data + 372) >> 8 & 1);
        }
        // Those that it really sees: note anew where they are
        if (Load16(kKnowledgeKinds + 6 + uint32_t(Short(known + 2)) * 16) == 0 && Load16(known + 4) == 1)
            result = Call(ctx, base, aim_record_update, known + 84, unit, kNone, 0u);
    }
    return result;
})

// Puts all objects where they are between two steps of the game, so that a picture can be drawn.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82107688, objects_interpolate, {
    constexpr uint32_t kIsAttached = 4, kIsDone = 8, kFollows = 1;
    const uint32_t moved = TlsSlot(ctx, tls::kEarlyMovers), count = Load32(moved + 9856);
    // While this is set, nothing may be taken out of the table
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 3, 1);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t object = Load32(moved + 9728 + i * 4), bits = Load8(ObjectEntry(ctx, object) + 2);
        if ((bits & kIsAttached) == 0 || (bits & kIsDone) != 0)
            continue;
        // First its bones, then where it is between the two steps
        Call(ctx, base, object_update_all, object);
        Call(ctx, base, object_note_movement, object, i);
    }
    // Then all others that follow something: only objects with bit 2, of the types in 12
    constexpr uint32_t kBits = 2, kTypes = 12, kHow = 4;
    GuestFrame frame(ctx, base, 96);
    const uint32_t search = frame.Address(12);
    BeginTableSearch(search, TlsSlot(ctx, tls::kObjects));
    while (const uint32_t entry = Call(ctx, base, data_iterator_next_with_flags, search, kBits, kTypes, kHow))
        if ((Load32(Load32(entry + 12) + 172) & kFollows) == 0)
            Call(ctx, base, object_update_all, Load32(search + 4));
    const uint32_t result = Call(ctx, base, weapons_fire_marked_barrels);
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 3, 0);
    return result;
})

// Finds the cluster (room) in which a camera is. When it is in none, the last one that was known counts.
//   In:  r3 view {.., +332 where the camera is, .., +660 = 1 it is in none, +661 the last cluster: part of the level, number};
//        r4 where to put it, two bytes
//   Out: r3 = the cluster, none = -1
// (name unconfirmed)
H3_REPLACE_INT(82153E00, view_find_cluster, {
    const uint32_t view = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t cluster = kNone;
    {
        GuestFrame frame(ctx, base, 48);
        const uint32_t part = frame.Address(0);
        if (const uint32_t leaf = Call(ctx, base, level_find_leaf_of_point, view + 332, part); leaf != kNone)
            cluster = Call(ctx, base, structure_bsp_leaf_get_cluster_reference, Load32(part), leaf);
    }
    Store16(out, cluster);
    if (Load8(out) != 0xFF)
    {
        Store16(view + 661, cluster);
        Store8(view + 660, 0);
        return cluster;
    }
    int32_t part = Byte(view + 661);
    const uint32_t loaded = Load32(kActiveParts);
    Store8(view + 660, 1);
    if (part == -1 || (ShiftBit(uint32_t(part)) & loaded) == 0)
        part = 31 - std::countl_zero(loaded & (0 - loaded));  // the first one that is there
    part = int8_t(part);
    Store8(out, uint32_t(part));
    // The number may not fit to this part of the level
    const int32_t last = int32_t(Load32(LevelPart(part) + 180)) - 1;
    Store8(out + 1, uint32_t(std::min(int32_t(Load8(view + 662)), last)));
    return cluster;
})

// Makes the camera of a player's view from what the player looks through, and keeps two copies: one for each step of drawing.
//   In:  r3 {.., +4 the camera, 136 bytes, +140 its matrices, 192 bytes, +332 and +468 the copies, +664 where the player looks:
//        {.., +4 direction, +28 upwards, +40 place, +52 how far in front}}; r4 the picture's width; r5 its height
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8217E710, view_make_camera, {
    constexpr uint32_t kTwo = 0x820242D8, kMinusHalf = 0x82000ABC, kNearest = 0x82000AC4;
    const uint32_t view = ctx.r3.u32, width = ctx.r4.u32, height = ctx.r5.u32;
    const uint32_t camera = view + 4, matrices = view + 140, look = view + 664, distance = look + 52;
    ppc::FlushModeOff flushModeOff(ctx);
    // Two areas of the picture {top, left, bottom, right}: what is seen, and what is drawn
    Store16(camera + 82, width);
    Store16(camera + 74, width);
    Store16(camera + 80, height);
    Store16(camera + 78, 0);
    Store16(camera + 70, 0);
    Store16(camera + 76, 0);
    Store16(camera + 68, 0);
    Store16(camera + 72, height);
    // It stands a little behind
    const double back = Single(Real(distance) * Real(kMinusHalf));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(camera + i, MultiplyAdd(Real(look + 4 + i), back, Real(look + 40 + i)));
    Copy(camera + 12, look + 4, 12);
    Copy(camera + 24, look + 28, 12);
    StoreFloat(camera + 92, Real(distance));
    const double far = Real(distance);
    Store8(camera + 36, 0);
    const double near = Real(camera + 92);
    Store8(camera + 116, 0);
    StoreFloat(camera + 40, Real(kNearest));
    StoreFloat(camera + 96, MultiplyAdd(far, Real(kTwo), near));
    StoreFloat(camera + 44, Real(kOne));
    // Its matrices, and the copies
    Call(ctx, base, camera_make_matrices, look, camera + 68, matrices);
    Call(ctx, base, memory_copy, view + 332, camera, 136u);
    return Call(ctx, base, memory_copy, view + 468, matrices, 192u);
})

// Counts how long a vehicle has stood still. After a while it looks for another state.
//   In:  r3 vehicle: +358 where its state is {.., +14 which, +15 how many ticks}
//   Out: r3 is what the last function leaves, or the vehicle
// (name unconfirmed)
H3_REPLACE_INT(82389468, vehicle_update_rest, {
    constexpr int32_t kMost = 126;
    const uint32_t vehicle = ctx.r3.u32, data = Data(ctx, vehicle), state = data + uint32_t(Short(data + 358));
    const int32_t now = Byte(state + 14);
    const uint32_t contact = Load32(data + 160);
    // It has no state yet, no body in the physics, or it still moves
    if (now == -1 || contact == kNone || (Load32(Element(Load32(kPhysicsBodies), contact, 144) + 4) >> 8 & 1) == 0)
        return vehicle;
    // One byte, so the count stops at 126
    const int32_t ticks = std::min(Byte(state + 15) + 1, kMost);
    ppc::FlushModeOff flushModeOff(ctx);
    Store8(state + 15, uint32_t(ticks));
    // How many ticks are enough? About a quarter of a second
    const double rate = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
    if (ticks > TruncateToInt32(MultiplyAdd(rate, Real(kHalf - 4), Real(kHalf))))
        if (const uint32_t next = Call(ctx, base, biped_find_upper_side, vehicle); int32_t(next) != now)
            Call(ctx, base, unit_begin_after_physics, vehicle, next);
    // Move its animation on in any case
    return Call(ctx, base, unit_update_muscles, vehicle);
})

// An AI character takes a place at an object, such as a seat, for itself. Who had it before loses it.
//   In:  r3 character: +32 its kind, +1364 whose place it has, +1368 when, +1374 which; r4 object; r5 which place; f1 when
//   Out: r3 = 1 it has it now
// (name unconfirmed)
H3_REPLACE_INT(8251ACF0, actor_take_place_at_object, {
    constexpr uint32_t kPlaces = 64, kIsComing = 4;
    const uint32_t handle = ctx.r3.u32, object = ctx.r4.u32, place = ctx.r5.u32;
    const double when = ctx.f1.f64;
    // There are 64 places at most
    if (place >= kPlaces)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, object), actor = Actor(ctx, handle);
    // Two lists of places: for those on the one side and for the others
    const uint32_t kind = uint32_t(Short(actor + 32));
    const bool isFirstSide = kind == 1 || True(Call(ctx, base, teams_are_allied, kind, 1u));
    // Somebody has it already: take it away, and make that one choose again
    if (const uint32_t before = Call(ctx, base, vehicle_seat_get_next_user, object, place, uint32_t(Short(actor + 32))); before != kNone)
    {
        const uint32_t loser = Actor(ctx, before);
        Call(ctx, base, actor_forget_target_slot, before);
        const int32_t state = Short(loser + 1376);
        Store16(loser + 1374, kNone);
        Store32(loser + 1364, kNone);
        // It was on its way there already: back to the state before
        if (state >= 2)
        {
            Store16(loser + 1376, 2);
            Store16(loser + 1372, Load16(loser + 1372) & ~kIsComing);
            Store16(loser + 1384, 0);
        }
    }
    // Note it on both sides: who has this place, and which place the character has
    Store32(data + (place + (isFirstSide ? 0 : kPlaces) + 326) * 4, handle);
    StoreFloat(actor + 1368, when);
    Store16(actor + 1374, place);
    Store32(actor + 1364, object);
    return 1;
})

// Lets a sound or effect stay where it is: everything that hung on an object is now measured in the world.
//   In:  r3 effect {.., +4 bits, +8 its tag, .., +48 the object, .., +65 to +67 how it hangs there, .., +92 lists of parts}
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(820F7998, effect_detach, {
    constexpr uint32_t kHasEnded = 0x20, kIsDetached = 0x40, kHangs = 0x80;
    const uint32_t effect = TlsElement(ctx, tls::kEffects, ctx.r3.u32, 156), tag = TagData(Load32(effect + 8));
    ppc::FlushModeOff flushModeOff(ctx);
    // One that would go on forever has to end now. The others end by themselves
    if ((Load32(effect + 4) >> 1 & 1) == 0)
        Store32(effect + 4, Load32(effect + 4) | kIsDetached);
    else
    {
        Store32(effect + 4, Load32(effect + 4) | kHasEnded);
        StoreFloat(effect + 128, Real(tag + 16));
    }
    GuestFrame frame(ctx, base, 144);
    const uint32_t bone = frame.Address(0);  // a matrix
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(tag + 32)); ++i)
    {
        uint32_t next = Load32(effect + 92 + i * 4);
        while ((next = Call(ctx, base, effect_location_next, effect, next, 0u)) != kNone)
        {
            // {.., +2 which bone, .., +8 the next one, +12 where it is, as a matrix}
            const uint32_t location = TlsElement(ctx, tls::kEffectLocations, next, 64), node = Load16(location + 2);
            next = Load32(location + 8);
            // It was measured from a bone of the object: from now on it stays where it is in the world
            if (node != 0xFFFF && Load32(effect + 48) != kNone)
            {
                Call(ctx, base, effect_get_node_matrix, effect, node, bone);
                Call(ctx, base, matrix4x3_multiply, bone, location + 12, location + 12);
            }
            Store16(location + 2, kNone);  // it has no bone any more, also when there was no object
        }
    }
    // Now it hangs on nothing
    const uint32_t foundMapPart = Call(ctx, base, thing_find_map_part, effect);
    Store32(effect + 4, Load32(effect + 4) & ~kHangs);
    for (uint32_t i = 65; i <= 67; ++i)
        Store8(effect + i, 0);
    Store32(effect + 48, kNone);
    return foundMapPart;
})

// Works out how a sound is heard from where somebody listens: how loud on each loudspeaker, how late, how muffled, and at which
// pitch. This is X3DAudioCalculate of Microsoft's X3DAudio library.
//   In:  r3 the library's settings (loudspeakers, speed of sound); r4 the listener {forward, +12 up, +24 place, +36 speed, +48 its
//        cone}; r5 the source {its cone, +4 forward, +16 up, +28 place, +40 speed, .., +60 how many channels, ..}; r6 what is
//        wanted, one bit each; r7 where to put it (X3DAUDIO_DSP_SETTINGS): +36 how far
//   Out: r3 is what the last function leaves
// (name from the library, whose bits and values are in the same places)
H3_REPLACE_INT(8213BCE8, x3daudio_calculate, {
    // The bits of the library: X3DAUDIO_CALCULATE_MATRIX, _DELAY, .. By distance: how loud, how muffled (4 and 8) and the echo (16)
    constexpr uint32_t kLoudspeakers = 1, kDelay = 2, kByDistance = 0x1D, kDoppler = 0x20, kAngle = 0x40;
    const uint32_t settings = ctx.r3.u32, listener = ctx.r4.u32, source = ctx.r5.u32, wanted = ctx.r6.u32, out = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t way = frame.Address(0);
    ppc::FlushModeOff flushModeOff(ctx);
    // How far is it from the source to the listener?
    Call(ctx, base, vector3d_subtract, listener + 24, source + 28, way);
    uint32_t result = Call(ctx, base, magnitude3d, way);
    StoreFloat(out + 36, ctx.f1.f64);
    // The angle between where the source points and the way to the listener
    if ((wanted & kAngle) != 0)
        result = Call(ctx, base, sub_826E1C70, settings, listener, source, out);
    if ((wanted & kByDistance) != 0)
    {
        // What the distance does
        result = Call(ctx, base, x3daudio_calculate_distance_effects, settings, source, wanted, out);
        // A cone makes it quieter at the sides and behind: one that the source sounds into, and one that the listener hears with
        if (Load32(source + 60) == 1 && Load32(source) != 0)
            result = Call(ctx, base, sub_826E1D08, settings, listener, source, wanted, out);
        if (Load32(listener + 48) != 0)
            result = Call(ctx, base, sub_826E2018, settings, listener, source, wanted, out);
        // Share it out to the loudspeakers, by the direction from which it comes
        if ((wanted & kLoudspeakers) != 0)
            result = Call(ctx, base, sound_get_loudspeaker_volumes, settings, listener, source, wanted, out);
    }
    // It reaches one ear a little later than the other
    if ((wanted & kDelay) != 0)
        result = Call(ctx, base, sub_826E23D0, settings, listener, source, out);
    // The pitch is higher while they come closer, and lower while they move apart
    if ((wanted & kDoppler) != 0)
        return Call(ctx, base, x3daudio_calculate_doppler, settings, listener, source, out);
    return result;
})

// Chooses how bright and how colorful a view is, from the settings of the room in which the camera is.
//   In:  r3 view: +664 its settings {.., +228 what they are now}, +668 and +672 two results, +8552 the brightness; f1 how much
//        time has passed
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8216AD08, view_update_brightness, {
    const uint32_t view = ctx.r3.u32, level = Load32(kScenario);
    const double time = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const auto TagOrNone = [](uint32_t holder, uint32_t at) {
        return holder != 0 && Load32(holder + at) != kNone ? TagData(Load32(holder + at)) : 0;
    };
    // Three may have a say: this room, the level, and the game as a whole
    const uint32_t levelColors = TagOrNone(level, 1724);
    uint32_t own = 0;  // what this room wants
    {
        GuestFrame frame(ctx, base, 48);
        const uint32_t cluster = frame.Address(0);
        Call(ctx, base, view_find_cluster, view, cluster);
        const uint32_t part = LevelPart(Byte(cluster));
        if (const int32_t which = Byte(Load32(part + 184) + Load8(cluster + 1) * 220 + 26); which != -1)
            own = Load32(part + 148) + uint32_t(which) * 48;
        const uint32_t gameColors = TagOrNone(Load32(kGameGlobalsTag), 1288), settings = Load32(view + 664);
        // It changes slowly, as eyes do when one goes from the dark into the light
        ctx.f1.f64 = time;
        Call(ctx, base, view_update_exposure, settings + 228, settings, own, levelColors, gameColors);
        Call(ctx, base, exposure_scale_get, Load32(view + 664) + 228);
        const uint32_t now = Load32(view + 664) + 228;
        StoreFloat(view + 8552, Single(Real(TlsSlot(ctx, tls::kScriptedExposure) + 4) * ctx.f1.f64));
        Call(ctx, base, view_get_exposure, now);
        StoreFloat(view + 668, ctx.f1.f64);
        const uint32_t result = Call(ctx, base, exposure_scale_get, Load32(view + 664) + 228);
        StoreFloat(view + 672, ctx.f1.f64);
        return result;
    }
})

// Chooses which character a player who plays here controls, or none (-1).
//   In:  r3 which player here, 0 to 3; r4 character
//   Out: r3 is what the last function leaves, or as it came
// (name unconfirmed)
H3_REPLACE_INT(821F7750, local_player_set_unit, {
    const uint32_t player = ctx.r3.u32, unit = ctx.r4.u32, place = (player + 50) * 4;
    const uint32_t before = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + place);
    // Nothing changes
    if (unit == before)
        return player;
    // First the player has none
    if (unit != kNone)
    {
        Call(ctx, base, local_player_set_unit, player, kNone);
        Store32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + place, unit);
    }
    // What the player did with the buttons begins again
    if (player != kNone)
    {
        const uint32_t inputs = TlsSlot(ctx, tls::kPlayerControlGlobals), own = inputs + 960 + player * 108;
        if (Load8(inputs + 1419) == 0 || Load32(own) != unit)
        {
            Store32(own, unit);
            Call(ctx, base, player_input_start, unit, own + 4);
        }
    }
    // The view in front of the eyes, the music and the rest have to know as well
    Call(ctx, base, first_person_set_body, player, unit, 1u);
    if (unit != kNone)
    {
        Call(ctx, base, engine_player_marker_set, player, unit);
        return Call(ctx, base, effects_player_mask_set, unit, player, 1u);
    }
    const uint32_t result = Call(ctx, base, effects_player_mask_set, before, player, 0u);
    Store32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + place, kNone);
    return result;
})

// Looks from one place towards another, and gives the point where the view ends: a little before a wall, or the place itself.
//   In:  r3 from; r4 the way to go; r5 where to put the point; r6 an object that doesn't count
//   Out: r3 = 1 there is one, 0 the start already lies in something
// (name unconfirmed)
H3_REPLACE_INT(8228C500, world_point_before_wall, {
    constexpr uint32_t kMore = 0x200, kLittle = 0x820334A8, kIsInside = 0xFF;
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32, out = ctx.r5.u32, except = ctx.r6.u32;
    GuestFrame frame(ctx, base, 176);
    const uint32_t way = frame.Address(0), hit = frame.Address(16);  // {.., +8 where, .., +24 in what, .., +32 which material}
    ppc::FlushModeOff flushModeOff(ctx);
    // Two words of flags in one register: what can be hit
    const Whole flags{Load64(kLineTestShot) | uint64_t(kMore) << 32};
    Store64(way, flags.bits);
    Store16(hit + 32, kNone);
    if (!True(Call(ctx, base, collision_test_between, flags, from, to, except, kNone, hit)))
    {
        Copy(out, to, 12);
        return 1;
    }
    if (Load8(hit + 24) == kIsInside)
        return 0;
    // A little back towards the start
    double wall[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        wall[i] = Real(hit + 8 + i * 4);
        StoreFloat(way + i * 4, Single(Real(from + i * 4) - wall[i]));
    }
    // Make it one long, then go a little of that
    Call(ctx, base, vector3d_normalize, way);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(out + i * 4, MultiplyAdd(Real(way + i * 4), Real(kLittle), wall[i]));
    return 1;
})

// A character gets into the air, by a jump or a fall.
//   In:  r3 character: +354 where its slots are, +358 where the motor's part of its data is
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82385640, motor_airborne_enter, {
    constexpr uint32_t kFalls = 0x82033BC0, kIsInAir = 1;
    const uint32_t object = ctx.r3.u32, movement = Data(ctx, object) + uint32_t(Short(Data(ctx, object) + 358));
    ppc::FlushModeOff flushModeOff(ctx);
    // Everything as in the first moment
    Store16(movement + 8, 0);
    Store16(movement + 4, 0);
    if (Load8(Data(ctx, object) + 1218) != kIsInAir)
        Call(ctx, base, character_movement_set_way, Data(ctx, object) + 1216, 1u);
    // Does it move upwards (a jump), or not (a fall)? That decides where in the arc its animation begins
    GuestFrame frame(ctx, base, 80);
    const uint32_t speed = frame.Address(0);
    Call(ctx, base, object_get_velocities, object, speed, 0u);
    const bool rises = Real(speed + 8) > Real(kAlmostNothing);
    const double start = Real(rises ? kZero : kHalf);
    StoreFloat(movement + 12, Real(rises ? kZero : kFalls));
    StoreFloat(movement + 20, start);
    Store32(movement + 24, 0);
    StoreFloat(movement + 16, start);
    // If it dashes or leaps at the moment, that is over
    const uint32_t slot = Data(ctx, object) + uint32_t(Short(Data(ctx, object) + 354)), kind = Load32(slot + 4);
    if (Load32(slot) != kNone && Load32(slot + 8) != kNone && Load8(slot + 26) != 0 && (kind == 6 || kind == 42))
        Call(ctx, base, motor_stop_slots, object, 1u, 0u);
    return 1;
})
