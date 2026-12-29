// Larger functions from many places: scripts, the AI's timing and groups, weapons and other objects, the camera, light, and what
// is drawn on the screen.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_news.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/string_names.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_ai.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82084740, data_iterator_next);

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace motor_states = h3::native::motor_states;
namespace motor_tasks = h3::native::motor_tasks;

namespace
{
    namespace match_news = h3::native::game::match_news;
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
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

    constexpr uint32_t kTwo = 0x820242D8;          // 2.0
    constexpr uint32_t kNothing = 0x8272D274;      // the number that stands for "nothing to do" when an AI character decides
    constexpr uint32_t kAnyChoice = 0x8272D278;    // the same for "whatever is best"
    constexpr uint32_t kBoneSpace = 0x8203AAC8;    // a place of zeros, for things without one of their own
    constexpr uint32_t kSquads = 132;              // slot of the table of squads, 176 bytes each
    constexpr uint32_t kPropSize = 60, kTargetSize = 196, kSquadSize = 176, kPlaceSize = 1316;

    // Whole numbers with the nearest float
    double Float(int64_t value) { return Single(double(value)); }

    // A number of seconds in ticks of the game, rounded
    int32_t Ticks(const PPCContext& ctx, uint32_t secondsAt)
    {
        const double rate = Float(Short(TlsSlot(ctx, kGameTime) + 4));
        return ppc::Fctiwz(Single(rate * Real(secondsAt) + Real(kHalf)));
    }

    // The current tick
    int32_t Now(const PPCContext& ctx) { return int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)); }

    // Is the AI switched on? (Its state can be gone while a map is loaded)
    bool AiIsOn(const PPCContext& ctx) { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; }

    // Asks for each entry of a table in turn, as long as the AI is on. Calls visit(entry, handle)
    template <typename Visit>
    void ForEachWhileAiIsOn(PPCContext& ctx, uint8_t* base, uint32_t search, uint32_t slot, Visit visit)
    {
        if (AiIsOn(ctx))
            BeginTableSearch(search, TlsSlot(ctx, slot));
        while (AiIsOn(ctx))
        {
            const uint32_t entry = Call(ctx, base, data_iterator_next, search);
            if (entry == 0)
                break;
            visit(entry, Load32(search + 4));
        }
    }

    // Finds the two keys of a curve between which a time lies. A curve is {how many keys, +4 where they are}, and each key starts
    // with its time, a whole number.
    //   share: how far the time is from the first of the two to the second, 0 to 1
    // Returns the address of the first one
    uint32_t FindKey(uint32_t curve, uint32_t keySize, double search, double time, double& share)
    {
        const uint32_t keys = Load32(curve + 4);
        // From the end back to the last key that isn't after the time; never past the first one
        int32_t i = int32_t(Load32(curve)) - 2;
        while (i > 0 && Float(Load32(keys + uint32_t(i) * keySize)) > search)
            --i;
        const uint32_t key = keys + uint32_t(i) * keySize;
        const uint32_t from = Load32(key), length = Load32(key + keySize) - from;
        share = ClampToUnit(Single(Single(time - Float(from)) / Float(length)));
        return key;
    }
}

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820A8BF0, ai_iterator_next_marked);
H3_GAME_FUNCTION(820A9A98, squads_update_spawning);
H3_GAME_FUNCTION(820AAF90, script_thread_evaluate);
H3_GAME_FUNCTION(820AB6C8, hs_reference_get_address);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820AB9C0, hs_global_get_type);
H3_GAME_FUNCTION(820ABA10, script_value_convert);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFA48, prop_reference_is_visible_target);
H3_GAME_FUNCTION(820AFF38, object_aim_state_get);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B1F00, pathfinding_surface_find);
H3_GAME_FUNCTION(820B2590, actor_update_prop);
H3_GAME_FUNCTION(820B2C90, aim_record_update);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820B8188, point_to_marker_point_vector);
H3_GAME_FUNCTION(820BF098, actor_get_engage_properties);
H3_GAME_FUNCTION(820C4E80, marker_points_vector);
H3_GAME_FUNCTION(820C7FD0, prop_ref_clear);
H3_GAME_FUNCTION(820C8898, actor_get_morph_form);
H3_GAME_FUNCTION(820CC240, prop_reference_weight_get);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820D1C58, actor_damage_or_copy);
H3_GAME_FUNCTION(820D2588, actor_get_search_properties);
H3_GAME_FUNCTION(820D28B0, actor_squad_task_allows_search);
H3_GAME_FUNCTION(820D2AA8, actor_choose_next_step);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);
H3_GAME_FUNCTION(820DC638, vehicle_movement_get_value);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820EA4F8, function_evaluate);
H3_GAME_FUNCTION(820F2DF0, matrix3x3_multiply);
H3_GAME_FUNCTION(820F3050, matrix3x3_transform_vector);
H3_GAME_FUNCTION(820F7D68, vector3d_perpendicular);
H3_GAME_FUNCTION(82111810, multiplayer_object_iterator_next);
H3_GAME_FUNCTION(8211A5F8, matrix3x3_from_angles);
H3_GAME_FUNCTION(8211AC08, actor_choose_position_or_keep);
H3_GAME_FUNCTION(8211AD78, actor_choose_position);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(8211FD90, actor_know_target_for_sure);
H3_GAME_FUNCTION(82127D60, vector3d_project);
H3_GAME_FUNCTION(8212B340, camera_observer_repair);
H3_GAME_FUNCTION(82139C80, voice_set_effect_values);
H3_GAME_FUNCTION(82139D38, sound_function_evaluate);
H3_GAME_FUNCTION(82139E20, voice_set_outputs);
H3_GAME_FUNCTION(82142B10, effect_get_part);
H3_GAME_FUNCTION(82143DF0, effect_property_get);
H3_GAME_FUNCTION(82143E98, vector_slerp);
H3_GAME_FUNCTION(82144000, game_asin);  // asin
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(82157498, room_find_visible_triangles);
H3_GAME_FUNCTION(82158C30, level_model_make_visible_bits);
H3_GAME_FUNCTION(82161F78, weighted_vector_combine_normalize);
H3_GAME_FUNCTION(82162240, sh_basis_weights);
H3_GAME_FUNCTION(82162340, floats_scale9);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82170020, render_globals_reset);
H3_GAME_FUNCTION(82175948, shader_set_known_value);
H3_GAME_FUNCTION(82175F40, cluster_get_cubemap_bitmap_index);
H3_GAME_FUNCTION(8217A188, device_set_pixel_constants);
H3_GAME_FUNCTION(8217CA00, box_make_lines);
H3_GAME_FUNCTION(8217CD90, edges_get_rectangle_on_screen);
H3_GAME_FUNCTION(82189420, text_writer_create);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(82189A10, text_draw);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(821F6E10, seeded_random_real_in_range);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(8220C330, round_get_time_left);
H3_GAME_FUNCTION(82232C40, contrail_try_and_get);
H3_GAME_FUNCTION(822369A0, particle_system_update_places);
H3_GAME_FUNCTION(82241E68, recorded_animation_is_playing);
H3_GAME_FUNCTION(82247ED0, value_list_remove_and_release);
H3_GAME_FUNCTION(822494B0, impact_lose_contact);
H3_GAME_FUNCTION(82249EE0, effect_links_stop);
H3_GAME_FUNCTION(8224D2F0, hs_global_get_value);
H3_GAME_FUNCTION(8224D840, script_thread_stack_allocate);
H3_GAME_FUNCTION(8225B608, hit_describe);
H3_GAME_FUNCTION(82279580, object_can_be_aimed_at);
H3_GAME_FUNCTION(82279C68, aim_target_describe);
H3_GAME_FUNCTION(8227A5E0, way_between_places_is_free);
H3_GAME_FUNCTION(8227AC38, object_target_get_markers);
H3_GAME_FUNCTION(823220E0, object_play_kind_sound);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82345C58, unit_find_usable);
H3_GAME_FUNCTION(82345D50, structure_or_object_reference_valid);
H3_GAME_FUNCTION(82351FF8, unit_describe_body);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(82357610, unit_start_and_keep_movement);
H3_GAME_FUNCTION(82357718, unit_begin_task_with_animation);
H3_GAME_FUNCTION(8236D508, unit_state_change);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(8244C3A8, water_draw_part);
H3_GAME_FUNCTION(8249D168, chud_get_color);
H3_GAME_FUNCTION(8249D440, value_from_two_lists);
H3_GAME_FUNCTION(8249D4B0, bitmap_get_sprite_bounds);
H3_GAME_FUNCTION(8249D718, rectangle_from_center_extents);
H3_GAME_FUNCTION(8249D7A8, screen_make_grid);
H3_GAME_FUNCTION(824A3A30, array_lerp);
H3_GAME_FUNCTION(824F8F38, unit_get_controlled);
H3_GAME_FUNCTION(824F9DC0, ai_note_damage);
H3_GAME_FUNCTION(82505260, ranged_record_initialize);
H3_GAME_FUNCTION(825052D0, ai_find_nearby_actor);
H3_GAME_FUNCTION(8250B490, actor_change_form);
H3_GAME_FUNCTION(8250B6E8, actor_may_change_form);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82513CA8, actor_react_to_noticed);
H3_GAME_FUNCTION(82518400, actor_path_get_length);
H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);
H3_GAME_FUNCTION(8251BD70, actor_touched_by);
H3_GAME_FUNCTION(82528C78, path_edge_cross_at);
H3_GAME_FUNCTION(82533728, actor_engage_delay_roll);
H3_GAME_FUNCTION(8254BF90, ai_update_who_sleeps);
H3_GAME_FUNCTION(8254C4E0, squad_group_activity_update);
H3_GAME_FUNCTION(8254C5D8, squad_group_count);
H3_GAME_FUNCTION(8254CA40, squad_update_state);
H3_GAME_FUNCTION(82552E50, actor_begin_tracking);
H3_GAME_FUNCTION(82553698, actor_prop_acknowledge);
H3_GAME_FUNCTION(82554710, noise_strength_at);
H3_GAME_FUNCTION(82554DC0, actor_clump_new);
H3_GAME_FUNCTION(82555120, clump_add_actor);
H3_GAME_FUNCTION(82555490, actor_remove_from_group);
H3_GAME_FUNCTION(82555588, actor_groups_join_targets);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(825626B0, actor_choose_ordered_place);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

// Updates four texts that fade in and out on the screen one after the other: when a new one comes, waits until its letters are
// loaded, and calculates how visible it is now.
//   In:  r3 the screen {from +1304 on, 224 bytes for each: a text, +196 how long it stays in ticks, +200 its letters are there,
//        +204 since when, +212 and +220 how far it has come in, +216 how visible}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82135258, fading_texts_update, {
    constexpr uint32_t kFirst = 1304, kSize = 224, kCount = 4;
    constexpr uint32_t kLoaded = 200, kSince = 204, kGrown = 212, kVisible = 216, kMissing = 220, kStays = 196;
    constexpr uint32_t kFadeIn = 0x8202B10C;                                    // 0.15 seconds
    constexpr uint32_t kLockFunctions = 0x820410B0, kWriterFunctions = 0x82040D9C;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448);
    const uint32_t lock = frame.Address(8), writer = frame.Address(64);
    uint32_t text = ctx.r3.u32 + kFirst;
    for (uint32_t i = 0; i < kCount; ++i, text += kSize)
    {
        // There is a text, but its letters aren't here yet
        if (Load8(text + kLoaded) == 0 && Load16(text) != 0)
        {
            Call(ctx, base, text_writer_create, writer);
            Call(ctx, base, font_lock_holder_create, lock);
            if (True(Call(ctx, base, text_draw, writer, lock, text, 6u)))
            {
                Store8(text + kLoaded, 1);
                Store32(text + kSince, uint32_t(Now(ctx)));
            }
            // The end of the two helpers: each gets the functions of its base class back
            Store32(lock, kLockFunctions);
            Call(ctx, base, font_lock_release, lock + 4);
            Store32(writer, kWriterFunctions);
        }
        if (Load8(text + kLoaded) == 0)
            continue;
        // The first two come in from the side; the others are there at once
        if (i < 2)
        {
            const double elapsed = Float(Now(ctx) - int32_t(Load32(text + kSince)));
            const double part = Single(elapsed / Float(Ticks(ctx, kFadeIn)));
            const double missing = Single(Real(kOne) - (part < Real(kOne) ? part : Real(kOne)));
            StoreFloat(text + kMissing, missing);
            StoreFloat(text + kGrown, Single(missing + Real(kOne)));
        }
        else
        {
            StoreFloat(text + kGrown, Real(kOne));
            StoreFloat(text + kMissing, Real(kZero));
        }
        // After its time it fades away, within two seconds
        const int32_t stays = int32_t(Load32(text + kStays));
        if (stays > 0)
        {
            const double after = Float(Now(ctx) - int32_t(Load32(text + kSince)) - stays);
            const double rate = Float(Short(TlsSlot(ctx, kGameTime) + 4));
            const double gone = ClampToUnit(Single(after / Single(rate * Real(kTwo))));
            StoreFloat(text + kVisible, Single(Single(Real(kOne) - gone) * Real(text + kVisible)));
        }
        else
            StoreFloat(text + kVisible, Real(kOne));
    }
    return ctx.r3.u32;
})

// The script command (if <condition> <then> <else>). It is called several times: first to begin, and then each time when a part
// that it asked for has its result.
//   In:  r3 which command this is; r4 the script's thread; r5 1 when it begins
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8224BD38, script_if_evaluate, {
    constexpr uint32_t kNodeSize = 24;
    const uint32_t thread = ctx.r4.u32;
    const bool begins = True(ctx.r5.u32);
    GuestFrame frame(ctx, base, 64);
    const uint32_t conditionPlace = frame.Address(0), resultPlace = frame.Address(4);
    const uint32_t data = TlsElement(ctx, tls::kScriptThreads, thread, kPlaceSize);
    // What it has to remember lies on the thread's own stack: the condition's result, which part was chosen, and that part's
    // result
    const uint32_t condition = Call(ctx, base, script_thread_stack_allocate, thread, 4u, 2u, conditionPlace);
    const uint32_t chosen = Call(ctx, base, script_thread_stack_allocate, thread, 4u, 2u, 0u);
    const uint32_t result = Call(ctx, base, script_thread_stack_allocate, thread, 4u, 2u, resultPlace);
    if (condition == 0 || chosen == 0 || result == 0)
        return ctx.r3.u32;  // the stack is full

    // The parts of a command are a chain: +16 the first one, and +8 of each part the next one
    const auto Node = [&](uint32_t handle) { return Load32(Load32(kScriptNodes) + 68) + (handle & 0xFFFF) * kNodeSize; };
    const auto ConditionNode = [&] {
        // The top frame of the stack says which command runs now
        const uint32_t own = Load32(data + uint32_t(Short(data + 16)) + 36);
        return Node(Load32(Node(Load32(Node(own) + 16)) + 8));  // the very first part is the command's name
    };
    // Lets the thread calculate a part, and put the result to a place on its stack
    const auto Evaluate = [&](uint32_t part, uint32_t scratch, uint32_t to) {
        Store32(scratch, 0);
        Store16(scratch, 1);
        Store16(scratch + 2, Load16(to));
        return Call(ctx, base, script_thread_evaluate, thread, part, Load32(scratch), 0u);
    };
    if (begins)
    {
        Store32(condition, 0);
        Store32(chosen, kNone);
        const uint32_t own = Load32(data + uint32_t(Short(data + 16)) + 36);
        return Evaluate(Load32(Node(Load32(Node(own) + 16)) + 8), resultPlace, conditionPlace);
    }
    if (Load32(chosen) != kNone)
        return Call(ctx, base, hs_thread_return, thread, Load32(result));  // all done
    // The condition is known now. The part after it is for "yes", the one after that for "no"
    uint32_t next = Load32(ConditionNode() + 8);
    if (Load8(condition) == 0)
        next = Load32(Node(next) + 8);
    Store32(chosen, next);
    if (Load8(condition) == 0 && next == kNone)
        return Call(ctx, base, hs_thread_return, thread, 0u);  // "no", and there is nothing for that
    return Evaluate(Load32(chosen), conditionPlace, resultPlace);
})

