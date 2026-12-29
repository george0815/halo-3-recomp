// Medium-sized functions from many places: commands for the graphics chip (shaders, textures, planes that cut), particles, sounds,
// memory in pieces, the counters of AI characters, safe text copies, and the clean-up of things that lie around.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(8209E200, material_flags_get_stages);
H3_GAME_FUNCTION(8209F170, collision_test_object_list);
H3_GAME_FUNCTION(820AFAF0, prop_reference_get_visibility_record);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B3248, unit_find_ground);
H3_GAME_FUNCTION(820B35E0, object_stands_still_allowed);
H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820BAAE8, matrix4x3_transform_plane);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C1E48, actor_find_way_around);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820C7F60, object_or_parent_is_hidden);
H3_GAME_FUNCTION(820CB690, actor_get_squad_role_value);
H3_GAME_FUNCTION(820CB8A8, actor_get_general_properties_word_6);
H3_GAME_FUNCTION(820CB988, actor_mobility_get);
H3_GAME_FUNCTION(820CBA08, firing_places_begin);
H3_GAME_FUNCTION(820CBDB0, ai_group_iterator_next);
H3_GAME_FUNCTION(820CC190, zone_area_contains_firing_position);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E3EC8, object_set_active);
H3_GAME_FUNCTION(820F0D58, unit_update_boosting_flag);
H3_GAME_FUNCTION(820F0E68, vehicle_steer_towards);
H3_GAME_FUNCTION(820F1968, schedule_work_set);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820FC768, object_root_has_flag_40);
H3_GAME_FUNCTION(820FCAA0, object_recycling_candidate_set);
H3_GAME_FUNCTION(821015F0, block_heap_take);
H3_GAME_FUNCTION(821034F0, physics_memory_get_pressure);
H3_GAME_FUNCTION(821035F0, pools_have_large_block);
H3_GAME_FUNCTION(82110A38, object_delete_at_once);
H3_GAME_FUNCTION(8211AD78, actor_choose_position);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(8213D038, sound_fade_is_audible);
H3_GAME_FUNCTION(821430B0, particle_place_new);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(8214BC18, draw_state_set_shader);
H3_GAME_FUNCTION(8214BCF0, effect_inputs_update);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214D8E0, shader_set_numbers);
H3_GAME_FUNCTION(8214E468, light_volume_give_numbers);
H3_GAME_FUNCTION(8214E5A0, particles_set_shader_numbers);
H3_GAME_FUNCTION(8214E850, light_volume_send_update_counts);
H3_GAME_FUNCTION(8214E9B8, draw_shapes);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82156B40, view_test_ball);
H3_GAME_FUNCTION(82156C38, windows_test_ball);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167CC8, texture_set_edge_mode);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(8216B9C8, memory_make_visible_to_chip);
H3_GAME_FUNCTION(8216BEE8, matrix4x4_transpose);
H3_GAME_FUNCTION(8216BFE0, matrix4x4_invert);
H3_GAME_FUNCTION(8216D238, surface_get_size_at_68);
H3_GAME_FUNCTION(8216D278, surface_get_size_at_72);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216D528, stencil_choose_way);
H3_GAME_FUNCTION(8216DC58, device_set_low_precision_blend_all);
H3_GAME_FUNCTION(8216DCB0, renderer_rechoose_targets);
H3_GAME_FUNCTION(8216DF18, device_draw_whole_picture);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(82171168, device_make_room);
H3_GAME_FUNCTION(82176760, shader_patch_vertex_reads);
H3_GAME_FUNCTION(8217A6C0, device_write_registers);
H3_GAME_FUNCTION(82185FF0, bitmap_reference_get_image_texture);
H3_GAME_FUNCTION(82187790, crt_errno_address);
H3_GAME_FUNCTION(8218A520, text_place);
H3_GAME_FUNCTION(821BD218, physics_remove_one_object);
H3_GAME_FUNCTION(821BD5E0, physics_write_statistics);
H3_GAME_FUNCTION(821E2DA0, film_set_speed);
H3_GAME_FUNCTION(821F7DF8, looping_sound_chain_next);
H3_GAME_FUNCTION(821FF7F0, object_sound_find_place);
H3_GAME_FUNCTION(822147B0, player_control_update);
H3_GAME_FUNCTION(82215130, debug_buttons_update);
H3_GAME_FUNCTION(82216C80, hit_make_effect_description);
H3_GAME_FUNCTION(82216E40, player_control_apply);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(8222F218, mark_new);
H3_GAME_FUNCTION(8225E8D8, physics_restart);
H3_GAME_FUNCTION(82262590, havok_shape_get_note);
H3_GAME_FUNCTION(82286978, cache_find_gap);
H3_GAME_FUNCTION(8231A950, object_connect_to_map);
H3_GAME_FUNCTION(8231ACF8, object_wake_physics);
H3_GAME_FUNCTION(8231B7E0, object_let_go_of_parent);
H3_GAME_FUNCTION(8231B8B0, object_move_out_of);
H3_GAME_FUNCTION(8231FBA0, object_update_lights);
H3_GAME_FUNCTION(8232F468, object_inherit_root_slot_flags);
H3_GAME_FUNCTION(8232F590, object_stick_to_partner);
H3_GAME_FUNCTION(823309E0, object_wake_neighbors);
H3_GAME_FUNCTION(82336BC0, damage_area);
H3_GAME_FUNCTION(82346428, unit_test_resting_contact);
H3_GAME_FUNCTION(82352E30, unit_cry_if_silent);
H3_GAME_FUNCTION(82363D40, garbage_choose_oldest);
H3_GAME_FUNCTION(82387330, ragdoll_update_joints);
H3_GAME_FUNCTION(823BCF48, simulation_send_player_actions);
H3_GAME_FUNCTION(823D6B50, block_list_add);
H3_GAME_FUNCTION(8249D4B0, bitmap_get_sprite_bounds);
H3_GAME_FUNCTION(8249D7A8, screen_make_grid);
H3_GAME_FUNCTION(82500580, actor_set_team);
H3_GAME_FUNCTION(825006F0, actor_set_active);
H3_GAME_FUNCTION(82503700, actor_check_follow);
H3_GAME_FUNCTION(82503800, actor_stay_time_update);
H3_GAME_FUNCTION(82503918, actor_check_wait);
H3_GAME_FUNCTION(82503A60, actor_cover_timer_update);
H3_GAME_FUNCTION(825103B8, ai_task_choose_leader);
H3_GAME_FUNCTION(8251B658, ground_find_along);
H3_GAME_FUNCTION(8251B8E8, walkable_surface_at_point);
H3_GAME_FUNCTION(8254D740, squad_wake_up);
H3_GAME_FUNCTION(82561800, firing_position_evaluate);
H3_GAME_FUNCTION(825621A0, actor_path_place_initialize);
H3_GAME_FUNCTION(8256EAC0, flight_way_is_in_sight);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825932B0, invalid_parameter);
H3_GAME_FUNCTION(825A3DF0, D3DDevice_BlockUntilIdle);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A5420, D3D_SetRenderState6bit);
PPC_EXTERN_FUNC(sub_825AA870);
PPC_EXTERN_FUNC(sub_825AB770);
PPC_EXTERN_FUNC(sub_825B3710);
PPC_EXTERN_FUNC(sub_826259B0);

namespace
{
    namespace entry_points = h3::native::entry_points;  // ways of drawing
    namespace shaders = h3::native::shaders;  // the game's own shaders
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    namespace vertex_types = h3::native::vertex_types;  // what is known about each corner
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::LookAt;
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
    using objects::TruncateToInt32;

    constexpr uint32_t kForward = 0x8203AACC;       // the direction (1, 0, 0) or another fixed one, three floats
    constexpr uint32_t kOneTenth = 0x82022DBC;  // 0.1

    // Shifts a whole register to the left as the console does: by 64 or more, nothing is left
    uint64_t ShiftLeft64(uint64_t value, uint32_t by) { return by > 63 ? 0 : value << by; }

    // An address in the game's memory as the graphics chip knows it. The memory from 0xE0000000 on begins 4096 bytes later there
    uint32_t ChipAddress(uint32_t address, uint32_t mask = 0x1FFFFFFF)
    {
        return (((address >> 20) + 512) & 0x1000) + (address & mask);
    }

    // Sends the numbers of a trail of particles to the graphics chip: how many there are, and where each of its up to eight
    // pieces begins. The pieces are a chain {.., +2 how many particles, .., +8 the next piece}
    uint32_t SendPieceCounts(PPCContext& ctx, uint8_t* base, uint32_t trail, uint32_t shader, uint32_t constant, uint32_t count)
    {
        ppc::FlushModeOff flushModeOff(ctx);
        GuestFrame frame(ctx, base, 192);
        const uint32_t numbers = frame.Address(16);  // eight rows of four numbers, but only the first of each is used
        StoreFloat(numbers + 16, Real(kZero));
        StoreFloat(numbers, Single(double(int32_t(count))));
        Call(ctx, base, memory_fill, numbers + 32, 0u, 112u);
        // The piece's entry, or 0 if it doesn't exist any more
        const uint32_t table = TlsSlot(ctx, tls::kLightVolumeGpuRows), first = Load32(trail + 8);
        auto entryOf = [&](uint32_t piece) -> uint32_t {
            const uint32_t index = piece & 0xFFFF;
            if (piece == kNone || int32_t(index) >= int32_t(Load32(table + 56)))
                return 0;
            const uint32_t entry = Load32(table + 68) + Load32(table + 36) * index;
            const int32_t salt = Short(entry);
            return salt != 0 && salt == int32_t(piece) >> 16 ? entry : 0;
        };
        // How many pieces are there?
        uint32_t pieces = 0;
        for (uint32_t entry = entryOf(first); entry != 0 && pieces < 8; entry = entryOf(Load32(entry + 8)))
            ++pieces;
        // The first piece goes into the last row
        uint32_t row = numbers + pieces * 16;
        for (uint32_t entry = entryOf(first); entry != 0; entry = entryOf(Load32(entry + 8)), row -= 16)
            StoreFloat(row, Single(double(Load16(entry + 2))));
        return Call(ctx, base, shader_set_numbers, shader, constant, numbers);
    }
}

