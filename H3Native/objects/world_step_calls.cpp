// Larger functions from many places: whole steps that the game does each tick or each picture (sounds that follow an object,
// weapons that are readied, rumble and fades, the list of things that glow), and the start of new entries in its tables.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"
#include "types/speech_names.h"

#include <atomic>
#include <cmath>
#include <cstdint>

namespace speech = h3::native::speech;

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209F748, object_get_node_counts);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A8BF0, ai_iterator_next_marked);
H3_GAME_FUNCTION(820A8C90, ai_players_update);
H3_GAME_FUNCTION(820A9858, ai_update_now_and_then);
H3_GAME_FUNCTION(820A9B38, ai_zones_update);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC440, actor_clumps_step);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AD6A0, ambient_effects_update);
H3_GAME_FUNCTION(820AD7F0, ai_update_actors);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B19D8, object_get_ai_place);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B4710, actor_get_style);
H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820C4370, tick_part_of_second);
H3_GAME_FUNCTION(820C8040, damage_data_initialize);
H3_GAME_FUNCTION(820CC240, prop_reference_weight_get);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D30C8, flocks_update);
H3_GAME_FUNCTION(820D61B0, data_iterator_next_with_flags);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820E61D0, unit_state_ask_at_32);
H3_GAME_FUNCTION(820F7EF0, particle_system_follow_effect);
H3_GAME_FUNCTION(820FCA20, object_name_forget);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82103460, resources_make_room);
H3_GAME_FUNCTION(821073C8, physics_relieve_groups);
H3_GAME_FUNCTION(821084B8, object_get_scaled_timer_seconds);
H3_GAME_FUNCTION(82108530, object_type_call_at_144);
H3_GAME_FUNCTION(8210B210, biped_update_on_ground);
H3_GAME_FUNCTION(821171B0, object_get_marker_point);
H3_GAME_FUNCTION(82120020, prop_reference_release_target);
H3_GAME_FUNCTION(82120098, actor_surroundings_initialize);
H3_GAME_FUNCTION(8213EC40, voice_begin);
H3_GAME_FUNCTION(8213EFB0, sound_engine_work);
H3_GAME_FUNCTION(821465D0, rasterizer_chain_new);
H3_GAME_FUNCTION(82146870, effect_get_location_progress);
H3_GAME_FUNCTION(82147430, visible_list_next);
H3_GAME_FUNCTION(82147490, renderer_update_display);
H3_GAME_FUNCTION(82147C60, device_call_list);
H3_GAME_FUNCTION(82148158, device_write_mark);
H3_GAME_FUNCTION(82148518, screen_get_sure_area);
H3_GAME_FUNCTION(82149720, object_get_render_state);
H3_GAME_FUNCTION(82149A20, global_lighting_get_scale);
H3_GAME_FUNCTION(8214B438, particle_system_end_places);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(8215C608, cluster_point_update_when_done);
H3_GAME_FUNCTION(8215CA08, object_sample_light);
H3_GAME_FUNCTION(8215D3A0, light_find_on_line);
H3_GAME_FUNCTION(8216CD78, device_get_activity);
H3_GAME_FUNCTION(8216D1C0, renderer_draws_in_pieces);
H3_GAME_FUNCTION(82172D18, command_memory_get);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(821A1CF0, map_get_progress);
H3_GAME_FUNCTION(821BC888, physics_update_all_filters);
H3_GAME_FUNCTION(821BE450, object_versions_changed);
H3_GAME_FUNCTION(821DAD90, iterator_next_skipping_unowned);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(822286F8, shared_list_take_next);
H3_GAME_FUNCTION(8222ECD8, clusters_seen_changed);
H3_GAME_FUNCTION(8222F760, decal_system_delete);
H3_GAME_FUNCTION(822303D0, decal_system_decal_delete);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(82251170, physics_delete_all);
H3_GAME_FUNCTION(822565D0, object_make_bodies);
H3_GAME_FUNCTION(82257E80, group_make_one_body);
H3_GAME_FUNCTION(82262FC8, choices_collect);
H3_GAME_FUNCTION(822631C8, model_choose_part_looks);
H3_GAME_FUNCTION(82266410, weapon_traits_set_first_weapon);
H3_GAME_FUNCTION(822664D8, weapon_traits_set_second_weapon);
H3_GAME_FUNCTION(8228B3E8, solid_things_collect);
H3_GAME_FUNCTION(8229A3C0, solid_things_find_first_hit);
H3_GAME_FUNCTION(8229C920, objects_clear_flag_200);
H3_GAME_FUNCTION(8229CA28, objects_clear_flag_400);
H3_GAME_FUNCTION(8229CB40, teleporter_update);
H3_GAME_FUNCTION(8229E140, visible_objects_list_update);
H3_GAME_FUNCTION(8229FDF8, note_show_to_players);
H3_GAME_FUNCTION(822B6700, light_volume_part_free);
H3_GAME_FUNCTION(822B7420, beams_delete);
H3_GAME_FUNCTION(822FE928, game_area_switch);
H3_GAME_FUNCTION(8231BFF0, object_get_node_mask_second);
H3_GAME_FUNCTION(8231C050, object_compute_node_mask);
H3_GAME_FUNCTION(8231C2A0, object_choose_versions_again);
H3_GAME_FUNCTION(8231CF70, object_update_with_children);
H3_GAME_FUNCTION(8231FA68, object_move_attached_effects);
H3_GAME_FUNCTION(8231FDA0, placed_object_make);
H3_GAME_FUNCTION(82320230, object_set_display_part);
H3_GAME_FUNCTION(823208C8, object_type_slot_forget);
H3_GAME_FUNCTION(82321420, shared_list_add_8);
H3_GAME_FUNCTION(8232EC90, object_wake_surrounding);
H3_GAME_FUNCTION(8232EE88, object_collect_contacts);
H3_GAME_FUNCTION(8233BC50, object_part_start_effects);
H3_GAME_FUNCTION(82347760, unit_begin_usual_movement);
H3_GAME_FUNCTION(82355E10, unit_request_animation);
H3_GAME_FUNCTION(82361D58, unit_get_animation_end);
H3_GAME_FUNCTION(8236D598, motor_get_usual_state);
H3_GAME_FUNCTION(82387920, unit_update_limp_body);
H3_GAME_FUNCTION(82389EA0, motor_dead_is_airborne);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(823D1D68, session_send_join_refuse);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(82448150, picture_describe);
H3_GAME_FUNCTION(82448728, picture_copy_from_chip);
H3_GAME_FUNCTION(8244EC60, object_light_update);
H3_GAME_FUNCTION(824508D0, loading_picture_begin);
H3_GAME_FUNCTION(82450BC0, loading_is_recent);
H3_GAME_FUNCTION(82450F48, loading_ring_update);
H3_GAME_FUNCTION(82464798, rasterizer_chain_new2);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82489BF8, widget_read_layout);
H3_GAME_FUNCTION(8248A820, widget_update_movements);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(824EE330, film_file_entry_make);
H3_GAME_FUNCTION(824EF3F0, film_file_copy);
H3_GAME_FUNCTION(824EF650, file_belongs_to_list);
H3_GAME_FUNCTION(824F7CB0, waiting_bodies_update);
H3_GAME_FUNCTION(82502D80, actor_stand_still);
H3_GAME_FUNCTION(82511550, squad_set_task);
H3_GAME_FUNCTION(825190E0, actor_get_combatform_properties);
H3_GAME_FUNCTION(82524070, speech_start_waiting);
H3_GAME_FUNCTION(82524810, swarm_new_creature);
H3_GAME_FUNCTION(82524E58, swarm_delete);
H3_GAME_FUNCTION(8254AA10, squad_group_note);
H3_GAME_FUNCTION(8254BF90, ai_update_who_sleeps);
H3_GAME_FUNCTION(8254CA40, squad_update_state);
H3_GAME_FUNCTION(8254F518, actor_switch_berserk_weapon);
H3_GAME_FUNCTION(82553C58, actors_make_room);
H3_GAME_FUNCTION(825544A8, actor_clumps_update);
H3_GAME_FUNCTION(82557C60, clump_actor_may_attack);
H3_GAME_FUNCTION(82558338, ai_command_update_state);
H3_GAME_FUNCTION(82564E60, actor_say);
H3_GAME_FUNCTION(82569818, object_get_way_place);
H3_GAME_FUNCTION(8257F068, cinematic_light_keep);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8260C180, havok_array_reserve);
PPC_EXTERN_FUNC(sub_825A3B00);
PPC_EXTERN_FUNC(sub_825A5200);
PPC_EXTERN_FUNC(sub_825A7FF8);  // D3D_CreateDevice_inner2
PPC_EXTERN_FUNC(sub_825AA920);
PPC_EXTERN_FUNC(sub_8261AE98);
PPC_EXTERN_FUNC(sub_8263CD08);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace game = h3::native::game;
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

    // Does this console only take part in a multiplayer game, while another one decides what happens?
    bool IsNetworkClient(const PPCContext& ctx) { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; }

    // Makes a new entry in one of the two tables of effects that belong to the rasterizer. Both work the same way.
    //   slot: which table; limits: where the table of limits lies in the settings; full: a byte for each type, 0 = no room left
    //   start: prepares the new entry's parts; release: takes the entry back
    // Returns the entry's handle, or kNone
    template <typename Start, typename Release>
    uint32_t NewChain(PPCContext& ctx, uint8_t* base, uint32_t slot, uint32_t limits, uint32_t full, bool clear28, Start&& start,
                      Release&& release)
    {
        const uint32_t which = ctx.r3.u32, type = which & 0xFF, a = ctx.r4.u32, b = ctx.r5.u32, seed = ctx.r6.u32;
        ppc::FlushModeOff flushModeOff(ctx);
        const uint32_t table = TlsSlot(ctx, slot);
        // Each type may only have so many
        const uint32_t limit = Load32(Load32(Load32(kEffectLimits) + 4) + limits) + type * 16;
        if (Load32(table + 60) + 1 > Load32(limit + 12))
        {
            Store8(full + type, 0);
            return kNone;
        }
        uint32_t made = Call(ctx, base, datum_new, table);
        const uint32_t entry = TlsElement(ctx, slot, made, 52);
        // Nothing is connected to it yet
        Store32(entry + 16, a);
        Store32(entry + 4, kNone);
        Store32(entry + 12, b);
        Store32(entry + 20, 0);
        Store32(entry + 24, kNone);
        if (clear28)
            Store32(entry + 28, kNone);
        Store32(entry + 32, kNone);
        Store32(entry + 36, kNone);
        // It has random numbers of its own. The first two are used at once
        Store32(entry + 40, seed);
        StoreFloat(entry + 44, NextRandomUnit(entry + 40));
        StoreFloat(entry + 48, NextRandomUnit(entry + 40));
        const uint32_t parts = start(which, made);
        Store32(entry + 8, parts);
        if (parts == kNone)
        {
            release(made);
            made = kNone;
        }
        Store8(full + type, 1);
        return made;
    }
}