// Is any part of a box, which was turned and moved, visible in the current view and inside of its rectangle on the screen?
//   In:  r3 the box {size, +4 three directions of three numbers, +40 its place, +52 half of its length, width and height}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8245D8D8, box_is_in_view, {
    constexpr uint32_t kLines = 12, kPoints = 2 * kLines;
    const uint32_t box = ctx.r3.u32, view = Load32(kViewNotesPlace);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 736);
    const uint32_t bounds = frame.Address(32), turned = frame.Address(64), lines = frame.Address(352);
    // The box lies around its middle: from -half to +half in each direction
    for (uint32_t i = 0; i < 3; ++i)
    {
        const double half = Real(box + 52 + i * 4);
        StoreFloat(bounds + i * 8, -half);
        StoreFloat(bounds + i * 8 + 4, half);
    }
    // Its twelve edges, with two points each
    Call(ctx, base, box_make_lines, bounds, kLines, lines);
    const double size = Real(box);
    for (uint32_t i = 0; i < kPoints; ++i)
    {
        const uint32_t from = lines + i * 12;
        const double x = Single(Real(from) * size), y = Single(Real(from + 4) * size), z = Single(Real(from + 8) * size);
        for (uint32_t axis = 0; axis < 12; axis += 4)
        {
            const double turn = Single(Real(box + 28 + axis) * z +
                                       Single(Real(box + 4 + axis) * x + Single(Real(box + 16 + axis) * y)));
            StoreFloat(turned + i * 12 + axis, Single(turn + Real(box + 40 + axis)));
        }
    }
    // Which rectangle of the screen do they cover?
    Store8(frame.Address(23), 0);
    Store8(frame.Address(15), 0);
    Store8(frame.Address(7), 1);
    ctx.f1.f64 = Real(view + 128);
    const uint32_t visible = Call(ctx, base, edges_get_rectangle_on_screen, view + 16, 0u, turned, kPoints, 0u, 0u, 0u, bounds);
    // Compare it with the borders of the view
    const bool outside = Real(view + 268) > Real(bounds + 4) || Real(view + 272) < Real(bounds) ||
                         Real(view + 276) > Real(bounds + 12) || Real(view + 280) < Real(bounds + 8);
    return outside ? 0 : visible & 1;
})

// Reads one of the values that a vehicle gives to animations, lights and sounds, by its name.
//   In:  r3 vehicle; r4 the value's name; r6 where to put the value, 0 to 1; r7 where to put whether it is active
//   Out: r3 = 1 if there is such a value; otherwise 0, and nothing is written
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(820EE8C8, vehicle_get_function_value, {
    constexpr uint32_t kSpeedShare = 0x82000A0C;  // 3.33: how much of the full value one unit of speed is
    const uint32_t weapon = ctx.r3.u32, valueTo = ctx.r6.u32, activeTo = ctx.r7.u32;
    const int32_t name = ctx.r4.s32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t active = frame.Address(0), known = frame.Address(4);
    Store8(active, 0);
    StoreFloat(known, Real(kZero));
    const uint32_t data = Data(ctx, weapon);
    const auto Flag = [](bool set) { return Real(set ? kOne : kZero); };
    const auto ChannelPlays = [&](uint32_t channel) {
        return Flag(True(Call(ctx, base, unit_does_action, weapon, channel)));
    };
    double value;
    // Each kind of vehicle (tank, jeep, plane, ...) has some of its own; those are looked up first
    if (True(Call(ctx, base, vehicle_movement_get_value, data + 1112, weapon, uint32_t(name), known, active)))
        value = Real(known);
    else
        switch (name)
        {
        // Does the driver press the button for jumping (the hand brake)?
        case names::kJump:
            value = Flag((Load32(data + 392) & 0x2) != 0);
            break;
        // How strongly does it boost?
        case names::kBoost:
            if ((Load32(data + 392) & 0x1000) != 0)
                value = Real(kOne);
            else
            {
                Call(ctx, base, unit_get_boost, weapon);
                value = ctx.f1.f64;
            }
            break;
        case names::kWingtipContrail:
        {
            // How fast it moves, without the part of the speed that goes along its up direction
            const uint32_t across = frame.Address(8), along = frame.Address(24);
            Call(ctx, base, vector3d_project, data + 120, data + 96, along, across);
            const double x = Real(across), y = Real(across + 4), z = Real(across + 8);
            const double speed = Single(std::sqrt(Single(x * x + Single(y * y + Single(z * z)))));
            const double part = Single(speed * Real(kSpeedShare));
            value = Single(part * part);
            break;
        }
        case names::kMeanAntigrav:
            value = Real(data + 1108);
            break;
        case names::kEmitting:
            value = ChannelPlays(35);
            break;
        case names::kSurge:
            value = ChannelPlays(48);
            break;
        case names::kPhase:
            value = ChannelPlays(49);
            break;
        default:
            return 0;
        }
    // Hand it out as 0 to 1, and whether there is anything of it
    value = ClampToUnit(value);
    StoreFloat(valueTo, value);
    Store8(activeTo, value > Real(kZero) || Load8(active) != 0 ? 1 : 0);
    return 1;
})

// Lets a unit die: ends what it does, whatever state it is in, and gives its body over to the physics.
//   In:  r3 unit; r4 the wish {.., +12 1 = its body goes limp at once}
//   Out: r3 = 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(82395508, motor_task_unit_die_begin, {
    constexpr uint32_t kPlaysOwn = motor_states::kCustomAnimation;
    const uint32_t object = ctx.r3.u32, settings = ctx.r4.u32;
    GuestFrame frame(ctx, base, 256);
    const uint32_t type = Load8(ObjectEntry(ctx, object) + 3), first = Data(ctx, object);
    const uint32_t state = first + uint32_t(Short(first + 358));
    // The timer of a movement that is still going on
    const auto StopMovement = [&] {
        const uint32_t data = Data(ctx, object), movement = data + uint32_t(Short(data + 336));
        StoreFloat(movement + 104, Real(kZero));
        Store16(movement + 114, 0);
        StoreFloat(movement + 108, Real(kZero));
        Call(ctx, base, object_wake, object);
    };
    // Asks for a task of its new state
    //   at: where to write the wish down: {1, a flag, .., +4 the task, +8 no action}
    const auto Ask = [&](uint32_t at, uint32_t task) {
        Store8(at, 1);
        Store8(at + 1, 0);
        Store32(at + 4, task);
        Store32(at + 8, kNone);
        Call(ctx, base, motor_submit_task, object, at);
    };
    const bool sat = Load16(first + 582) != 0xFFFF;
    if (sat)
    {
        Call(ctx, base, unit_start_and_keep_movement, object, 0u, 0u, 0u, 0u, 0u);
        Call(ctx, base, motor_stop_slots, object, 15u, 0u);
        if (type == 0)
        {
            Store8(frame.Address(15), 1);
            Store32(frame.Address(4), 31);
            ctx.f1.f64 = Real(kZero);
            Call(ctx, base, unit_begin_task_with_animation, object, 0u, kNone, names::kCurrent, names::kAirborneDead, 0u, 1u, 528u);
            StopMovement();
        }
    }
    if (type != 0)
        return 1;
    const uint32_t data = Data(ctx, object);
    const bool inAir = True(Call(ctx, base, unit_state_ask_at_28, object));
    const bool playedOwn = Load32(state) == kPlaysOwn && (Load16(data + 1096) & 0x1800) == 0x1800;
    // The new state of its motor: dead
    Call(ctx, base, unit_state_change, state, object, motor_states::kDead);
    if (Load8(settings + 12) != 0)
    {
        const uint32_t wish = frame.Address(16);
        Store32(wish + 12, 0);
        Store8(wish + 16, 0);
        Ask(wish, motor_tasks::kBipedDeadForceRelaxationState);
    }
    // It sat somewhere, was in the air, or a scene had control of it: it has to fall
    if (sat || inAir || playedOwn)
        Ask(frame.Address(80), motor_tasks::kBipedDeadForceAirborne);
    if (playedOwn)
        StopMovement();
    return 1;
})

// Draws the water that is visible (seas, rivers, puddles), piece by piece. Each piece belongs to a room of the map, which has its
// own light
// and its own reflections.
//   In:  r3 for which step, one of entry_points: 3 or 4 = its colors, 15 = cut it into finer triangles (see
//        types/graphics_names.h)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244C170, water_parts_draw, {
    constexpr uint32_t kSamplers = 0x82025088, kSamplerCount = 49, kSamplerSize = 20;
    const uint32_t step = ctx.r3.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t room = frame.Address(0), hasOwn = frame.Address(20);
    for (int32_t i = 0; i < int32_t(Load32(kWaterCount)); ++i)
    {
        // {+0 flags, +4 which piece of the map, +5 which room in it, +6 and +8 what to draw}
        const uint32_t part = kDrawingSteps + 132 + (Load32(kWaterOrder + uint32_t(i) * 4) & 0xFFFF) * 12;
        if ((Load32(part) & 3) == 0)
            continue;
        // Which piece of the map is it in, and what is known about that?
        const int32_t piece = Byte(part + 4);
        const uint32_t tag = Load32(Load32(Load32(kScenario) + 24) + uint32_t(piece) * 108 + 12);
        const uint32_t pieceData = TagData(tag);
        Store32(hasOwn, Load32(kDrawingSteps + 4 + uint32_t(piece) * 4) != 0 ? 1 : 0);
        Call(ctx, base, device_set_bool_constants, Load32(kDevice), 100u, hasOwn, 1u);
        const uint32_t materials = Load32(pieceData + 196);
        const uint32_t reflection = Call(ctx, base, cluster_get_cubemap_bitmap_index, uint32_t(Load16(part + 4)));
        // Remember what is current now: later steps only change what is different
        const uint32_t light = Load32(kDrawingSteps + 68 + uint32_t(piece) * 4);
        Store32(kShaderPieceNow, uint32_t(piece));
        Store32(kReflectionPictures, reflection);
        Store32(kReflectionPictures + 4, reflection);
        for (const uint32_t to : {room, kShaderRoomNow, kShaderRoomNow + 4, kShaderRoomNow + 8})
            Store16(to, Load16(part + 4));
        Store8(kShaderObjectIsKnown, 1);
        StoreFloat(kShaderFade, Real(kOne));
        Store32(0x82737704, kNone);
        Store32(kShaderAskFunction, 0);
        Store32(kReflectionPictures + 8, kNone);
        // Another piece of the map than the last time: the pictures that belong to it have to be set again
        if (piece != -1 && uint32_t(piece) != Load32(kShaderPieceLast))
        {
            for (uint32_t sampler = 0; sampler < kSamplerCount; ++sampler)
                if (Load32(kSamplers + sampler * kSamplerSize) == 2)
                    Call(ctx, base, shader_set_known_value, sampler);
            Store32(kShaderPieceLast, uint32_t(piece));
        }
        // Draw it, then forget what was set only for it
        Call(ctx, base, water_draw_part, light, uint32_t(Load16(part + 6)), uint32_t(Load16(part + 8)), step, materials);
        Store8(kShaderObjectIsKnown, 0);
        Call(ctx, base, render_globals_reset);
    }
    return ctx.r3.u32;
})

// The AI's work that isn't needed in every tick: each group of squads once in two seconds, and each squad twice a second. Not all
// squads at the same time, so that no tick becomes slow.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A9858, ai_update_now_and_then, {
    constexpr uint32_t kSquadGroups = 324;  // slot of the table
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t search = frame.Address(20);
    const int32_t now = Now(ctx);
    const double rate = Float(Short(TlsSlot(ctx, kGameTime) + 4)), half = Real(kHalf);
    const int32_t second = ppc::Fctiwz(Single(rate + half)), halfSecond = ppc::Fctiwz(Single(rate * half + half));
    const int32_t twoSeconds = ppc::Fctiwz(Single(rate * Real(kTwo) + half));
    // Is this one of the ticks for something that is due every few ticks?
    const auto Rest = [](int32_t tick, int32_t every) { return every == 0 ? tick : tick % every; };
    const auto IsTopGroup = [](uint32_t group) { return Load32(group + 16) == kNone; };
    if (Rest(now, second) == 0)
    {
        // Once a second: the squads that wait for new characters, and which groups still do something
        Call(ctx, base, squads_update_spawning);
        Call(ctx, base, ai_update_who_sleeps);
        ForEachWhileAiIsOn(ctx, base, search, kSquadGroups, [&](uint32_t group, uint32_t handle) {
            if (IsTopGroup(group))
                Call(ctx, base, squad_group_activity_update, handle);
        });
    }
    // Once in two seconds: count how many are left in each group
    if (Rest(now, twoSeconds) == 10)
        ForEachWhileAiIsOn(ctx, base, search, kSquadGroups, [&](uint32_t group, uint32_t handle) {
            if (IsTopGroup(group))
                Call(ctx, base, squad_group_count, handle);
        });
    // Each squad has its own tick, by its number
    ForEachWhileAiIsOn(ctx, base, search, kSquads, [&](uint32_t squad, uint32_t handle) {
        const uint32_t index = handle & 0xFFFF;
        if (Rest(int32_t(index) + now, halfSecond) == 0 && (Load16(squad + 2) & 0x80) != 0)
            Call(ctx, base, squad_update_state, index);
    });
    return Call(ctx, base, squads_update_spawning);
})

// The physics tells that two things may touch: calculates how one of the rays (of a wheel, for example) meets the ground there, and
// remembers it if it is better than what is known.
//   In:  r3 the rays {.., +8 their results, 64 bytes each, +12 the smallest slope to stand on, +16 how many, +20 whose};
//        r4 what touches {.., +32 the first thing's parts, +36 the second one's}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8225B3C8, ray_results_note_hit, {
    constexpr uint32_t kResultSize = 64, kBodySize = 144;
    const uint32_t rays = ctx.r3.u32, touch = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    const uint32_t part = Load32(touch + 32), other = Load32(touch + 36);
    // Only rays are of interest here
    if (Load32(Load32(part) + 12) != 3)
        return ctx.r3.u32;
    // Which ray is it? If many are kept in one list, the place in that list counts, too
    uint32_t index = Load32(part + 4);
    const uint32_t outer = Load32(part + 12), list = outer != 0 ? Load32(outer) : 0;
    if (list != 0 && Load32(list + 12) == 16)
    {
        const uint32_t kind = Load32(Load32(other) + 8);
        if (kind >= 1 && kind <= 16)
            index += Load32(list + 8) * 8 - 8;
    }
    if (int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(rays + 16)))
        return ctx.r3.u32;

    // Everything about the hit: how far, where, in which direction the ground faces, and what it is
    const uint32_t surfaceKind = frame.Address(64), material = frame.Address(66), distance = frame.Address(68);
    const uint32_t body = frame.Address(72), piece = frame.Address(76), extra = frame.Address(80), unused = frame.Address(84);
    const uint32_t normal = frame.Address(88), place = frame.Address(104), speed = frame.Address(120);
    const uint32_t result = Load32(rays + 8) + index * kResultSize;
    const uint32_t outputs[] = {speed, place, normal, material, body, piece, unused, extra};
    for (uint32_t i = 0; i < 8; ++i)
        Store32(frame.Address(4 + i * 8), outputs[i]);
    Store16(material, 0xFFFF);
    ctx.f1.f64 = Real(result + 4);  // only what is closer than this is of interest
    if (!True(Call(ctx, base, hit_describe, 0u, 1u, 1u, Load32(rays + 20), touch, kNone, distance, surfaceKind)))
        return ctx.r3.u32;
    if (!(Real(normal + 8) > Real(rays + 12)))
        return ctx.r3.u32;  // too steep
    Store8(result, 1);
    Copy(result + 12, place, 12);
    Copy(result + 24, normal, 12);
    Store16(result + 8, Load16(material));
    Copy(result + 4, distance, 4);
    // The object that the ground belongs to, if it isn't the map itself
    const uint32_t handle = Load32(body);
    Store32(result + 40, handle != kNone ? Load32(Element(Load32(kPhysicsBodies), handle, kBodySize) + 8) : kNone);
    Store32(result + 44, Load32(piece));
    Store8(result + 48, Load8(surfaceKind));
    Copy(result + 52, speed, 12);
    Store32(result + 36, Load32(extra));
    return ctx.r3.u32;
})