// Copies a vertex shader into the memory for commands and adapts it there to the vertices that it will read. (A shader is a
// small program for the graphics chip.)
//   In:  r3 the chip's state; r4 the pixel shader that is used with it, or 0; r5 the vertex shader; r6 to r9 for the called
//        functions; r10 which of the shader's versions
//   Out: r3 0 if there was no memory
// (name unconfirmed)
H3_REPLACE_INT(82176600, device_send_vertex_shader, {
    constexpr uint32_t kSetShaderConstants = 0xC0003B00, kLoadShaderHere = 0xC0002B00;
    const uint32_t device = ctx.r3.u32, pixelShader = ctx.r4.u32, shader = ctx.r5.u32, a = ctx.r6.u32, b = ctx.r7.u32;
    const uint32_t c = ctx.r8.u32, d = ctx.r9.u32, version = ctx.r10.u32, versionAt = shader + (version + 112) * 8;
    const uint32_t bytes = Load32(Load32(versionAt) + shader + 876), words = bytes >> 2;
    uint32_t place = Call(ctx, base, device_make_room, device, words + 5);
    if (place == 0)
        return 0;
    // The command, then the shader follows directly
    const auto Write = [&](uint32_t word) { Store32(place += 4, word); };
    Write(kSetShaderConstants);
    Write(256);
    Write(((words + 1) << 16 & 0x3FFF0000) | kLoadShaderHere);
    Write(0);
    Write(words & 0x3FFF);
    // The chip wants to see what the processor wrote: wait until all is in memory, copy, and empty the cache for that part
    const uint32_t copy = place + 4;
    const uint32_t from = 0xC0000000 + ChipAddress(Load32(Load32(versionAt) + shader + 872) + Load32(shader + 32));
    std::atomic_thread_fence(std::memory_order_seq_cst);
    Call(ctx, base, memory_copy, copy, from, bytes);
    Call(ctx, base, memory_make_visible_to_chip, from, from + bytes);
    // Connect what it hands on with what the pixel shader reads
    if (pixelShader != 0)
    {
        GuestFrame frame(ctx, base, 144);
        Call(ctx, base, sub_825AB770, frame.Address(0), c, copy, a, d);
    }
    Store8(device + 10942, (Load8(device + 10942) & 0x7F) | (pixelShader != 0 ? 0x80 : 0));
    // Change how it reads the corners, and note which registers that needs
    const uint32_t result = Call(ctx, base, shader_patch_vertex_reads, shader, copy, b, device + 12520, version);
    const uint64_t first = Load64(device + 12520), second = Load64(device + 12528);
    Store64(device + 11824, first);
    Store64(device + 11832, second);
    // The next command goes behind the shader
    Store32(device + 48, words * 4 + place);
    return result;
})

// Theater mode: when the viewer jumps ahead in a film, it is played faster until that point is reached, and at its usual speed from there
// on.
//   In:  r3 how far the film is now, in ticks
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E2908, film_update_fast_forward, {
    const uint32_t game = TlsSlot(ctx, kGame);
    const int32_t tick = int32_t(ctx.r3.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    // Only while a game runs, and only for a film
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return ctx.r3.u32;
    uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (!True(isPlayback) || Load32(kFilm + 64) != 0)
        return isPlayback;
    // No jump is wanted
    const int32_t wanted = int32_t(Load32(kFilm + 66056));
    if (wanted == -1)
        return isPlayback;
    if (tick < wanted)
    {
        // Not there yet: three times as fast with one player, twice as fast with more
        ctx.f1.f64 = Real(Load16(game + 320) == 1 ? 0x820242D4 : 0x820242D8);
        return Call(ctx, base, film_set_speed, isPlayback, 1u);
    }
    if (tick != wanted && tick != wanted - 1)
        return isPlayback;
    // It is reached: stop (speed 0) or go on as usual (speed 1), and forget it
    ctx.f1.f64 = Real(Load8(kFilm + 66060) != 0 ? kZero : kOne);
    isPlayback = Call(ctx, base, film_set_speed, isPlayback, 0u);
    Store32(kFilm + 66056, kNone);
    Store8(kFilm + 66060, 0);
    return isPlayback;
})

// Ends all sounds of an object: they fade out in a given time.
//   In:  r3 why (5 and 6 are special); r5 the object; f1 the time in seconds
// (name unconfirmed)
H3_REPLACE_INT(821F8BD0, object_sounds_fade_out, {
    const uint32_t why = ctx.r3.u32, object = ctx.r5.u32;
    const double seconds = ctx.f1.f64;
    if (object == kNone)
        return why;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t search = frame.Address(0);  // {+0 the object, +4 the sound that was found, +8 how far the search is}
    Store32(search, object);
    Store32(search + 4, object);
    Store32(search + 8, 0);
    uint32_t result;
    while (True(result = Call(ctx, base, looping_sound_chain_next, search)))
    {
        const uint32_t handle = Load32(search + 4), entry = Element(Load32(kPlayedSounds), handle, 192), globals = Load32(kGameGlobalsTag);
        // Its kind says whether it stops at once (1) or may play to its end
        const int32_t kind = int8_t(Load8(TagData(Load32(entry + 12)) + 2));
        const uint32_t kinds = TagData(Load32(globals + 188) != 0 ? Load32(Load32(globals + 192) + 12) : 0u);
        uint32_t way = (Load16(Load32(kinds + 4) + uint32_t(kind) * 152 + 10) >> 10 & 1) ^ 1;
        if (why == 5 || why == 6)
            way = 2;
        if (handle == kNone)
            continue;
        // Begin at the loudness that it has now
        const uint32_t now = Call(ctx, base, sound_fade_is_audible, handle);
        Store32(entry + 180, now);
        Store8(entry + 178, way);
        Store32(entry + 188, kNone);
        Store32(entry + 184, uint32_t(TruncateToInt32(Single(seconds * Real(0x820336F0)))));  // in the sound system's own unit
        Store16(entry + 4, Load16(entry + 4) | 128);
    }
    return result;
})

// Draws the whole screen as 10 x 10 pieces, one triangle for each, so that a shader works on every part.
// (name unconfirmed)
H3_REPLACE_INT(824590A0, screen_draw_pieces, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 30048);
    const uint32_t corners = frame.Address(32);  // {x, y on the screen, x, y from 0 to 1, a color}
    const double step = Real(kOneTenth), two = Real(0x820242D8), one = Real(kOne);
    uint32_t corner = corners;
    for (int32_t y = 0; y < 10; ++y)
        for (int32_t x = 0; x < 10; ++x)
        {
            const double left = Single(double(x) * step), right = Single(double(x + 1) * step);
            const double top = Single(double(y) * step), bottom = Single(double(y + 1) * step);
            const double places[3][2] = {{left, top}, {right, top}, {left, bottom}};
            for (const auto& place : places)
            {
                StoreFloat(corner + 8, place[0]);
                StoreFloat(corner + 12, place[1]);
                // On the screen it goes from -1 to 1, and up instead of down
                StoreFloat(corner, Single(place[0] * two - one));
                StoreFloat(corner + 4, Single(-(place[1] * two - one)));
                Store32(corner + 16, 0xFFFFFFFF);
                corner += 20;
            }
        }
    // Draw both sides of the triangles, 300 corners in all, and set that back
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    Call(ctx, base, device_change_block, Load32(kDevice), 0u);
    Call(ctx, base, device_draw_corners_now, Load32(kDevice), 8u, 300u, corners, 20u);
    return Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 2u);
})

// A particle system makes a new place where its particles come from, and puts it at the end of its chain.
//   In:  r3 the system {+0 its handle's upper half, .., +17 for which view, .., +44 its random numbers, .., +64 the first place, +68 the
//        last}
//   Out: r3 the new place, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82142F48, particle_system_add_place, {
    const uint32_t system = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // A random number, which decides how the place begins
    const double random = Single(double(NextRandom(system + 44) >> 16));
    const int32_t begin = TruncateToInt32(Single(Single(random * Real(kRandomToUnit)) * Real(0x82000A80)));
    // Its handle: from where it is in its table
    const int32_t index = int32_t(system - Load32(TlsSlot(ctx, tls::kParticleSystems) + 68)) / 88;
    const uint32_t handle = uint32_t(index) | uint32_t(Load16(system)) << 16;
    const uint32_t made = Call(ctx, base, particle_place_new, uint32_t(Load8(system + 17)), handle, uint32_t(begin));
    if (made == kNone)
        return made;
    // The handle of the new one
    const uint32_t place = TlsElement(ctx, tls::kParticleLocations, made, 96), table = Load32(TlsSlot(ctx, tls::kParticleLocations) + 68);
    const uint32_t placeHandle = uint32_t(int32_t(place - table) / 96) | uint32_t(Load16(place)) << 16;
    Store32(place + 16, kNone);  // nothing behind it
    // It is the first one, or it goes behind the last one
    if (Load32(system + 64) == kNone)
        Store32(system + 64, placeHandle);
    if (const uint32_t last = Load32(system + 68); last != kNone)
        Store32(TlsElement(ctx, tls::kParticleLocations, last, 96) + 16, placeHandle);
    Store32(system + 68, placeHandle);
    return made;
})

// Sends the numbers of a light volume's pieces to the graphics chip, when it is drawn.
//   In:  r3 the light volume; r4 the shader's constants {.., +4 where they begin}; r5 how many slices it has
// (name unconfirmed)
H3_REPLACE_INT(82182520, light_volume_send_draw_counts, {
    const uint32_t constants = ctx.r4.u32;
    return SendPieceCounts(ctx, base, ctx.r3.u32, constants, Load32(constants + 4), ctx.r5.u32);
})

// Works out the numbers that the shaders need for a lamp: where it is, how far its light reaches, and the shape of its cone.
//   In:  r3 where to put them (17 numbers); f1 how large the lamp itself is; f2 how far it reaches; f3 the angle of its cone, 0 = it
//        shines in all directions; f4 how quickly it gets darker towards the cone's edge; f5 how much of it shines in all directions
//        anyway (0 to 1); r4 and r5 its place, r6 and r7 its color, r10 and the stack its direction (three floats each)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8245D2D8, light_get_shader_constants, {
    const uint32_t out = ctx.r3.u32, stack = ctx.r1.u32;
    const double size = ctx.f1.f64, angle = ctx.f3.f64, power = ctx.f4.f64, part = ctx.f5.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // Three floats come in two registers. The original puts them on the stack to take them apart; so do we
    Store64(stack + 80, ctx.r10.u64);
    Store64(stack + 32, ctx.r4.u64);
    Store64(stack + 40, ctx.r5.u64);
    Store64(stack + 48, ctx.r6.u64);
    Store64(stack + 56, ctx.r7.u64);
    // Place and size, and the direction turned around: from the lit point back to the lamp
    StoreFloat(out + 12, size);
    StoreFloat(out + 24, -Real(stack + 88));
    Copy(out, stack + 32, 12);
    StoreFloat(out + 28, part);
    StoreFloat(out + 16, -Real(stack + 80));
    StoreFloat(out + 20, -Real(stack + 84));
    // Never divide by 0
    const double one = Real(kOne), least = Real(0x8202989C), reach = Single(ctx.f2.f64 * ctx.f2.f64);
    const double perSize = Single(one / (size > least ? size : least));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(out + 32 + i, Single(Real(stack + 48 + i) * perSize));
    StoreFloat(out + 44, power);
    if (angle < Real(kAlmostNothing))
    {
        // No cone: the same in all directions
        StoreFloat(out + 52, Real(kZero));
        StoreFloat(out + 60, one);
    }
    else
    {
        ctx.f1.f64 = Single(angle * Real(kHalf));
        Call(ctx, base, math_cosine);
        // Half of the cone's angle. Its edge gets 0 and its middle 1, changed by the power
        const double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = Single(one - part);
        ctx.f2.f64 = Single(one / power);
        Call(ctx, base, game_pow);  // to the power of
        const double scale = Single(Single(ctx.f1.f64) / Single(one - cosine));
        StoreFloat(out + 52, scale);
        StoreFloat(out + 60, -Single(scale * cosine));
    }
    // It gets darker with the distance, so that nothing is left where its reach ends
    const double perReach = Single(one / reach);
    StoreFloat(out + 64, reach);
    StoreFloat(out + 48, Single(Single(Single(reach + size) * perReach) * size));
    StoreFloat(out + 56, -Single(perReach * size));
    return ctx.r3.u32;
})