// One step of the physics: moves the physics' world (made by Havok) on by one tick, and lets go of memory that is no longer needed.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821032D8, physics_world_step, {
    if (Load32(kHavokWorld) == 0)
        return ctx.r3.u32;
    const double time = Real(TlsSlot(ctx, kGameTime) + 8);
    Call(ctx, base, sub_8261AE98, 0u);
    // While these are 1, others keep their hands off
    Store8(Load32(kPhysicsListener) + 24, 1);
    Call(ctx, base, resources_make_room);
    const uint32_t world = Load32(kHavokWorld);
    Store8(kPhysicsIsWorking, 1);
    Store8(kPhysicsWorld + 84, 1);
    ctx.f1.f64 = time;
    // The step itself: everything falls, bumps into each other and comes to rest
    Call(ctx, base, sub_8263CD08, world);
    Store8(kPhysicsWorld + 84, 0);
    // A list {+0 its memory, +4 how many are in it, +8 how many fit}. Does its memory lie in the store that will be emptied?
    const uint32_t list = Load32(Load32(kHavokWorld) + 120), store = Load32(kPhysicsStoreThird), memory = Load32(list);
    const uint32_t begin = Load32(store + 2608);
    if (memory >= begin && memory <= Load32(store + 2612) + begin)
    {
        // Give the memory back, unless it was only borrowed (the highest bit), and start with an empty list
        if (const uint32_t room = Load32(list + 8); (room & 0x80000000) == 0)
            ReleaseMemory(ctx, base, list, (room & 0x3FFFFFFF) * 20, 21);
        const uint32_t room = Load32(list + 8);
        Store32(list, 0);
        Store32(list + 4, 0);
        Store32(list + 8, (room & 0x40000000) | 0x80000000);
    }
    Store8(kPhysicsIsWorking, 0);
    // Then look after what the step has left behind
    Call(ctx, base, physics_update_all_filters);
    // Somebody asked for a stop that has not happened yet: it is done now
    if (Load8(kPhysicsMustWait) != 0 && Load8(kPhysicsWorld + 83) == 0)
    {
        Store8(kPhysicsWorld + 83, 0);
        Store8(kPhysicsMustWait, 0);
    }
    Call(ctx, base, physics_relieve_groups);
    const uint32_t result = Call(ctx, base, resources_make_room);
    Store8(Load32(kPhysicsListener) + 24, 0);
    return result;
})

// Hands the commands that were written so far to the graphics chip, and begins a new piece behind them.
//   In:  r3 the chip's state {.., +48 the last command, +56 the end of the memory, .., +14912 where the piece begins}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82147FD0, device_finish_piece, {
    constexpr uint32_t kRunPiece = 0x81000000;  // the command "do what is written there", with how many words
    const uint32_t device = ctx.r3.u32, begin = Load32(device + 14912);
    uint32_t end = Load32(device + 48) + 4, result = device;
    const uint32_t words = uint32_t(int32_t(end - begin) >> 2);
    // Bit 0x20: nothing is handed over at all just now
    if ((Load8(device + 10941) & 0x20) == 0)
    {
        if ((Load8(device + 10940) & 0x80) != 0)
        {
            // A list of commands is being recorded: note the piece in it
            const uint32_t recorded = Load32(device + 13500);
            if (recorded != 0 && Load32(recorded + 152) == 0 && words != 0)
            {
                result = Load32(device + 13520);
                if (result >= Load32(device + 13524))
                    result = Call(ctx, base, sub_825AA920, device);
                Store32(result, words | kRunPiece);
                Store32(result + 4, ChipPlace(begin));
                Store32(device + 13520, result + 8);
            }
        }
        else if (Load32(device + 13216) != 0)
        {
            // The pieces are collected and handed over together later
            if (words != 0)
            {
                const uint32_t list = device + 13352;
                uint32_t place = Load32(list + 8);
                result = list;
                if (place + 8 > Load32(list + 12))
                    place = result = Call(ctx, base, sub_825A3B00, list);
                Store32(place + 4, ChipPlace(begin));
                Store32(place, words | kRunPiece);
                Store32(device + 13360, place + 8);
            }
        }
        else
        {
            // The usual way: finish the piece and hand it over at once
            const uint32_t last = Call(ctx, base, device_write_mark, device, end);
            end = result = Call(ctx, base, device_call_list, device, last, ChipPlace(begin), uint32_t(int32_t(last - begin) >> 2), 0u,
                                device + 13352);
        }
    }
    // The next piece begins at a multiple of 32 bytes. If that is behind the end, more memory is needed
    const uint32_t next = (end + 31) & 0xFFFFFFE0;
    if (next > Load32(device + 56))
    {
        Store32(device + 48, end - 4);
        return Call(ctx, base, command_memory_get, device, 0u);
    }
    Store32(device + 14912, next);
    Store32(device + 48, next - 4);
    return result;
})

// Moves a point out of a wall that it is too close to.
//   In:  r3 the point (3 floats), is changed; r4 a direction; r5 the point where it came from; f1 how far to look back along the
//        direction; f2 how much room it needs
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82205490, point_keep_distance, {
    constexpr uint32_t kMinusOne = 0x82032938;
    const uint32_t point = ctx.r3.u32, direction = ctx.r4.u32, from = ctx.r5.u32;
    const uint32_t unused1 = ctx.r5.u32;
    const double room = ctx.f2.f64;
    // The search fills in a large list of everything that it finds
    GuestFrame frame(ctx, base, 50320);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t start = frame.Address(0), move = frame.Address(16), hit = frame.Address(32), found = frame.Address(80);
    // Look from a point further back
    const double back = Single(ctx.f1.f64 * Real(kMinusOne));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(start + i, Single(Real(direction + i) * back + Real(point + i)));
    // Is something within the room that it needs?
    ctx.f1.f64 = room;
    ctx.f2.f64 = Real(kZero);
    ctx.f3.f64 = room;
    uint32_t result = Call(ctx, base, solid_things_collect, Whole{0x0010000100000000}, start, unused1, 0u, 0u, kNone, kNone,
        found);
    if (!True(result))
        return result;
    // Go from where it came to that point, and see where it hits the first thing
    double way[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        // From there to the start
        way[i] = Single(Real(start + i * 4) - Real(from + i * 4));
        StoreFloat(move + i * 4, way[i]);
    }
    result = Call(ctx, base, solid_things_find_first_hit, found, from, move, hit);
    if (!True(result))
        return result;
    // Move the point as far as the start had to be moved to get to where it hit
    const double part = Real(hit + 16);
    double change[3];
    for (uint32_t i = 0; i < 3; ++i)
        change[i] = Single(Single(way[i] * part + Real(from + i * 4)) - Real(start + i * 4));
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(point + i * 4, Single(Real(point + i * 4) + change[i]));
    return result;
})

// Makes the physics' body of a character: the one that it walks with, or a limp one when it is dead.
//   In:  r3 the body {.., +8 the character, +14 1 if it is a limp one, .., +36 its parts}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82257CF8, biped_make_physics_body, {
    const uint32_t body = ctx.r3.u32, unit = Load32(body + 8), data = Data(ctx, unit), tag = TagData(Load32(data));
    const uint32_t model = TagData(Load32(tag + 64));
    // Does it crouch, or does it hold on to something (state 6) and has to be small for that?
    const bool crouches = (Load32(data + 372) >> 22 & 1) != 0 || (Load8(data + 1218) == 6 && (Load32(data + 1224) >> 4 & 1) != 0);
    const bool isDead = Load8(data + 1218) == 3;
    uint32_t group = 12, last = 0;
    bool decided = false;
    if (isDead && Load32(model + 60) != kNone)
    {
        const uint32_t kind = Call(ctx, base, unit_state_ask_at_32, unit);
        if (int16_t(kind) == 1 || (Load32(tag + 784) >> 11 & 1) != 0)
        {
            // A limp body (ragdoll), which has a part for each limb. The flag means "always ragdoll when dead". If that works, it is all
            const uint32_t started = Call(ctx, base, object_make_bodies, body, 0u, 0u);
            const uint32_t ready = Load32(body + 36);
            Store8(body + 14, started);
            if (ready != 0)
                return started;
            Call(ctx, base, physics_delete_all, body);
            decided = true;
        }
    }
    // The usual body, a capsule
    if (!decided)
    {
        const uint32_t now = Load32(body + 8), its = Data(ctx, now), part = its + uint32_t(Short(its + 358));
        last = Load16(part + 4) >> 2 & 1;
        group = int16_t(Call(ctx, base, unit_state_ask_at_32, now)) == 2 ? 2 : 12;
    }
    return Call(ctx, base, group_make_one_body, body, tag + 908, data + 1216, 11u, group, uint32_t(crouches), uint32_t(isDead), last);
})

// Changes the weapons' part of the rules that count for one player ("weapon traits"), and tells the others if anything was different.
//   In:  r3 player; r4 the new ones {+0 (2 bytes) grenades at the start, +2 and +3 the two weapons, +4 how much damage, +5, +6 and +7
//        three switches, such as weapons that never run out}; 0 = leave it as it is, for the weapons -3
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82267488, player_change_weapon_traits, {
    const uint32_t handle = ctx.r3.u32, wanted = ctx.r4.u32, settings = TlsElement(ctx, kPlayers, handle, 880) + 728;
    bool changed = false;
    // Takes one number over if it is from 1 to most. A wrong one is refused, but still counts as a change
    const auto TakeByte = [&](uint32_t to, uint32_t from, uint32_t most) {
        const uint32_t value = Load8(wanted + from);
        if (Load8(settings + to) == value)
            return;
        if (value <= most && value != 0)
            Store8(settings + to, value);
        changed = true;
    };
    // How much damage its weapons do
    TakeByte(4, 4, 12);
    // The two weapons to begin with: these have functions of their own
    if (Byte(settings + 2) != Byte(wanted + 2))
    {
        Call(ctx, base, weapon_traits_set_first_weapon, settings, uint32_t(Load8(wanted + 2)), 0u);
        changed = true;
    }
    if (Byte(settings + 3) != Byte(wanted + 3))
    {
        Call(ctx, base, weapon_traits_set_second_weapon, settings, uint32_t(Load8(wanted + 3)), 0u);
        changed = true;
    }
    // Whether it has grenades at the start
    if (const uint32_t value = Load16(wanted); Load16(settings) != value)
    {
        if (value <= 2 && value != 0)
            Store16(settings, value);
        changed = true;
    }
    // The three switches: 1 off, 2 on
    for (uint32_t i = 5; i <= 7; ++i)
        TakeByte(i, i, 2);
    return changed ? Call(ctx, base, player_rules_changed, uint32_t(int32_t(int16_t(handle))), 4u) : handle;
})