// How full is the memory that the physics uses for a short time? Adds up what is in use in the thread's own lists of pieces, and what
// was taken from the shared store.
//   In:  r3 the physics' world
//   Out: f1 a share of all that there is (1 = full)
// (name unconfirmed)
H3_REPLACE_FLOAT(822E0678, physics_memory_part_in_use, {
    // 16 lists, one for each size of piece. What was made of each size, what is free again, and what the store has back
    constexpr uint32_t kSizes = 2692, kMade = kSizes + 0x384308, kFree = kSizes + 0x38434C, kOther = 0x384D84;
    constexpr uint32_t kLists = 16;
    constexpr int32_t kLargestPiece = 512;
    constexpr uint32_t kToKilobytes = 0x82000A04, kShare = 0x82000A28;  // 1/8192 and 1/450
    const uint32_t world = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t threadStore = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
    uint32_t small = 0, large = 0;
    for (uint32_t i = 0; i < kLists; ++i)
    {
        const uint32_t size = Load32(world + kSizes + i * 4), free = Load32(world + kFree + i * 4);
        if (int32_t(size) > kLargestPiece)
        {
            large += free * size;
            continue;
        }
        const uint32_t used = Load32(world + kMade + i * 4) - Load32(threadStore + 68 + i * 8) - free;
        // The smallest pieces have something of the same size in front of them
        small += used * size * (size == 8 ? 2 : 1);
    }
    const double scale = Real(kToKilobytes);
    const uint32_t smallPart = ToWhole(Single(Float(int32_t(small)) * scale + Real(kOne)));
    const uint32_t largePart = ToWhole(Single(Float(int32_t(large)) * scale));
    const int32_t total = int32_t(smallPart - largePart + Load32(world + kOther));
    return float(Single(Float(total) * Real(kShare)));
})

// Has a flood creature that is a tank change its form when an enemy has hurt it from far away for some time.
//   In:  r3 actor
//   Out: r3 = -1: no other behavior has to begin
// (name from the game's own list of behaviors: "tank_distance_damage_morph")
H3_REPLACE_INT(82573E68, impulse_tank_distance_damage_morph, {
    constexpr uint32_t kFar = 1158, kFarAndSeen = 1160;  // of the actor: for how many ticks
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // What its kind of character says about that {+112 how far, +116 how far to go on, +120 and +124 how long}
    const uint32_t settings = Call(ctx, base, character_get_morph_properties, Load32(actor + 92));
    if (settings == 0 || Load32(actor + 1196) == kNone)
        return kNone;
    const uint32_t enemy = TlsElement(ctx, kProps, Load32(actor + 1196), kPropSize);
    if (Load8(TlsElement(ctx, kTargets, Load32(enemy + 12), kTargetSize) + 45) == 0)
        return kNone;
    // Far enough? Once it has begun, another distance counts; and while it does behavior 27, twice as much
    const int32_t before = Short(actor + kFar);
    double far = Real(settings + (before > 0 ? 116 : 112));
    if (int16_t(Call(ctx, base, actor_find_behavior_depth, handle, behaviors::kMeleeCharge)) != -1)
        far = Single(far * Real(kTwo));
    if (Real(enemy + 52) < far)
    {
        Store16(actor + kFarAndSeen, 0);
        Store16(actor + kFar, 0);
        return kNone;
    }
    // It doesn't see the enemy: count the ticks since then
    if (Load8(enemy + 6) == 3)
    {
        Store16(actor + kFar, uint32_t(before + 1));
        Store16(actor + kFarAndSeen, 0);
    }
    else if (before > 0)
    {
        const int32_t seen = int16_t(Load16(actor + kFarAndSeen) + 1);
        Store16(actor + kFar, uint32_t(before + 1));
        Store16(actor + kFarAndSeen, uint32_t(seen));
        if (seen > Ticks(ctx, settings + 124))
        {
            Store16(actor + kFar, 0);
            Store16(actor + kFarAndSeen, 0);
        }
    }
    // Long enough, and it can do it, and nothing speaks against it
    if (Short(actor + kFar) <= Ticks(ctx, settings + 120) || Call(ctx, base, actor_get_morph_form, handle) == 0 ||
        !True(Call(ctx, base, actor_may_change_form, handle, 0u, 0u))
            || True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))) ||
        !True(Call(ctx, base, actor_change_form, handle, 0u, 1u, 0u)))
        return kNone;
    Store16(actor + kFarAndSeen, 0);
    Store16(actor + kFar, 0);
    return kNone;
})

// Updates what an AI character knows about somebody: where they are now, and whether they are still worth knowing about.
//   In:  r3 actor; r4 the entry for what it knows; r5 1 = do it in any case
//   Out: r3 = 0 if the entry was removed, otherwise 1
// (name unconfirmed)
H3_REPLACE_INT(820D1A18, actor_update_knowledge, {
    constexpr uint32_t kKindSize = 16;
    const uint32_t actorHandle = ctx.r3.u32, propHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t aim = frame.Address(0), eyes = frame.Address(12), hit = frame.Address(64);
    const uint32_t prop = TlsElement(ctx, kProps, propHandle, kPropSize);
    const uint32_t target = TlsElement(ctx, kTargets, Load32(prop + 12), kTargetSize);
    const auto Treatment = [](int32_t kind) { return Load16(kKnowledgeKinds + 8 + uint32_t(kind) * kKindSize); };

    // How long until the next time: 3 updates for something unimportant, otherwise 1
    const int32_t wait = Byte(prop + 28), kind = int8_t(Load16(target + 2));
    Store8(prop + 2, uint32_t(kind));
    const bool important = True(ctx.r5.u32) || Treatment(kind) != 2;
    Store8(prop + 28, important ? 1 : 3);
    if (wait == 1 || wait == 2)
        return 1;

    // Somebody who hasn't been looked at yet
    if (Short(target + 4) <= 0 && Load16(kKnowledgeKinds + 4 + uint32_t(Short(target + 2)) * kKindSize) == 1)
    {
        Store16(target + 4, 1);
        Call(ctx, base, aim_record_update, target + 84, Load32(target + 8), kNone, 0u);
    }
    // Look at them: from the own eyes to their head and middle
    Call(ctx, base, object_aim_state_get, Load32(prop + 16), aim);
    if (True(Call(ctx, base, actor_damage_or_copy, actorHandle, eyes, hit)))
    {
        Call(ctx, base, actor_update_prop, actorHandle, propHandle, hit, aim, 1u);
        // Someone unimportant can become a real opponent; then everything has to be found out again
        if (Treatment(Byte(prop + 2)) == 2 && Load32(prop + 20) == kNone)
        {
            const uint32_t actor = Actor(ctx, actorHandle);
            Call(ctx, base, prop_reference_weight_get, propHandle);
            if (ctx.f1.f64 > Real(actor + 104) && Call(ctx, base, actor_begin_tracking, actorHandle, propHandle) != kNone)
                Call(ctx, base, actor_update_prop, actorHandle, propHandle, hit, aim, 1u);
        }
    }
    if (!important)
    {
        if (!True(Call(ctx, base, prop_reference_is_visible_target, prop)))
        {
            Call(ctx, base, prop_ref_clear, actorHandle, propHandle);
            return 0;
        }
        Call(ctx, base, actor_know_target_for_sure, actorHandle, propHandle, 1u);
    }
    Call(ctx, base, actor_react_to_noticed, actorHandle, propHandle, wait == 0 ? 1u : 0u);
    return 1;
})

// Somebody bumps into an AI character. When it happens for long enough, the character takes notice; then nothing happens for half a
// second.
//   In:  r3 the character's object; r4 who, or -1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8210DA18, character_note_bump, {
    constexpr uint32_t kCount = 1168, kWho = 1164;  // of the character. Below 0: how long to wait
    constexpr uint32_t kLongEnough = 0x82022DBC;    // 0.1 seconds
    const uint32_t object = ctx.r3.u32, other = ctx.r4.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const auto Wait = [&] { Store8(data + kCount, uint32_t(-Ticks(ctx, kHalf))); };
    if (Byte(data + kCount) < 0)
    {
        if (other == kNone)
        {
            Store8(data + kCount, uint32_t(Byte(data + kCount) + 1));
            return ctx.r3.u32;
        }
        Wait();  // still touching: wait again from the beginning
    }
    if (other == kNone || Call(ctx, base, object_try_and_get_and_verify_type, other, kNone) == 0)
        return ctx.r3.u32;
    // Somebody (type 0) who is in a certain state: remember that they touched
    if (Load8(ObjectEntry(ctx, other) + 3) == 0 && Load8(Data(ctx, other) + 1218) == 6)
        Store16(data + 1096, Load16(data + 1096) | 0x4000);
    if (Byte(data + kCount) < 0)
        return ctx.r3.u32;
    // If one of them belongs to a player, the AI characters learn about each other
    if (AiIsOn(ctx))
        if (const uint32_t body = Call(ctx, base, unit_get_controlled, other, 0u); body != kNone)
        {
            const uint32_t bodyData = Data(ctx, body), ownActor = Load32(Data(ctx, object) + 364);
            if (ownActor != kNone)
                Call(ctx, base, actor_touched_by, ownActor, body);
            if (const uint32_t otherActor = Load32(bodyData + 364); otherActor != kNone)
                Call(ctx, base, actor_touched_by, otherActor, object);
        }
    if (Load32(data + 380) == kNone && !True(Call(ctx, base, recorded_animation_is_playing, object)))
        return ctx.r3.u32;
    if (Load32(data + kWho) != other)
    {
        // Somebody else than before: count from the beginning
        Store32(data + kWho, other);
        Store8(data + kCount, 0);
        return ctx.r3.u32;
    }
    const int32_t count = int8_t(Load8(data + kCount) + 1);
    Store8(data + kCount, uint32_t(count));
    const double seconds = Single(Real(TlsSlot(ctx, kGameTime) + 8) * Float(count));
    if (seconds > Real(kLongEnough))
        Wait();
    return ctx.r3.u32;
})

// Sets how the surroundings echo for one of the players' ears.
//   In:  r4 which ears; r5 settings {how it echoes, or 0, +4 the weather and distance, .., +20 how loud}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82139A40, sound_set_surroundings, {
    // For each pair of ears: +0 its voice, +8 how it echoes now (72 bytes), +152 how loud, +192 must be set again
    constexpr uint32_t kEchoSize = 72;
    constexpr uint32_t kHundred = 0x82022BA4;  // 100.0
    const uint32_t which = ctx.r4.u32, settings = ctx.r5.u32, echo = Load32(settings);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t known = kSoundEffectVoices + 8 + which * kEchoSize, values = frame.Address(32);
    const auto Voice = [&] { return Load32(kSoundEffectVoices + which * 4); };
    const auto Differs = [&] {
        for (uint32_t i = 0; i < kEchoSize; ++i)
            if (Load8(known + i) != Load8(echo + i))
                return true;
        return false;
    };
    // Only tell the console's sound system what has changed
    if (echo != 0 && (Load8(kSoundEffectVoices + 192 + which) != 0 || Differs()))
    {
        // The console's sound system wants some of the numbers in hundredths, and some of those as whole numbers
        enum { kAsItIs, kHundredths, kWhole };
        constexpr int kHow[] = {kWhole, kWhole, kAsItIs, kAsItIs, kAsItIs, kWhole,
                                kAsItIs, kWhole, kAsItIs, kHundredths, kHundredths, kAsItIs};
        for (uint32_t i = 0; i < 12; ++i)
        {
            const double value = Real(echo + 8 + i * 4), scaled = Single(value * Real(kHundred));
            if (kHow[i] == kWhole)
                Store32(values + i * 4, ToWhole(scaled));
            else
                StoreFloat(values + i * 4, kHow[i] == kHundredths ? scaled : value);
        }
        const uint32_t list = frame.Address(0);
        Store32(list, values);
        Store32(list + 4, 48);
        Call(ctx, base, voice_set_effect_values, Voice(), 0u, 1u, 3u, list);
        Call(ctx, base, memory_copy, known, echo, kEchoSize);
    }
    // How loud the four parts of a sound are: {which part, +4 how loud}
    constexpr uint32_t kPartNames[] = {0, 1, 4, 5};
    const double loudness = Real(settings + 20);
    for (uint32_t i = 0; i < 4; ++i)
    {
        Call(ctx, base, sound_function_evaluate, i, settings + 4);
        Store8(values + i * 8, kPartNames[i]);
        StoreFloat(values + i * 8 + 4, Single(ctx.f1.f64 * loudness));
    }
    Store8(values + 32, 3);
    StoreFloat(values + 36, loudness);
    // Lists in lists: {how many, +4 where}
    const uint32_t numbers = frame.Address(8), parts = frame.Address(16), all = frame.Address(24);
    Store8(numbers, 5);
    Store32(numbers + 4, values);
    Store8(parts, 0);
    Store32(parts + 4, numbers);
    Store8(all, 1);
    Store32(all + 4, parts);
    Call(ctx, base, voice_set_outputs, Voice(), all);
    StoreFloat(kSoundEffectVoices + 152 + which * 4, Real(settings + 20));
    return ctx.r3.u32;
})

// Gives an emitter (it makes the particles of an effect) the place and direction where it begins.
//   In:  r3 the emitter {+4 flags, +20 what it belongs to, +28 its place in there, +40 its direction, +96 directions, +132 where it is};
//        r4 its definition {+24 the place, +80 the direction}; r6 a number from which its random values are made
//   Out: f1 = 1
// (name unconfirmed)
H3_REPLACE_FLOAT(82143BB0, particle_emitter_set_start, {
    constexpr uint32_t kChanges = 0x80;  // a flag of a value: it is another one each time
    const uint32_t part = ctx.r3.u32, definition = ctx.r4.u32, random = ctx.r6.u32;
    const uint32_t place = part + 28, direction = part + 40, turned = part + 96;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t vector = frame.Address(0), turn = frame.Address(16);
    const uint32_t owner = TlsElement(ctx, tls::kParticleLocations, Load32(part + 20), 96) + 24;
    // The place: somewhere between two corners
    if (Load32(place) == kNone || (Load8(definition + 52) & kChanges) == 0)
    {
        const uint32_t range = definition + 24;
        Call(ctx, base, effect_property_get, range, random);
        const double share = ctx.f1.f64, rest = Single(Real(kOne) - share);
        double corner[3];
        for (uint32_t i = 0; i < 3; ++i)
            corner[i] = Single(Real(range + 32 + i * 4) * rest + Single(Real(range + 44 + i * 4) * share));
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(vector + i * 4, corner[i]);
        Copy(place, vector, 12);
    }
    // The direction: one between two others
    if (Load32(direction) == kNone || (Load8(definition + 108) & kChanges) == 0)
    {
        const uint32_t range = definition + 80;
        Call(ctx, base, effect_property_get, range, random);
        Call(ctx, base, vector_slerp, vector, range);  // f1 is still the share
        Copy(direction, vector, 12);
    }
    // As angles: to the side, and up
    Copy(vector, direction, 12);
    Call(ctx, base, vector3d_normalize, vector);
    ctx.f2.f64 = Real(vector);
    ctx.f1.f64 = Real(vector + 4);
    Call(ctx, base, game_atan2);
    const double side = Single(ctx.f1.f64);
    ctx.f1.f64 = Real(vector + 8);
    Call(ctx, base, game_asin);
    const double up = Single(ctx.f1.f64);
    // Begin where the owner is, and turn from there if there is anything to turn
    Call(ctx, base, memory_copy, part + 92, owner, 52u);
    if (!(std::fabs(up) < Real(kAlmostNothing)) || !(std::fabs(side) < Real(kAlmostNothing)))
    {
        ctx.f3.f64 = Real(kZero);
        ctx.f2.f64 = up;
        ctx.f1.f64 = side;
        Call(ctx, base, matrix3x3_from_angles, turn);
        Call(ctx, base, matrix3x3_multiply, turned, turn, turned);
    }
    Call(ctx, base, matrix3x3_transform_vector, turned, place, vector);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(part + 132 + i, Single(Real(vector + i) + Real(part + 132 + i)));
    Store16(part + 4, Load16(part + 4) | 4);
    return float(Real(kOne));
})