// Prepares the small picture of a navpoint (the mark on the display that shows where to go, or where a friend is): how large it is, and
// which part of the picture with all such marks it is.
//   In:  r3 for whose part of the screen; r4 and r5 which picture; r8 the picture's description to fill in; f1 how opaque; f2 how large
//   Out: f1 how wide it will be
// (name unconfirmed)
H3_REPLACE_FLOAT(824A0668, navpoint_picture_prepare, {
    const uint32_t a = ctx.r4.u32, b = ctx.r5.u32, out = ctx.r8.u32;
    const double opaque = ctx.f1.f64, large = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // The settings of this player's display, with the tag of the picture
    const uint32_t which = Call(ctx, base, output_user_find_state_entry);
    const uint32_t entry = Load32(Load32(kDisplaySettings) + 4) + which * 520;
    GuestFrame frame(ctx, base, 176);
    const uint32_t part = frame.Address(16), size = frame.Address(32), found = frame.Address(48);
    Call(ctx, base, bitmap_get_sprite_bounds, Load32(entry + 280), a, b, found);
    const double high = Real(found + 32), wide = Real(found + 36), zero = Real(kZero), half = Real(kHalf);
    StoreFloat(part + 12, wide);
    Copy(size, found + 16, 16);
    StoreFloat(part, Single(high * Real(0x820254E4)));
    StoreFloat(part + 4, Single(high * half));
    StoreFloat(part + 8, zero);
    ctx.f1.f64 = ctx.f2.f64 = Real(kOne);
    // Its four corners, around the middle (the two fractions take the places of two more numbers; the last one is 0)
    Call(ctx, base, screen_make_grid, part, part, size, out, 0u, 0u, 0u);
    // Its middle
    const double left = Real(out + 52), right = Real(out + 56), top = Real(out + 60), bottom = Real(out + 64);
    const double across = Single(right - left), down = Single(bottom - top);
    StoreFloat(out + 8, zero);
    StoreFloat(out + 12, large);
    // How large it is in both directions, how it is turned, and how opaque
    Store32(out + 44, kNone);
    StoreFloat(out + 16, large);
    StoreFloat(out + 20, zero);
    StoreFloat(out + 24, opaque);
    for (const uint32_t i : {28, 32, 36})
        StoreFloat(out + i, zero);
    StoreFloat(out, Single(across * half + left));
    StoreFloat(out + 40, zero);
    StoreFloat(out + 4, Single(down + top));
    if (Load32(entry + 264) != kNone)
    {
        // Where the picture itself is in memory
        Call(ctx, base, bitmap_get_image_texture, Load32(entry + 280), 0u, out + 44, frame.Address(0), 0u);
        Store32(out + 48, 3);
    }
    return float(Single(wide * large));
})

// Puts an AI character into a squad.
//   In:  r3 the character; r4 the squad; r5 1 = it may keep its place, even if the squad would like it elsewhere
// (name unconfirmed)
H3_REPLACE_INT(8254D910, squad_add_actor, {
    const uint32_t handle = ctx.r3.u32, squadHandle = ctx.r4.u32;
    const bool keepPlace = (ctx.r5.u32 & 0xFF) != 0;
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return handle;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = Actor(ctx, handle), squad = TlsElement(ctx, tls::kSquads, squadHandle, 176);
    const uint32_t shortHandle = uint32_t(int32_t(int16_t(squadHandle)));
    // It is awake, so the squad is, too
    if (Load8(actor + 9) != 0 && (Load16(squad + 2) & 0x80) == 0)
        Call(ctx, base, squad_wake_up, shortHandle);
    // It becomes the first of the squad's chain
    Store32(actor + 28, Load32(squad + 108));
    Store32(squad + 108, handle);
    Store32(actor + 48, shortHandle);
    Call(ctx, base, actor_set_active, handle, uint32_t(Load16(squad + 2) >> 7 & 1));
    const int32_t wanted = int8_t(Load8(squad + 122));
    if (Short(actor + 32) != wanted && !keepPlace)
        Call(ctx, base, actor_set_team, handle, uint32_t(wanted));
    // How strong and how many the squad is
    if (Load32(actor + 20) != kNone)
        StoreFloat(squad + 8, Single(Real(actor + 16) + Real(squad + 8)));
    const uint32_t bits = Load16(squad + 2);
    StoreFloat(squad + 12, Single(Real(squad + 12) + Real(kOne)));
    Store16(squad + 2, bits | 256);
    // The best rank of all
    const uint32_t rank = Call(ctx, base, actor_get_general_properties_word_6, handle);
    if (Short(squad + 172) < int16_t(rank))
        Store16(squad + 172, rank);
    const uint32_t result = Call(ctx, base, objective_task_reference_valid, squad);
    if (!True(result))
        return result;
    return Call(ctx, base, ai_task_choose_leader, uint32_t(Load16(squad + 96)), uint32_t(Load16(squad + 98)), 0u, handle);
})

// Can an AI character that flies get to a place along one of the flight ways ("flight hints") that the level's designers drew for its area?
//   In:  r3 from: where it is
//        r4 unit: itself, which doesn't count as an obstacle
//        r5 place: where it wants to go (the lower half says in which zone)
//        r6 points: the points of flight ways that are near {60 of them, 8 bytes each: .., +2 which way, .., +6 whether it is free}
//   Out: r3 = 1 if there is such a way
// (name unconfirmed)
H3_REPLACE_INT(8256EBC8, area_has_flight_way, {
    const uint32_t from = ctx.r3.u32, unit = ctx.r4.u32, place = ctx.r5.u32, points = ctx.r6.u32, zone = place & 0xFFFF;
    // "No place", or none of this level
    if ((zone & 0x8000) != 0 || place == Load32(0x8272D278))
        return 0;
    // The place, its zone and its area. All three have to exist in the level
    const uint32_t entry = Call(ctx, base, firing_position_get, place);
    if (entry == 0)
        return 0;
    const uint32_t level = Load32(kScenario);
    if (int32_t(zone) >= int32_t(Load32(level + 920)))
        return 0;
    const int32_t which = Short(entry + 20);
    const uint32_t zoneData = Load32(level + 924) + zone * 64;
    if (which < 0 || which >= int32_t(Load32(zoneData + 52)))
        return 0;
    const uint32_t area = Load32(zoneData + 56) + uint32_t(which) * 108;
    // One bit for each way, so that none is asked twice
    GuestFrame frame(ctx, base, 80);
    const uint32_t asked = frame.Address(0);
    Store64(asked, 0);
    for (int32_t i = 0; i < int32_t(Load32(area + 96)); i = int16_t(i + 1))
    {
        const int32_t way = Short(Load32(area + 100) + uint32_t(i) * 8);
        const uint32_t word = asked + uint32_t(way >> 5) * 4, bit = 1u << (way & 31);
        if ((Load32(word) & bit) != 0)
            continue;
        Store32(word, Load32(word) | bit);
        // Does this way lead there? One is enough
        if (True(Call(ctx, base, flight_way_is_in_sight, uint32_t(way), from, unit, points)))
            return 1;
    }
    return 0;
})

// Asks the physics whether two things may touch, if one of them has a special body.
//   In:  r3 the physics; r4 and r5 the two things {+0 their shape, .., +12 what they are a part of, .., +28 their filter};
//        r6 the second one's shape, or 0; r7 where to put the answer
//   Out: r3 1 if there is an answer
// (name unconfirmed)
H3_REPLACE_INT(82105B40, collision_ask_special_filter, {
    const uint32_t world = ctx.r3.u32, one = ctx.r4.u32, other = ctx.r5.u32, otherShape = ctx.r6.u32, out = ctx.r7.u32;
    const uint32_t oneShape = Load32(one);
    const uint32_t oneBody = oneShape != 0 ? Call(ctx, base, havok_shape_get_note, oneShape) : 0;
    const uint32_t otherBody = otherShape != 0 ? Call(ctx, base, havok_shape_get_note, otherShape) : 0;
    // +31: its own kind of filter, 255 = none
    const bool oneSpecial = oneBody != 0 && Load8(oneBody + 31) != 255, otherSpecial = otherBody != 0 && Load8(otherBody + 31) != 255;
    if (!oneSpecial && !otherSpecial)
        return 0;
    // The filter of the whole thing: go up to what everything is a part of
    auto filterOf = [](uint32_t thing) {
        while (const uint32_t above = Load32(thing + 12))
            thing = above;
        return Load32(thing + 28);
    };
    uint32_t oneFilter = filterOf(one), otherFilter = filterOf(other);
    // The special kind takes the place of the lower half
    if (oneSpecial)
        oneFilter = (oneFilter & 0xFFFF0000) | uint32_t(int32_t(int8_t(Load8(oneBody + 31))));
    if (otherSpecial)
        otherFilter = (otherFilter & 0xFFFF0000) | uint32_t(int32_t(int8_t(Load8(otherBody + 31))));
    // Ask with these
    GuestFrame frame(ctx, base, 64);
    const uint32_t answer = Call(ctx, base, sub_826259B0, frame.Address(0), world, otherFilter, oneFilter);
    Store8(out, Load8(answer) != 0 ? 1 : 0);
    return 1;
})

// Sends the numbers of a light volume's pieces to the graphics chip. The same as light_volume_send_draw_counts, for the update.
//   In:  r3 the light volume; r4 the shader's constants {.., +4 where they begin}; r5 how many slices it has
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214E850, light_volume_send_update_counts, {
    const uint32_t constants = ctx.r4.u32;
    return SendPieceCounts(ctx, base, ctx.r3.u32, constants, Load32(constants + 4) + 12, ctx.r5.u32);
})

// Chooses the place where an AI character should stand (a "firing position"). If nothing better is found, it may stay with the one it has.
//   In:  r3 the character; r4 the state of the choice; r5 where to put more about it, or 0; r6 where to put a number; r7 for the
//        called function; r8 where to put a mark
//   Out: r3 the place, or the game's "none"
// (name unconfirmed)
H3_REPLACE_INT(8211AC08, actor_choose_position_or_keep, {
    constexpr uint32_t kNoPosition = 0x8272D274;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, details = ctx.r5.u32, numberOut = ctx.r6.u32, markOut = ctx.r8.u32;
    const uint32_t actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    // Does it have one now that still counts?
    auto hasOne = [&] { return Load32(actor + 1488) != Load32(kNoPosition) && Load8(actor + 1444) != 0; };
    Store8(state + 21, hasOne() ? 0 : 1);
    // Look at all places
    const uint32_t found = Call(ctx, base, actor_choose_position, handle, state, details, numberOut, ctx.r7.u32, markOut);
    if (found != Load32(kNoPosition) || !hasOne())
        return found;
    // Nothing found: is the old one still good enough? Judge it by the same rules
    uint32_t position = Load32(actor + 1488);
    if (details != 0 && Call(ctx, base, firing_position_get, position) != 0 &&
        True(Call(ctx, base, actor_path_place_initialize, handle, Load32(actor + 1488), details, state)))
    {
        // How far is it (squared) from the point that the choice is about?
        double far = Real(kZero);
        if (Load8(state + 1816) != 0)
        {
            const double x = Single(Real(details + 12) - Real(state + 1824)), z = Single(Real(details + 20) - Real(state + 1832));
            const double y = Single(Real(details + 16) - Real(state + 1828));
            far = Single(y * y + Single(x * x + Single(z * z)));
        }
        StoreFloat(details + 48, far);
        if (!True(Call(ctx, base, firing_position_evaluate, handle, state, details)))
            position = Load32(kNoPosition);
    }
    Store8(markOut, 0);
    Store32(numberOut, kNone);
    return position;
})