// Gives an object another look (which parts of its model are shown, how damaged they look).
//   In:  r3 object; r4, r5 and r6 what to look for
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231BE68, object_choose_look, {
    const uint32_t object = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t statesAt = frame.Address(0), countAt = frame.Address(4), shownAt = frame.Address(8), copyAt = frame.Address(12);
    const uint32_t before = frame.Address(16);
    const uint32_t data = Data(ctx, object), tag = TagData(Load32(data));
    // Which part shows what: one byte for each part. Remember how it was
    Call(ctx, base, object_get_node_counts, object, countAt, shownAt, copyAt, statesAt);
    const uint32_t count = Load32(countAt), shown = Load32(shownAt);
    Call(ctx, base, memory_copy, before, shown, count);
    const uint32_t model = Load32(tag + 64);
    if (model != kNone)
    {
        // Choose how each part looks
        Call(ctx, base, model_choose_part_looks, model, uint32_t(Byte(data + 186)), shown, Load32(statesAt), a, b, c);
        if (True(Call(ctx, base, object_get_node_mask_second, object, shownAt)))
        {
            // Which nodes are in use: none, then add those of the look that was chosen
            const uint32_t nodes = Load32(shownAt), modelData = TagData(Load32(tag + 64));
            const int32_t look = Byte(data + 186);
            Store32(nodes, 0);
            Store32(nodes + 4, 0);
            if (look != -1)
            {
                const uint32_t which = Load32(Load32(modelData + 104) + uint32_t(look) * 56 + 44);
                if (which != kNone)
                    Call(ctx, base, choices_collect, modelData, which, nodes);
            }
        }
    }
    else
    {
        // No model: everything as it is at first. (A state has 8 bytes, of which 3 are set.)
        uint32_t state = Load32(statesAt);
        for (int32_t i = 0; i < int32_t(count); ++i, state += 8)
        {
            Store8(shown + uint32_t(i), 0);
            Store8(state, 0xFF);
            Store8(state + 1, 0);
            Store8(state + 2, 0);
        }
    }
    // Keep a copy, and bring what depends on it up to date: the bones and the effects
    Call(ctx, base, memory_copy, Load32(copyAt), shown, count);
    Call(ctx, base, object_compute_node_mask, object);
    Call(ctx, base, object_move_attached_effects, object);
    // Tell the others what is different from before
    return Call(ctx, base, object_versions_changed, object, count, before);
})

// Finds out once how bright the light is where a system of leaves is (leaves that fall from a tree): a number each for red, green and blue.
//   In:  r3 which one {.., +4 object, .., +2340 a place, .., +2364 already done, +2368 the three numbers}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8236BB88, leaf_system_find_light, {
    constexpr uint32_t kUpVector = 0x8203AB18, kFar = 0x82032900, kScale = 0x82000BA4;
    const uint32_t leaves = TlsElement(ctx, tls::kLeafSystems, ctx.r3.u32, 2380);
    if (Load8(leaves + 2364) != 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 544);
    ppc::FlushModeOff flushModeOff(ctx);
    // Note the three numbers, either as they are or from a light's description (and then it is done for good)
    const auto SetAll = [&](double red, double green, double blue) {
        StoreFloat(leaves + 2368, red);
        StoreFloat(leaves + 2372, green);
        StoreFloat(leaves + 2376, blue);
    };
    const auto SetFrom = [&](uint32_t red, uint32_t green, uint32_t blue) {
        const double scale = Real(kScale);
        Store8(leaves + 2364, 1);
        SetAll(Single(Real(red) * scale), Single(Real(green) * scale), Single(Real(blue) * scale));
    };
    const double half = Real(kHalf);
    uint32_t result = Load32(leaves + 4);
    if (result != kNone)
    {
        // It belongs to an object, whose light is already known
        result = Call(ctx, base, object_get_render_state, result);
        if (result == kNone)
            SetAll(half, half, half);
        else
        {
            const uint32_t light = TlsElement(ctx, tls::kObjectRenderStates, result, 1228);
            SetFrom(light + 608, light + 752, light + 896);
        }
        return result;
    }
    // Otherwise look straight up or down from the place for a lit surface
    const uint32_t ray = frame.Address(0), found = frame.Address(16);
    const double far = Real(kFar);
    // 20 world units far
    StoreFloat(ray, Real(kZero));
    StoreFloat(ray + 4, Single(Real(kUpVector + 4) * far));
    StoreFloat(ray + 8, Single(Real(kUpVector + 8) * far));
    result = Call(ctx, base, light_find_on_line, leaves + 2340, ray, 1u, kNone, 1u, 0u, found);
    if (result == 0)
        SetFrom(found + 12, found + 156, found + 300);
    else
        SetAll(half, half, half);
    return result;
})

// Reads how a text in a menu is to be shown: everything that all parts of a menu have, and then its color and its font.
//   In:  r3 its description; r4 where to put it; r5 and r6 are passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E5DB8, text_widget_read_layout, {
    const uint32_t text = ctx.r3.u32, out = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32;
    const uint32_t shared = Call(ctx, base, user_interface_shared_globals_get);
    const uint32_t result = Call(ctx, base, widget_read_layout, 0u, text, out, a, b);
    // Two numbers, if they are set
    for (uint32_t i = 0; i < 8; i += 4)
    {
        if (const uint32_t value = Load32(text + 44 + i); value != 0 && value != kNone)
            Store32(out + 52 + i, value);
    }
    if (shared != 0)
    {
        // All menus share a list of colors {color, 4 numbers}. Take the one with the color that is wanted; without a color, the
        // first one, but only if there is no color yet
        const uint32_t wanted = Load32(text + 52), color = out + 60;
        const int32_t count = int32_t(Load32(shared + 100));
        uint32_t found = 0;
        if (wanted == 0)
        {
            if ((Load32(color) | Load32(color + 4) | Load32(color + 8) | Load32(color + 12)) == 0 && count > 0)
                found = Load32(shared + 104);
        }
        else
        {
            uint32_t one = Load32(shared + 104);
            for (int32_t i = 0; i < count && found == 0; ++i, one += 20)
            {
                if (Load32(one) == wanted)
                    found = one;
            }
        }
        if (found != 0)
            Copy(color, found + 4, 16);
    }
    // Which of the ten fonts
    if (const int32_t kind = Short(text + 56); kind > 0 && kind < 11)
        Store32(out + 76, uint32_t(kind));
    return shared != 0 ? 0 : result;
})

// Gives what a camera needs to know about the unit that it looks at: a player on foot, or the seat of the vehicle that the player sits in.
//   In:  r3 unit; r4 where to put it {unit, +4 which seat, +8 the camera's settings, +12 the point to look from, +24 a rider who counts,
//        too}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A0738, unit_get_camera_info, {
    const uint32_t unit = ctx.r3.u32, out = ctx.r4.u32;
    // Nothing known yet
    Store32(out, unit);
    Store16(out + 4, 0xFFFF);
    Store32(out + 8, 0);
    Store32(out + 24, kNone);
    if (unit == kNone)
        return unit;
    const uint32_t data = Data(ctx, unit);
    uint32_t result = Call(ctx, base, unit_get_eye_place, unit, out + 12);
    if (Load16(data + 582) != 0xFFFF)
    {
        // It sits in a vehicle: the seat has camera settings of its own
        const uint32_t vehicle = Load32(data + 16), which = uint32_t(Short(data + 582));
        const uint32_t seat = Load32(TagData(Load32(Data(ctx, vehicle))) + 676) + which * 228;
        Store32(out, vehicle);
        Store32(out + 8, seat + 104);
        Store16(out + 4, which);
        const uint32_t bits = Load32(seat);
        if ((bits & 0x10) != 0 && (bits & 4) != 0)
            result = Call(ctx, base, object_get_center_of_mass, Load32(out), out + 12);
    }
    else
        Store32(out + 8, TagData(Load32(data)) + 292);
    // Somebody in it who may be seen from outside?
    const uint32_t its = Data(ctx, Load32(out));
    const int32_t place = Byte(its + 602);
    if (place == -1)
        return result;
    const uint32_t rider = Load32(its + uint32_t(place + 152) * 4);
    if (rider != kNone && (Load32(TagData(Load32(Data(ctx, rider))) + 428) >> 13 & 1) != 0)
        Store32(out + 24, rider);
    return result;
})

// One step of all objects: first those that others can stand on and ride along with (such as elevators), then all others.
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(820D6028, objects_step, {
    GuestFrame frame(ctx, base, 112);
    const uint32_t movers = TlsSlot(ctx, tls::kEarlyMovers), list = movers + 9728;
    const int32_t count = int32_t(Load32(movers + 9856));
    // Note that the objects are being moved now
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 3, 1);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t object = Load32(list + uint32_t(i) * 4), entry = ObjectEntry(ctx, object);
        // Bits: 1 there, 2 awake, 4 connected, 8 about to go
        if (const uint32_t bits = Load8(entry + 2); (bits & 1) == 0 || (bits & 2) == 0 || (bits & 8) != 0)
            continue;
        // Move it, and note where its body is, so that what stands on it can follow
        Call(ctx, base, object_update_with_children, object);
        Call(ctx, base, object_collect_contacts, object, uint32_t(i));
        // That may have changed them
        if (const uint32_t bits = Load8(entry + 2); (bits & 4) != 0 && (bits & 8) == 0)
            Call(ctx, base, object_wake_surrounding, object);
    }
    // The rest: walk through the whole table, but only entries with bit 2 and without the bits 8 and 1
    const uint32_t search = frame.Address(12);
    BeginTableSearch(search, TlsSlot(ctx, game::tls::kObjects));
    uint32_t result;
    while ((result = Call(ctx, base, data_iterator_next_with_flags, search, 2u, 11u, 3u)) != 0)
    {
        const uint32_t object = Load32(search + 4);
        if ((Load32(Data(ctx, object) + 172) & 1) != 0)
            continue;
        // Others can see which one it is at the moment
        Store32(TlsSlot(ctx, tls::kObjectGlobals) + 28, uint32_t(int32_t(int16_t(object))));
        Call(ctx, base, object_update_with_children, object);
    }
    Store32(TlsSlot(ctx, tls::kObjectGlobals) + 28, kNone);
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 3, 0);
    return result;
})

// Prepares the renderer for a new picture: forgets what the last one counted, and what hasn't been used for two pictures.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821472A8, renderer_begin_picture, {
    constexpr uint32_t kFirstValue = 0x820008F8;  // 98304.0
    constexpr uint32_t kLast = 0x828C48B8, kInMainMenu = 0x828C46AD;
    // Set the counters back
    StoreFloat(kRenderHeap + 0x29040, Real(kFirstValue));
    Store32(kRenderHeap + 8, 0);
    Store32(kRenderHeap + 0x29010, 0);
    Store32(kRenderHeap + 0x2901C, 0);
    Call(ctx, base, memory_fill, kVisibleClusters, 0u, 512u);
    const uint32_t picture = Load32(kLensFlares + 21508);
    Store32(kLast, Load32(kScreenTextureIsUsed));
    Store32(kScreenTextureIsUsed, 0);
    // The cache: entries of 80 bytes {in which picture it was last used, ..}
    uint32_t i = Call(ctx, base, visible_list_next, kLensFlares, kNone);
    while (i != kNone)
    {
        if (int32_t(picture - Load32(kLensFlares + 48 + i * 80)) > 1)
        {
            // Too old. One fewer in its group, and one fewer altogether
            const uint32_t groupAt = kLensFlares + 20996 + i * 2;
            const uint32_t inGroup = kLensFlares + 20484 + uint32_t(Short(groupAt)) * 2;
            Store16(inGroup, Load16(inGroup) - 1);
            Store16(groupAt, 0xFFFF);
            Store32(kLensFlares, Load32(kLensFlares) - 1);
        }
        i = Call(ctx, base, visible_list_next, kLensFlares, i);
    }
    Store32(kLensFlares + 21508, Load32(kLensFlares + 21508) + 1);
    // Is something running, and is it the main menu (kind 3)?
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool running = game != 0 && (Load8(game) != 0 || Load8(game + 1) != 0);
    Store8(kInMainMenu, running && Load32(game + 16) == 3 ? 1 : 0);
    return Call(ctx, base, renderer_update_display);
})