// Can somebody take over or attack a target by hand (with a sword, or by getting on it)? Looks at the target's points for that, and
// notes how it would go.
//   In:  r3 what unit_get_aim_help gave; r4 the eyes; r5 where they look; r6 the number of a group of objects (not certain); r7 the
//        character, or the vehicle in which they sit; r8 their team; r9 the aim {.., +12 and +16 how much it is on the target}; r10 where
//        to put the result {which, .., +8 the place, +32 how far, +88 and +92 how good the aim is, +96}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8227A9F8, target_can_be_reached, {
    constexpr uint32_t kUsableTypes = 0x188B;   // one bit for each type of object
    constexpr uint32_t kUnitTypes = 0x1003;     // people, animals, ...
    constexpr uint32_t kAlmostWhole = 0x820265BC;  // 0.9
    const uint32_t aimHelp = ctx.r3.u32, eyes = ctx.r4.u32, look = ctx.r5.u32, objectGroup = ctx.r6.u32;
    const uint32_t holder = ctx.r7.u32, team = ctx.r8.u32, aim = ctx.r9.u32, result = ctx.r10.u32;
    GuestFrame frame(ctx, base, 272);
    const uint32_t withoutAim = frame.Address(32), hasSecond = frame.Address(33), targetPlace = frame.Address(36);
    const uint32_t pointPlace = frame.Address(40), kindPlace = frame.Address(44);
    const uint32_t secondPoint = frame.Address(48), firstPoint = frame.Address(112);
    // The aim is nowhere near anything
    if (!(Real(aim + 12) > Real(kZero)) && !(Real(aim + 16) > Real(kZero)))
        return 0;
    if (!True(Call(ctx, base, object_target_get_markers, aim, targetPlace, pointPlace, kindPlace, firstPoint, secondPoint, hasSecond)))
        return 0;
    const uint32_t target = Load32(targetPlace);
    Store8(withoutAim, 0);
    if (!True(Call(ctx, base, object_can_be_aimed_at, target, objectGroup, holder, team, withoutAim)))
        return 0;
    // Only some types, nothing that is hidden or gone, and nobody who is whole
    const uint32_t entry = ObjectEntry(ctx, target), data = Load32(entry + 12), type = ShiftBit(Load8(entry + 3));
    if ((type & kUsableTypes) == 0 || (Load8(entry + 2) & 0x10) != 0 || (Load32(data + 4) & 1) != 0)
        return 0;
    if ((type & kUnitTypes) != 0 && !(Real(data + 856) < Real(kAlmostWhole)))
        return 0;
    // Calculate how to get there, with the points that were found
    const uint32_t point = Load32(pointPlace);
    const bool hasPoint = point != kNone;
    Store32(frame.Address(4), eyes);
    Store32(frame.Address(12), look);
    Store32(frame.Address(20), result);
    if (!True(Call(ctx, base, aim_target_describe, aimHelp, target, objectGroup, uint32_t(Load8(withoutAim)), point,
                   hasPoint ? Load32(kindPlace) : 0u, hasPoint ? firstPoint : 0u,
                   hasPoint && Load8(hasSecond) != 0 ? secondPoint : 0u)))
        return 0;
    const bool noAim = Load8(withoutAim) != 0;
    StoreFloat(result + 88, Real(noAim ? kZero : aim + 12));
    StoreFloat(result + 92, Real(noAim ? kZero : aim + 16));
    StoreFloat(result + 96, Real(kZero));
    // And nothing may be in the way
    ctx.f1.f64 = Real(result + 32);
    return True(Call(ctx, base, way_between_places_is_free, eyes, result + 8, 0u, holder, Load32(result), 0u)) ? 1 : 0;
})

// Makes a character that can become invisible fade out and in again. Being hit, holding something heavy, or using up its time makes
// it visible.
//   In:  r3 the character's object {+372 0x08000000 = invisible, +392 4 = wants to be, +692 how invisible, +696 time left}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82322150, character_update_invisibility, {
    constexpr uint32_t kInvisible = 0x08000000, kShare = 692, kTimeLeft = 696;
    constexpr uint32_t kFourSeconds = 0x8202A1A4, kFadeOut = 0x8203385C, kFadeIn = 0x82022510;  // 0.2 and 0.8 seconds
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Only in the campaign (mode 1), and only for characters of a player or of the AI
    if ((Load32(data + 380) == kNone && Load32(data + 364) == kNone) || Load32(TlsSlot(ctx, kGame) + 16) != 1)
        return ctx.r3.u32;
    const auto SetInvisible = [&](bool set) {
        const uint32_t flags = Load32(data + 372);
        Store32(data + 372, set ? flags | kInvisible : flags & ~kInvisible);
    };
    const auto IsInvisible = [&] { return (Load32(data + 372) & kInvisible) != 0; };
    // Switched on or off
    if ((Load32(data + 392) & 4) != 0)
    {
        if (IsInvisible())
        {
            Call(ctx, base, object_play_kind_sound, object, 1u);
            SetInvisible(false);
        }
        else
        {
            Call(ctx, base, object_play_kind_sound, object, 0u);
            SetInvisible(true);
            StoreFloat(data + kTimeLeft, Real(kFourSeconds));
        }
    }
    // How much it changes in one tick, if all of it takes this time
    const auto Step = [&](uint32_t secondsAt) { return Single(Real(kOne) / Float(Ticks(ctx, secondsAt))); };
    if (IsInvisible())
    {
        if (Real(data + kTimeLeft) > Real(kZero))
        {
            StoreFloat(data + kTimeLeft, Single(Real(data + kTimeLeft) - Real(TlsSlot(ctx, kGameTime) + 8)));
            if (!(Real(data + kTimeLeft) > Real(kZero)))
                StoreFloat(data + kTimeLeft, Real(kZero));
        }
        // It ends when the time is over, and in a vehicle, or dead
        if (Load32(data + 16) != kNone || (Load32(data + 276) & 4) != 0 ||
            (Load8(TlsSlot(ctx, tls::kLightGlobals)) == 0 && Real(data + kTimeLeft) == Real(kZero)))
            SetInvisible(false);
        // Fade out a bit more
        const double share = Real(data + kShare);
        if (share == Real(kOne))
            return ctx.r3.u32;
        const double next = Single(Step(kFadeOut) + share);
        StoreFloat(data + kShare, next > Real(kOne) ? Real(kOne) : next);
        return ctx.r3.u32;
    }
    const double share = Real(data + kShare);
    if (share == Real(kZero))
        return ctx.r3.u32;
    const double next = Single(share - Step(kFadeIn));
    StoreFloat(data + kShare, next < Real(kZero) ? Real(kZero) : next);
    return ctx.r3.u32;
})

// Makes a line between two points wide: calculates the corners of a flat strip around it, or of two strips that cross each other.
//   In:  f1 half of the width; r3 and r4 the points; r6 how many sides (4 = two strips); r7 and r8 where to put the corners at the
//        first and at the second point, three numbers each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823427A8, line_make_strip, {
    constexpr uint32_t kSomeSide = 0x8203AAD8;  // for a line that goes straight up: any side is as good
    const double width = ctx.f1.f64;
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32, sides = ctx.r6.u32, cornersFrom = ctx.r7.u32, cornersTo = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t vector = frame.Address(0);
    const double zero = Real(kZero);
    const double x = Single(Real(to) - Real(from)), y = Single(Real(to + 4) - Real(from + 4));
    const double z = Single(Real(to + 8) - Real(from + 8));
    // The first side is at a right angle to the line and to "up"
    const double xNone = Single(x * zero), zNone = Single(z * zero);
    StoreFloat(vector, Single(zNone - y));
    StoreFloat(vector + 4, Single(x - zNone));
    StoreFloat(vector + 8, Single(y * zero - xNone));
    Call(ctx, base, vector3d_normalize, vector);
    if (ctx.f1.f64 == zero)
        Copy(vector, kSomeSide, 12);
    // Puts two corners at each end: to one side, and to the other
    const auto AddCorners = [&](uint32_t at, double sideX, double sideY, double sideZ) {
        const double side[] = {sideX, sideY, sideZ};
        for (uint32_t i = 0; i < 3; ++i)
        {
            const double by = Single(side[i] * width);
            StoreFloat(cornersFrom + at + i * 4, Single(Real(from + i * 4) + by));
            StoreFloat(cornersTo + at + i * 4, Single(Real(to + i * 4) + by));
            StoreFloat(cornersFrom + at + 12 + i * 4, Single(side[i] * -width + Real(from + i * 4)));
            StoreFloat(cornersTo + at + 12 + i * 4, Single(side[i] * -width + Real(to + i * 4)));
        }
    };
    const double sideX = Real(vector), sideY = Real(vector + 4), sideZ = Real(vector + 8);
    // The second side is at a right angle to both
    StoreFloat(vector, Single(sideY * z - Single(sideZ * y)));
    StoreFloat(vector + 4, Single(sideZ * x - Single(z * sideX)));
    StoreFloat(vector + 8, Single(y * sideX - Single(sideY * x)));
    Call(ctx, base, vector3d_normalize, vector);
    AddCorners(0, sideX, sideY, sideZ);
    if (sides == 4)
        AddCorners(24, Real(vector), Real(vector + 4), Real(vector + 8));
    return ctx.r3.u32;
})

// Prepares where an AI character that follows somebody wants to go: chooses a place, and calculates the direction to it.
//   In:  r3 actor; r4 what it chose before; r5 the place that was chosen, or 0; r6 the state {.., +36 flags, +48 the direction};
//        r7 passed on to the choice, but only if r8 is not 0; r9 passed on to that too
//   Out: r3 = 1, or 0 if there is no place
// (name unconfirmed)
H3_REPLACE_INT(82530CF0, actor_prepare_follow, {
    constexpr uint32_t kTrailSize = 28;             // of a place where the other one was: the actor remembers a few
    constexpr uint32_t kSameDirection = 0x827C37A4;  // 0.707: within 45 degrees
    const uint32_t handle = ctx.r3.u32, choice = ctx.r4.u32, place = ctx.r5.u32, state = ctx.r6.u32, passedOn = ctx.r9.u32;
    const uint32_t extra = True(ctx.r8.u32) ? ctx.r7.u32 : 0;
    const uint32_t actor = Actor(ctx, handle), direction = state + 48;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    Store16(state + 36, Load16(state + 36) & ~0x10u);
    // Take the choice. The actor may then have nothing to do any more
    const uint32_t chosen = Call(ctx, base, actor_set_firing_position, handle, choice, place, passedOn, extra, 1u);
    Store16(state + 36, Load16(state + 36) & ~2u);
    if (chosen == Load32(kNothing))
    {
        Store8(Actor(ctx, handle) + 60, 0);
        return 0;
    }
    // Where does it think that its enemy is?
    const uint32_t enemy = TlsElement(ctx, kProps, Load32(actor + 1196), kPropSize);
    const uint32_t enemyPlace = Call(ctx, base, prop_reference_position, enemy) + 4;
    Store32(actor + 1720, Load32(actor + 1720) & ~0x10000000u);
    bool ahead = false;
    if (place != 0 && (Load16(place + 8) == 3 || Load8(place + 101) != 0))
    {
        // From the chosen place to the enemy
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(direction + i, Single(Real(enemyPlace + i) - Real(place + 12 + i)));
        Call(ctx, base, vector3d_normalize, direction);
        ahead = ctx.f1.f64 > Real(kZero);
    }
    else if (Byte(actor + 1898) > 0)
    {
        // Along the way that was gone last: from the last place but one to the last one
        Call(ctx, base, actor_update_own_location, handle);
        const int32_t count = Byte(actor + 1898);
        const uint32_t last = actor + 1884 + uint32_t(count) * kTrailSize;
        const uint32_t before = count > 1 ? last - kTrailSize : actor + 920;
        Call(ctx, base, marker_points_vector, last, before, direction);
        StoreFloat(direction + 8, Real(kZero));
        Call(ctx, base, vector3d_normalize, direction);
        if (ctx.f1.f64 > Real(kZero))
        {
            // Does the enemy lie elsewhere than in that direction?
            const uint32_t toEnemy = frame.Address(0);
            Call(ctx, base, point_to_marker_point_vector, enemyPlace, last, toEnemy);
            StoreFloat(toEnemy + 8, Real(kZero));
            Call(ctx, base, vector3d_normalize, toEnemy);
            if (ctx.f1.f64 > Real(kZero))
            {
                const double across = Single(Real(direction + 4) * Real(toEnemy + 4) +
                                             Single(Real(direction + 8) * Real(toEnemy + 8)));
                ahead = Single(Real(direction) * Real(toEnemy) + across) < Real(kSameDirection);
            }
        }
    }
    if (ahead)
        Store16(state + 36, Load16(state + 36) | 0x10);
    return 1;
})

// Puts each AI character into the "clump" (a group of characters near each other) that fits best to where it is, and makes a new one where
// there is none.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825547E0, actors_choose_clumps, {
    constexpr uint32_t kGroupSize = 264, kGroupOfActor = 108;
    GuestFrame frame(ctx, base, 176);
    const uint32_t place = frame.Address(0), search = frame.Address(20), actors = frame.Address(48);
    if (AiIsOn(ctx))
    {
        BeginTableSearch(actors + 4, TlsSlot(ctx, kActors));
        Store8(actors + 16, 1);
    }
    while (const uint32_t actor = Call(ctx, base, ai_iterator_next_marked, actors))
    {
        const uint32_t isAnimal = Call(ctx, base, record_object_is_creature, actor), handle = Load32(actors + 20);
        Copy(place, Actor(ctx, handle) + 856, 12);
        // The best one of the same team and kind. Those that are far away count nothing
        uint32_t best = kNone;
        double bestValue = Real(kZero);
        ForEachWhileAiIsOn(ctx, base, search, kActorSquads, [&](uint32_t group, uint32_t groupHandle) {
            if (Load16(group + 18) != Load16(actor + 32) ||
                Load8(group + 37) != (Call(ctx, base, record_object_is_creature, actor) & 0xFF))
                return;
            Call(ctx, base, noise_strength_at, actor, place, group);
            if (ctx.f1.f64 > bestValue)
            {
                bestValue = ctx.f1.f64;
                best = groupHandle;
            }
        });
        // Is it in the best one already?
        const uint32_t old = Load32(actor + kGroupOfActor);
        if (best == kNone)
        {
            best = Call(ctx, base, actor_clump_new, place, uint32_t(Load16(actor + 32)), isAnimal);
            if (best == kNone)
                continue;  // no room for another group
            if (Load32(actor + kGroupOfActor) != kNone)
                Copy(TlsElement(ctx, kActorSquads, best, kGroupSize) + 4, place, 12);
        }
        else if (best == old)
            continue;
        // Leave the old group. The new one takes over what that knows
        if (Load32(actor + kGroupOfActor) != kNone)
        {
            Call(ctx, base, actor_groups_join_targets, best, Load32(actor + kGroupOfActor));
            Call(ctx, base, actor_remove_from_group, Load32(actor + kGroupOfActor), handle);
        }
        Call(ctx, base, clump_add_actor, best, handle);
    }
    return ctx.r3.u32;
})