// Tells the graphics chip which parts of the picture it may skip while it draws (a list that it made in an earlier pass).
//   In:  r3 the chip's state; r4 one bit for each part, 0 = work it out: everything
// (name unconfirmed)
H3_REPLACE_INT(82192C50, device_set_visible_parts, {
    constexpr uint32_t kSetVisibleParts = 0xC0006000;
    const uint32_t device = ctx.r3.u32, parts = ctx.r4.u32, bits = Load8(device + 10940);
    if (parts == 0)
    {
        Store32(device + 12708, 0);
        // Is the list still right? Bits 8 and 4: no. Bit 16: yes. Bit 32: only if the five settings are as they were then
        bool right = false;
        if ((bits & 12) == 0 && Load8(device + 12179) == 0)
        {
            right = (bits & 16) != 0;
            if (!right && (bits & 32) != 0)
            {
                right = true;
                for (uint32_t i = 0; i < 20; i += 4)
                    if (const uint32_t now = Load32(device + 12432 + i); now != 0 && now != Load32(device + 12720 + i))
                        right = false;
            }
        }
        // All parts for now, and bit 1 says whether the list can be used
        Store32(device + 12700, 0xFFFFFFFF);
        Store8(device + 10940, (bits & ~1u) | (right ? 1 : 0));
    }
    else
    {
        // Exactly these parts: the list isn't needed
        Store32(device + 12700, parts);
        Store32(device + 12708, 1);
        Store8(device + 10940, bits & ~1u);
    }
    // Where the next command goes. If the chip's list of commands is nearly full, make room first
    uint32_t place = Load32(device + 48);
    Store32(device + 12704, 0);
    Store32(device + 10932, parts);
    Store32(device + 10936, 0);
    if (place > Load32(device + 56))
        place = Call(ctx, base, device_begin_command_part, device);
    // The command itself
    Store32(place + 4, kSetVisibleParts);
    Store32(place + 8, Load32(device + 12700));
    Store32(device + 48, place + 8);
    return place + 8;
})

// Does all the damage that was noted while something moved, and empties the list.
//   entry {+0 the kind of damage, +4 where, +16 a kind, +24 direction or place, +36 another number} (52 bytes)
//   In:  r3 the list {the entries, .., +416 how many, .., +2980 and more: what is worked on}
// (name unconfirmed)
H3_REPLACE_INT(8233E1A0, damage_list_apply, {
    const uint32_t list = ctx.r3.u32;
    uint32_t result = list;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t damage = frame.Address(0);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list + 416)); ++i)
    {
        const uint32_t entry = list + i * 52;
        // Describe the damage as if it came from an object
        Store16(damage + 128, kNone);
        Call(ctx, base, object_placement_data_initialize, damage, Load32(entry));
        const uint32_t tag = TagData(Load32(entry));
        StoreFloat(damage + 84, Real(kOne));
        // The place three times (where it hits, where it comes from, ..), and a direction that is always the same
        Copy(damage + 32, entry + 36, 4);
        Copy(damage + 36, entry + 24, 12);
        Copy(damage + 48, entry + 24, 12);
        Store8(damage + 136, Load8(entry + 16));
        Store32(damage + 140, list);
        Copy(damage + 60, 0x8203AAE4, 12);
        Copy(damage + 108, 0x8203AAE4, 12);
        Copy(damage + 8, entry + 4, 12);
        // The list's own notes: which one it is, and how far this kind reaches
        Store32(list + 2984, i);
        StoreFloat(list + 2992, Real(tag));
        const double far = Real(tag + 4);
        StoreFloat(list + 2996, far);
        StoreFloat(list + 2988, Single(far + Real(0x82026484)));
        result = Call(ctx, base, damage_area, damage, kNone, kNone);
    }
    Store32(list + 416, 0);
    Store32(list + 2980, 0);
    return result;
})

// Copies a text into a place of a given size, and never writes behind its end (the C library's strncpy_s).
//   In:  r3 where to put it; r4 how large that is; r5 the text; r6 how many letters at most, NONE = as many as fit
//   Out: r3 0 = fine, 22 = bad arguments, 34 = there is not enough room, 80 = it was cut off
H3_REPLACE_INT(820948E8, text_copy_bounded, {
    constexpr uint32_t kBadArgument = 22, kNoRoom = 34, kCutOff = 80;
    const uint32_t to = ctx.r3.u32, size = ctx.r4.u32, from = ctx.r5.u32;
    uint32_t left = ctx.r6.u32;
    // Writes the error where a program can ask for it, and tells the one who watches for bad arguments
    auto fail = [&](uint32_t error) {
        Store32(Call(ctx, base, crt_errno_address), error);
        Call(ctx, base, invalid_parameter, 0u, 0u, 0u, 0u, 0u);
        return error;
    };
    // Nothing to do at all
    if (left == 0 && to == 0 && size == 0)
        return 0;
    if (to == 0 || size == 0)
        return fail(kBadArgument);
    // Nothing to copy: make the place an empty text
    if (left == 0 || from == 0)
    {
        Store8(to, 0);
        return left == 0 ? 0 : fail(kBadArgument);
    }
    // Copy letter by letter until the text ends, the room ends, or enough are copied
    const bool asMuchAsFits = left == kNone;
    uint32_t room = size, at = to, source = from;
    while (true)
    {
        const uint32_t letter = Load8(source++);
        Store8(at++, letter);
        if (letter == 0 || --room == 0)
            break;
        if (!asMuchAsFits && --left == 0)
            break;
    }
    // All letters that were wanted are there: end the text
    if (left == 0)
        Store8(at, 0);
    // It fitted
    if (room != 0)
        return 0;
    // It didn't fit. Either cut it off, or leave an empty text and report an error
    if (asMuchAsFits)
    {
        Store8(to + size - 1, 0);
        return kCutOff;
    }
    Store8(to, 0);
    return fail(kNoRoom);
})

// Has the graphics chip move the parts of one light volume (such as the cone of light of a lamp in fog). light_volume_draw draws it.
//   In:  r3 what the chip knows about it {.., +4 its profile}; r4 the state that its values are worked out from
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214E2F8, light_volume_update_on_chip, {
    constexpr uint32_t kConstants = 0x827BF420, kVolumes = 500;
    const uint32_t drawn = ctx.r3.u32, state = ctx.r4.u32;
    const uint64_t drawnRegister = ctx.r3.u64, stateRegister = ctx.r4.u64;
    ppc::FlushModeOff flushModeOff(ctx);
    // How many slices is it drawn with? Nothing to do without any
    const uint32_t profile = TlsElement(ctx, tls::kLightVolumesSecond, Load32(drawn + 4), 52);
    const int32_t count = TruncateToInt32(Single(Real(profile + 32) * Real(profile + 24)));
    if (count <= 0)
        return drawn;
    // The called functions send rows to the chip of which they only set the first number; the rest is what was on the stack before.
    // For the same rest, they have to run at the same place of the stack, and registers 28 to 31, which the functions below them
    // save there, have to contain what they contain in the original
    GuestFrame frame(ctx, base, 48);
    const uint64_t saved[] = {ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64};
    ctx.r28.u64 = uint32_t(count);
    ctx.r29.u64 = drawnRegister;
    ctx.r30.u64 = stateRegister;
    ctx.r31.u64 = kVolumes;
    // What it belongs to. Each time that something is new, the values that depend on it have to be worked out again
    const uint32_t volume = TlsElement(ctx, tls::kLightVolumes, Load32(profile + 16), 44);
    Call(ctx, base, draw_state_set_shader, state, TlsElement(ctx, tls::kLightVolumeSystems, Load32(volume + 8), 44));
    const uint32_t volumeNow = TlsElement(ctx, tls::kLightVolumes, Load32(profile + 16), 44);
    if (volumeNow != Load32(state + 4))
    {
        Store32(state + 4, volumeNow);
        Call(ctx, base, effect_inputs_update, state, 0u);
    }
    if (profile != Load32(state + 8))
    {
        Store32(state + 8, profile);
        Store32(state + 52, Load32(state + 52) & ~0x30u);
        Call(ctx, base, effect_inputs_update, state, 48u);
    }
    // Send everything to the chip, then let it work. The console fills all 64 bits of a register with an address such as this one
    const uint64_t constants = uint64_t(int64_t(int32_t(kConstants)));
    ctx.r31.u64 = constants;
    Call(ctx, base, shader_set_numbers, Whole{constants + 8}, Load32(kConstants + 12) + 72, Load32(0x827BF860));
    Call(ctx, base, light_volume_give_numbers, drawn, Whole{constants + 8});
    Call(ctx, base, particles_set_shader_numbers, drawn, Whole{constants + 8}, state);
    Call(ctx, base, light_volume_send_update_counts, drawn, Whole{constants + 8}, uint32_t(count));
    uint32_t result = Call(ctx, base, draw_shapes, 0u, 0u, uint32_t(count));
    if (Load8(0x828C4849) != 0)
        result = Call(ctx, base, D3DDevice_BlockUntilIdle, Load32(kDevice));
    ctx.r28.u64 = saved[0];
    ctx.r29.u64 = saved[1];
    ctx.r30.u64 = saved[2];
    ctx.r31.u64 = saved[3];
    return result;
})