// Tells the graphics chip about a change of how pictures are shown: how often, and in which size.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82147490, renderer_update_display, {
    constexpr uint32_t kWanted = 0x8272CE7B, kUsed = 0x8272CE7E;              // how often a new picture is shown
    constexpr uint32_t kOption = 0x828C446E, kInMainMenu = 0x828C46AD;
    constexpr uint32_t kMode = 0x830E9FDC, kSize = 0x830E9FD8;
    GuestFrame frame(ctx, base, 160);
    uint32_t result = ctx.r3.u32;
    bool changed = Load8(kWanted) != Load8(kUsed);
    // Asks what is right now, and passes it on
    const auto Pass = [&] {
        const uint32_t interval = Call(ctx, base, renderer_draws_in_pieces);
        result = Call(ctx, base, sub_825A5200, Load32(kDevice), interval & 0xFF);
        changed = true;
    };
    // An option was switched
    if (const uint32_t option = Load8(kOption); Load8(kDrawsWhole) != option)
    {
        Store8(kDrawsWhole, option);
        Pass();
    }
    // How often new pictures come: the main menu always takes the highest setting
    int32_t mode = Load8(kInMainMenu) != 0 ? 2 : int32_t(Load32(kMode));
    if (int32_t(Load32(kPieceLayout)) != mode)
    {
        mode = mode <= 0 ? 0 : (mode < 2 ? mode : 2);
        Store32(kPieceLayout, uint32_t(mode));
        Pass();
    }
    // Tell the chip how many of the television's pictures each of ours stays
    if (changed)
    {
        result = Call(ctx, base, renderer_draws_in_pieces);
        if (!True(result))
        {
            result = Call(ctx, base, sub_825A5200, Load32(kDevice), uint32_t(Load8(kWanted)));
            Store8(kUsed, Load8(kWanted));
        }
    }
    if (Load32(kSmoothingKind) != Load32(kSize))
    {
        // Another size: only the usual one, 1152 by 640, is left, so go back to that
        const uint32_t settings = frame.Address(0);
        Store32(kSmoothingKind, 0);
        Store32(kSize, 0);
        Call(ctx, base, picture_describe, settings);
        if (Load32(kSmoothingKind) == 0)
        {
            for (const uint32_t place : {settings, settings + 104, kScreenWidth})
            {
                Store32(place, 1152);
                Store32(place + 4, 640);
            }
        }
        result = Call(ctx, base, sub_825A7FF8, Load32(kDevice), settings);
        StoreFloat(kBrightnessSet + 4, Real(kZero));
    }
    return result;
})

// Makes one of the level's named objects (those that its maker placed and gave a name), or a new one instead of it.
//   In:  r3 which name; r4 (bool) forget the one that is there first; r5 (bool) passed on
//   Out: r3 the object, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8231C860, named_object_make, {
    const int32_t name = int16_t(ctx.r3.u32);
    const uint32_t extra = ctx.r5.u32;
    const bool forget = True(ctx.r4.u32);
    // Which object has the name now?
    const uint32_t object = name >= 0 && name < 2048 ? Load32(TlsSlot(ctx, tls::kNamedObjects) + uint32_t(name) * 4) : kNone;
    if (object != kNone)
    {
        if (!forget)
            return kNone;
        // It stays in the level, but no longer counts as the one with this name
        const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12), type = Load8(entry + 3);
        Call(ctx, base, object_name_forget, object);
        Call(ctx, base, object_type_slot_forget, kNone);
        Store16(data + 22, 0xFFFF);
        // It gets a number that no other object has
        const uint32_t state = TlsSlot(ctx, tls::kObjectGlobals);
        Store32(state + 24, Load32(state + 24) + 1);
        Store8(data + 154, type);
        Store8(data + 155, 2);
        Store16(data + 152, 0xFFFF);
        Store32(data + 148, Load32(TlsSlot(ctx, tls::kObjectGlobals) + 24));
        Store8(data + 158, 0);
    }
    // Where the level describes it: which kind of object, and which one of that kind
    const uint32_t scenario = Load32(kScenario), named = Load32(scenario + 180) + uint32_t(name) * 36;
    const int32_t which = Short(named + 34), kind = Short(named + 32);
    if (which == -1)
        return kNone;
    // For each kind: {.., +10 where its placements are in the level's data, +12 where its list of tags is, +14 how large one is}
    const uint32_t layout = Load32(kObjectTypes + uint32_t(kind) * 4);
    const uint32_t tags = scenario + uint32_t(Short(layout + 12)), placements = scenario + uint32_t(Short(layout + 10));
    const uint32_t placement = Load32(placements + 4) + uint32_t(Short(layout + 14) * which);
    // Make it as the level describes it
    const bool plain = !True(extra);
    return Call(ctx, base, placed_object_make, uint32_t(kind), uint32_t(which), placement, tags, kNone, plain ? 1u : 0u, 0u,
                plain ? 0u : extra);
})

// Goes through the consoles that wait to join our game: gives up on those that have been silent for too long, and tells the others
// from time to time that they still have to wait (message 11, "join-refuse", with a reason). See types/network_names.h.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82407250, network_join_queue_update, {
    // {.., +472 how joining works now: 1 open to join the squad, 3 lets the waiting ones into the group, +476 how many wait,
    // .., +488 one after the other}
    constexpr uint32_t kMachine = 2208;  // {its wish to join (2192 bytes), when it was last heard, +2196 when it was last answered}
    uint32_t result = ctx.r3.u32, session = 0;
    if (const uint32_t role = Load32(kJoiningState + 472); (role == 1 || role == 3) && Load8(kLifeCycle) != 0)
        session = Load32(kLifeCycle + (role == 1 ? 88 : 96));
    // The time in milliseconds; while a film is made, a fixed one
    const auto Now = [&] { return result = Load8(kClockIsHeld) != 0 ? Load32(kClockIsHeld + 4) : Call(ctx, base, system_milliseconds); };
    uint32_t machine = kJoiningState + 488;
    for (int32_t i = 0; i < int32_t(Load32(kJoiningState + 476));)
    {
        const uint32_t heard = Load32(machine + 2192);
        if (int32_t(Now() - heard) > int32_t(Load32(kNetworkSettings + 3584)))
        {
            // Silent for too long: the last one takes its place, and is looked at next
            if (session != 0)
                Call(ctx, base, session_send_join_refuse, session, machine, 23u);
            const uint32_t last = kJoiningState + 488 + (Load32(kJoiningState + 476) - 1) * kMachine;
            result = Call(ctx, base, memory_copy, machine, last, kMachine);
            Store32(kJoiningState + 476, Load32(kJoiningState + 476) - 1);
            continue;
        }
        const uint32_t asked = Load32(machine + 2196);
        if (asked == kNone || int32_t(Now() - asked) > int32_t(Load32(kNetworkSettings + 3588)))
        {
            if (session != 0)
                Call(ctx, base, session_send_join_refuse, session, machine, 27u);
            Store32(machine + 2196, Now());
        }
        machine += kMachine;
        ++i;
    }
    return result;
})

// Puts a squad (a group of AI characters that the level's maker placed) into the level.
//   In:  r3 squad
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254AAE8, squad_place, {
    const uint32_t squad = ctx.r3.u32, scenario = Load32(kScenario);
    const uint32_t entry = TlsElement(ctx, tls::kSquads, squad, 176), described = Load32(scenario + 912) + (squad & 0xFFFF) * 64;
    GuestFrame frame(ctx, base, 64);
    // The last steps are always done, also for a squad that is already there (bit 4)
    const auto Finish = [&] {
        Call(ctx, base, squad_update_state, squad);
        Call(ctx, base, ai_update_who_sleeps);
        return Call(ctx, base, actor_clumps_update);
    };
    if ((Load16(entry + 2) & 4) != 0)
        return Finish();
    // Note that it is there now
    const uint32_t numbers = frame.Address(0);
    for (uint32_t i = 0; i < 20; i += 4)
        Store32(numbers + i, 0);
    Store16(entry + 2, Load16(entry + 2) | 4);
    // Its group comes first, unless that is there already
    const uint32_t group = Load16(described + 38);
    if (group != 0xFFFF && Load8(TlsElement(ctx, tls::kSquadGroups, group, 36) + 21) == 0)
        Call(ctx, base, squad_group_note, uint32_t(int32_t(int16_t(group))), numbers);
    // Which orders does it get? Its own, if it has any
    const int32_t orders = Short(described + 44);
    if (orders >= 0 && orders < int32_t(Load32(scenario + 1820)))
    {
        const int32_t place = Short(described + 46);
        const bool known = place >= 0 && place < int32_t(Load32(Load32(scenario + 1824) + uint32_t(orders) * 20 + 8));
        Call(ctx, base, squad_set_task, squad, uint32_t(orders), known ? uint32_t(place) : kNone, 0u);
    }
    else
    {
        // Otherwise those of its group, or of the group that this one belongs to, and so on
        for (uint32_t up = Load16(described + 38); up != 0xFFFF;)
        {
            const uint32_t one = Load32(scenario + 900) + up * 40;
            const int32_t its = Short(one + 36);
            if (its >= 0 && its < int32_t(Load32(scenario + 1820)))
            {
                Call(ctx, base, squad_set_task, squad, uint32_t(its), kNone, 0u);
                break;
            }
            up = Load16(one + 32);
        }
    }
    return Finish();
})

// Should one of the flood's fighters go berserk now, and run straight at its target?
//   In:  r3 actor
//   Out: r3 = kNone: it never answers with something to do; it only changes the actor
// (name from the game's own list of behaviors: "combat form berserk control")
H3_REPLACE_INT(82569EB0, impulse_combat_form_berserk_control, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    // Behavior 5 is running already
    if (int16_t(Call(ctx, base, actor_find_behavior_depth, handle, 5u)) != -1)
        return kNone;
    // Goes berserk: takes the weapon for that, too
    const auto GoBerserk = [&] {
        Call(ctx, base, actor_switch_berserk_weapon, handle, 1u, 0u);
        return kNone;
    };
    const uint32_t prop = Load32(actor + 1196);
    // {how close the target must be, how likely it happens in one second anyway}
    const uint32_t settings = prop != kNone ? Call(ctx, base, actor_get_combatform_properties, handle) : 0;
    if (settings != 0)
    {
        const uint32_t seen = TlsElement(ctx, kProps, prop, 60);
        // The target is known well, close, and nobody has claimed it
        if ((Byte(seen + 30) >> 4) >= 2 && Real(seen + 52) < Real(settings) &&
            Load32(Call(ctx, base, prop_reference_position, seen) + 68) == kNone)
            return GoBerserk();
        if (Load8(actor + 60) != 0)
        {
            // How likely for one tick, from how likely in one second. Then try
            ctx.f1.f64 = Real(settings + 4);
            Call(ctx, base, tick_part_of_second);
            const double likely = ctx.f1.f64;
            if (NextRandomUnit(TlsSlot(ctx, kRandomSeed)) < likely)
            {
                const uint32_t squad = Load32(actor + 108);
                if (squad == kNone || True(Call(ctx, base, clump_actor_may_attack, squad, handle, Load32(actor + 1196))))
                    return GoBerserk();
            }
        }
    }
    // Remember that this was looked at, for characters of the first two kinds
    const uint32_t character = Call(ctx, base, actor_get_style, handle);
    if (character == 0 || Short(character + 34) < 2)
        Store8(actor + 1624, 1);
    return kNone;
})