// Lets an AI character look for an enemy that it has lost. The task of its squad can forbid that.
//   In:  r3 actor; r4 which of its behaviors this is; r5 passed on to the search
//   Out: r3 the behavior that comes next, -1 for none
// (name from the game's own list of behaviors: "search")
H3_REPLACE_INT(820D2668, behavior_search_decide, {
    const uint32_t handle = ctx.r3.u32, behavior = ctx.r4.u32, extra = ctx.r5.u32;
    const uint32_t actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 80);
    // The behavior's own memory {+2 which place, +4 how it goes, +44 whom it looks for}
    uint32_t state = 0;
    if (const int32_t slot = int16_t(behavior); slot >= 0 && slot < 8)
        state = actor + uint32_t(Short(actor + uint32_t(slot + 314) * 2)) + 116;
    if (Load32(actor + 1196) == kNone)
        return kNone;
    const uint32_t tracking = Load32(TlsElement(ctx, kProps, Load32(actor + 1196), kPropSize) + 20);
    if (tracking == kNone)
        return kNone;
    const uint32_t known = Load32(TlsSlot(ctx, kTrackings) + 68) + ((tracking << 8) & 0x00FFFF00);
    if (known == 0)
        return kNone;
    const uint32_t flagsPlace = known + 116;  // bit 0x10: nobody has to look any more, bit 2: begin again
    if ((Load16(flagsPlace) & 0x10) != 0)
        return kNone;
    // Note at the squad's task when somebody has looked for the enemy last
    if (Load32(actor + 48) != kNone)
    {
        const uint32_t squad = TlsElement(ctx, tls::kSquads, Load32(actor + 48), kSquadSize);
        if (True(Call(ctx, base, objective_task_reference_valid, squad)))
        {
            const uint32_t objective = Load16(squad + 96), task = Load16(squad + 98);
            const uint32_t firstTask = Load16(Load32(TlsSlot(ctx, tls::kObjectives) + 68) + objective * 10 + 2);
            const uint32_t taskState = TlsSlot(ctx, tls::kTaskRecords) + uint32_t(int16_t(firstTask + task) * 56);
            const uint32_t settings = Call(ctx, base, actor_get_search_properties, handle);
            if (settings != 0 && (Load32(settings) & 8) != 0)
                Store32(taskState + 16, uint32_t(Now(ctx)));
        }
    }
    const auto BeginAgain = [&] {
        Store16(state + 2, kNone);
        Store16(state + 4, 3);
    };
    // Another enemy than before, or a new trace of it
    if (Load32(state + 44) != Load32(actor + 1196))
    {
        Store32(state + 44, Load32(actor + 1196));
        BeginAgain();
    }
    if ((Load16(flagsPlace) & 2) != 0)
    {
        Store16(flagsPlace, Load16(flagsPlace) & ~2u);
        BeginAgain();
    }
    // It isn't searching yet, and its squad's task forbids to begin
    if (int16_t(Call(ctx, base, actor_find_behavior_depth, handle, behaviors::kSearchSync)) == -1
        && !True(Call(ctx, base, actor_squad_task_allows_search, handle))) BeginAgain();
    // Let the behavior choose its next step. If there is none, it has seen enough of this enemy
    const uint32_t next = Call(ctx, base, actor_choose_next_step, handle, behavior, extra);
    if (int16_t(next) == -1)
        Call(ctx, base, actor_prop_acknowledge, handle, Load32(actor + 1196), 0u);
    return next;
})

// Prepares the smooth way of a player's camera from where it is to where it should be. For each of its numbers, this finds the curve
// that begins with the current place, speed and acceleration, and has all three at zero when the time is over.
//   In:  r3 which player
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82203708, observer_make_curves, {
    constexpr uint32_t kObserverSize = 968;  // slot
    // Six groups: the place, two offsets, the distance, the opening angle, the directions; and how many numbers each has
    constexpr uint32_t kGroups = 6;
    constexpr uint32_t kThree = 0x820242D4, kFour = 0x8202A1A4, kSix = 0x820397E4, kSeven = 0x820397E8, kEight = 0x82026480,
                       kTen = 0x82022850, kFifteen = 0x82022BBC;
    const uint32_t observers = TlsSlot(ctx, tls::kObservers), observer = observers + ctx.r3.u32 * kObserverSize + 4;
    ppc::FlushModeOff flushModeOff(ctx);
    Call(ctx, base, camera_observer_repair, observer + 8);
    uint32_t first = 0;  // of the group, counted in bytes
    for (uint32_t group = 0; group < kGroups; ++group)
    {
        const double time = Real(observer + 200 + group * 4);
        const int32_t size = Short(kCameraGroupSizes + group * 2);
        // Only what still has to move
        if ((Load32(observer + 8) & 1) != 0 && time > Real(observers))
        {
            const double by1 = Single(Real(kOne) / time), by2 = Single(by1 * by1), by3 = Single(by2 * by1);
            const double by4 = Single(by3 * by1), by5 = Single(by4 * by1), half = Real(kHalf);
            for (int32_t i = 0; i < size; ++i)
            {
                const uint32_t at = observer + first + uint32_t(i) * 4;
                const uint32_t to5 = at + 600, to4 = at + 652, to3 = at + 704;
                const double speed = Real(at + 496), change = Real(at + 548), way = Real(at + 912);
                // The parts with time^5, ^4 and ^3
                const double a = Single(Single(way * by5) * Real(kSix) + Single(Single(speed * by4) * Real(kThree)));
                StoreFloat(to5, Single(Single(change * by3) * half - a));
                const double b = Single(Single(way * by4) * Real(kFifteen) + Single(Single(speed * by3) * Real(kSeven)));
                StoreFloat(to4, Single(ppc::Fnmsub(change, by2, b)));
                const double c = Single(Single(way * by3) * Real(kTen) + Single(Single(speed * by2) * Real(kFour)));
                StoreFloat(to3, Single(Single(change * by1) * half - c));
                // Those with time^2 and ^1, and the end itself
                StoreFloat(at + 756, Real(kZero));
                StoreFloat(at + 808, Real(kZero));
                StoreFloat(at + 860, Real(at + 912));
                // What the camera looks at can move, too: arrive with its speed
                if (group == 0 && Load8(observer + 246) == 0)
                {
                    const double moves = Real(observer + 76 + uint32_t(i) * 4);
                    StoreFloat(to5, Single(ppc::Fnmsub(Single(moves * by4), Real(kThree), Real(to5))));
                    StoreFloat(to4, Single(Single(moves * by3) * Real(kEight) + Real(to4)));
                    StoreFloat(to3, Single(ppc::Fnmsub(Single(moves * by2), Real(kSix), Real(to3))));
                    StoreFloat(at + 808, Single(Real(at + 808) + moves));
                }
            }
        }
        first += uint32_t(size) * 4;
    }
    return ctx.r3.u32;
})

// Updates the clock of a round. Tells the players when it changes, and announces when only 30 minutes, 15 minutes, ... are left.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822094C8, round_clock_update, {
    constexpr uint32_t kClock = 63884, kBegan = 57612;  // in there: what the clock shows, and the tick when the round began
    constexpr int32_t kMostSeconds = 32767;
    constexpr uint32_t kTimeIsUp = 18, kClockChanged = 32;
    // Seconds, and the announcement for that
    static constexpr struct { int32_t seconds; uint32_t event; } kAnnouncements[] = {
        {1800, match_news::any::k30MinutesLeft}, {900, match_news::any::k15MinutesLeft}, {300, match_news::any::k5MinutesLeft},
        {60, match_news::any::k1MinuteLeft}, {30, match_news::any::k30SecondsLeft}, {10, match_news::any::k10SecondsLeft}};
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    if (!True(Call(ctx, base, engine_round_counts)))
        return ctx.r3.u32;
    const uint32_t game = TlsSlot(ctx, kGame), time = TlsSlot(ctx, kGameTime);
    if (Load8(game + 20) == simulation::kClient)
        return ctx.r3.u32;
    // An event for all players that has to do with nobody in particular
    const auto Announce = [&](uint32_t at, uint32_t event) {
        match_news::Send(ctx, base, at, { .kind = match_news::kAnyGame, .which = event });
    };
    // Shows this many seconds. Returns whether that is a change
    const auto Show = [&](int32_t seconds) {
        const uint32_t clock = TlsSlot(ctx, tls::kGameEngineGlobals) + kClock;
        if (seconds == Short(clock))
            return false;
        Store16(clock, uint32_t(seconds));
        Call(ctx, base, engine_state_note_change, kClockChanged);
        return true;
    };
    const auto Seconds = [&](int32_t ticks) { return ppc::Fctiwz(Single(Real(time + 8) * Float(ticks))); };

    // Is there a time limit? Only network games have one
    const uint32_t rules = Load32(game + 16) == 2 ? game + 568 : 0;
    if (Load8(rules + 261) != 0)
    {
        const int32_t left = int32_t(Call(ctx, base, round_get_time_left, 1u)), seconds = Seconds(left);
        if (Show(seconds))
            for (const auto& announcement : kAnnouncements)
                if (announcement.seconds == seconds)
                    Announce(frame.Address(16), announcement.event);
        if (left <= 0)
            Announce(frame.Address(64), kTimeIsUp);
        return ctx.r3.u32;
    }
    // Without one, the clock shows how long the round has been going on
    const int32_t elapsed = int32_t(Load32(time + 12) - Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + kBegan));
    Show(std::min(Seconds(std::max(elapsed, 0)), kMostSeconds));
    return ctx.r3.u32;
})

// Updates a list of the visible objects of one kind, up to 32, for drawing something special for each. An object that was in the
// list before keeps its entry, because that remembers things; the others get what is free.
//   In:  r3 the list {112 bytes for each: .., +96 the object; +3584 how many, +3588 which kind, +3592 types of objects, +3596 flags}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8229E140, visible_objects_list_update, {
    constexpr uint32_t kEntrySize = 112, kObject = 96, kMost = 32;
    constexpr uint32_t kCompare = 0x822FEA30;  // the function that says which of two objects comes first
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 352);
    const uint32_t search = frame.Address(0), found = frame.Address(32), spare = frame.Address(160);
    const uint32_t types = Load32(list + 3592);
    BeginObjectSearch(search, types != 0 ? types : kNone);
    Store32(search + 12, Load32(list + 3596));
    // The object's settings for that {.., +10 which kind}, or 0. An object can be gone although it was just found
    const auto Settings = [&](uint32_t object) -> uint32_t {
        const uint32_t table = TlsSlot(ctx, h3::native::game::tls::kObjects), index = object & 0xFFFF;
        if (object == kNone || int32_t(index) >= int32_t(Load32(table + 56)))
            return 0;
        const uint32_t entry = Load32(table + 68) + Load32(table + 36) * index;
        const int32_t salt = Short(entry);  // the same index with another salt is another object
        if (salt == 0 || salt != int32_t(object) >> 16 || ShiftBit(Load8(entry + 3)) == 0)
            return 0;
        const uint32_t data = Load32(entry + 12);
        if (data == 0 || Load16(data + 340) == 0xFFFF)
            return 0;
        return data + uint32_t(Short(data + 340));
    };
    uint32_t count = 0;
    while (True(Call(ctx, base, multiplayer_object_iterator_next, search)) && count < kMost)
    {
        const uint32_t object = Load32(search + 20), settings = Settings(object);
        if ((Load8(ObjectEntry(ctx, object) + 2) & 0x10) != 0)
            continue;  // hidden
        if (settings == 0 || Load16(settings + 10) == Load32(list + 3588))
            Store32(found + count++ * 4, object);
    }
    Call(ctx, base, crt_sort, found, count, 4u, kCompare);

    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t object = Load32(found + i * 4), entry = list + i * kEntrySize;
        if (Load32(entry + kObject) != object)
        {
            // Does it have an entry further back? Then those two change places
            Call(ctx, base, memory_copy, spare, entry, kEntrySize);
            for (uint32_t j = i; int32_t(j) < int32_t(Load32(list + 3584)); ++j)
            {
                const uint32_t other = list + j * kEntrySize;
                if (Load32(other + kObject) != object)
                    continue;
                Call(ctx, base, memory_copy, entry, other, kEntrySize);
                Call(ctx, base, memory_copy, other, spare, kEntrySize);
                break;
            }
        }
        // Every entry gets what is true for its object now, also one that was in its place already
        Store32(entry + kObject, object);
        if (object != kNone)
            Call(ctx, base, unit_describe_body, object, entry);
    }
    Store32(list + 3584, count);
    return ctx.r3.u32;
})

// Lets an AI character that fights choose another place to fight from, and send itself there.
//   In:  r3 actor
//   Out: r3 = 1, or 0 if it found no place at all
// (name from the game's own list of behaviors: "wander behavior")
H3_REPLACE_INT(82540A50, behavior_wander_decide, {
    constexpr uint32_t kQuestionSize = 5924;
    constexpr uint32_t kFar = 0x82024264, kFarHurried = 0x8202B128, kFarOtherwise = 0x82022514;  // 5, 1.2 and 0.6
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    if (Load8(actor + 60) == 0)
        return 1;
    GuestFrame frame(ctx, base, 6032);
    const uint32_t sure = frame.Address(0), rating = frame.Address(4), bufferPlace = frame.Address(8), question = frame.Address(16);
    // What kind of place it needs
    Call(ctx, base, memory_fill, question, 0u, kQuestionSize);
    Store8(question + 21, 1);
    Store8(question + 96, 1);
    Store16(question, 4);
    Store8(question + 2008, Short(actor + 1178) <= 3 ? 1 : 0);
    const uint32_t current = Load32(actor + 1488);
    if (current != Load32(kNothing))
    {
        // It has a place already. If the way there is still long, that one may be chosen again; otherwise rather another one
        double farAway = Real(kFar);
        if (Load32(actor + 904) == kNone)
            farAway = Real(Load8(actor + 834) != 0 ? kFarHurried : kFarOtherwise);
        bool keep = false;
        if (Load16(actor + 1828) != 2)
        {
            Call(ctx, base, actor_path_get_length, handle, kNone);
            keep = !(ctx.f1.f64 < farAway);
        }
        if (keep)
        {
            Store8(question + 1932, 1);
            Store32(question + 1934, Load32(actor + 1488));
        }
        else
            Call(ctx, base, actor_recent_value_add, handle, Load32(actor + 1488), 0u);
    }
    // Look at all places. That needs much memory for a moment
    const uint32_t buffer = Call(ctx, base, shared_buffer_take);
    Store32(bufferPlace, buffer);
    const uint32_t chosen = Call(ctx, base, actor_choose_position, handle, question, 0u, rating, buffer, sure);
    const uint32_t now = Actor(ctx, handle);
    // There is no place at all
    if (chosen == Load32(kNothing))
    {
        Store8(now + 60, 0);
        Call(ctx, base, shared_buffer_release, bufferPlace);
        return 0;
    }
    const uint32_t way = Load16(now + 1828);
    const bool stands = (Load8(now + 1836) != 0 && way == 1) || way == 3;
    bool avoid;  // remember this place, so that it isn't chosen again soon
    if (stands && Load32(actor + 1728) == chosen)
        avoid = Short(actor + 2012) > 4;  // it is there, and has tried that several times
    else
    {
        const uint32_t sent = Call(ctx, base, actor_set_firing_position, handle, chosen, 0u, Load32(rating), Load8(sure) != 0 ? buffer : 0u,
            1u);
        Store16(actor + 1726, Load16(actor + 1726) | 4);
        avoid = sent == Load32(kNothing) && Load32(actor + 904) != kNone;
    }
    if (avoid)
        Call(ctx, base, actor_recent_value_add, handle, chosen, 0u);
    Call(ctx, base, shared_buffer_release, bufferPlace);
    return 1;
})