// Measures a text without drawing it.
//   In:  r3 the writer {.., +12 its font, .., +120 to +132 the borders, .., +152 where it is}; r6 where to put the text's
//        rectangle, or 0; r7 where to put the rectangle of the place behind it, or 0 {top, left, bottom, right}
//   Out: r3 what the writer returns
// (name unconfirmed)
H3_REPLACE_INT(8218A3B0, text_measure, {
    constexpr uint32_t kOnlyMeasure = 16;
    const uint32_t writer = ctx.r3.u32, textOut = ctx.r6.u32, behindOut = ctx.r7.u32;
    if (textOut == 0 && behindOut == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    // Begin with borders that are the wrong way round: each letter makes them larger
    const double largest = Real(0x820330B0), smallest = Real(0x820330B4);
    StoreFloat(writer + 128, largest);
    StoreFloat(writer + 120, largest);
    StoreFloat(writer + 132, smallest);
    StoreFloat(writer + 124, smallest);
    // Go through the text as if it was drawn
    Store32(writer + 4, Load32(writer + 4) | kOnlyMeasure);
    const uint32_t result = Call(ctx, base, text_place, writer);
    Store32(writer + 4, Load32(writer + 4) & ~kOnlyMeasure);
    const auto Put = [](uint32_t place, double value) { Store16(place, uint32_t(TruncateToInt32(value))); };
    if (behindOut != 0)
    {
        // One dot wide, and as high as the font goes above and below the line
        Put(behindOut + 2, Real(writer + 152));
        Put(behindOut + 6, Single(Real(writer + 152) + Real(kOne)));
        Put(behindOut, Single(Real(writer + 156) - Single(double(Short(Load32(writer + 12) + 36)))));
        Put(behindOut + 4, Single(Single(double(Short(Load32(writer + 12) + 38))) + Real(writer + 156)));
    }
    if (textOut == 0)
        return result;
    Put(textOut + 2, Real(writer + 120));
    Put(textOut + 6, Real(writer + 124));
    Put(textOut, Real(writer + 128));
    Put(textOut + 4, Real(writer + 132));
    return result;
})

// Makes the decals (pictures on surfaces, such as signs or stains) that belong to one room of the level, and notes that this is done.
//   In:  r3 {+0 which structure of the level, +1 which cluster (room) in it}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8222EFD8, cluster_make_decals, {
    const uint32_t which = ctx.r3.u32;
    uint32_t result = which;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t structure = uint32_t(int32_t(int8_t(Load8(which))));
    const uint32_t tag = TagData(Load32(Load32(Load32(kScenario) + 24) + structure * 108 + 12));
    const uint32_t cluster = Load32(tag + 184) + uint32_t(Load8(which + 1)) * 220;
    GuestFrame frame(ctx, base, 128);
    const uint32_t forward = frame.Address(0), up = frame.Address(16), matrix = frame.Address(32);
    for (int32_t i = 0; i < int32_t(Load16(cluster + 44)); ++i)
    {
        // decal {+0 which kind, +4 how it is turned, +20 where it is}
        const uint32_t decal = Load32(tag + 360) + uint32_t(Short(cluster + 42) + i) * 36;
        const uint32_t kind = Load32(Load32(kScenario) + 864) + uint32_t(Short(decal)) * 16, decalTag = Load32(kind + 12);
        if (decalTag == kNone)
            continue;
        // It is thrown against the surface, so its directions are the opposite ones
        Call(ctx, base, matrix3x3_from_quaternion, matrix, decal + 4);
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(forward + k, -Real(matrix + 24 + k));
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(up + k, -Real(matrix + k));
        result = Call(ctx, base, mark_new, 0u, kNone, decalTag, kNone, 1u, decal + 20, forward, up);
    }
    // Done with this room
    const uint32_t number = Load8(which + 1), word = kDecalClusters + uint32_t(int32_t(int8_t(Load8(which)))) * 32 + (number >> 5) * 4;
    Store32(word, Load32(word) | 1u << (number & 31));
    return result;
})

// Follows a line through the level until it hits something.
//   In:  r3 for the called function; r4 what can be hit (64 bits); r5 where it begins; r6 its direction and length;
//        r9 where to put the result {+0 what was hit, +4 how far along, 0 to 1, +8 the point, +24 where that is in the level, ..}
//   Out: r3 1 if something was hit
// (name unconfirmed)
H3_REPLACE_INT(8228AD38, line_test_with_result, {
    const uint32_t a = ctx.r3.u32, from = ctx.r5.u32, way = ctx.r6.u32, out = ctx.r9.u32;
    uint64_t what = ctx.r4.u64;
    ppc::FlushModeOff flushModeOff(ctx);
    // Nothing hit yet: the end of the line
    StoreFloat(out + 4, Real(kOne));
    Store32(out, 0);
    Store32(out + 28, 0);
    for (const uint32_t i : {20, 24, 52, 56, 60, 68, 80, 76, 72})
        Store32(out + i, kNone);
    Store8(out + 92, 255);
    // Bit 1 means the level: if none of its bits is there yet, take all of them
    if ((what & 1) != 0 && (Load32(kLineTestObjects + 4) & uint32_t(what)) == 0)
        what |= Load64(kLineTestObjects);
    uint32_t hit = 0;
    // Hidden things can't be hit
    if (!True(Call(ctx, base, object_or_parent_is_hidden, a)))
    {
        GuestFrame frame(ctx, base, 112);
        const uint32_t which = Call(ctx, base, material_flags_get_stages, uint32_t(what >> 32));
        Store32(frame.Address(4), kNone);
        Store32(frame.Address(12), out);
        hit = True(Call(ctx, base, collision_test_object_list, a, 0u, Whole{what}, which, from, way, kNone, kNone)) ? 1 : 0;
    }
    // The point, and which part of the level it is in
    const double along = Real(out + 4);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(out + 8 + i, Single(Real(way + i) * along + Real(from + i)));
    Call(ctx, base, cluster_reference_from_point, out + 24, out + 8);
    return hit;
})

// Updates a body that lies around limp (a "ragdoll").
//   In:  r3 the unit
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82387920, unit_update_limp_body, {
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), bits = Load32(data + 172);
    if ((bits & 0x210) != 0)
    {
        // Its bits say that it isn't there any more: nothing more happens
        Store8(data + 176, 0);
        Store8(data + 177, 0);
        return unit;
    }
    ppc::FlushModeOff flushModeOff(ctx);
    // Some of it is only done every 0.3 seconds
    const double ticksPerSecond = double(Short(TlsSlot(ctx, kGameTime) + 4));
    const int32_t every = TruncateToInt32(Single(ticksPerSecond * Real(0x82022518) + Real(kHalf)));
    // Only while it is really limp, and has a body in the physics
    if (Load8(data + uint32_t(Short(data + 358)) + 24) == 1 && Load32(data + 160) != kNone)
    {
        const uint32_t body = Load32(Load32(kPhysicsBodies) + 68) + (Load32(data + 160) & 0xFFFF) * 144;
        ctx.f1.f64 = Single(ToReal(Load32(body + 120)) * Real(kOneTenth));
        // Not for all units in the same tick: each has its own offset
        uint32_t offset = Call(ctx, base, schedule_work_set, unit, uint32_t(every));
        if (offset == kNone)
            offset = unit & 0xFFFF;
        Call(ctx, base, object_place_with_children, unit);
        const int32_t now = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) + offset);
        if ((every == 0 ? now : every == -1 ? 0 : now % every) == 0)
            Call(ctx, base, unit_test_resting_contact, unit, 1u);
        Call(ctx, base, ragdoll_update_joints, unit);
    }
    return Call(ctx, base, object_stick_to_partner, unit, 0x82388628u);
})

// Counts all the timers of an AI character's senses, once each tick.
//   In:  r3 the character
// (name unconfirmed)
H3_REPLACE_INT(82503B98, actor_update_sense_timers, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    // This one counts up, until it would be too large. Less than 0: it doesn't run
    if (const int32_t since = Short(actor + 1064); since >= 0 && since < 32767)
        Store16(actor + 1064, uint32_t(since + 1));
    // These count down to 0
    for (const uint32_t i : {1156, 1172, 1150})
        if (const int32_t left = Short(actor + i); left > 0)
            Store16(actor + i, uint32_t(left - 1));
    // May it move again, does it follow somebody, has it waited or hidden long enough?
    Call(ctx, base, actor_stay_time_update, handle);
    Call(ctx, base, actor_check_follow, handle);
    Call(ctx, base, actor_check_wait, handle);
    uint32_t result = Call(ctx, base, actor_cover_timer_update, handle);
    if (const int32_t count = int8_t(Load8(actor + 838)); count != -1)
        Store8(actor + 838, count == 127 ? kNone : uint32_t(count + 1));
    // An animation that it plays when its time has come
    if (Short(actor + 1144) <= 0)
        return result;
    Store16(actor + 1144, Load16(actor + 1144) - 1);
    if (Load16(actor + 1144) != 0)
        return result;
    if (const uint32_t animation = Load16(actor + 1142), unit = Load32(actor + 20); animation != 0xFFFF && unit != kNone)
    {
        GuestFrame frame(ctx, base, 32);
        const uint32_t how = frame.Address(0);
        Store8(how, Load8(actor + 1146));
        Store8(how + 1, Load8(actor + 1147));
        result = Call(ctx, base, unit_cry_if_silent, unit, kNone, animation, 2u, how);
    }
    Store16(actor + 1142, kNone);
    Store16(actor + 1144, kNone);
    Store8(actor + 1146, 0);
    Store8(actor + 1147, 0);
    return result;
})

// Works out where in the level's ways (for walking) the target of an AI character is, unless that is known.
//   In:  r3 the character; r4 what it knows about the target
// (name unconfirmed)
H3_REPLACE_INT(820C1188, target_find_way_place, {
    const uint32_t handle = ctx.r3.u32, prop = TlsElement(ctx, kProps, ctx.r4.u32, 60), tracking = Load32(prop + 20);
    ppc::FlushModeOff flushModeOff(ctx);
    // The place: from what it tracks, else from the target itself {+4 the point, +72 the answer, .., +110 it is known}
    const uint32_t place =
        tracking != kNone ? TlsElement(ctx, kTrackings, tracking, 256) + 4 : TlsElement(ctx, kTargets, Load32(prop + 12), 196) + 84;
    uint32_t result = handle;
    if (const int32_t kind = int8_t(Load8(prop + 28)); kind == 1 || kind == 2)
    {
        // Something that it sees. If that stands on the ground, its own place is enough
        const uint32_t object = Load32(prop + 16);
        result = Call(ctx, base, object_stands_still_allowed, object);
        if (True(result) || Load8(place + 110) == 0)
        {
            result = Call(ctx, base, unit_find_ground, handle, object, place);
            Store8(place + 110, 1);
            return result;
        }
    }
    if (Load8(place + 110) != 0)
        return result;
    if (True(Call(ctx, base, record_object_is_creature, Actor(ctx, handle))))
    {
        // It is a giant: the point itself
        result = Call(ctx, base, walkable_surface_at_point, place + 4);
        Store32(place + 72, result);
        Copy(place + 76, place + 4, 12);
        Store16(place + 88, kNone);
        Store16(place + 90, kNone);
    }
    else
    {
        // Look for the ground below it
        GuestFrame frame(ctx, base, 112);
        Store16(frame.Address(32), kNone);
        ctx.f1.f64 = Real(kHalf);
        result = Call(ctx, base, ground_find_along, place + 4, 0x8203AAE4u, place + 76, frame.Address(0));
        Store32(place + 72, result);
    }
    Store8(place + 110, 1);
    return result;
})

// Gets room in the game's store for data that comes and goes (such as pictures), if there is some.
//   store {+60 how large a page is (as a shift), .., +80 for each of 8 sizes the largest room that may be free, +112 the table of
//          entries, .., +124 its lock}
//   In:  r3 the store; r4 the entry that it is for, or NONE; r5 how many bytes; r6 how important it is, 0 to 7
//   Out: r3 the new block, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82141A08, page_store_allocate, {
    const uint32_t store = ctx.r3.u32, entry = ctx.r4.u32, bytes = ctx.r5.u32, important = ctx.r6.u32, lock = Load32(store + 124);
    if (lock != kNone)
        Call(ctx, base, lock_take, lock);
    // Whole pages
    const uint32_t shift = Load32(store + 60);
    uint32_t pages = ShiftRight(bytes, shift), made = kNone;
    if ((bytes & (ShiftBit(shift) - 1)) != 0)
        ++pages;
    const int32_t level = int32_t(important) <= 0 ? 0 : int32_t(important) >= 7 ? 7 : int32_t(important);
    const uint32_t largest = store + 80 + uint32_t(level) * 4;
    // If so much was already looked for in vain, don't try again. The least important ones always try
    bool tryIt = int32_t(pages) < int32_t(Load32(largest)) || level <= 0;
    if (tryIt && entry != kNone)
    {
        // The entry has to be free
        const uint32_t table = Load32(store + 112), index = entry & 0xFFFF;
        tryIt = int32_t(index) < int32_t(Load32(table + 32)) && Load16(Load32(table + 68) + Load32(table + 36) * index) == 0;
    }
    if (tryIt)
    {
        GuestFrame frame(ctx, base, 112);
        const uint32_t behind = frame.Address(4), found = frame.Address(16);
        Store32(behind, kNone);
        // Look for a place where so many pages fit, by throwing out what matters less
        if (True(Call(ctx, base, cache_find_gap, store, pages, important, found, behind, frame.Address(0))))
            made = Call(ctx, base, block_heap_take, store, entry, Load32(behind), found, pages);
        else if (int32_t(important) == level && int32_t(Load32(largest)) > int32_t(pages))
            Store32(largest, pages);
    }
    Call(ctx, base, lock_release, lock);
    return made;
})