// While a player joins a game on another console: shows the loading screen, with how far the map of that game is copied to the
// hard disk. Takes it away again when nobody joins any more.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220D630, loading_screen_update_for_join, {
    constexpr uint32_t kPart = 0x8203AA78;  // 0.001
    ppc::FlushModeOff flushModeOff(ctx);
    // Only the thread that draws the loading screen may change it
    const auto Ours = [&] {
        const uint32_t thread = TlsSlot(ctx, tls::kThreadIndex);
        return Load32(kDeviceThread) == thread && Load32(kLoadingPicture + 8) == thread;
    };
    if (Load8(kPendingJoin + 16) != 0)
    {
        // Somebody joins: look up the map of that session in the game's list of levels. Without that there is nothing to show
        GuestFrame frame(ctx, base, 896);
        const uint32_t map = frame.Address(0), campaign = frame.Address(8), level = frame.Address(16), path = level + 328;
        Call(ctx, base, network_session_get_map_ids, campaign, map);
        uint32_t result = Call(ctx, base, level_table_find, Load32(kCampaignLevels), Load32(map), level);
        if (!True(result))
            return result;
        // Open the loading screen, if it isn't there yet
        if (Load8(kLoadingPicture) == 0)
            Call(ctx, base, loading_picture_begin);
        // How much of the map is copied? The original works with whole numbers here, so it moves in steps
        result = Call(ctx, base, map_get_progress, 0u, path, 1u);
        const uint32_t amount = uint32_t(TruncateToInt32(ctx.f1.f64)) >> 2;
        Store32(map, uint32_t(TruncateToInt32(ctx.f1.f64)));
        if (!Ours())
            return result;
        ctx.f1.f64 = Single(ToReal(amount * 1000) * Real(kPart));
        return Call(ctx, base, loading_ring_update);
    }
    // Nobody joins, but loading began only a moment ago: the screen stays, and shows 0
    const uint32_t result = Call(ctx, base, loading_is_recent);
    if (True(result))
    {
        if (!Ours())
            return result;
        ctx.f1.f64 = Real(kZero);
        return Call(ctx, base, loading_ring_update);
    }
    // Nobody waits any more: take the loading screen away
    if (Load8(kLoadingPicture) != 0)
    {
        Store8(kLoadingPicture, 0);
        Store32(kLoadingPicture + 8, kNone);
    }
    return result;
})

// Makes a new part of a beam (a laser, lightning): a chain of points that is drawn as one band.
//   In:  r3 type; r4 and r5 are kept in it; r6 where its random numbers begin
//   Out: r3 the part, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822B7290, beam_part_new, {
    return NewChain(
        ctx, base, 536, 152, 0x8319A45C, false,
        [&](uint32_t which, uint32_t made) { return Call(ctx, base, rasterizer_chain_new2, which, made); },
        [&](uint32_t made) { Call(ctx, base, beams_delete, made); });
})

// Makes a new part of a light volume (such as the cone of light of a lamp in fog): a chain of points that is drawn as one band.
//   In:  r3 type; r4 and r5 are kept in it; r6 where its random numbers begin
//   Out: r3 the part, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82146438, light_volume_part_new, {
    return NewChain(
        ctx, base, 532, 392, 0x8319A450, true,
        [&](uint32_t which, uint32_t made) { return Call(ctx, base, rasterizer_chain_new, which, made); },
        [&](uint32_t made) { Call(ctx, base, light_volume_part_free, made); });
})

// Takes away an object's shield: it is empty, stays empty for now, and its parts break.
//   In:  r3 object; r4 who did it; r5 the damage {.., +48 bits about it, .., +56 (byte) without a sound}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823367C0, object_break_shield, {
    constexpr uint32_t kEffectSettings = 0x82029720;
    const uint32_t object = ctx.r3.u32, who = ctx.r4.u32, damage = ctx.r5.u32, data = Data(ctx, object);
    if ((Load32(data + 276) >> 3 & 1) != 0)
        return object;  // is already broken
    GuestFrame frame(ctx, base, 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t settings = Call(ctx, base, object_get_damage_info, object);
    const double zero = Real(kZero);
    StoreFloat(data + 252, zero);
    StoreFloat(data + 256, zero);
    Store32(data + 276, Load32(data + 276) | 8);
    Store32(damage + 48, Load32(damage + 48) | 8);
    if (settings != 0)
    {
        // Show the shield breaking, if there was one
        if (Real(data + 244) > zero && Load8(damage + 56) == 0)
        {
            const uint32_t effect = frame.Address(16);
            Store32(effect, Load32(settings + 176));
            Store32(frame.Address(4), 1);
            ctx.f1.f64 = zero;
            ctx.f2.f64 = zero;
            Call(ctx, base, effect_start_at_object, Load32(effect), kEffectSettings, 0u, object);
        }
        if ((Load32(settings) & 0x200) != 0)
            Store32(data + 276, Load32(data + 276) | 16);
        // The parts that break together with the shield
        if (!IsNetworkClient(ctx))
            for (int32_t i = 0; i < int32_t(Load32(settings + 196)); ++i)
                if ((Load32(Load32(settings + 200) + uint32_t(i) * 68 + 4) & 0x200) != 0)
                    Call(ctx, base, object_part_start_effects, settings, object, who, 0u, uint32_t(i), damage);
    }
    // Tell the others
    return Call(ctx, base, object_choose_versions_again, object, kNone, 2u, kNone, 0u);
})

// Lets an AI character follow something closely: it may only do so with a few things at a time, and gives up the least
// important one if there are too many.
//   In:  r3 actor; r4 what it knows about the thing (prop)
//   Out: r3 the new entry for it, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82552E50, actor_begin_tracking, {
    const uint32_t actor = ctx.r3.u32, prop = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // How important a thing is
    const auto Importance = [&](uint32_t which) {
        Call(ctx, base, prop_reference_weight_get, which);
        return ctx.f1.f64;
    };
    const double important = Importance(prop);
    double least = important;
    uint32_t leastProp = kNone, next;
    int16_t count = 0;
    // Look at those that it follows already
    for (uint32_t i = Load32(Actor(ctx, actor) + 100); i != kNone; i = next)
    {
        const uint32_t one = TlsElement(ctx, kProps, i, 60);
        next = Load32(one + 36);
        if (Load32(one + 20) == kNone)
            continue;
        if (const double value = Importance(i); value < least)
        {
            least = value;
            leastProp = i;
        }
        ++count;
    }
    if (count >= 4)
    {
        // No room. Only if one of them is less important than the new one, that one goes
        if (leastProp == kNone)
            return kNone;
        Call(ctx, base, prop_reference_release_target, actor, leastProp);
    }
    uint32_t made = Call(ctx, base, datum_new, TlsSlot(ctx, kTrackings));
    if (made == kNone)
    {
        // The table for all characters is full: maybe another one has something less important
        ctx.f1.f64 = important;
        if (True(Call(ctx, base, actors_make_room, actor)))
            made = Call(ctx, base, datum_new, TlsSlot(ctx, kTrackings));
    }
    if (made == kNone)
        return made;
    // Connect both, and begin with the usual values
    const uint32_t tracking = TlsElement(ctx, kTrackings, made, 256);
    Store32(TlsElement(ctx, kProps, prop, 60) + 20, made);
    Call(ctx, base, actor_surroundings_initialize, tracking + 4);
    Call(ctx, base, damage_data_initialize, tracking + 116);
    return made;
})

// One step of all AI characters.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A8A60, ai_step, {
    const uint32_t ai = TlsSlot(ctx, tls::kAiGlobals);
    if (Load8(ai + 1) == 0 || IsNetworkClient(ctx))
        // Another console decides what the AI does; here only the last part is needed
        return IsNetworkClient(ctx) ? Call(ctx, base, flocks_update) : ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load8(ai) != 0)
    {
        // Everything in its fixed order: what they see, their squads, what they decide, what they do
        Call(ctx, base, ai_players_update);
        Call(ctx, base, waiting_bodies_update);
        Call(ctx, base, ai_update_now_and_then);
        Call(ctx, base, ai_zones_update);
        Call(ctx, base, actor_clumps_step);
        const uint32_t search = frame.Address(4);
        BeginTableSearch(search, TlsSlot(ctx, tls::kJointStates));
        while (Call(ctx, base, data_iterator_next, search) != 0)
            Call(ctx, base, ai_command_update_state, Load32(search + 4));
        Call(ctx, base, ambient_effects_update);
        Call(ctx, base, ai_update_actors);
        Call(ctx, base, speech_start_waiting);
        const uint32_t result = Call(ctx, base, flocks_update);
        Store8(TlsSlot(ctx, tls::kAiGlobals) + 2, 1);
        return result;
    }
    if (Load8(ai + 2) == 0)
        return ctx.r3.u32;
    // It was switched off just now: every character stops what it does
    const uint32_t search = frame.Address(0);
    BeginTableSearch(search + 4, TlsSlot(ctx, kActors));
    Store8(search + 16, 1);
    uint32_t result;
    while ((result = Call(ctx, base, ai_iterator_next_marked, search)) != 0)
        Call(ctx, base, actor_stand_still, Load32(search + 20));
    Store8(TlsSlot(ctx, tls::kAiGlobals) + 2, 0);
    return result;
})

// Finds the place where a character stands, for the AI: on which piece of the ground, and the point itself.
//   In:  r3 actor, or kNone; r4 its object; r5 where to put it {.., +68 the object that counts instead, +72 the piece, +76 the
//        point, .., +110 (byte) it is a small creature}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B3248, unit_find_ground, {
    const uint32_t actor = ctx.r3.u32, object = ctx.r4.u32, out = ctx.r5.u32;
    if (actor != kNone && True(Call(ctx, base, record_object_is_creature, Actor(ctx, actor))))
    {
        const uint32_t result = Call(ctx, base, object_get_way_place, object, out + 72, out + 76);
        Store8(out + 110, 1);
        return result;
    }
    // Which actor moves the object? Characters (types 0, 1 and 12) know it themselves; for a creature (11) that is part of a
    // swarm it is written somewhere else
    const uint32_t data = Data(ctx, object);
    const int32_t type = Byte(data + 154);
    uint32_t mover = kNone;
    if ((ShiftBit(uint32_t(type)) & 0x1003) != 0)
        mover = Load32(data + 364);
    else if (type == 11 && Load32(data + 368) == 0)
    {
        if (const uint32_t part = data + uint32_t(Short(data + 374)); part != 0)
            mover = Load32(part + 4);
    }
    if (mover != kNone)
    {
        const uint32_t its = Actor(ctx, mover);
        if (its != 0 && !True(Call(ctx, base, record_object_is_creature, its)) && Load32(its + 24) == kNone)
        {
            // The actor looks for its ground anyway: use what it found
            const uint32_t result = Call(ctx, base, actor_update_own_location, mover);
            Store16(out + 72, Load16(its + 936));
            Store16(out + 74, Load16(its + 938));
            Copy(out + 76, its + 920, 16);
            return result;
        }
    }
    // Nobody has looked yet: look now
    const uint32_t instead = Load32(out + 68);
    return Call(ctx, base, object_get_ai_place, instead != kNone ? instead : object, out + 72, out + 76);
})