// Lets a script's thread calculate one part of the script. Values and variables are known at once; a command is put on the thread's
// stack, and gives its result later.
//   In:  r3 the script's thread; r4 which part; r5 where on the stack its result belongs; r6 where the value goes too if it is
//        known at once (-1 if not), or 0
//   Out: r3 = 1, or 0 if the stack is full
// (name unconfirmed)
H3_REPLACE_INT(820AAF90, script_thread_evaluate, {
    constexpr uint32_t kNodeSize = 24;
    constexpr uint32_t kIsValue = 1, kIsVariable = 4, kIsParameter = 0x10;  // what kind of part it is
    constexpr uint32_t kStackSize = 1280, kFrameSize = 20;
    constexpr uint32_t kStack = 36;  // where the stack begins. A frame is {part, .., +8 where the result goes, +12, +14 the one before, +16 size}
    const uint32_t threadHandle = ctx.r3.u32, part = ctx.r4.u32, resultPlace = ctx.r5.u32, valueTo = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    // {.., +2 its type, +4 the type needed, +6 flags, +16 value}
    const uint32_t node = Load32(Load32(kScriptNodes) + 68) + (part & 0xFFFF) * kNodeSize;
    const uint32_t thread = TlsElement(ctx, tls::kScriptThreads, threadHandle, kPlaceSize);      // {.., +16 the top frame, +29 flags}
    const auto Frame = [&](uint32_t offsetPlace) { return thread + uint32_t(Short(offsetPlace)) + kStack; };
    uint32_t result = 1, known = kNone;
    if (const uint32_t flags = Load16(node + 6); (flags & kIsValue) != 0)
    {
        const uint32_t own = Load32(node + 16);
        uint32_t value, type;
        if ((flags & kIsVariable) == 0)
        {
            value = own;
            type = Load16(node + 2);
        }
        else if ((flags & kIsParameter) == 0)
        {
            value = Call(ctx, base, hs_global_get_value, own & 0xFFFF);
            type = Call(ctx, base, hs_global_get_type, Load32(node + 16) & 0xFFFF);
        }
        else
        {
            // A parameter of the script that is running: look for the frame of its beginning
            uint32_t begin = Frame(thread + 16);
            while (Load32(begin + 4) == kNone)
                begin = Frame(begin + 14);
            const uint32_t script = Load32(Load32(kScenario) + 1016) + Load32(begin + 4) * 52;
            type = Load16(Load32(script + 44) + own * 36 + 32);
            value = Load32(Frame(begin + 12) + own * 4);
        }
        // As the type that is needed here
        known = Call(ctx, base, script_value_convert, threadHandle, type, uint32_t(Load16(node + 4)), value);
        if (const uint32_t to = Call(ctx, base, hs_reference_get_address, thread, resultPlace); to != 0)
            Store32(to, known);
    }
    else
    {
        // A command: a new frame on the stack
        const uint32_t top = Frame(thread + 16);
        Store32(top + 8, resultPlace);
        const int32_t next = int16_t(Short(top + 16) + Short(thread + 16) + int32_t(kFrameSize));
        if (uint32_t(next) + kFrameSize <= kStackSize)
        {
            const uint32_t added = thread + uint32_t(next) + kStack;
            for (uint32_t i = 0; i < kFrameSize; i += 4)
                Store32(added + i, 0);
            Store16(added + 14, Load16(thread + 16));
            Store16(thread + 16, uint32_t(next));
            Store16(added + 12, kNone);
            Store32(added + 4, kNone);
            Store32(added, kNone);
        }
        else
        {
            // Too deep: stop the script
            Store16(thread + 16, 0);
            Store8(thread + 29, Load8(thread + 29) | 0x40);
            result = 0;
        }
        Store8(thread + 29, Load8(thread + 29) | 1);
        Store32(Frame(thread + 16), part);
    }
    if (valueTo != 0)
        Store32(valueTo, known);
    return result;
})

// Gives the graphics chip the light that comes from all sides, as a program for each corner of a triangle needs it.
//   In:  f1 how strong; r3, r4 and r5 the red, green and blue light, nine numbers each ("spherical harmonics")
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82179F40, shader_set_ambient_light, {
    constexpr uint32_t kRootOfPiKnown = 0x8319AFF8, kRootOfPi = 0x8319AFF4, kThree = 0x82000C68, kPi = 0x82000C78;
    constexpr uint32_t kRows = 10;
    const uint32_t colors[] = {ctx.r3.u32, ctx.r4.u32, ctx.r5.u32};
    const double strength = Single(ctx.f1.f64);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    const uint32_t rows = frame.Address(0);
    const auto RootOfDouble = [](uint32_t at) { return Single(std::sqrt(std::bit_cast<double>(Load64(at)))); };
    const double rootOfThree = RootOfDouble(kThree);
    // Another function needs this number; it is calculated once
    if ((Load32(kRootOfPiKnown) & 1) == 0)
    {
        Store32(kRootOfPiKnown, Load32(kRootOfPiKnown) | 1);
        StoreFloat(kRootOfPi, RootOfDouble(kPi));
    }
    // Ten rows of four numbers, each times the strength
    const auto StoreRow = [&](uint32_t row, double x, double y, double z, double w) {
        const double values[] = {x, y, z, w};
        for (uint32_t i = 0; i < 4; ++i)
            // Every number is rounded once, as in the original
            StoreFloat(rows + row * 16 + i * 4, Single(strength * values[i]));
    };
    const auto Light = [&](uint32_t color, uint32_t which) { return Real(colors[color] + which * 4); };
    const double zero = Real(kZero);
    // The light from everywhere, of all three colors
    StoreRow(0, Light(0, 0), Light(1, 0), Light(2, 0), zero);
    // Three rows for each color, in the order and with the signs that the program wants
    for (uint32_t i = 0; i < 3; ++i)
    {
        const double sixth = Single(Light(i, 6) * rootOfThree), eighth = Light(i, 8);
        StoreRow(1 + i, Light(i, 3), Light(i, 1), -Light(i, 2), zero);
        StoreRow(4 + i, -Light(i, 4), Light(i, 5), Light(i, 7), zero);
        StoreRow(7 + i, -eighth, eighth, -sixth, sixth);
    }
    // For the programs that calculate each corner, and for those that calculate each point of the picture
    Call(ctx, base, device_set_pixel_constants, Load32(kDevice), 1u, rows, kRows, Whole{uint64_t(7) << 61});
    Call(ctx, base, device_set_constants, Load32(kDevice), 240u, rows, kRows, 14u);
    return ctx.r3.u32;
})

// Reads the color of a curve at some time: finds the two keys around it, and mixes their colors.
//   In:  f1 the time by which the keys are chosen; r3 the curve {how many keys, +4 the keys: {time, +4 four numbers}, +12 a function}
//        or 0; f2 the time, 0 to 1, which goes through the curve's function; f3 how long the whole curve is; r7 where to put the
//        color
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821874C8, color_curve_evaluate, {
    constexpr uint32_t kKeySize = 20;
    const uint32_t curve = ctx.r3.u32, to = ctx.r7.u32;
    const double search = ctx.f1.f64, length = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // Without a curve: two ones and two zeros
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat(to + i * 4, Real(i < 2 ? kOne : kZero));
    if (curve == 0)
        return ctx.r3.u32;
    // The curve's function changes how the time runs, for example slow first and fast later
    ctx.f1.f64 = ctx.f2.f64;
    ctx.f2.f64 = Real(kOne);
    Call(ctx, base, function_evaluate, curve + 12);
    // Find the last key before that time, and how far it is from there to the next key (0 to 1)
    double share;
    const uint32_t key = FindKey(curve, kKeySize, search, Single(ctx.f1.f64 * length), share);
    // Mix the colors of the two keys: four numbers each, behind the key's time
    ctx.f1.f64 = share;
    return Call(ctx, base, array_lerp, key + 4, key + kKeySize + 4, 0u, to, 4u);
})

// Prepares how a part of the player's display (HUD) is drawn, a picture or a text: its shaders, its colors, and other numbers for them.
//   In:  r3 the widget {what it belongs to, +4 whose, +16 its settings}; r4 where to put it, 152 bytes; r5 1 = only if it has the shader
//        type 20, which is drawn at another time, 0 = only if not
//   Out: r3 = 1, or 0 if it isn't drawn now
// (name unconfirmed)
H3_REPLACE_INT(8249CC80, chud_widget_prepare_render_data, {
    constexpr uint32_t kMustPrepare = 0x827C8864, kUsual = 0x8319AE58;  // settings for widgets without their own
    constexpr uint32_t kDepth = 0x82897840;
    constexpr int32_t kOnTop = 20;  // a type of shader
    const uint32_t widget = ctx.r3.u32, to = ctx.r4.u32, onlyOnTop = ctx.r5.u32 & 0xFF;
    GuestFrame frame(ctx, base, 64);
    // Once: the usual settings {the type of shader, +4 and +6 what the values follow, +40 six colors, +52 six values}
    if (Load8(kMustPrepare) != 0)
    {
        Store16(kUsual, 0);
        Store16(kUsual + 4, 1);
        Store16(kUsual + 6, 1);
        for (uint32_t i = 0; i < 4; ++i)
            Store16(kUsual + 40 + i * 2, 14 + i);
        for (uint32_t i = 0; i < 6; ++i)
            Store16(kUsual + 52 + i * 2, 0);
        Store8(kMustPrepare, 0);
    }
    const uint32_t own = Load32(widget + 16);
    uint32_t settings = kUsual;
    if (Load32(own + 44) != 0 && Load32(own + 48) != 0)
        settings = Load32(own + 48);
    if (((Short(settings) != kOnTop ? 1u : 0u) ^ onlyOnTop) == 0)
        return 0;
    for (uint32_t i = 0; i < 6; ++i)
        Call(ctx, base, chud_get_color, Load32(widget), uint32_t(Load16(settings + 40 + i * 2)), settings, to + 8 + i * 16);
    // The six values, which can depend on what the widget shows
    const auto Value = [&](uint32_t which) {
        Call(ctx, base, value_from_two_lists, uint32_t(Load16(settings + 52 + which * 2)), settings, Load32(widget + 4));
        return ctx.f1.f64;
    };
    const double fourth = Value(3), third = Value(2), second = Value(1), first = Value(0);
    StoreFloat(to + 104, first);
    StoreFloat(to + 108, second);
    StoreFloat(to + 112, third);
    StoreFloat(to + 116, fourth);
    const double depth = Real(kDepth), sixth = Value(5), fifth = Value(4);
    StoreFloat(to + 120, fifth);
    StoreFloat(to + 124, sixth);
    StoreFloat(to + 132, depth);
    StoreFloat(to + 128, Real(kZero));
    // Each type of shader has two in the tag of the display: one for the corners, one for the points between them
    const uint32_t tags = Load32(kDisplaySettings);
    const int32_t type = Short(settings);
    const bool exists = type >= 0 && type < int32_t(Load32(tags + 12));
    const uint32_t entry = Load32(tags + 16) + uint32_t(type) * 32;
    Store32(to, exists ? Load32(entry + 12) : kNone);
    Store32(to + 4, exists ? Load32(entry + 28) : kNone);
    // How it is stretched and moved: not at all
    StoreFloat(to + 136, Real(kOne));
    StoreFloat(to + 140, Real(kOne));
    StoreFloat(to + 144, Real(kZero));
    StoreFloat(to + 148, Real(kZero));
    if (onlyOnTop != 0)
        Store8(kDisplayHasNoise, 1);
    return 1;
})

// Describes one step of an AI character's way: where it is, and which corner and side of the walkable ground it belongs to.
//   In:  r3 which part of the map; r4 the step {.., +4 which corner, +8 flags and which side, +12 a number}; r5 passed on;
//        r6 and r7 where to put its place and the place where it ends; r8 where to put {part of the map, +2 side}; r9 where to put
//        its number. Each of these four can be 0
//   Out: r3 = 1, or 0 if there is no such step
// (name unconfirmed)
H3_REPLACE_INT(820CDF30, path_step_describe, {
    constexpr uint32_t kIsJump = 4;  // a jump, or something like that: it is described in another list
    constexpr uint32_t kUseLast = 2;
    const uint32_t piece = ctx.r3.u32, step = ctx.r4.u32, point = ctx.r5.u32;
    const uint32_t placeTo = ctx.r6.u32, endTo = ctx.r7.u32, sideTo = ctx.r8.u32, numberTo = ctx.r9.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t ground = Call(ctx, base, structure_bsp_get_pathfinding_data, piece);
    // Both kinds have the same things, but in different places
    uint32_t where = piece, corners, sidePlace, flags, number;
    // A jump can lead into another part of the map, so find out where it is described
    if ((Load32(step + 8) & kIsJump) != 0)
    {
        const uint32_t otherPiece = frame.Address(0);
        Store16(otherPiece, 0xFFFF);
        const uint32_t which = Call(ctx, base, path_edge_cross_at, ground, step, point, otherPiece);
        where = Load16(otherPiece);
        if (where == 0xFFFF)
            return 0;
        ground = Call(ctx, base, structure_bsp_get_pathfinding_data, where);
        const uint32_t jump = Load32(ground + 76) + which * 20;
        corners = jump + 4;
        sidePlace = jump + 12;
        flags = Load32(jump + 12);
        number = numberTo != 0 ? Load32(jump + 16) : 0;
    }
    else
    {
        corners = step + 4;
        sidePlace = step + 8;
        flags = Load32(step + 8);
        number = numberTo != 0 ? Load16(step + 12) : 0;
    }
    // Hand out what was asked for: the side,
    if (sideTo != 0)
    {
        const uint32_t side = Load16(sidePlace);
        Store16(sideTo, side != 0xFFFF ? where : kNone);
        Store16(sideTo + 2, side);
    }
    // its number,
    if (numberTo != 0)
        Store16(numberTo, number);
    // and the places. The ground keeps its corners in a list, 12 bytes each
    const auto CopyCorner = [&](uint32_t to, uint32_t corner) { Copy(to, Load32(ground + 52) + corner * 12, 12); };
    if (placeTo != 0)
        CopyCorner(placeTo, Load16(corners + 2));
    if (endTo != 0)
    {
        // It ends at another corner, unless there is none
        const uint32_t end = Load16(corners);
        CopyCorner(endTo, (flags & kUseLast) == 0 && end != 0xFFFF ? end : Load16(corners + 2));
    }
    return 1;
})

// Splits light into one strong lamp and the light that comes from all sides: finds how strong a lamp in the main direction must be
// for each color, and how well that describes the light.
//   In:  r3, r4 and r5 red, green and blue light, nine numbers each ("spherical harmonics"); the last five of each are replaced by
//        those of the lamp; r6 how much each color counts; r7 where to put the main direction; r8 where to put how well it fits
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82161FF0, light_find_main_lamp, {
    constexpr uint32_t kTen = 0x82022850, kNumbers = 9;
    const uint32_t colors[] = {ctx.r3.u32, ctx.r4.u32, ctx.r5.u32};
    const uint32_t weights = ctx.r6.u32, direction = ctx.r7.u32, fitTo = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t scaled = frame.Address(0), lamp = frame.Address(48);
    // From where does most of the light come?
    Call(ctx, base, weighted_vector_combine_normalize, colors[0], colors[1], colors[2], direction);
    // The nine numbers of a lamp that shines from there
    Call(ctx, base, sh_basis_weights, lamp, 3u, direction);
    for (uint32_t i = 0; i < 3; ++i)
    {
        ctx.f1.f64 = Real(weights + i * 4);
        Call(ctx, base, floats_scale9, scaled, 0u, lamp);
        for (uint32_t j = 16; j <= 32; j += 4)
            StoreFloat(colors[i] + j, Real(scaled + j));
    }
    // Compare the green light with that of the lamp: green counts most for the eye
    const uint32_t green = colors[1];
    const double weight = Real(weights + 4), two = Real(kTwo);
    const auto Difference = [&](uint32_t i) { return Single(weight * Real(lamp + i * 4) - Real(green + i * 4)); };
    const auto Square = [&](uint32_t i) { return Single(Real(green + i * 4) * Real(green + i * 4)); };
    double wrong = Single(Difference(0) * Difference(0));
    double all = Single(Square(0) * two + Single(Square(1) * two));
    for (uint32_t i = 1; i < kNumbers; ++i)
    {
        wrong = Single(Difference(i) * Difference(i) + wrong);
        if (i > 1)
            all = Single(Square(i) * two + all);
    }
    // 10 = all the light comes from the lamp. The fourth power makes it fall quickly
    double fit = Real(kTen);
    if (all > Real(kAlmostNothing))
    {
        const double part = Single(Real(kOne) - Single(wrong / all));
        fit = Single(Single(Single(Single(part * part) * part) * part) * Real(kTen));
    }
    StoreFloat(fitTo, fit);
    return ctx.r3.u32;
})