// On what does an object stand, for the ways that AI characters walk: on a vehicle, or on the level?
//   In:  r3 the object; r4 where to put what it stands on, or 0; r5 where to put its point {x, y, z, two halves NONE}, or 0
//   Out: r3 what it stands on, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82569818, object_get_way_place, {
    constexpr uint32_t kCanBeWalkedOn = 4099;  // one bit for each type of object
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32, pointOut = ctx.r5.u32;
    // What everything is attached to
    uint32_t top = kNone;
    for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
        top = next;
    GuestFrame frame(ctx, base, 80);
    const uint32_t point = frame.Address(8), data = Data(ctx, top);
    auto isPlace = [](uint32_t what) { return (Load32(what + 1024) & 1) != 0; };
    uint32_t result = kNone;
    if ((ShiftBit(uint32_t(int32_t(int8_t(Load8(data + 154))))) & kCanBeWalkedOn) != 0 && isPlace(data))
    {
        // It knows that itself
        if (pointOut != 0)
        {
            Call(ctx, base, object_get_origin, top, point);
            Copy(pointOut, point, 12);
            Store16(pointOut + 12, kNone);
            Store16(pointOut + 14, kNone);
        }
        if (const uint32_t now = Data(ctx, top); isPlace(now))
            result = Load32(now + 1028);
    }
    else if (pointOut != 0)
    {
        // Look for it, from the object's middle
        Copy(pointOut, Data(ctx, object) + 32, 12);
        Store16(pointOut + 12, kNone);
        Store16(pointOut + 14, kNone);
        if (out == 0)
            return object;
        result = Call(ctx, base, walkable_surface_at_point, pointOut);
    }
    if (out != 0)
        Store32(out, result);
    return result;
})

// Reads what the players do with their controllers for the next tick, and sends it on.
//   In:  f1 and f2 how much time has passed
// (name unconfirmed)
H3_REPLACE_INT(82098900, players_read_actions, {
    const double passed = ctx.f1.f64, passed2 = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 560);
    const uint32_t actions = frame.Address(0);  // 116 bytes for each player at this console
    uint32_t active = 0;                        // one bit for each
    for (uint32_t user = 0; user < 4; ++user)
    {
        const uint32_t users = TlsSlot(ctx, tls::kPlayerMappingGlobals), player = Load32(users + user * 4 + 4), action = actions + user * 116;
        if (player == kNone)
            continue;
        ctx.f1.f64 = passed;
        ctx.f2.f64 = passed2;
        // From the controller to what the player wants to do, and that into the form that is sent
        Call(ctx, base, player_control_update, player, user, Load32(users + ((player & 0xFFFF) + 13) * 4));
        const uint32_t control = TlsSlot(ctx, tls::kPlayerControlGlobals) + user * 236 + 16;
        Call(ctx, base, hit_make_effect_description, control + 4, action);
        // Which weapon set its unit has
        if (const uint32_t unit = Load32(control); unit != kNone)
        {
            Store32(action, 1);
            Store8(action + 4, Load8(Data(ctx, unit) + 520));
        }
        Call(ctx, base, player_control_apply, user);
        active |= 1u << user;
    }
    // Over the network the other consoles need them, too
    if (Load8(kSimulation + 3) == 0)
        if (const uint32_t session = Load32(kSimulation + 20); Load32(session + 8) != 0)
            Call(ctx, base, simulation_send_player_actions, session, active, actions, Load32(TlsSlot(ctx, tls::kPlayerControlGlobals)));
    // When was that? The clock has only 32 bits: note when it begins again at 0
    const uint32_t now = Call(ctx, base, system_milliseconds), times = TlsSlot(ctx, tls::kMainTiming);
    const int64_t before = int64_t(Load64(times + 8));
    int64_t time = int64_t((uint64_t(before) & 0xFFFFFFFF00000000) | now);
    if (time < before)
        time = int64_t(uint64_t(time) + (uint64_t(1) << 32));
    Store64(times + 40, uint64_t(time));
    return Call(ctx, base, debug_buttons_update);
})

// Works out the planes that cut off what is drawn in a cutscene (things on their other side can't be seen), as the camera sees them.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216BD70, clip_planes_update, {
    constexpr uint32_t kPlanes = 0x82825DA0;
    // cut {+0 the plane's direction, +12 a point on it, +24 from when to +28 until when} (132 bytes); +4020 how many, +4024 the first
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t point = frame.Address(0), nothing = frame.Address(16), seen = frame.Address(32), result = frame.Address(48);
    const uint32_t matrix = frame.Address(64), cuts = TlsSlot(ctx, tls::kCinematicNow);
    const int32_t count = int32_t(Load32(cuts + 4020));
    // Planes need the matrix of the camera turned over and mirrored
    Call(ctx, base, memory_copy, matrix, Load32(kViewNow) + 260, 64u);
    Call(ctx, base, matrix4x4_transpose, matrix, matrix);
    Call(ctx, base, matrix4x4_invert, matrix, 0u, matrix);
    const int32_t now = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t cut = cuts + 4024 + uint32_t(i) * 132;
        uint32_t plane;
        if (now >= int32_t(Load32(cut + 24)) && now < int32_t(Load32(cut + 28)))
        {
            // How far is the plane from the world's middle?
            Copy(point, cut + 12, 12);
            double far = Single(Real(cut + 4) * Real(point + 4));
            far = Single(Real(cut) * Real(point) + far);
            far = Single(Real(cut + 8) * Real(point + 8) + far);
            StoreFloat(point + 12, far);
            Call(ctx, base, matrix4x3_transform_plane, Load32(kViewNow) + 140, point, seen);
            StoreFloat(seen + 12, -Real(seen + 12));
            Call(ctx, base, sub_825B3710, result, seen, matrix);
            plane = result;
        }
        else
        {
            // Not now: all zero cuts nothing
            for (uint32_t k = 0; k < 16; k += 4)
                StoreFloat(nothing + k, Real(kZero));
            plane = nothing;
        }
        // Keep it for the functions that draw
        Copy(kPlanes + uint32_t(i) * 16, plane, 16);
    }
    return Call(ctx, base, D3D_SetRenderState6bit, Load32(kDevice), 0u);
})

// Works out from where a sound comes: from its object, if it has one. Some kinds of sounds have a fixed direction around the listener
// instead.
//   In:  r3 the object, or NONE; r4 the sound's tag; r5 for the called function; r6 the place to fill in {+0 bits, .., +12 the direction,
//        .., +40 a speed}
//   Out: r3 1 if there is a place
// (name unconfirmed)
H3_REPLACE_INT(821FF678, sound_get_place, {
    const uint32_t object = ctx.r3.u32, tag = ctx.r4.u32, place = ctx.r6.u32;
    // The place of the object. It fails if the object is hidden, for example
    if (object != kNone && !True(Call(ctx, base, object_sound_find_place)))
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    // The angle belongs to its kind. The lower bits say what of it counts
    const uint32_t entry = Load32(Load32(kSoundTags) + 16) + uint32_t(Short(TagData(tag) + 12)) * 68, turn = entry + 52;
    if ((Load32(turn) & 7) == 0 || turn == 0 || (Load32(turn) & 1) == 0)
        return 1;
    Store16(place, Load16(place) | 1);
    Copy(place + 40, kZeroVector, 12);
    Copy(place + 12, kForward, 12);
    // Turn it around the axis that points up: that needs the angle's sine and cosine
    ctx.f1.f64 = Real(turn + 4);
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = Real(turn + 4);
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64), zero = Real(kZero);
    const double x = Real(place + 12), y = Real(place + 16), z = Real(place + 20);
    // The original's general formula, with an axis of (0, 0, 1) put in
    const double zeroZ = Single(z * zero), acrossZ = Single(y * zero - Single(x * zero));
    const double acrossX = Single(zeroZ - y), acrossY = Single(x - zeroZ);
    StoreFloat(place + 20, Single(z * cosine + Single(acrossZ * sine)));
    StoreFloat(place + 12, Single(x * cosine + Single(acrossX * sine)));
    StoreFloat(place + 16, Single(y * cosine + Single(acrossY * sine)));
    return 1;
})

// Sends all vertex shader constants that have changed to the graphics chip. Rows that lie side by side go into one command.
//   In:  r3 the chip's state (+48 where the next command goes, +52 and +56 where the room ends); r4 one bit for each row that has
//        changed, from the highest bit on
// (name unconfirmed)
H3_REPLACE_INT(8214FE28, device_send_extra_constants, {
    constexpr uint32_t kWords = 4;  // one row
    const uint32_t device = ctx.r3.u32;
    uint64_t changed = ctx.r4.u64;
    uint32_t result = 3, place = Load32(device + 48), rows = device + 10268, chipRegister = 9096;
    if (place > Load32(device + 56))
        place = Call(ctx, base, device_begin_command_part, device);
    // First wait until the chip doesn't use the old ones any more
    const uint32_t wait[] = {8199, Load32(device + 10396), 2609, 0x10000, 0x10A2F, 0, 4096, 0xC0043C00, 3, 2609, 0, 0x80000000, 8};
    for (const uint32_t word : wait)
        Store32(place += 4, word);
    Store32(device + 48, place);
    do
    {
        // Go to the next one that has changed, and count how many follow directly
        const uint32_t skip = uint32_t(std::countl_zero(changed));
        changed = ShiftLeft64(changed, skip);
        chipRegister += skip * kWords;
        rows += skip * kWords * 4;
        const uint32_t run = uint32_t(std::countl_zero(~changed)), words = run * kWords;
        if (place + words * 4 + 4 >= Load32(device + 52))
        {
            // Not enough room: this function gets more
            place = result = Call(ctx, base, device_write_registers, device, place, chipRegister, rows, words, kWords);
            rows += words * 4;
            changed = ShiftLeft64(changed, run);
        }
        else
        {
            // An empty command, if needed, so that the rows begin at a multiple of 8
            Store32(place + 4, 0x80000000);
            place += place & 7;
            place += 4;
            // How many words, and where in the chip they go
            Store32(place, (words - 1) << 16 | chipRegister);
            for (uint32_t i = 0; i < run; ++i)
            {
                const uint64_t first = Load64(rows + 4), second = Load64(rows + 12);
                Store64(place + 4, first);
                Store64(place + 12, second);
                rows += 16;
                place += 16;
                changed <<= 1;
            }
        }
        chipRegister += words;
    } while (changed != 0);
    Store32(device + 48, place);
    return result;
})