// Works out where an object's origin is while it is animated: the animation may move the whole object.
//   In:  r3 the animation {.., +4 bits, +8 object, +12 (byte) which node, +13 (byte) which one belongs to it, .., +36 how many
//        nodes}; r4 where to put the matrix (52 bytes); r5 the matrix before
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82108328, animation_get_origin, {
    const uint32_t animation = ctx.r3.u32, out = ctx.r4.u32, from = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    ppc::FlushModeOff flushModeOff(ctx);
    // The whole object moves, not just one of its bones
    if ((Load32(animation + 4) >> 6 & 1) != 0)
    {
        uint32_t result = Call(ctx, base, memory_copy, out, from, 52u);
        const uint32_t object = Load32(animation + 8);
        // Type 0: a character. One that is just getting into a vehicle only gets a little higher
        if ((ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & 1) != 0)
        {
            const uint32_t height = frame.Address(0);
            result = Call(ctx, base, object_get_scaled_timer_seconds, object, height);
            if (True(result))
            {
                StoreFloat(out + 48, Single(Real(height) + Real(out + 48)));
                return result;
            }
        }
        return Call(ctx, base, object_type_call_at_144, object, out);
    }
    const int32_t node = Byte(animation + 12);
    const bool known = node >= 0 && node < int32_t(Load32(animation + 36));
    const uint32_t result = Call(ctx, base, memory_copy, out, from, 52u);
    const int32_t other = Byte(animation + 13);
    if (!known || other == -1)
        return result;
    // The model says how that node lies in it; go back by that
    const uint32_t model = TagData(Load32(TagData(Load32(Data(ctx, Load32(animation + 8)))) + 64));
    const uint32_t nodes = Load32(TagData(Load32(model + 12)) + 52);
    return Call(ctx, base, matrix4x3_multiply, out, nodes + uint32_t(other) * 96 + 40, out);
})

// Where on the screen one player's part of the picture lies, when up to four share it.
//   In:  r3 which player, from 1; r4 how many; r5 where to put it {up, left, down, right: 2 bytes each}; r6 where to put the part
//        of it that every television shows
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82148608, screen_get_player_part, {
    const uint32_t player = ctx.r3.u32, count = ctx.r4.u32, out = ctx.r5.u32, sure = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t area = frame.Address(0), width = Load32(kScreenWidth), height = Load32(kScreenWidth + 4);
    Call(ctx, base, screen_get_sure_area, area);
    const uint32_t settings = Call(ctx, base, video_mode_get);
    // On a wide screen, two players are next to each other instead of one above the other: cases of their own
    const uint32_t which = count + (Load32(settings + 12) != 0 ? 4 : 0);
    const uint32_t part = kSplitScreenParts + (which * 4 + player - 4) * 20;
    const double across = double(int16_t(width)), down = double(int16_t(height));
    const auto Pixels = [&](uint32_t at, double size) { return uint32_t(TruncateToInt32(Single(Real(at) * size))); };
    // From parts of the picture to points on the screen
    Store16(out + 2, Pixels(part, across));
    Store16(out + 6, Pixels(part + 8, across));
    Store16(out, Pixels(part + 4, down));
    Store16(out + 4, Pixels(part + 12, down));
    for (uint32_t i = 0; i < 8; i += 2)
        Store16(sure + i, Load16(out + i));
    // The sure part doesn't go beyond the sure area of the whole screen
    if (Short(out + 2) < Short(area + 2))
        Store16(sure + 2, Load16(area + 2));
    if (Short(out + 6) > Short(area + 6))
        Store16(sure + 6, Load16(area + 6));
    if (Short(out) < Short(area))
        Store16(sure, Load16(area));
    if (Short(out + 4) > Short(area + 4))
        Store16(sure + 4, Load16(area + 4));
    return settings;
})

// Finds how an object is lit. Something that is held or worn has the light of whoever carries it.
//   In:  r3 object; f1 how much time has passed
//   Out: r3 its light
// (name unconfirmed)
H3_REPLACE_INT(82149590, object_get_light, {
    constexpr uint32_t kSpareLight = 0x831DB0E8, kFullLight = 0x82022DBC;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    const double time = ctx.f1.f64;
    // Who carries it in the end?
    uint32_t carrier = kNone;
    for (uint32_t i = object; i != kNone; i = Load32(Data(ctx, i) + 16))
        carrier = i;
    uint32_t light = 0;
    if (const uint32_t entry = Call(ctx, base, object_get_render_state, carrier); entry != kNone)
    {
        const uint32_t its = TlsElement(ctx, tls::kObjectRenderStates, entry, 1228);
        if (carrier == object)
        {
            ctx.f1.f64 = time;
            Call(ctx, base, object_light_update, entry, object);
            light = its + 584;
        }
        else if (const uint32_t own = Call(ctx, base, object_get_render_state, object); own != kNone)
        {
            // Copy both what it is now and what it changes to
            const uint32_t ours = TlsElement(ctx, tls::kObjectRenderStates, own, 1228);
            light = ours + 584;
            Call(ctx, base, memory_copy, light, its + 584, 536u);
            Call(ctx, base, memory_copy, ours + 32, its + 32, 536u);
        }
    }
    if (light == 0)
    {
        // There is no entry for it: work it out just for this once
        light = kSpareLight;
        Call(ctx, base, object_sample_light, carrier, 1u, light + 12, 0u);
        ctx.f1.f64 = Real(kFullLight);
        Call(ctx, base, cluster_point_update_when_done, light + 516, data + 32);
    }
    // A cut scene may change it
    if ((Load8(data + 4) & 1) != 0)
        Call(ctx, base, cinematic_light_keep, object, light);
    else
        Store32(light + 532, kNone);
    Call(ctx, base, global_lighting_get_scale, uint32_t(Load8(ObjectEntry(ctx, object) + 3)), light + 24, light + 168, light + 312,
        light + 512);
    return light;
})

// Notes the colors that an object is painted with, for the renderer.
//   In:  r3 object; r4 (bool) always, not only if its kind can change its colors
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8215BEB0, object_note_colors, {
    constexpr uint32_t kScale = 0x82000A2C;
    const uint32_t object = ctx.r3.u32, always = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    if (TlsSlot(ctx, tls::kDrawState) == 0)
    {
        // This thread may not do it: leave a request {object, 2 = this, always} for the one that may
        const uint32_t request = frame.Address(8);
        Store32(request, object);
        Store16(request + 6, True(always) ? 1 : 0);
        Store16(request + 4, 2);
        return Call(ctx, base, shared_list_add_8, TlsSlot(ctx, tls::kObjectMessages), request);
    }
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (data == 0)
        return 0;
    // Where the renderer keeps what it knows about this object
    const uint32_t light = Load32(TlsSlot(ctx, tls::kObjectRenderData) + (object & 0xFFFF) * 4);
    if (light == kNone || (!True(always) && (Load32(TagData(Load32(data)) + 28) & 1) == 0))
        return data;
    const uint32_t entry = TlsElement(ctx, tls::kObjectRenderStates, light, 1228), colors = entry + 1120, color = frame.Address(16);
    ppc::FlushModeOff flushModeOff(ctx);
    Store8(entry + 1136, 0);
    const double scale = Real(kScale);
    uint32_t result = data;
    for (uint32_t i = 0; i < 4; ++i)
    {
        result = Call(ctx, base, object_get_marker_point, object, i + 1, color);
        if (!True(result))
            continue;
        // Three numbers from 0 to 1 become one byte each, with the highest byte full
        const auto Part = [&](uint32_t at) { return uint32_t(TruncateToInt32(Single(Real(color + at) * scale))); };
        const uint32_t red = Part(0), green = Part(4), blue = Part(8);
        Store32(colors + i * 4, ((red << 8 | 0x00FF0000) | green) << 8 | blue);
        Store8(entry + 1136, Load8(entry + 1136) + 1);
    }
    return result;
})

// Clears the pictures that are drawn into before the next one begins: all of them, or a part.
//   In:  r3 which part {left, up, ..: 2 bytes each}, or 0 for everything
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82184010, renderer_begin_targets, {
    const uint32_t part = ctx.r3.u32;
    const auto Begin = [&](uint32_t target, uint32_t second) {
        const uint32_t state = Call(ctx, base, device_get_activity, Load32(kDevice));
        Store8(kTargetsAreSplit, 0);
        // Copy the last picture out of the chip, or empty the target
        if ((state & 1) != 0)
            Call(ctx, base, picture_copy_from_chip, target, second, 0u, 0u);
        else
        {
            const uint32_t left = part != 0 ? uint32_t(Short(part)) : 0, up = part != 0 ? uint32_t(Short(part + 2)) : 0;
            Call(ctx, base, surface_copy_to_memory, target, second, part, up, left);
        }
    };
    // The two targets that say what the surfaces are like
    Begin(13, 0);
    if (Load8(kRenderSettings) != 0)
        Begin(14, 1);
    ctx.f1.f64 = Real(kZero);
    ctx.f2.f64 = Real(kOne);
    Call(ctx, base, render_set_view_part, kDrawnArea + 8);
    return Call(ctx, base, device_set_rectangle, kDrawnArea);
})

// Prepares a new shape for the physics from a list of bytes.
//   In:  r3 the shape; r4 kept in it; r5 the bytes; r6 how many; r7, r8 and r9 (bool) three switches
//   Out: r3 the shape
// (name unconfirmed)
H3_REPLACE_INT(82259970, shape_from_bytes_new, {
    const uint32_t shape = ctx.r3.u32, bytes = ctx.r5.u32, list = shape + 12;  // {its memory, how many, how many fit}
    const int32_t count = int32_t(ctx.r6.u32);
    const bool switches[3] = {True(ctx.r7.u32), True(ctx.r8.u32), True(ctx.r9.u32)};
    Store32(shape + 8, 0x80000000);
    Store32(shape, 0);
    Store32(shape + 4, 0);
    // The list begins with room for four inside the shape itself; the highest bit says that this memory isn't its own
    Store32(list + 4, 0);
    Store32(list + 8, 0x80000004);
    Store32(list, list + 12);
    Store32(shape + 64, ctx.r4.u32);
    Store8(shape + 68, 0);
    for (const uint32_t place : {40u, 52u, 28u})
        Copy(shape + place, kZeroVector, 12);
    // Not enough room? Then get memory: at least twice as much as now
    if (const int32_t room = int32_t(Load32(list + 8) & 0x3FFFFFFF); room < count)
        Call(ctx, base, havok_array_reserve, list, uint32_t(count < room * 2 ? room * 2 : count), 1u);
    Store32(list + 4, uint32_t(count));
    // The switches are the lowest three bits
    for (uint32_t i = 0; i < 3; ++i)
        Store8(shape + 68, switches[i] ? Load8(shape + 68) | (1u << i) : Load8(shape + 68) & ~(1u << i));
    for (int32_t i = 0; i < count; ++i)
        Store8(Load32(list) + uint32_t(i), Load8(bytes + uint32_t(i)));
    return shape;
})