namespace
{
    // Turns a vector around an axis by an angle, whose cosine and sine are given.
    //   axisFirst: in which order the last sum is made; every step is rounded, so the order matters
    struct Vector { double x, y, z; };
    Vector Turn(const Vector& v, const Vector& axis, double cosine, double sine, double one, bool axisFirst)
    {
        const double rest = Single(one - cosine);
        // The part along the axis stays; what is at right angles to both comes in with the sine
        const double along = Single(v.y * axis.y + Single(v.x * axis.x + Single(v.z * axis.z))), kept = Single(along * rest);
        const double acrossX = Single(v.y * axis.z - Single(v.z * axis.y));
        const double acrossY = Single(v.z * axis.x - Single(v.x * axis.z));
        const double acrossZ = Single(v.x * axis.y - Single(v.y * axis.x));
        const auto Add = [&](double part, double axisPart, double across) {
            const double sum = axisFirst ? Single(axisPart * kept + Single(part * cosine))
                                         : Single(part * cosine + Single(kept * axisPart));
            return Single(ppc::Fnmsub(across, sine, sum));
        };
        return {Add(v.x, axis.x, acrossX), Add(v.y, axis.y, acrossY), Add(v.z, axis.z, acrossZ)};
    }
    Vector ReadVector(uint32_t at) { return {Real(at), Real(at + 4), Real(at + 8)}; }
    void StoreVector(uint32_t at, const Vector& v)
    {
        StoreFloat(at, v.x);
        StoreFloat(at + 4, v.y);
        StoreFloat(at + 8, v.z);
    }
}

// Makes a random direction that differs from another one by up to some angle; for shots that spread, for example. Always the same
// numbers give the same direction.
//   In:  r3, r4, r5, r6, r8, r9 and r10 numbers from which the random ones are made, and one more on the stack; r7 the direction;
//        f2 the largest angle; f3 how the directions are spread (more than 1: most are close to the middle); on the stack where to
//        put the new one
//   Out: r3 where the new direction is
// (name unconfirmed)
H3_REPLACE_INT(821F6EA0, direction_random_within, {
    constexpr uint32_t kLargestAngle = 0x82000A90, kWholeTurn = 0x820249C8, kHalfTurn = 0x82024F00;  // a quarter turn; 2 pi; pi
    const uint32_t seeds[] = {ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32};
    const uint32_t direction = ctx.r7.u32, angleSeed = ctx.r8.u32, angleSeed2 = ctx.r9.u32, turnSeed = ctx.r10.u32;
    const uint32_t turnSeed2 = Load32(ctx.r1.u32 + 84), to = Load32(ctx.r1.u32 + 116);
    const double spread = ctx.f3.f64, zero = Real(kZero);
    double largest = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // The original also keeps its first number in the caller's part of the stack
    StoreFloat(ctx.r1.u32 + 92, ctx.f1.f64);
    GuestFrame frame(ctx, base, 128);
    if (!(largest > zero))
        largest = zero;
    else if (!(largest < Real(kLargestAngle)))
        largest = Real(kLargestAngle);
    const auto Random = [&](uint32_t seed, uint32_t seed2) {
        Call(ctx, base, seeded_random_real_in_range, seeds[0], seeds[1], seeds[2], seeds[3], seed, seed2);
        return ctx.f1.f64;
    };
    // The cosine and the sine of an angle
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
    // How far away from the middle
    Random(angleSeed, angleSeed2);
    ctx.f2.f64 = spread;
    Call(ctx, base, game_pow);
    const double angle = Single(Single(ctx.f1.f64) * Single(largest - zero) + zero);
    // And to which side: any direction at a right angle to it, turned around it
    const double side = Single(Random(turnSeed, turnSeed2) * Real(kWholeTurn) - Real(kHalfTurn));
    Copy(to, direction, 12);
    const uint32_t across = frame.Address(0);
    Call(ctx, base, vector3d_perpendicular, direction, across);
    const double sideCosine = Cosine(side), sideSine = Sine(side), one = Real(kOne);
    const Vector axis = Turn(ReadVector(across), ReadVector(direction), sideCosine, sideSine, one, true);
    // Around that, the direction itself is turned
    const double cosine = Cosine(angle), sine = Sine(angle);
    StoreVector(to, Turn(ReadVector(to), axis, cosine, sine, one, false));
    Call(ctx, base, vector3d_normalize, to);
    if (ctx.f1.f64 == zero)
        Copy(to, direction, 12);
    return to;
})

// Ends an "impact" (two bodies that touch, with the sound and the dust of that): removes its parts, also those that hang on other bodies.
//   In:  r3 the impact
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82248478, impact_delete, {
    constexpr uint32_t kEffectSize = 180;  // slots
    constexpr uint32_t kBodySize = 144;
    const uint32_t handle = ctx.r3.u32, effect = TlsElement(ctx, tls::kImpacts, handle, kEffectSize);
    GuestFrame frame(ctx, base, 112);
    const uint32_t search = frame.Address(0);
    const uint32_t data = Data(ctx, Load32(effect + 44));
    // Free the place that it has in a short list of impacts
    if (const int32_t place = Byte(effect + 3); place != -1)
        Store32(TlsSlot(ctx, tls::kImpactGlobals) + uint32_t(place + 1) * 4, kNone);
    const auto Body = [&](uint32_t body) { return Element(Load32(kPhysicsBodies), body, kBodySize); };
    const auto RemoveParts = [&] { Call(ctx, base, impact_lose_contact, effect, handle, 1u); };
    if (Load16(effect + 12) != 0)
    {
        if (const uint32_t kind = Load32(effect + 4); kind == 3 || kind == 0)
            RemoveParts();
        else
        {
            // Go through everything that touches the object's body, and look for this effect there
            const uint32_t body = Body(Load32(data + 160));
            Store8(search, 1);
            Store16(search + 8, 0);
            Store16(search + 10, 0xFFFF);
            Store32(search + 4, Load32(body + 8));
            Call(ctx, base, object_contact_iterator_next, search);
            while (True(Call(ctx, base, object_contact_iterator_is_valid, search)))
            {
                const uint32_t touching = Body(Load32(Data(ctx, Load32(search + 4)) + 160));
                const uint32_t list = Load32(Load32(touching + 32) + uint32_t(Short(search + 8)) * 72);
                const uint32_t touch = list + uint32_t(Short(search + 10)) * 68;
                if (Load32(touch + 4) == handle)
                {
                    RemoveParts();
                    Store32(touch + 4, kNone);
                }
                Call(ctx, base, object_contact_iterator_next, search);
            }
            // And the body's own list
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(body + 120)); ++i)
                if (Load32(Load32(body + 116) + i * 12 + 4) == handle)
                {
                    RemoveParts();
                    Store32(Load32(body + 116) + i * 12 + 4, kNone);
                }
        }
    }
    Call(ctx, base, effect_links_stop, effect, 1u, 1u);
    if (Load32(data + 160) != kNone)
        Call(ctx, base, value_list_remove_and_release, Body(Load32(data + 160)), handle);
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kImpacts), handle);
})

// Counts down the timers of a character: for being stunned, for a delayed damage, and others. Also wakes up a vehicle whose
// passengers want to get out.
//   In:  r3 object
//   Out: r3 = 1 if any timer is running
// (name unconfirmed)
H3_REPLACE_INT(82323978, character_update_timers, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 96);
    uint32_t running = 0;
    // Counts one timer down, if it is running. Returns whether it has just ended
    const auto CountDown = [&](uint32_t offset, bool counts) {
        const int32_t left = Short(data + offset);
        if (left <= 0)
            return false;
        Store16(data + offset, uint32_t(left - 1));
        if (counts)
            running = 1;
        return left == 1;
    };
    if (CountDown(916, true))
        StoreFloat(data + 912, Real(kZero));
    // The delayed damage: how much, from whom, and of what kind
    if (CountDown(886, true))
    {
        ctx.f1.f64 = Real(data + 888);
        Call(ctx, base, ai_note_damage, object, Load32(data + 892), uint32_t(Load16(data + 884)), 0u, 0u, 0u, 1u);
        StoreFloat(data + 888, Real(kZero));
        Store32(data + 892, kNone);
        Store16(data + 884, 0);
    }
    // This one only runs while the game isn't over
    if (Short(data + 874) > 0 && Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
    {
        CountDown(874, true);
        if (Load8(data + 154) == 1)
            Call(ctx, base, object_changed, object, 0x10000u);
    }
    // This one doesn't count as "a timer is running"
    CountDown(876, false);

    // A living vehicle that nobody drives, and whose passengers have to leave
    if ((Load32(data + 1024) & 2) == 0 || Load32(data + 364) != kNone || Load32(data + 664) != kNone ||
        (Load32(data + 276) & 4) != 0)
        return running;
    const uint32_t search = frame.Address(0);  // {.., +12 the vehicle, +16 the passenger, +20 the seat}
    Call(ctx, base, vehicle_passenger_iterator_new, search, object);
    while (True(Call(ctx, base, object_passenger_iterator_next, search)))
    {
        const int32_t seat = Short(search + 20);
        const uint32_t vehicle = Load32(search + 12);
        if (seat == -1 || vehicle == kNone)
            continue;
        const uint32_t seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 676);
        if ((Load32(seats + uint32_t(seat) * 228) & 0x800) != 0)
            Call(ctx, base, unit_begin_plain_task, Load32(search + 16), h3::native::actions::kVehicleExitImmediate);
    }
    if (object != kNone)
    {
        const uint32_t now = Data(ctx, object);
        Store32(now + 276, Load32(now + 276) | 0x40);
        Call(ctx, base, object_wake, object);
    }
    return running;
})

// Calculates how a picture of the player's display (HUD) is drawn: which one of its pictures, which part of that, and how it is stretched.
//   In:  r3 the widget {.., +16 its settings}; r4 where to put it {.., +44 the picture, +48 how to repeat it}
//   Out: r3 = 1, or 0 if there is no picture
// (name unconfirmed)
H3_REPLACE_INT(8249DAD8, chud_bitmap_widget_prepare, {
    constexpr uint32_t kAnimated = 0x20, kIsRepeated = 0x10, kKeepsSize = 4;  // flags of the settings
    constexpr uint32_t kSmallest = 0x820334A8, kThreeQuarters = 0x82022B14;
    const uint32_t settings = Load32(ctx.r3.u32 + 16), to = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t scale = frame.Address(0), part = frame.Address(16), corners = frame.Address(32), sprite = frame.Address(48);
    // How large the widget is, and which picture. One that moves shows another one in each frame
    const uint32_t size = Load32(settings + 20) != 0 ? Load32(settings + 24) : 0;
    uint32_t which = uint32_t(Byte(settings + 80));
    if ((Load16(settings + 60) & kAnimated) != 0)
        which += Load32(kDisplayLook);
    // {the picture, +4 which one in it, +8 width and height, +16 left, right, top, bottom, +32 the middle}
    if (!True(Call(ctx, base, bitmap_get_sprite_bounds, Load32(settings + 76), which, 0u, sprite)) || size == 0)
        return 0;
    const double zero = Real(kZero), one = Real(kOne);
    // Get what the graphics chip needs for the picture. Outside of it: repeat it, or go on with its last color
    Call(ctx, base, bitmap_get_image_texture, Load32(sprite), Load32(sprite + 4), to + 44, scale, 0u);
    const uint32_t flags = Load16(settings + 60);
    Store32(to + 48, (flags & kIsRepeated) != 0 ? 0 : 3);
    const double middleX = Real(sprite + 32), middleY = Real(sprite + 36);
    double left = Real(sprite + 16), right = Real(sprite + 20), top = Real(sprite + 24), bottom = Real(sprite + 28);
    double stretchX = one, stretchY = one, border = zero;
    if ((flags & kKeepsSize) != 0)
    {
        // As large as on the screen, however large the widget is
        const auto AtLeast = [&](double value) { return value < Real(kSmallest) ? Real(kSmallest) : value; };
        const auto Stretch = [&](uint32_t screenAt, uint32_t sizeAt, double middle) {
            return Single(Single(Single(Real(screenAt) / AtLeast(Real(sizeAt))) * Real(kThreeQuarters)) / middle);
        };
        stretchX = Stretch(kDisplayWidth, size + 20, middleX);
        stretchY = Stretch(kDisplayHeight, size + 24, middleY);
    }
    else
    {
        // As large as the widget, and a little more on each side, so that the edges look smooth
        border = Real(kTwo);
        const double pointX = Single(border / Float(int32_t(Load32(sprite + 8))));
        const double pointY = Single(border / Float(int32_t(Load32(sprite + 12))));
        left = Single(left - pointX);
        right = Single(right + pointX);
        top = Single(top - pointY);
        bottom = Single(bottom + pointY);
    }
    // part = what of the picture is shown, scale = where the picture's edges are, corners = where the drawn edges are
    const double width = Single(middleX * stretchX), height = Single(middleY * stretchY);
    StoreFloat(part, left);
    StoreFloat(part + 4, Single(right * stretchX));
    StoreFloat(part + 8, top);
    StoreFloat(part + 12, Single(bottom * stretchY));
    StoreFloat(scale, zero);
    StoreFloat(scale + 4, width);
    StoreFloat(scale + 8, zero);
    StoreFloat(scale + 12, height);
    StoreFloat(corners, -border);
    StoreFloat(corners + 4, Single(width + border));
    StoreFloat(corners + 8, -border);
    StoreFloat(corners + 12, Single(height + border));
    // Cut it into pieces that can be drawn, and put them where the widget is
    ctx.f2.f64 = Real(size + 24);
    ctx.f1.f64 = Real(size + 20);
    Call(ctx, base, screen_make_grid, scale, corners, part, to, 0u, 0u, (flags & kKeepsSize) != 0 ? 1u : 0u);
    Call(ctx, base, rectangle_from_center_extents, size, to);
    return 1;
})