// Sets a texture (a picture that is drawn onto surfaces) for one of the chip's 26 places.
//   In:  r3 the chip's state; r4 which place; r5 the texture, 0 = none; r6 the bit that says that this place has changed (64 bits)
// (name unconfirmed)
H3_REPLACE_INT(82167A60, device_set_texture, {
    const uint32_t device = ctx.r3.u32, which = ctx.r4.u32, texture = ctx.r5.u32, place = device + (which + 3134) * 4;
    const uint64_t changedBit = ctx.r6.u64;
    const uint32_t old = Load32(place);
    uint32_t result = device;
    if (texture != 0)
    {
        // The six words that the chip reads. Some of their bits come from the texture, the others from how it is read (stay)
        const uint32_t settings = device + (which + 48) * 24;
        auto mix = [](uint32_t ofTexture, uint32_t before, uint32_t stay) { return (ofTexture & ~stay) | (before & stay); };
        const uint32_t sizes = Load32(texture + 44);  // among others the smallest and largest of its smaller copies ("mipmaps")
        const uint32_t first = mix(Load32(texture + 28), Load32(settings), 0x003FFC00);
        const uint32_t image = mix(ChipAddress(Load32(texture + 32)), Load32(settings + 4), 0x00000800);
        const uint32_t third = Load32(texture + 36), fourth = mix(Load32(texture + 40), Load32(settings + 12), 0x7FF80000);
        const uint32_t copies = mix(ChipAddress(Load32(texture + 48), 0x1FFFFE00), Load32(settings + 20), 0x000001FF);
        uint32_t fifth = mix(sizes, Load32(settings + 16), 0xFFFFFC03);
        Store32(settings + 8, third);
        Store32(settings + 16, fifth);
        Store32(settings, first);
        Store32(settings + 4, image);
        Store32(settings + 12, fourth);
        Store32(settings + 20, copies);
        // Which copies may be used: what the texture has, but also not outside of what was set for this place
        const uint32_t least = Load8(device + which + 11942), most = Load8(device + which + 11968);
        const uint32_t its = Load32(texture + 44), from = its >> 2 & 15, to = its >> 6 & 15;
        result = (sizes >> 2 & 15) > least ? from : least;
        fifth = mix(result << 2, fifth, ~0x3Cu);
        Store32(settings + 16, fifth);
        fifth = mix((to < most ? to : most) << 6, fifth, ~0x3C0u);
        Store32(settings + 16, fifth);
        Store64(device + 24, Load64(device + 24) | changedBit);
    }
    // Note which texture is there now
    Store32(place, texture);
    if (old == 0)
        return result;
    // The one that was there before: note until when the chip still needs it
    if (const uint32_t fence = Load32(device + 10908); fence != 0)
        Store32(old + 8, fence);
    else if ((Load32(device + 10912) & Load32(old)) != 0)
    {
        // While a list of commands is recorded: note it there. One bit is left from whatever was on the stack
        uint32_t entry = Load32(device + 13508);
        if (entry >= Load32(device + 13512))
            entry = Call(ctx, base, sub_825AA870, device);
        GuestFrame frame(ctx, base, 96);
        const uint32_t word = (Load32(frame.Address(0)) & 0x80000000) | old >> 2;
        Store64(entry, uint64_t(word) << 32 | 0xFFFFFFFF);
        Store32(device + 13508, entry + 8);
        return entry;
    }
    return result;
})

// Fills the picture "depth_stencil_fill" (8) from one that the rasterizer keeps for this: the shader copies it point by point.
// (name unconfirmed)
H3_REPLACE_INT(8216D2B8, depth_stencil_fill_draw, {
    // The shader for this
    const uint32_t ready = Call(ctx, base, device_choose_own_shader, shaders::kPixelCopy, vertex_types::kScreen, 0u,
        entry_points::kDefault);
    if (!True(ready))
        return ready;
    // Don't mix colors
    if (Load32(kBlendWay) != 0)
    {
        Store32(kBlendWay, 0);
        Call(ctx, base, device_set_blend_enable, Load32(kDevice), 0u);
    }
    Call(ctx, base, rasterizer_set_depth_mode, 2u);
    Call(ctx, base, stencil_choose_way, 0u);
    Call(ctx, base, device_set_rectangle, 0u);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    Call(ctx, base, device_set_low_precision_blend_all);
    // Draw into that picture only
    Call(ctx, base, render_target_choose, 0u, surfaces::kDepthStencilFill);
    Call(ctx, base, render_target_choose, 1u, surfaces::kNone);
    Call(ctx, base, depth_target_choose, surfaces::kNone);
    Call(ctx, base, renderer_rechoose_targets);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 1u);
    // The picture to copy: number 9 of the rasterizer's own ones
    GuestFrame frame(ctx, base, 48);
    const uint32_t found = frame.Address(0), picture = frame.Address(4), none = frame.Address(8);
    const uint32_t tag = Load32(Load32(kGameGlobalsTag) + 1272);
    Call(ctx, base, bitmap_reference_get_image_texture, found, tag != kNone ? TagData(tag) : 0u, 9u);
    Store32(picture, Load32(found));
    Call(ctx, base, device_choose_texture, 0u, picture);
    Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
    Call(ctx, base, texture_set_edge_mode, 0u, 1u);
    // How large the picture is, then draw over all of it
    const uint32_t wide = Call(ctx, base, surface_get_size_at_68, 8u), high = Call(ctx, base, surface_get_size_at_72, 8u);
    Call(ctx, base, device_draw_whole_picture, wide, high);
    // All colors again, and no picture
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    Store32(none, kNone);
    return Call(ctx, base, device_choose_texture, 0u, none);
})

// Takes an object off the one that it is attached to. It keeps the speed that it had there.
//   In:  r3 the object
// (name unconfirmed)
H3_REPLACE_INT(8231B998, object_detach, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), parent = Load32(data + 16);
    const bool isInWorld = True(Call(ctx, base, object_root_has_flag_40, parent));
    // The parent's bone that it was fixed to
    const uint32_t parentData = Data(ctx, parent);
    const uint32_t bone = uint32_t(Byte(data + 20)) * 52 + uint32_t(Short(parentData + 316)) + parentData;
    // Take it out of the map, let go of the parent, put it where the bone was, and back into the map
    if (isInWorld)
        Call(ctx, base, object_update_lights, object, 1u, 0u, 0u, 0u);
    Call(ctx, base, object_let_go_of_parent, object);
    Call(ctx, base, object_move_out_of, object, bone);
    if (isInWorld)
        Call(ctx, base, object_connect_to_map, object, 1u, 0u);
    // Unless it is hidden, or of type 7, it is in the world for itself now
    if ((Load32(data + 172) & 0x100) == 0 && (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & 0x80) == 0)
        Call(ctx, base, object_wake_physics, object);
    GuestFrame frame(ctx, base, 112);
    const uint32_t turning = frame.Address(0), speed = frame.Address(16);
    // It goes on as fast as the parent, and takes part in everything again
    Call(ctx, base, object_get_velocities, parent, speed, turning);
    Call(ctx, base, object_set_velocities_and_wake, object, speed, turning);
    Call(ctx, base, object_set_active, object);
    Call(ctx, base, object_wake, object);
    Call(ctx, base, object_set_fixed_in_physics, object, 0u);
    Store32(data + 4, Load32(data + 4) & ~0x04000000u);
    Store8(data + 215, kNone);
    // Tell the one that everything there is attached to
    uint32_t top = kNone;
    for (uint32_t next = parent; next != kNone; next = Load32(Data(ctx, next) + 16))
        top = next;
    return Call(ctx, base, object_inherit_root_slot_flags, top, object);
})

// An AI character looks for its target: at the place where it should be, or for a moment longer at the target itself.
//   In:  r3 the character; r4 its state (+40 the direction to look in otherwise)
// (name from the game's own list of behaviors: "avoid")
H3_REPLACE_INT(8252B988, behavior_avoid_act, {
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t tracking = 0;
    // What does it know about its target?
    if (Load32(actor + 1196) != kNone)
        tracking = Call(ctx, base, prop_reference_get_visibility_record, Load32(actor + 1196));
    GuestFrame frame(ctx, base, 80);
    const uint32_t place = frame.Address(0);
    ctx.f1.f64 = Real(kOne);
    // Is there a place that is worth looking at?
    const uint32_t foundWayAround = Call(ctx, base, actor_find_way_around, handle, ctx.r4.u32, place);
    if (True(foundWayAround))
    {
        // Yes: go there
        Store8(actor + 1568, 1);
        Copy(actor + 1576, place, 12);
    }
    // No: at least be this wary
    else if (Short(actor + 2102) < 5)
        Store16(actor + 2102, 5);
    if (tracking != 0)
    {
        // Did it see it less than one second ago?
        const uint32_t clock = TlsSlot(ctx, kGameTime);
        const int32_t ago = int32_t(Load32(clock + 12) - Load32(tracking + 16));
        if (ago < TruncateToInt32(Single(Single(double(Short(clock + 4))) + Real(kHalf))))
        {
            Store8(actor + 1636, 1);
            Store8(actor + 1627, 1);
            LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
            return foundWayAround;
        }
    }
    // Otherwise look in the direction that was chosen before
    LookAtVector(actor, wishes::kAimsAndTurns, wishes::kDirection, state + 40);
    Store16(actor + 1536, 2);
    Store32(actor + 1540, 6);
    Store8(actor + 1627, 1);
    return foundWayAround;
})

// Reads a list of data blocks that came over the network. Everything in it is checked, because it could be broken.
//   list {+0 it is in use, +12 how many, +16 how many bytes in total, +20 the first, +24 the last}
//   block {+0 its kind, +4 the next, +8 how many bytes, +12 where they are}
//   In:  r3 the list; r4 the bits that came
//   Out: r3 1 if all is right
// (name unconfirmed)
H3_REPLACE_INT(820A5E58, block_list_read, {
    constexpr uint32_t kMostBlocks = 4096, kMostBytes = 131072, kKinds = 11;
    const uint32_t list = ctx.r3.u32, stream = ctx.r4.u32;
    for (uint32_t i = 4; i < 28; i += 4)
        Store32(list + i, 0);
    Store8(list, 1);
    // How many blocks, and how many bytes in all. More than possible: broken
    const uint32_t blocks = Call(ctx, base, bitstream_read_bits, stream, 12u), total = Call(ctx, base, bitstream_read_bits, stream, 17u);
    if (blocks > kMostBlocks || total > kMostBytes)
        return 0;
    GuestFrame frame(ctx, base, 96);
    const uint32_t made = frame.Address(0);
    uint32_t good = 1;
    for (int32_t i = 0; i < int32_t(blocks) && good != 0; ++i)
    {
        // Each block says first what it is and how long
        const uint32_t kind = Call(ctx, base, bitstream_read_bits, stream, 4u), bytes = Call(ctx, base, bitstream_read_bits, stream, 10u);
        Store32(made, 0);
        uint32_t block = 0;
        if (kind <= kKinds && kind != 0 && int32_t(bytes) > 0)
        {
            Call(ctx, base, block_list_add, list, bytes, made);
            block = Load32(made);
        }
        if (block == 0)
        {
            good = 0;
            break;
        }
        Store32(block, kind);
        // Then its content
        Call(ctx, base, bitstream_read_raw, stream, Load32(block + 12), Load32(block + 8) * 8);
        if (Load8(list) == 0)
            continue;
        // At the end of the chain
        const uint32_t last = Load32(list + 24);
        Store32(last == 0 ? list + 20 : last + 4, block);
        Store32(list + 24, block);
        Store32(list + 12, Load32(list + 12) + 1);
        Store32(list + 16, Load32(list + 16) + Load32(block + 8) + 16);
    }
    // Is it as many as was said at the beginning?
    if (blocks != Load32(list + 12))
        good = 0;
    return total == Load32(list + 16) ? good : 0;
})