// One step of the places in a multiplayer map that send whoever steps into them somewhere else (most likely teleporters): finds them,
// sends what is inside, and notes which players have come out of one but still stand in it, so that they aren't sent straight back.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8229C4C8, teleporters_step, {
    constexpr uint32_t kTeleporters = 0x13DD4, kTeleporterSize = 112, kCount = 3584;
    constexpr uint32_t kIsInside = 0x100, kWasSent = 0x200;
    GuestFrame frame(ctx, base, 80);
    const uint32_t current = frame.Address(0), search = frame.Address(4);
    // Find all of them that exist now
    Call(ctx, base, visible_objects_list_update, TlsSlot(ctx, tls::kGameEngineGlobals) + kTeleporters);
    const uint32_t teleporters = TlsSlot(ctx, tls::kGameEngineGlobals) + kTeleporters;
    if (!IsNetworkClient(ctx))
        for (uint32_t teleporter = teleporters; teleporter != teleporters + Load32(teleporters + kCount) * kTeleporterSize;
            teleporter += kTeleporterSize)
            // Goes on with what each of them is doing
            Call(ctx, base, game_area_switch, teleporter, 1u);
    // Nobody was found inside one yet in this tick
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, iterator_next_skipping_unowned, current)))
        Store32(Load32(current) + 4, Load32(Load32(current) + 4) & ~kIsInside);
    Call(ctx, base, objects_clear_flag_200);
    const auto End = [&] {
        const uint32_t now = TlsSlot(ctx, tls::kGameEngineGlobals) + kTeleporters;
        return now + Load32(now + kCount) * kTeleporterSize;
    };
    for (uint32_t teleporter = TlsSlot(ctx, tls::kGameEngineGlobals) + kTeleporters; teleporter != End(); teleporter += kTeleporterSize)
        // Send what is inside
        Call(ctx, base, teleporter_update, teleporter);
    // Whoever is no longer inside may be sent again
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, iterator_next_skipping_unowned, current)))
        if (const uint32_t player = Load32(current); (Load32(player + 4) & kIsInside) == 0)
            Store32(player + 4, Load32(player + 4) & ~kWasSent);
    // The same for objects that were sent
    return Call(ctx, base, objects_clear_flag_400);
})

// Tells the players what has happened in a multiplayer game (somebody was killed, a flag was taken: a message and a voice). Up to 64 such
// events wait for a moment first; those that have waited for long enough are told now, the oldest first.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822A0068, game_events_tell_due, {
    // An event: {since when, +4 bits: 1 in use, 2 told, 4 waits longer, .., +8 what happened, .., +16 which one it is}
    constexpr uint32_t kEvents = 0x14BE8, kEventSize = 48, kUsualWait = 0x8202B10C, kLongWait = 0x820242D8, kIsOlder = 0x8229FFD8;
    GuestFrame frame(ctx, base, 3168);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t due = frame.Address(16), time = TlsSlot(ctx, kGameTime), now = Load32(time + 12);
    const double perSecond = double(Short(time + 4));
    const uint32_t usualTime = uint32_t(int64_t(Single(perSecond * Real(kUsualWait))));
    const uint32_t longTime = uint32_t(int64_t(Single(perSecond * Real(kLongWait))));
    for (uint32_t i = 0; i < 64; ++i)
        Store8(due + i * kEventSize + 4, 0);
    // Copy those that have waited for long enough: 0.15 seconds, or 2
    uint32_t count = 0, event = TlsSlot(ctx, tls::kGameEngineGlobals) + kEvents;
    for (uint32_t i = 0; i < 64; ++i, event += kEventSize)
    {
        const uint32_t bits = Load8(event + 4);
        if ((bits & 3) != 1 || now - Load32(event) < ((bits & 4) != 0 ? longTime : usualTime))
            continue;
        Call(ctx, base, memory_copy, due + count * kEventSize, event, kEventSize);
        ++count;
    }
    // Sort the copies, then tell the events themselves in that order
    uint32_t result = Call(ctx, base, crt_sort, due, count, kEventSize, kIsOlder);
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t one = TlsSlot(ctx, tls::kGameEngineGlobals) + Load32(due + i * kEventSize + 16) * kEventSize + kEvents;
        result = Call(ctx, base, note_show_to_players, one + 8);
        Store8(one + 4, (Load8(one + 4) | 2) & ~1u);
    }
    return result;
})

// Starts one of the animations of a part of the menus, and of everything inside it.
//   In:  r3 the part {.., +8 what kind, .., +28 what is inside it, .., +84 to +96 when each of four groups started, +104 which
//        ones play, one bit each}; r4 which animation; r5 when, or kNone for now; r6 (bool) also inside
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8248B098, widget_start_animation, {
    constexpr uint32_t kText = 8;
    const uint32_t widget = ctx.r3.u32, which = ctx.r4.u32, when = ctx.r5.u32, inside = ctx.r6.u32;
    uint32_t start = when;
    if (when == kNone)
    {
        start = Load32(kMenuTime);
        std::atomic_thread_fence(std::memory_order_acquire);
    }
    uint64_t playing = Load64(widget + 104);
    const uint64_t bit = (which & 0x7F) > 63 ? 0 : uint64_t(1) << (which & 0x7F);
    // The animations come in four groups; of each group only one can play
    constexpr uint64_t kGroups[4] = {0xF00003FC0, 0xCFC0C000, 0x30000, 0x300000};
    // End the one that plays in the same group, and note when the new one begins
    for (uint32_t i = 0; i < 4; ++i)
    {
        if ((kGroups[i] & bit) == 0)
            continue;
        playing &= ~kGroups[i];
        // In the first group, a part follows the text inside it
        uint32_t since = start;
        if (i == 0 && Load32(widget + 8) != kText && Call(ctx, base, widget_find_own_screen, widget) != 0)
            since = Load32(Call(ctx, base, widget_find_own_screen, widget) + 84);
        Store32(widget + 84 + i * 4, since);
    }
    Store64(widget + 104, playing | bit);
    // The same for everything inside
    if (True(inside))
    {
        for (uint32_t one = Call(ctx, base, triple_value_get, widget + 28); one != 0; one = Call(ctx, base, triple_value_get, one + 40))
            if (Load32(one + 8) != kText)
                Call(ctx, base, widget_start_animation, one, which, when, inside);
    }
    return Call(ctx, base, widget_update_movements, widget, Load32(widget + 192));
})

// Takes the files that a search in the background has found so far into the list of a menu, and sorts it.
//   In:  r3 the list {.., +272 up to 151 entries of 696 bytes, .., +105368 how many, .., +105380 (byte) finished, +105384 the
//        search}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824EF260, file_list_take_found, {
    constexpr uint32_t kCount = 105368, kFinished = 105380, kSearch = 105384, kEntry = 696, kComesFirst = 0x824EF768;
    const uint32_t list = ctx.r3.u32, search = list + kSearch;
    if (Load8(list + kFinished) != 0)
        return list;
    GuestFrame frame(ctx, base, 1328);
    const uint32_t found = frame.Address(16), file = frame.Address(296), described = frame.Address(560);
    // Another thread searches; read each number only after the one before
    const auto Read = [&](uint32_t at) {
        const uint32_t value = Load32(at);
        std::atomic_thread_fence(std::memory_order_acquire);
        return value;
    };
    const auto IsMore = [&] {
        const int32_t written = int32_t(Read(search + 13944));
        return written > int32_t(Read(search + 13948));
    };
    while (IsMore() && True(Call(ctx, base, shared_list_take_next, search, found)))
    {
        // Only files (kind 1) that can be read, and only as many as fit
        if (Load32(found + 272) != 1 || !True(Call(ctx, base, file_belongs_to_list, list, file)))
            continue;
        const uint32_t count = Load32(list + kCount);
        if (int32_t(count) >= 151)
            continue;
        const uint32_t b = Load32(list + 105376), a = Load32(list + 105372);
        Store8(frame.Address(7), 0);
        Store32(list + kCount, count + 1);
        // Make an entry of 696 bytes from what is known about the file, and put it at the end of the list
        const uint32_t one = Call(ctx, base, film_file_entry_make, described, file, a, 2u, b, found, 0u, 0u);
        Call(ctx, base, film_file_copy, list + 272 + count * kEntry, one);
    }
    const uint32_t result = Call(ctx, base, crt_sort, list + 272, Load32(list + kCount), kEntry, kComesFirst);
    // Is the search over (0 or 3), and has everything been taken?
    const bool searching = Read(search + 4) != 0 && Read(search + 4) != 3;
    if (!searching && !IsMore())
        Store8(list + kFinished, 1);
    return result;
})

// Something dangerous is near an AI character (a grenade, a vehicle that drives at it): decides whether it dives out of the way, and lets
// it shout.
//   In:  r3 actor; r4 the dangerous object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82514898, actor_consider_diving, {
    const uint32_t handle = ctx.r3.u32, object = ctx.r4.u32, actor = Actor(ctx, handle);
    uint32_t result = handle;
    const auto Say = [&](uint32_t what) { return Call(ctx, base, actor_say, handle, what, object); };
    Store8(actor + 1225, 0);
    // It is busy with a danger already
    if (Load8(actor + 1227) != 0)
    {
        Store8(actor + 1224, 0);
        return Say(speech::kGrenadeSticksToMe);
    }
    bool dives = true;
    if (Load16(actor + 1222) == 0 && Load16(actor + 1220) != 1)
    {
        const uint32_t game = TlsSlot(ctx, kGame), skulls = Load32(game + 16) == 1 ? Load32(game + 340) : 0;
        if ((skulls >> 2 & 1) == 0)
        {
            // It is left to chance: its kind says how likely ("dive grenade chance"). With the skull "Tough Luck" (bit 2) everybody dives
            ppc::FlushModeOff flushModeOff(ctx);
            result = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
            const double likely = Real(result + 12);
            dives = NextRandomUnit(TlsSlot(ctx, kRandomSeed)) < likely;
        }
    }
    Store8(actor + 1224, dives ? 1 : 0);
    const int32_t danger = Short(actor + 1220);
    if (danger != 2)
        Store8(actor + 1225, 1);
    if (danger == 1)
        return Say(speech::kFloodBomb);
    // For the third kind of danger, only a vehicle (type 1) is worth a shout
    if (danger == 3 && (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & 2) != 0)
        return Say(speech::kVehicleExplodes);
    return result;
})