// Is a place free of friends, so that something that explodes there hurts none of them? Counts the enemies around it on the way.
//   In:  r3 actor; f1 within which distance enemies are counted; f2 within which distance no friend may be; r6 the place;
//        r7 and r8 where to put how many enemies there are, and how many of them are players; both can be 0
//   Out: r3 = 1 if no friend is too close
// (name unconfirmed)
H3_REPLACE_INT(8251DA98, place_is_free_of_friends, {
    const double enemiesWithin = ctx.f1.f64, nobodyWithin = ctx.f2.f64;
    const uint32_t actor = Actor(ctx, ctx.r3.u32), place = ctx.r6.u32, countTo = ctx.r7.u32, playersTo = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t playerSearch = frame.Address(4), search = frame.Address(16);  // {.., +76 the squared distance}
    const double enemiesSquared = Single(enemiesWithin * enemiesWithin), nobodySquared = Single(nobodyWithin * nobodyWithin);
    ctx.f1.f64 = enemiesWithin > nobodyWithin ? enemiesWithin : nobodyWithin;
    Call(ctx, base, ranged_record_initialize, search, place, 0u, uint32_t(Load16(actor + 32)), 2u);
    const auto IsEnemy = [&](uint32_t team) {
        const uint32_t own = uint32_t(Short(actor + 32));
        return own != team && True(Call(ctx, base, teams_are_enemies, own, team));
    };
    int16_t count = 0, players = 0;
    bool isFree = true;
    // The AI characters
    while (const uint32_t other = Call(ctx, base, ai_find_nearby_actor, search))
    {
        if (!IsEnemy(uint32_t(Short(other + 32))))
        {
            if (Real(search + 76) < nobodySquared)
            {
                isFree = false;
                break;
            }
        }
        else if (Real(search + 76) < enemiesSquared)
        {
            // A swarm counts as all of its members
            const uint32_t group = Load32(other + 24);
            count = int16_t(count + (group == kNone ? 1 : Load16(TlsElement(ctx, tls::kSwarms, group, 52) + 20)));
        }
    }
    // The players
    if (isFree)
    {
        BeginTableSearch(playerSearch, TlsSlot(ctx, kPlayers));
        while (const uint32_t player = Call(ctx, base, data_iterator_next, playerSearch))
        {
            if (Load32(player + 40) == kNone)
                continue;  // has no body at the moment
            const uint32_t body = Data(ctx, Load32(player + 40));
            const double x = Single(Real(body + 32) - Real(place)), y = Single(Real(body + 36) - Real(place + 4));
            const double z = Single(Real(body + 40) - Real(place + 8));
            const double squared = Single(y * y + Single(x * x + Single(z * z)));
            if (!IsEnemy(Load32(body + 376)))
            {
                if (squared < nobodySquared)
                {
                    isFree = false;
                    break;
                }
            }
            else if (squared < enemiesSquared)
            {
                ++count;
                ++players;
            }
        }
    }
    if (countTo != 0)
        Store16(countTo, uint32_t(count));
    if (playersTo != 0)
        Store16(playersTo, uint32_t(players));
    return isFree ? 1 : 0;
})

// Lets an AI character choose the place from which it attacks its enemy, and send itself there.
//   In:  r3 actor; r4 the behavior's memory {+38 how often, +40 there is nothing, +42 any place is good, +43 hurry}
//   Out: r3 = 1, or 0 if it has to do something else because there is no place
// (name unconfirmed)
H3_REPLACE_INT(825334D8, actor_choose_attack_place, {
    constexpr uint32_t kQuestionSize = 5924;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 6208);
    const uint32_t sure = frame.Address(0), bufferPlace = frame.Address(4), rating = frame.Address(8);
    const uint32_t answer = frame.Address(16), question = frame.Address(160);
    const uint32_t settings = Call(ctx, base, actor_get_engage_properties, handle);
    // What it had chosen before. "Any place" (+42) holds only as long as the actor's byte +822 is set
    const bool wantedAny = Load8(state + 42) != 0;
    const uint32_t before = Load32(wantedAny ? kAnyChoice : actor + 1488);
    const bool any = wantedAny && Load8(actor + 822) != 0;
    Store8(state + 42, any ? 1 : 0);
    // What kind of place it needs
    Call(ctx, base, memory_fill, question, 0u, kQuestionSize);
    Store8(question + 1980, 1);
    Store16(question, 0);
    Store8(question + 2269, 1);
    Store16(question + 1982, 2);
    Store8(question + 92, settings != 0 && (Load32(settings) & 1) != 0 ? 1 : 0);
    Store8(question + 2268, Load8(state + 43));
    if (any)
    {
        // Has it been ordered to a certain place? Then that is the only one to choose from
        if (True(Call(ctx, base, actor_choose_ordered_place, handle)))
        {
            Store8(question + 1932, 1);
            Store8(question + 1933, 0);
            Store8(question + 1938, 1);
            Store32(question + 1934, Load32(kAnyChoice));
        }
    }
    else if (Load32(actor + 1488) != Load32(kNothing))
    {
        // It has a place already: that one may be chosen again
        Store8(question + 1932, 1);
        Store8(question + 1933, 1);
        Store32(question + 1934, Load32(actor + 1488));
    }
    // Look at all places. That needs much memory for a moment
    const uint32_t buffer = Call(ctx, base, shared_buffer_take);
    // The best place, how good it is (rating), and whether the buffer holds a way there that can be used (sure)
    Store32(bufferPlace, buffer);
    const uint32_t chosen = Call(ctx, base, actor_choose_position_or_keep, handle, question, answer, rating, buffer, sure);
    uint32_t result = 1;
    // No place is good enough: some do something else then, the others stay and note that there is nothing
    if (chosen == Load32(kNothing))
    {
        if (Load8(actor + 822) != 0)
        {
            Store8(Actor(ctx, handle) + 60, 0);
            result = 0;
        }
        else
            Store8(state + 40, 1);
    }
    else
    {
        const bool isAny = chosen == Load32(kAnyChoice);
        Store8(state + 42, isAny ? 1 : 0);
        // A new place: decide again how long it stays before it changes its place
        if (chosen != before)
            Call(ctx, base, actor_engage_delay_roll, handle, state);
        // Send it there. With "any place" there is no certain one to go to
        const uint32_t target = chosen == Load32(kAnyChoice) ? Load32(kNothing) : chosen;
        const uint32_t sent = Call(ctx, base, actor_set_firing_position, handle, target, answer, Load32(rating),
                                   Load8(sure) != 0 ? buffer : 0u, chosen != before ? 1u : 0u);
        // It is on its way: begin to count again, and note that in the actor's bits
        if (sent != Load32(kNothing))
        {
            Store16(state + 38, 0);
            Store16(actor + 1726, Load16(actor + 1726) | 4);
        }
    }
    // Give the memory back, and forget the ordered place, which was only for this one time
    Call(ctx, base, shared_buffer_release, bufferPlace);
    if (Load8(question + 1938) != 0)
        Store8(kOrderedPlaceIsUsed, 0);
    return result;
})

// Finds the ground under an object: which part of the map or which other object, where on it, and which side of the walkable ground
// that is. What was found stays valid until the next tick.
//   In:  r3 object; r6 where to put {part of the map, +2 side}; r7 where to put the place; r8 and r9 where to put the other object and
//        its part. Each of these four can be 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B1CB0, object_get_ground, {
    // In the object: +1098 a part, +1100 in which tick, +1104 the ground, +1108 {part of the map, side}, +1112, +1116 the other object,
    // +1120 its part, +1124 the place
    const uint32_t object = ctx.r3.u32, sideTo = ctx.r6.u32, placeTo = ctx.r7.u32, otherTo = ctx.r8.u32, partTo = ctx.r9.u32;
    const uint32_t data = Data(ctx, object), side = data + 1108, place = data + 1124;
    GuestFrame frame(ctx, base, 112);
    const auto ForgetGround = [&] {
        Store16(data + 1098, kNone);
        Store32(data + 1104, kNone);
        Store32(side, kNone);
        for (uint32_t i = 1112; i <= 1120; i += 4)
            Store32(data + i, kNone);
    };
    if (Load8(data + 1218) == 2)
    {
        // It flies: there is no ground, only where it is
        ForgetGround();
        Call(ctx, base, object_get_origin, object, placeTo);
    }
    else
    {
        // It isn't known what is under it
        if (Load32(data + 1104) == kNone)
        {
            // Look for it, but only once in a tick
            if (Now(ctx) > int32_t(Load32(data + 1100)))
            {
                const uint32_t found = frame.Address(16);
                Store32(data + 1100, uint32_t(Now(ctx)));
                Copy(found, place, 12);
                if (const uint32_t other = Load32(data + 1116); other != kNone)
                    if (Call(ctx, base, object_try_and_get_and_verify_type, other, kNone) == 0)
                        Store32(data + 1116, kNone);  // that object is gone
                Store32(frame.Address(4), data + 1120);
                Call(ctx, base, unit_find_usable, object, Load32(data + 1116), Load32(data + 1112), found, data + 1098, data + 1104,
                     data + 1112, data + 1116);
                Store32(side, kNone);
                if (Load32(data + 1104) != kNone)
                    Copy(place, found, 12);
            }
        }
        else if (!True(Call(ctx, base, structure_or_object_reference_valid, uint32_t(Load16(data + 1098)), Load32(data + 1104),
            Load32(data + 1112), Load32(data + 1116))))
        {
            ForgetGround();
            Store32(data + 1100, kNone);
        }
        // The side of the walkable ground, if it isn't known yet
        if (Load32(side) == kNone)
            Store32(side, Load32(data + 1104) != kNone
                              ? Call(ctx, base, pathfinding_surface_find, uint32_t(Load16(data + 1098)), Load32(data + 1104),
                                     Load32(data + 1112), Load32(data + 1116), Load32(data + 1120), place)
                              : kNone);
    }
    if (placeTo != 0)
        Copy(placeTo, place, 12);
    if (otherTo != 0)
        Store32(otherTo, Load32(data + 1116));
    if (partTo != 0)
        Store32(partTo, Load32(data + 1120));
    if (sideTo != 0)
    {
        Store16(sideTo, Load16(side));
        Store16(sideTo + 2, Load16(side + 2));
    }
    return ctx.r3.u32;
})

// Lets a particle system (such as smoke) follow the effect that it belongs to: takes over where that is now, and whom it belongs to.
//   In:  r3 the particle system {.., +18 which kind, +20 the effect, +24, +28 what it touches, +32, +64 its parts}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F7EF0, particle_system_follow_effect, {
    const uint32_t trail = ctx.r3.u32, handle = Load32(trail + 20), table = TlsSlot(ctx, tls::kEffects);
    GuestFrame frame(ctx, base, 32);
    // Does the effect still exist?
    uint32_t followed = 0;
    if (handle != kNone && int32_t(handle & 0xFFFF) < int32_t(Load32(table + 56)))
    {
        followed = Load32(table + 68) + Load32(table + 36) * (handle & 0xFFFF);
        const int32_t salt = Short(followed);  // the same index with another salt is something else
        if (salt == 0 || salt != int32_t(handle) >> 16)
            followed = 0;
    }
    if (followed == 0)
    {
        Store32(trail + 20, kNone);
        return ctx.r3.u32;
    }
    if (Load8(followed + 32) == 0xFF)
    {
        const uint32_t cinematic = TlsSlot(ctx, tls::kCinematics);  // +5 = one runs now
        if (cinematic == 0 || Load8(cinematic + 5) == 0)
            return ctx.r3.u32;
    }
    // If the effect has a contrail, that must still exist, too
    if (Load32(followed + 68) != kNone && Call(ctx, base, contrail_try_and_get, Load32(followed + 68)) == 0)
        return ctx.r3.u32;
    Store32(trail + 24, Load32(followed + 124));
    Copy(trail + 36, followed + 76, 8);
    Store16(trail + 84, uint32_t(Byte(followed + 66) | Byte(followed + 65)));
    Copy(trail + 32, followed + 32, 4);
    // The place of the part of an object that it touches
    uint32_t place = 0;
    if (Load32(trail + 28) != kNone)
        if (const uint32_t touched = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, tls::kBrokenSurfaces), Load32(trail + 28)); touched != 0)
        {
            place = kBoneSpace;
            if (const int32_t part = Short(touched + 1120); part != -1)
            {
                const uint32_t maps = Load32(Load32(kScenario) + 24);
                const uint32_t map = TagData(Load32(maps + uint32_t(Byte(touched + 1122)) * 108 + 12));
                place = Load32(map + 436) + uint32_t(part) * 120;
            }
        }
    const uint32_t look = Call(ctx, base, effect_get_part, followed, uint32_t(Load8(trail + 16)));
    // Does it look like this already? Then all its parts go on
    if (((Load32(followed + 4) & 0x1000) != 0 || (Load8(look + 2) & 8) != 0) && Load16(look + 4) == Load16(trail + 18))
    {
        for (uint32_t i = Load32(trail + 64); i != kNone;)
        {
            const uint32_t part = TlsElement(ctx, tls::kParticleLocations, i, 96);
            i = Load32(part + 16);
            Store32(part + 4, Load32(part + 4) & ~0x10u);
        }
        Store16(trail + 8, (Load16(trail + 8) & 0xFF8D) | 0x70);
    }
    return Call(ctx, base, particle_system_update_places, followed, trail, place);
})

// Goes through what is visible of the map's fixed things: prepares the light for each group of them, and decides for each thing
// whether it is still large enough to be drawn.
//   In:  r3 shapesAt
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82157248, visible_instances_prepare, {
    constexpr uint32_t kBeginsSize = 18;
    constexpr uint32_t kGroups = kRenderObjects + 0x10000 + 25612, kInstances = kRenderObjects + 0x20000 - 27632,
        kLights = kRenderObjects + 0x20000 - 9196;
    constexpr uint32_t kGroupCount = kRenderObjects + 0x10000 + 25610, kLightCount = kRenderObjects + 0x10000 + 56338;
    constexpr uint32_t kSix = 0x820397E4;
    constexpr uint32_t kIsHidden = 4;
    const uint32_t shapesAt = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    for (int32_t i = Load16(kRenderListBegins + 8 + Load32(kRenderListLevel) * kBeginsSize); i < Load16(kLightCount); ++i)
        Call(ctx, base, room_find_visible_triangles, shapesAt, kLights + uint32_t(i) * 16);
    for (int32_t i = Load16(kRenderListBegins + 4 + Load32(kRenderListLevel) * kBeginsSize); i < Load16(kGroupCount); ++i)
    {
        const uint32_t group = kGroups + uint32_t(i) * 12;  // {.., +6 its first thing, +8 how many}
        const uint32_t first = Load16(group + 6), count = Load16(group + 8);
        for (uint32_t j = first; j < first + count; ++j)
        {
            const uint32_t instance = kInstances + j * 16;  // {flags, +2 which one, +4 in which part of the map, +12}
            const uint32_t flags = Load16(instance);
            if ((flags & kIsHidden) != 0)
                continue;
            const uint32_t map = Load32(Load32(kScenario) + 24) + uint32_t(Short(instance + 4)) * 108;
            const uint32_t definition = Load32(TagData(Load32(map + 12)) + 436) + Load16(instance + 2) * 120u;
            Store32(instance + 12, 0);
            // A thing with a radius up to 6 isn't worth the work: it is left out
            if (Real(definition + 76) > Real(kSix))
                Call(ctx, base, level_model_make_visible_bits, shapesAt, instance);
            else
                Store16(instance, flags | kIsHidden);
        }
    }
    return ctx.r3.u32;
})

// Reads three numbers of a curve (a place, for example) at some time: finds the two keys around it, and mixes them.
//   In:  f1 the time by which the keys are chosen; r3 the curve {how many keys, +4 the keys: {time, +4 three numbers}, +12 a
//        function} or 0; f2 the time, 0 to 1, which goes through the curve's function; f3 how long the whole curve is; r7 where to
//        put the numbers
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82186C08, vector_curve_evaluate, {
    constexpr uint32_t kKeySize = 16;
    const uint32_t curve = ctx.r3.u32, to = ctx.r7.u32;
    const double search = ctx.f1.f64, length = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // Without a curve: three zeros
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(to + i, Real(kZero));
    if (curve == 0)
        return ctx.r3.u32;
    // The curve's function changes how the time runs, for example slow first and fast later
    ctx.f1.f64 = ctx.f2.f64;
    ctx.f2.f64 = Real(kOne);
    Call(ctx, base, function_evaluate, curve + 12);
    // Find the last key before that time, and how far it is from there to the next key (0 to 1)
    double share;
    const uint32_t key = FindKey(curve, kKeySize, search, Single(ctx.f1.f64 * length), share);
    // Mix the numbers of the two keys: from the first one, that share of the way to the second one
    for (uint32_t i = 4; i <= 12; i += 4)
    {
        const double from = Real(key + i);
        StoreFloat(to + i - 4, Single(Single(Real(key + kKeySize + i) - from) * share + from));
    }
    return ctx.r3.u32;
})