// Is an object to be drawn in this view, and can the graphics chip draw it in the short way?
//   In:  r3 the view; r4 the object; r5 to r7 and r9 for the called functions; r7 where to put whether it can be done the short
//        way; r8 where to put whether it is large enough; r10 its description {+1 bits, +4 its middle, +16 its radius}
//   Out: r3 1 if it is to be drawn
// (name unconfirmed)
H3_REPLACE_INT(82159590, view_should_draw_object, {
    constexpr uint32_t kOwnPlace = 0x2FC64, kViewBits = 0x2FC4C;  // in the view's own data
    const uint32_t view = ctx.r3.u32, object = ctx.r4.u32, which = ctx.r5.u32, a = ctx.r6.u32, shortWayOut = ctx.r7.u32;
    const uint32_t largeOut = ctx.r8.u32, b = ctx.r9.u32, description = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t middle = frame.Address(8);
    // Its sphere, from the description or from the object as it is now
    double radius = Real(description + 16);
    uint32_t from = description + 4;
    if (Load32(Load32(view) + kOwnPlace) != 0)
    {
        const uint32_t data = Data(ctx, object);
        radius = Real(data + 76);
        from = data + 64;
    }
    const uint32_t x = Load32(from), y = Load32(from + 4), z = Load32(from + 8);
    auto putMiddle = [&] {
        Store32(middle, x);
        Store32(middle + 4, y);
        Store32(middle + 8, z);
    };
    putMiddle();
    ctx.f1.f64 = radius;
    // Is it in front of the camera, and not behind a wall?
    const uint32_t seen = Call(ctx, base, view_test_ball, view, middle, which, uint32_t(int32_t(int16_t(which))), 0u, b, a, shortWayOut);
    // Some views draw everything
    const uint32_t draw = True(seen) || (Load32(Load32(view) + kViewBits) & 0x40) != 0 ? 1 : 0;
    const uint32_t shortWay = ~uint32_t(Load8(description + 1)) >> 1 & 1, viewData = Load32(view);
    const bool ownPlace = Load32(viewData + kOwnPlace) != 0;
    Store8(shortWayOut, shortWay);
    if (ownPlace || shortWay == 0)
        return draw;
    if (draw == 0)
    {
        // It isn't seen, but maybe its shadow is: how large would it be? Three times the size, to be sure
        putMiddle();
        ctx.f1.f64 = Single(radius * Real(0x820242D4));
        Store8(largeOut, Call(ctx, base, windows_test_ball, viewData, which, middle, ctx.r6.u32, frame.Address(0)));
    }
    else
        Store8(largeOut, 1);
    return draw;
})

// Removes objects that nobody needs until there is room again: first those that matter least.
// (name unconfirmed)
H3_REPLACE_INT(8225E758, garbage_make_room, {
    // Are objects still missing room, and how many of the two kinds of room are short?
    auto howShort = [&] { return int32_t(Call(ctx, base, physics_memory_get_pressure)); };
    int32_t need = howShort();
    int32_t kind = True(Call(ctx, base, pools_have_large_block)) ? 0 : 1;
    if (kind < 7 && need >= 2)
    {
        for (; kind < 7 && need >= 2; ++kind)
        {
            uint32_t removed = 0;  // counted anew for each kind
            if (need >= 3)
                Call(ctx, base, physics_write_statistics);
            need = howShort();
            // Three rounds, each one less careful than the one before
            for (int32_t round = 0; round < 3 && need >= 2; ++round)
            {
                const uint32_t onlyFar = kind != 0 ? round == 2 : round == 0, alsoSeen = round > 1 ? 1 : 0;
                int32_t inThisRound = 0;
                auto removeOne = [&] {
                    return True(Call(ctx, base, physics_remove_one_object, uint32_t(kind), onlyFar, alsoSeen, kNone));
                };
                while (removeOne())
                {
                    const uint32_t stillShort = Call(ctx, base, pools_have_large_block);
                    need = howShort();
                    if (need < 2)
                        break;
                    if (kind == 0 && !True(stillShort))
                    {
                        round = 3;  // this kind is fine now
                        break;
                    }
                    ++removed;
                    ++inThisRound;
                    // Now and then the rest of the game has to go on, or it would look as if it hangs
                    if (int32_t(removed) % 32 == 0)
                    {
                        Call(ctx, base, physics_restart);
                        need = howShort();
                    }
                    if (inThisRound > 1024)
                    {
                        Call(ctx, base, physics_write_statistics);
                        break;
                    }
                }
            }
        }
    }
    Store32(0x82EB6AA4, 0);
    return ctx.r3.u32;
})

// Removes one object from the lists of things that lie around, from the list with the most.
//   In:  r3 which ones count; r4 the lists {+4 how many, +8 the first: {+0 how full, +4 its handle} (32 bytes each)};
//        r6 where to put 1 if one was removed
//   Out: r3 the same
// (name unconfirmed)
H3_REPLACE_INT(82363E90, garbage_remove_one, {
    constexpr uint32_t kCompareFullness = 0x82363638;
    const uint32_t which = ctx.r3.u32, lists = ctx.r4.u32, removedOut = ctx.r6.u32, first = lists + 8;
    Store8(removedOut, 0);
    if (int32_t(Load32(lists + 4)) <= 0)
        return 0;
    // Note how many are in each. The number goes into the upper half, so that they can be sorted by it
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(lists + 4)); ++i)
    {
        const uint32_t entry = first + i * 32, handle = Load32(entry + 4);
        if (handle == kNone)
            Store32(entry, 0);
        else
        {
            const uint32_t list = TlsElement(ctx, tls::kRecyclingGroups, handle, 20);
            Store16(entry, 0);
            Store32(entry, uint32_t(Load16(list + 2)) << 16 | Load32(entry));
        }
    }
    // Sort them, the fullest first
    if (const int32_t count = int32_t(Load32(lists + 4)); count > 1)
        Call(ctx, base, crt_sort, first, uint32_t(count), 32u, kCompareFullness);
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    uint32_t object = kNone;
    // From the fullest on: take the first list in which there is one that may go, and there the oldest
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(lists + 4)) && object == kNone; ++i)
    {
        if (const uint32_t handle = Load32(first + i * 32 + 4); handle != kNone)
            object = Call(ctx, base, garbage_choose_oldest, which, TlsElement(ctx, tls::kRecyclingGroups, handle, 20), now);
    }
    // Nothing may go
    if (object == kNone)
        return 0;
    // Remove it from the game, take it off its list, and clean up
    Call(ctx, base, object_wake_neighbors, object, 0u);
    Call(ctx, base, object_recycling_candidate_set, object, 0u, kNone);
    Call(ctx, base, object_delete_at_once, object);
    Store8(removedOut, 1);
    return 1;
})

// Does an AI character walk on a way that its squad was told to take, and may it leave that?
//   In:  r3 the character; r4 where it is
// (name unconfirmed)
H3_REPLACE_INT(825160A8, actor_check_ordered_way, {
    const uint32_t handle = ctx.r3.u32, where = ctx.r4.u32, actor = Actor(ctx, handle), squad = Load32(actor + 48);
    if (squad == kNone)
        return handle;
    // Only for one that follows such a way now (+1445), or is ready to fight
    const bool follows = Load8(actor + 1445) != 0 && Load8(actor + 831) == 0, isReady = Short(actor + 1448) == 2;
    if (!isReady && !follows)
        return handle;
    // Go through all tasks of its squad, and stop at the first one that has a place for it
    const uint32_t a = Call(ctx, base, actor_mobility_get, handle), b = Call(ctx, base, actor_get_squad_role_value, handle);
    GuestFrame frame(ctx, base, 112);
    const uint32_t search = frame.Address(0);  // {+0 the kind, +4 one part, +8 which, +10 the other, .., +24 its data}
    Call(ctx, base, firing_places_begin, search, uint32_t(int32_t(int16_t(squad))), b, a, 0u, kNone);
    bool mustFollow = false;
    uint32_t mark = 0, result;
    while (int16_t(result = Call(ctx, base, ai_group_iterator_next, search)) != -1)
    {
        result = Call(ctx, base, zone_area_contains_firing_position, uint32_t(Load16(search + 10)), uint32_t(Load16(search + 4)), where);
        if (!True(result))
            continue;
        // Kind 2 comes from a task of the AI's objectives, which has a rule for this place: 1 = it has to stay on it
        if (Load16(search) == 2)
        {
            const uint32_t rule = Load32(Load32(search + 24) + 4) + uint32_t(Short(search + 8)) * 10;
            mark = Load16(rule + 2) & 1;
            mustFollow = Load16(rule) == 1;
        }
        break;
    }
    // Note the result
    if (follows && !mustFollow)
        Store8(actor + 1445, 0);
    if (isReady)
        Store8(actor + 1446, mark);
    return result;
})

// Steers a plane (of the kind "human plane"): its angle follows the one that the driver wants.
//   In:  r3 its state {.., +4 for the called function, +12 the angle that it wants, +16 the angle that it has}; r4 the vehicle
// (name unconfirmed)
H3_REPLACE_INT(820F0BD0, plane_update_steering, {
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32, data = Data(ctx, vehicle);
    const uint32_t steering = Load32(TagData(Load32(data)) + 812);
    ppc::FlushModeOff flushModeOff(ctx);
    // Does it boost now?
    Call(ctx, base, unit_update_boosting_flag, vehicle, 0u);
    // More arguments than there are registers: the rest goes on the stack
    GuestFrame frame(ctx, base, 80);
    Store32(frame.Address(36), state);
    Store32(frame.Address(44), state + 4);
    Store32(frame.Address(4), steering + 16);
    Store32(frame.Address(28), 0);
    Store8(frame.Address(23), 0);
    Store8(frame.Address(15), 0);
    ctx.f1.f64 = Real(data + 496);
    ctx.f2.f64 = Real(data + 500);
    const uint32_t result = Call(ctx, base, vehicle_steer_towards, vehicle, data + 96, data + 108, vehicle, data, 0u, 0u, steering);
    const double wanted = ctx.f1.f64, one = Real(kOne), least = Real(kOneTenth);
    StoreFloat(state + 12, wanted);
    // How quickly it reacts, from a tenth to all at once
    double react = Single(one - Real(steering + 68));
    react = !(react > least) ? least : !(react < one) ? one : react;
    // The most that it can turn. (Almost) no limit in the tag means: the game's own
    const double limitInTag = Real(steering + 72), rest = Single(limitInTag - Real(kAlmostNothing));
    const double chosen = Real(rest < Real(kZero) ? 0x820585D0 : 0x820585D4);
    const double most = chosen >= 0.0 ? limitInTag : Real(0x8279DCF0);
    // A step from the angle that it has to the one that it wants
    const double has = Real(state + 16), difference = Single(wanted - has), least2 = -most;
    const double atLeast = difference > least2 ? difference : least2, step = !(atLeast < most) ? most : atLeast;
    StoreFloat(state + 16, Single(step * react + has));
    return result;
})