// Makes a new swarm: a group of small creatures (such as infection forms) that the AI moves as one.
//   In:  r3 the tag of the character; r4 where they should be {.., +54 how many (2 bytes)}; r5 bits about them
//   Out: r3 the swarm, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82524680, swarm_new, {
    const uint32_t tag = ctx.r3.u32, place = ctx.r4.u32, bits = ctx.r5.u32, data = TagData(tag);
    if ((Load32(Call(ctx, base, character_get_general_properties, tag)) & 1) == 0 || Load32(data + 48) == kNone)
        return kNone;
    const uint32_t swarm = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kSwarms));
    if (swarm == kNone)
        return kNone;
    // Everything empty at first
    const uint32_t entry = TlsElement(ctx, tls::kSwarms, swarm, 52), creature = Load32(data + 48);
    Store32(entry + 4, kNone);
    Store32(entry + 24, kNone);
    Store16(entry + 20, 0);
    Store16(entry + 22, 0);
    Copy(entry + 8, kZeroVector, 12);
    Store16(entry + 28, 0);
    Copy(entry + 36, kZeroVector, 12);
    Store8(entry + 48, 0);
    Store8(entry + 49, 0);
    // Ten, unless it says how many
    int32_t count = Short(place + 54);
    if (count <= 0)
        count = 10;
    for (int32_t i = 0; i < count; ++i)
        Call(ctx, base, swarm_new_creature, swarm, tag, creature, place, i == 0 ? 1u : 0u, bits >> 2 & 1);
    // Did any of them get in?
    if (Short(entry + 20) > 0)
    {
        Store16(entry + 22, Load16(entry + 20));
        return swarm;
    }
    Call(ctx, base, swarm_delete, swarm);
    return kNone;
})

// Chooses from which side a character gets into a seat: the one that is closest to where it stands.
//   In:  r3 the character; r4 the vehicle; r5 which seat; r6 where to put the seat's place, or 0; r7 where to put the place to go
//        to, or 0
//   Out: r3 the name of the animation for that side, or kNone
// (name unconfirmed)
H3_REPLACE_INT(820D9170, unit_choose_seat_side, {
    constexpr uint32_t kSides = 0x8273D504;  // five names of animations
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32, seatOut = ctx.r6.u32, placeOut = ctx.r7.u32;
    const int32_t which = int16_t(ctx.r5.u32);
    GuestFrame frame(ctx, base, 320);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t matrix = frame.Address(0), marker = frame.Address(64), relative = frame.Address(176);
    const uint32_t data = Data(ctx, unit);
    const uint32_t seat = Load32(TagData(Load32(Data(ctx, vehicle))) + 676) + uint32_t(which) * 228;
    const uint32_t plain = ~Load32(seat) >> 5 & 1;
    // Where the seat is: a marked place on the vehicle
    if (int16_t(Call(ctx, base, object_markers_get, vehicle, Load32(seat + 8), marker, 1u, 0u)) == 0)
        return kNone;
    if (seatOut != 0)
        Copy(seatOut, marker + 96, 12);
    uint32_t best = kNone;
    double least = Real(kLargest);
    for (uint32_t side = kSides; side != kSides + 20; side += 4)
    {
        // Where must it stand, so that this animation ends in the seat?
        if (!True(Call(ctx, base, unit_get_animation_end, unit, Load32(seat + 4), Load32(side), plain, 1u, relative)))
            continue;
        Call(ctx, base, matrix4x3_multiply, marker + 56, relative, matrix);
        // How far would it have to go?
        const uint32_t place = matrix + 40;
        const double x = Single(Real(place) - Real(data + 32)), z = Single(Real(place + 8) - Real(data + 40));
        const double y = Single(Real(place + 4) - Real(data + 36));
        const double distance = Single(y * y + Single(x * x + Single(z * z)));  // squared; that is enough to compare
        if (!(distance < least) && best != kNone)
            continue;
        best = Load32(side);
        least = distance;
        if (placeOut != 0)
            Copy(placeOut, place, 12);
    }
    return best;
})

// Stops everything that is being read from the disc for one of the two sorts of data, and marks it as no longer wanted.
//   In:  r3 (bool) which sort
//   Out: r3 = kNone
// (name unconfirmed)
H3_REPLACE_INT(8213F6C0, disc_requests_stop, {
    constexpr uint32_t kRequestCount = kSoundVoices + 6312;
    const bool sort = True(ctx.r3.u32);
    uint32_t handle = Call(ctx, base, data_next_handle, Load32(kSoundImpulses), kNone);
    while (handle != kNone)
    {
        // {.., +3 bits: 1 which sort, higher ones: still in use, +4 what it reads}
        const uint32_t entry = Element(Load32(kSoundImpulses), handle, 28), bits = Load8(entry + 3);
        if (((bits & 1) != 0) == sort && Load32(entry + 4) != kNone && (bits & 0xFC) == 0)
        {
            // Its requests, 32 bytes each {+40 state, +42 bits, .., +52 which one, +56 for what}
            bool waits = false;
            const int32_t count = int32_t(Load32(kRequestCount));
            for (int32_t i = 0; i < count; ++i)
            {
                const uint32_t request = kSoundVoices + uint32_t(i) * 32;
                if (Load32(request + 56) != handle || (Load16(request + 40) & 0xF000) == 0)
                    continue;
                if ((Load16(request + 42) & 0x80) != 0)
                {
                    Call(ctx, base, voice_begin, Load32(request + 52), 1u);
                    Store16(request + 42, Load16(request + 42) & 0xFF7F);
                }
                waits = true;
            }
            // Wait until the disc has really stopped
            if (waits)
                Call(ctx, base, sound_engine_work);
            if (!sort)
                Store8(entry + 3, Load8(entry + 3) | 3);
        }
        // The next one: its handle has a number of its own in the upper half
        const uint32_t table = Load32(kSoundImpulses), next = Call(ctx, base, data_next_index, table, (handle + 1) & 0xFFFF);
        handle = next == kNone ? kNone : Load16(Load32(table + 68) + Load32(table + 36) * next) << 16 | next;
    }
    return kNone;
})

// One step of a particle system (smoke, sparks): is it still needed, and does it make new particles?
//   In:  r3 the particle system {.., +8 bits, .., +16, +18, +20 the effect that it belongs to, .., +86 how many particles it has}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82149D40, particle_system_step, {
    const uint32_t system = ctx.r3.u32;
    Call(ctx, base, particle_system_follow_effect, system);
    const uint32_t state = Call(ctx, base, effect_get_location_progress, Load32(system + 20), uint32_t(Load8(system + 16)),
        uint32_t(Load16(system + 18)), system + 4);
    // 0: it goes on; 1: it waits; more: it is over
    const uint32_t before = Load16(system + 8);
    Store16(system + 8, state == 0 ? before | 16 : (state == 1 ? before & ~16u : before & ~24u));
    const uint32_t effect = Load32(system + 20);
    if (effect == kNone)
    {
        // It belongs to nothing any more: end it, unless it should first finish
        const uint32_t bits = Load16(system + 8);
        if ((bits & 32) != 0 && ((bits & 2) == 0 || (bits & 4) == 0))
            return state;
        const uint32_t result = Call(ctx, base, particle_system_end_places, system);
        Store16(system + 86, 0);
        return result;
    }
    // Bit 32: its effect goes on, or it still has particles. Bit 64: the same, and its effect has another bit that is off
    const auto SetBit = [&](uint32_t bit, bool on) {
        Store16(system + 8, on ? Load16(system + 8) | bit : Load16(system + 8) & ~bit);
    };
    const uint32_t bitsAt = TlsElement(ctx, tls::kEffects, effect, 156) + 4;
    SetBit(32, (Load32(bitsAt) & 2) == 0 || Short(system + 86) > 0);
    SetBit(64, (Load32(bitsAt) & 4) == 0 && (Load16(system + 8) & 32) != 0);
    return state;
})

// One step of the decals (bullet holes, scorch marks, blood on surfaces): they get older, and go after their time.
//   In:  f1 how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214C058, decals_step, {
    const double time = ctx.f1.f64;
    GuestFrame frame(ctx, base, 80);
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t result = ctx.r3.u32;
    if (Load8(kDecalsAreFrozen) == 0)
    {
        // Is it still the same level? 512 bytes say which one
        const uint32_t names = TlsSlot(ctx, kGame) + 64056;
        result = kDecalClusters;
        for (uint32_t i = 0; i < 512; ++i)
            if (Load8(kDecalClusters + i) != Load8(names + i))
            {
                result = Call(ctx, base, clusters_seen_changed, kDecalClusters, names, 1u);
                break;
            }
    }
    if (!(time > Real(kZero)))
        return result;
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kDecalSystems));
    // Each system {.., +8 its first decal, +12 bits: 1 stays as it is}
    while (const uint32_t system = Call(ctx, base, data_iterator_next, search))
    {
        if ((Load32(system + 12) & 1) != 0)
            continue;
        uint32_t last = 0;  // the last decal that stays
        for (uint32_t i = Load32(system + 8), next; i != kNone; i = next)
        {
            // {.., +12 the next one, .., +28 bits: 1 is still needed, +32 how old, +36 how old it may get}
            const uint32_t decal = TlsElement(ctx, tls::kDecals, i, 196);
            const double age = Single(Real(decal + 32) + time), most = Real(decal + 36);
            StoreFloat(decal + 32, age);
            if (age > most)
                Store32(decal + 28, Load32(decal + 28) & ~1u);
            next = Load32(decal + 12);
            if ((Load32(decal + 28) & 1) != 0)
            {
                last = decal;
                continue;
            }
            // Take it out of the system's system, then release it
            Store32(last != 0 ? last + 12 : system + 8, next);
            Call(ctx, base, decal_system_decal_delete, i);
        }
        if (Load32(system + 8) == kNone)
            Call(ctx, base, decal_system_delete, Load32(search + 4));
    }
    return 0;
})

// Can a character get up again that was stunned (by an EMP) and lay there like a dead one? Then it does.
//   In:  r3 the character
//   Out: r3 the state that follows (its usual one), or NONE: it stays as it is
// (name unconfirmed)
H3_REPLACE_INT(82389220, motor_dead_choose_next, {
    constexpr uint32_t kSeconds = 0x82026484;  // 1.5
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), tag = TagData(Load32(data));
    const uint32_t part = data + uint32_t(Short(data + 358));
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    Call(ctx, base, unit_update_limp_body, unit);
    // Stop what its body does at the moment
    const uint32_t moving = Load8(part + 24) != 0 ? 1 : 0;
    const uint32_t animation = Call(ctx, base, motor_dead_is_airborne, unit);
    Call(ctx, base, biped_update_on_ground, unit, animation, 0u, moving, 0u, frame.Address(16));
    // Its body must have come to rest (1) and be a limp one (3), its kind must do that ("dead physics when stunned"), and it must be alive
    if (Load8(data + 1170) != 1 || Load8(data + 1218) != 3 || (Load32(tag + 784) >> 10 & 1) == 0 ||
        (Load32(data + 276) >> 2 & 1) != 0)
        return kNone;
    Call(ctx, base, unit_begin_usual_movement, unit);
    Store8(frame.Address(7), 0);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, unit_request_animation, unit, 1u, names::kCurrent, names::kCurrent, 1u, 0u, 2u, 31u);
    Call(ctx, base, object_set_display_part, unit, 0u);
    if (Load8(data + 1218) == 2)
    {
        // It moves on its own now: for so many ticks, and from standing still
        const double ticks = double(Short(TlsSlot(ctx, kGameTime) + 4));
        Store32(data + 1224, uint32_t(TruncateToInt32(Single(ticks * Real(kSeconds) + Real(kHalf)))));
        Copy(data + 1228, kZeroVector, 12);
    }
    return Call(ctx, base, motor_get_usual_state, unit);
})
