// More small functions from many places: animations, the network session, particles, effects, the first-person camera,
// paths of actors.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(820844F0, active_session_find);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82088CD0, player_mapping_get_appearance);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
PPC_EXTERN_FUNC(sub_820AB8A0);  // hs_thread_return
H3_GAME_FUNCTION(820B7EB8, actor_get_destination_radius);
H3_GAME_FUNCTION(820B8070, object_get_aim_point);
H3_GAME_FUNCTION(820B8188, point_to_marker_point_vector);
PPC_EXTERN_FUNC(sub_820D4F60);  // ai_reference_search_begin
PPC_EXTERN_FUNC(sub_820D5040);  // squad_actors_iterator_next
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);
H3_GAME_FUNCTION(820DB4C8, animation_state_record_clear);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(82102240, object_get_definition_of_record);
H3_GAME_FUNCTION(821105C0, light_get_shape);
H3_GAME_FUNCTION(821215C8, object_animation_find_current);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(8217C6B0, projected_light_describe);
H3_GAME_FUNCTION(8218A520, text_place);
H3_GAME_FUNCTION(8218ECD8, vector3d_turn_part_toward);
H3_GAME_FUNCTION(82191C80, menu_picture_prepare);
H3_GAME_FUNCTION(8222AE28, glass_break_piece);
H3_GAME_FUNCTION(82239C80, transform_matrix_build);
H3_GAME_FUNCTION(8223AFA0, effect_get_node_matrix);
PPC_EXTERN_FUNC(sub_8224DAC0);  // script_arguments_evaluate
H3_GAME_FUNCTION(8228E7A8, animation_find);
H3_GAME_FUNCTION(8229F7C0, engine_get_shared_entry);
H3_GAME_FUNCTION(822FA908, animation_channel_reset);
H3_GAME_FUNCTION(822FB998, animation_channel_get_duration);
H3_GAME_FUNCTION(822FD128, mixing_board_initialize);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(8237D8B0, action_leap_anticipation_ended);
H3_GAME_FUNCTION(823B2C80, own_report_get);
H3_GAME_FUNCTION(823B2D08, own_report_set);
H3_GAME_FUNCTION(823C0F48, controller_get_network_value);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823D1FB0, shared_object_note_change);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(82455920, rasterizer_buffer_flush);
H3_GAME_FUNCTION(824613F0, decal_delete);
H3_GAME_FUNCTION(82515870, actor_has_arrived);
H3_GAME_FUNCTION(825182D8, actor_check_target_reached);
H3_GAME_FUNCTION(82556040, actor_clump_list_objects);
H3_GAME_FUNCTION(82556108, clump_rate_target);
H3_GAME_FUNCTION(8257FBE8, text_expand_commands);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    // An element of the data array at Load32(global), `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }

    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kActors, handle, 2700); }

    // The network session the manager (0x82F11308) has established, or 0.
    uint32_t EstablishedSession()
    {
        // The network code isn't up
        if (Load8(kLifeCycle) == 0)  // the network games: whether there are any, +88 the first
            return 0;
        // The state of a session: 4 to 9 is a game that runs, or is just ending
        uint32_t session = Load32(kLifeCycle + 88), state = Load32(session + 0x679F8);
        return state >= 4 && state < 10 ? session : 0;
    }

    // The established session sub_820844F0 finds, or 0.
    uint32_t FindSession(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction find)
    {
        GuestFrame frame(ctx, base, 16);
        // The function writes the session's address to the stack
        uint32_t found = frame.Address(0);
        Store32(found, 0);
        if (!True(Call(ctx, base, find, found)))
            return 0;
        uint32_t session = Load32(found), state = Load32(session + 0x679F8);
        return state >= 4 && state < 10 ? session : 0;
    }

    void Copy12(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }

    constexpr uint32_t kIdentity = 0x8203AAC8;  // a matrix that changes nothing: size 1, not turned, not moved
}

// Notes which parts of the state of a match's rules have changed, so that the other consoles get them. Only the host does that, and not in a film.
//   In:  r3 changes: one bit for each part (what they mean depends on the kind of game)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823A97C0, engine_state_note_change, {
    uint32_t changes = ctx.r3.u32;
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) != simulation::kHost)
        return changes;
    uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (True(isPlayback))
        return isPlayback;
    // The entry in the table of shared things that stands for the rules
    uint32_t entry = Call(ctx, base, engine_get_shared_entry);
    if (entry == kNone)
        return entry;
    // +4 of the entry (16 bytes) is the shared thing itself
    uint32_t shared = Load32(Load32(objects::TlsSlot(ctx, tls::kNetworkEntities) + 68) + ((entry << 4) & 0x000FFFF0) + 4);
    return shared != kNone ? Call(ctx, base, shared_object_note_change, shared, kNone, changes) : shared;
})

// Gives the rules of the match that the session plays or will play.
//   In:  nothing
//   Out: r3 = the address of the rules {.., +20 their name, .., +260 bit 0: with teams}, or 0 when none are chosen
// (name unconfirmed)
H3_REPLACE_INT(823B5178, active_session_get_rules, {
    uint32_t session = FindSession(ctx, base, active_session_find);
    // Flag 1 says that it is known, and the byte after it that there is one
    return session != 0 && (Load32(session + 31504) & 1) != 0 && Load8(session + 31508) != 0 ? session + 31512 : 0u;
})

// Gives the film that the session shows, or has chosen to show.
//   In:  nothing
//   Out: r3 = its address, or 0 when it isn't known
// (name unconfirmed)
H3_REPLACE_INT(823B5238, active_session_get_film, {
    uint32_t session = FindSession(ctx, base, active_session_find);
    // Flag 1 of the word before it says that it is known
    return session != 0 && (Load32(session + 20232 + 0x30338) & 1) != 0 ? session + 20232 + 0x3033C : 0u;
})

// Whether another console in the session isn't fully connected yet.
//   In:  r3 session
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823CFC80, network_session_has_waiting_peer, {
    uint32_t session = ctx.r3.u32, state = Load32(session + 0x679F8), peers = session + 32;
    if (state < 4 || state >= 10)
        return 0;
    // Go through the consoles that are there (280 bytes each), and leave out the host. State 8 is connected
    for (uint32_t peer = Call(ctx, base, bit_vector16_first_set, peers); peer != kNone; peer = Call(ctx, base, bit_vector16_next_set, peers,
        peer))
    {
        if (peer != Load32(peers + 19060) && Load32(peers + peer * 280 + 76) != 8)
            return 1;
    }
    return 0;
})

// Finds where a place on the screen is, seen as a direction.
//   In:  r3 view {the directions of its four corners, then +96, +104 and +108}; f1 and f2 how far across and down;
//        r6 where to put x and y
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8249B610, projection_get_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t projection = ctx.r3.u32, out = ctx.r6.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64;
    GuestFrame frame(ctx, base, 96);
    uint32_t between = frame.Address(0), bottom = frame.Address(16), top = frame.Address(32);
    // Go along the upper edge, along the lower edge, and then from one to the other
    Call(ctx, base, vector3d_turn_part_toward, projection, projection + 16, 0u, top);
    ctx.f1.f64 = f1;
    Call(ctx, base, vector3d_turn_part_toward, projection + 48, projection + 32, 0u, bottom);
    ctx.f1.f64 = f2;
    Call(ctx, base, vector3d_turn_part_toward, top, bottom, 0u, between);
    uint32_t result = Call(ctx, base, vector3d_normalize, between);
    // Divide by the depth: that is what makes things that are far away smaller
    double depth = Single(Real(projection + 96) + Real(between + 8));
    double y = Single(Real(projection + 108) * Real(between + 4)), x = Single(Real(projection + 104) * Real(between));
    StoreFloat(out + 4, Single(y / depth));
    StoreFloat(out, Single(x / depth));
    return result;
})

// Works out in which direction an actor has to look for the next point of its path.
//   In:  r3 actor {+1899 which point (28 bytes each), +2056 the direction}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(825157B0, actor_path_direction_update, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    GuestFrame frame(ctx, base, 48);
    uint32_t from = frame.Address(0);
    uint32_t near = Load8(actor + 825);
    Store32(actor + 1720, Load32(actor + 1720) | 1);
    // From the aiming point of its vehicle or body, or from where it stands
    if (near == 0)
        Copy12(from, actor + 856);
    else
    {
        uint32_t object = Load32(actor + 904);
        Call(ctx, base, object_get_aim_point, object != kNone ? object : Load32(actor + 20), from);
    }
    // The present point of the path
    uint32_t goal = actor + 1836 + uint32_t(int32_t(int8_t(Load8(actor + 1899)))) * 28 + 76;
    return Call(ctx, base, point_to_marker_point_vector, from, goal, actor + 2056);
})

// Chooses the animation for a mode, a weapon and a name, and takes a similar one if there is none.
//   In:  r3 where to put {graph, index}; r4 animation state {+136 mode, +140 weapon}; r5 mode; r6 weapon; r7 name
//   Out: r3 as it came; both are NONE when there is none
// (name unconfirmed)
H3_REPLACE_INT(8228E8C0, animation_choose, {
    uint32_t out = ctx.r3.u32, state = ctx.r4.u32, mode = ctx.r5.u32, weapon = ctx.r6.u32, name = ctx.r7.u32;
    Store16(out, kNone);
    Store16(out + 2, kNone);
    // 226 is "any": use what the object does now
    if (mode == names::kCurrent || mode == kNone)
        mode = Load32(state + 136);
    if (weapon == 226 || weapon == kNone)
        weapon = Load32(state + 140);
    GuestFrame frame(ctx, base, 64);
    uint32_t found = Call(ctx, base, animation_find, frame.Address(0), state, mode, weapon, name);
    uint32_t graph = Load16(found), index = Load16(found + 2);
    Store16(out + 2, index);
    Store16(out, graph);
    // 0x8000 and up is a negative index: none. Ask the other function
    if (index < 0x8000)
        return out;
    found = Call(ctx, base, object_animation_find_current, frame.Address(0), state, mode, weapon, name);
    graph = Load16(found);
    index = Load16(found + 2);
    Store16(out, graph);
    Store16(out + 2, index);
    return out;
})

// Each tick while a character gets ready for a long jump: when the animation for that is nearly over, the jump itself can follow.
//   In:  r3 unit; r4 the jump
//   Out: r3 = 1 when it is over, else 0
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(8237D7F0, action_leap_anticipation_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t unit = ctx.r3.u32;
    uint32_t known = Call(ctx, base, motor_find_slot_of_action, unit);
    // None is playing
    if (known == 0)
        return 1;
    uint32_t channel = Call(ctx, base, object_get_definition_of_record, unit, known);
    // Which speed does it play at? 0 when it doesn't
    double speed = Real(0x8202251C);  // 0.0
    if (Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 0x8000)
        speed = Real(channel + 28);
    Call(ctx, base, animation_channel_get_duration, channel);
    // How long is it at that speed?
    if (!(Single(ctx.f1.f64 * speed) > Real(0x82022DB8)))  // 0.4
        return 1;
    Call(ctx, base, animation_channel_reset, channel);
    Call(ctx, base, action_leap_anticipation_ended, unit);
    return 0;
})

// Fills one of the GPU's buffers.
//   In:  r3 buffer; r4 kind; r5 source {+0 size}
//   Out: r3 = 1 when it worked, else 0
// (name unconfirmed)
H3_REPLACE_INT(824556F8, rasterizer_buffer_fill, {
    uint32_t buffer = ctx.r3.u32, kind = ctx.r4.u32, source = ctx.r5.u32;
    // Nothing to put in, or the renderer isn't up
    if (source == 0 || Load32(source) == 0 || Load32(kFilesAreOff) == 1)
        return 0;
    if (!True(Call(ctx, base, menu_picture_prepare)))
        return 0;
    uint32_t result = Call(ctx, base, text_place, buffer, kind, source);
    // Both steps have to work
    result &= Call(ctx, base, rasterizer_buffer_flush, buffer, kind) & 0xFF;
    // Then go back to the normal state
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(0), kNone);
    Call(ctx, base, device_choose_texture, 0u, frame.Address(0));
    return result;
})

// Deletes a decal (a picture on a surface, such as a bullet hole), with those behind it if wanted.
//   In:  r3 decal, or NONE; r4 1 for all behind it in its list as well
//   Out: r3 is what sub_82085528<datum_delete> left
// (name unconfirmed)
H3_REPLACE_INT(824613F0, decal_delete, {
    uint32_t handle = ctx.r3.u32, all = ctx.r4.u32;
    if (handle == kNone)
        return handle;
    uint32_t element = TlsElement(ctx, tls::kContrailGpuRows, handle, 20);
    // Join the two neighbours, so that the list has no hole
    uint32_t before = Load32(element + 4);
    if (before != kNone)
        Store32(TlsElement(ctx, tls::kContrailGpuRows, before, 20) + 8, Load32(element + 8));
    uint32_t after = Load32(element + 8);
    if (after != kNone)
        Store32(TlsElement(ctx, tls::kContrailGpuRows, after, 20) + 4, Load32(element + 4));
    // The function calls itself for those behind it
    if (True(all))
        Call(ctx, base, decal_delete, Load32(element + 8), 1u);
    return Call(ctx, base, datum_delete, objects::TlsSlot(ctx, tls::kContrailGpuRows), handle);
})

// Works out the matrix of a player's first-person view (where the arms and the gun are drawn).
//   In:  r3 which player at this console
//   Out: r3 is what the last function left; the matrix is at +9200 of the player's part of TLS 728
// (name unconfirmed)
H3_REPLACE_INT(82474F30, first_person_camera_matrix_update, {
    uint32_t user = ctx.r3.u32, data = objects::TlsSlot(ctx, tls::kFirstPersonWeapons) + user * 9264, matrix = data + 9200;
    uint32_t camera = Call(ctx, base, player_mapping_get_appearance, user);
    // No camera: take a matrix that doesn't change anything
    if (camera == 0)
        return Call(ctx, base, memory_copy, matrix, kIdentity, 52u);
    // From forward and up; the position goes to +40
    uint32_t result = Call(ctx, base, matrix4x3_from_forward_and_up, matrix, camera + 40, camera + 52);
    Copy12(matrix + 40, camera);
    // An animation can move the view as well: multiply the two
    if (Load32(data + 4516) != kNone && (Load32(data + 48) & 0x10) != 0)
        return Call(ctx, base, matrix4x3_multiply, matrix, data + 4520, matrix);
    return result;
})

// Draws a text with the fonts for a language.
//   In:  r3, r4 and r5 passed on; r6 where to put whether it didn't fit, or 0; r7 language
//   Out: r3 is what the drawing function left
// (name unconfirmed)
H3_REPLACE_INT(82487390, text_draw_with_fonts, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32, out = ctx.r6.u32, language = ctx.r7.u32;
    GuestFrame frame(ctx, base, 1056);
    // The drawing function wants an object with functions of its own (0x820584E8 is its C++ vtable)
    uint32_t drawer = frame.Address(0), fonts = frame.Address(16), count = 0;
    Store32(drawer + 12, 0);
    Store32(drawer, 0x820584E8);
    int32_t total = int32_t(Load32(kFillInCount));
    for (int32_t i = 0; i < total; ++i)
    {
        uint32_t font = kFillInCount + 4 + uint32_t(i) * 8, known = Load32(font + 4);
        // Take the fonts for all languages, and those for this one
        if (known == kNone || known == language)
            Store32(fonts + count++ * 4, Load32(font));
    }
    Store32(drawer + 4, count);
    Store32(drawer + 8, fonts);
    uint32_t result = Call(ctx, base, text_expand_commands, drawer, a, b, c);
    // >> 1 moves flag 2 to the lowest bit
    if (out != 0)
        Store8(out, (Load32(drawer + 12) >> 1) & 1);
    return result;
})

// Starts the first effect that is waiting for its turn (cutscene sounds, for example).
//   In:  nothing (+4 how many, +3576 the list, 56 bytes each)
//   Out: r3 is what the start function left
// (name unconfirmed)
H3_REPLACE_INT(8222AFB0, effect_start_first_waiting, {
    uint32_t state = objects::TlsSlot(ctx, tls::kBreakableSurfaces), result = ctx.r3.u32;
    int32_t count = int32_t(Load32(state + 4));
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t entry = state + 3576 + uint32_t(i) * 56;
        // It isn't waiting, or is gone
        if (Load8(entry + 4) == 0 || Load32(entry) == kNone)
            continue;
        uint32_t effect = TlsElement(ctx, tls::kBrokenSurfaces, Load32(entry), 1124);
        result = Call(ctx, base, glass_break_piece, uint32_t(int32_t(int8_t(Load8(effect + 1122)))), uint32_t(Short(effect + 1120)),
            Load32(effect + 1108), effect + 1068, effect + 1064);
        // Only one each time
        Store8(entry + 4, 0);
        break;
    }
    return result;
})

// Gives how far the black bars of a cutscene reach into the picture.
//   In:  nothing
//   Out: f1 = the bars' height as a part of the picture
// (name unconfirmed)
H3_REPLACE_FLOAT(822401D8, cutscene_black_bars_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t screen = Call(ctx, base, video_mode_get);
    // The size of the screen: 640 x 480 unless it is known
    double width = 640, height = 480;
    if (Load32(screen + 12) != 0)
    {
        width = int16_t(Load32(kScreenWidth));  // 1152 and 640, to divide by
        height = int16_t(Load32(kScreenHeight));
    }
    // A wide picture on a narrower screen leaves this much free: none when the screen is wide enough
    double share = Single(-(Single(width / height) * Real(0x82058894) - Real(0x820221FC)));  // 0.4255319; 1.0
    double least = Real(0x8202251C);  // 0.0
    if (!(share > least))
        share = least;
    share = Single(share * Real(0x82022DC0));  // 0.5
    // Half above and half below, times how far the bars have come in
    return float(Single(share * Real(objects::TlsSlot(ctx, tls::kCinematics))));
})

// Sets up the animations of an object: nothing plays.
//   In:  r3 animation state; r4 owner; r5 which kind of object (0 to 2 have more channels)
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8228E0E0, object_animation_state_initialize, {
    uint32_t state = ctx.r3.u32, owner = ctx.r4.u32, kind = ctx.r5.u32;
    Store32(state + 120, owner);
    // Two channels are always there
    Call(ctx, base, animation_state_record_clear, state);
    uint32_t result = Call(ctx, base, animation_state_record_clear, state + 52);
    double none = Real(0x8202251C);  // 0.0
    Store32(state + 124, kNone);
    Store16(state + 128, 0);
    Store16(state + 130, 0);
    StoreFloat(state + 104, none);
    Store16(state + 114, 0);
    StoreFloat(state + 108, none);
    // Mode, weapon, name and so on: none
    for (uint32_t i = 132; i < 164; i += 4)
        Store32(state + i, kNone);
    Store32(state + 116, kind);
    // A table (300 bytes for each kind) says which more channels there are
    if (kind <= 2)
        return Call(ctx, base, mixing_board_initialize, state, state + 176, kMixingBoards + kind * 300);
    return result;
})

// Sends a player's own settings (name, colours, emblem) to the session when they have changed.
//   In:  r3 player
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(823C1088, network_player_profile_update, {
    uint32_t player = ctx.r3.u32, controller = uint32_t(Short(kUserPlayer + player * 2512));
    // They don't play at this console
    if (controller == kNone)
        return player;
    GuestFrame frame(ctx, base, 320);
    uint32_t id = frame.Address(0), size = frame.Address(4), profile = frame.Address(16);
    // Set up an empty record on the stack
    Call(ctx, base, memory_fill, profile, 0u, 200u);
    Call(ctx, base, memory_fill, frame.Address(216), 0u, 72u);
    Store32(frame.Address(252), kNone);
    Store32(frame.Address(248), kNone);
    Store32(size, 0);
    Store32(id, kNone);
    // Get what is known now
    uint32_t result = Call(ctx, base, own_report_get, controller, id, profile, size);
    if (!True(result))
        return result;
    uint32_t peer = Call(ctx, base, controller_get_network_value, player);
    return Call(ctx, base, own_report_set, controller, player, profile, peer);
})

// Clears the parts of the network's memory that belong to players who have left, or who are somebody else now.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(823C5A68, network_saves_check_players, {
    uint32_t result = ctx.r3.u32;
    for (uint32_t save = kNetworkSavesUsers; save != kNetworkSavesUsers + 4 * 2336; save += 2336)
    {
        // Not in use
        if (Load8(save) == 0)
            continue;
        uint32_t player = kConsoleUsers + Load32(save + 4) * 2512;  // the players at this console, 2512 bytes each
        result = Call(ctx, base, local_user_is_online, player);
        // Still signed in: is it the same person? Compare the two halves of the id
        if (True(result))
        {
            int32_t controller = Short(player + 2);
            uint32_t id[] = {0, 0};
            // The id belongs to the controller that the player holds (0 to 3)
            for (uint32_t i = 0; i < 2 && controller >= 0 && controller < 4; ++i)
                id[i] = Load32(kOwnReports + 256 + uint32_t(controller) * 392 + i * 4);
            if (Load32(save + 8) == id[0] && Load32(save + 12) == id[1])
                continue;
        }
        // Somebody else, or nobody: clear the record
        result = Call(ctx, base, memory_fill, save, 0u, 2336u);
    }
    return result;
})

// Gives how long a frame took on average over the last 14.
//   In:  nothing
//   Out: f1 = the time
// (name unconfirmed)
H3_REPLACE_FLOAT(82448D70, frame_time_get_mean, {
    ppc::FlushModeOff flushModeOff(ctx);
    // 15 times are kept in a circle: +24 is where the next one goes
    int32_t next = int32_t(Load32(kScreenPictures + 24));
    double sum = Real(0x8202251C), count = sum;  // 0.0
    // Go backwards from there. "+ 14, then the rest of dividing by 15" is one step back
    for (int32_t i = int16_t((next + 14) % 15); i != next; i = int16_t((i + 14) % 15))
    {
        count = Single(count + Real(0x820221FC));  // the same - 3012
        sum = Single(Single(double(int32_t(Load32(kScreenPictures + 28 + uint32_t(i) * 4)))) + sum);
    }
    // Only divide when there was at least one
    if (count > Real(0x82022DC0))
        sum = Single(sum / count);
    return float(sum);
})

// Lists an object and all that is attached to it, for a clump (a group of actors near each other) that cares for
// them.
//   In:  r3 object; r4 clump; r5 where to put them (16 bytes each, 100 at most); r6 address of how many there are
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_INT(82556040, actor_clump_list_objects, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, clump = ctx.r4.u32, out = ctx.r5.u32, count = ctx.r6.u32;
    uint32_t element = TlsElement(ctx, tls::kClumps, clump, 264);
    while (object != kNone && Short(count) < 100)
    {
        uint32_t data = Data(ctx, object);
        Call(ctx, base, clump_rate_target, object, clump, kNone, out + uint32_t(Short(count)) * 16, 0u);
        // How much does it matter to the clump? Below its limit it is dropped again
        if (ctx.f1.f64 > Real(element + 44))
            Store16(count, Load16(count) + 1);
        // The function calls itself for what is attached to it, and then goes on beside it
        uint32_t child = Load32(data + 12);
        if (child != kNone)
            Call(ctx, base, actor_clump_list_objects, child, clump, out, count);
        object = Load32(data + 8);
    }
    return object;
})

// Gives where a particle emitter is and how it is turned.
//   In:  r3 effect; r4 emitter's definition; r5 location {+2 bone, +12 matrix}; r6 where to put the matrix
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82239CE8, particle_get_matrix, {
    uint32_t system = ctx.r3.u32, particle = ctx.r4.u32, location = ctx.r5.u32, out = ctx.r6.u32, marker = Load16(location + 2);
    uint32_t result = Call(ctx, base, transform_matrix_build, particle, location + 12, out);
    GuestFrame frame(ctx, base, 96);
    uint32_t matrix = frame.Address(0);
    // It is attached to a bone: multiply by that one's matrix
    if (marker != 0xFFFF && Load32(system + 48) != kNone)
    {
        Call(ctx, base, effect_get_node_matrix, system, marker, matrix);
        result = Call(ctx, base, matrix4x3_multiply, matrix, out, out);
    }
    // Flag 1: always upright
    if ((Load16(particle + 8) & 1) != 0)
    {
        Copy12(out + 4, kIdentity + 80);
        Copy12(out + 28, kIdentity + 4);
    }
    return result;
})

// Finds out whether a light can be seen from a view at all, by its size and brightness.
//   In:  r3 light; r4 where to put what is worked out
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82334470, light_is_visible_from_view, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, antenna = TlsElement(ctx, tls::kLights, handle, 228);
    uint32_t definition = objects::RawTagAddress(Load32(antenna + 4));
    // Its shape, then its colour and brightness now
    Call(ctx, base, light_get_shape, handle, state);
    ctx.f1.f64 = Real(antenna + 188);
    Call(ctx, base, projected_light_describe, antenna + 124, antenna + 136, antenna + 164, antenna + 176, 0u, Load32(definition + 108),
        state);
    double limit = Real(0x8202490C);  // 0.0001
    // Shape 0 shines in all directions: it only has to be bright enough
    if (int16_t(Load32(state)) == 0)
        return Real(state + 68) > limit ? 1u : 0u;
    // Another shape (a spotlight) has to be bright enough, too...
    if (!(Real(state + 100) > limit))
        return 0;
    // ...and large enough
    double x = Real(state + 104), y = Real(state + 108);
    return Single(x * x + Single(y * y)) > Real(0x82000A6C) ? 1u : 0u;
})

// Gives which level the players of a network session have chosen: the campaign's number and the map's number.
//   In:  r3 where to put the campaign's number; r4 the map's
//   Out: r3 = 1, or 0 when they aren't known
// (name unconfirmed)
H3_REPLACE_INT(823B4E98, network_session_get_map_ids, {
    uint32_t campaign = ctx.r3.u32, map = ctx.r4.u32;
    uint32_t session = FindSession(ctx, base, active_session_find);
    // Flag 1 says that they are known
    if (session == 0 || (Load32(session + 20528) & 1) == 0)
        return 0;
    Store32(campaign, Load32(session + 20532));
    Store32(map, Load32(session + 20536));
    return 1;
})

// Pushes a vehicle forward while it boosts.
//   In:  r3 vehicle; r4 movement {+12 direction}
//   Out: r3 is what the last function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(82378A28, vehicle_move_by_boost, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, movement = ctx.r4.u32, data = Data(ctx, object);
    // Flag 0x10: it boosts now
    if ((Load16(data + 1096) & 0x10) == 0)
        return object;
    Call(ctx, base, unit_get_boost, object);
    // How strongly it boosts (0 to 1) times the most from the definition (+720: "boost peak power")
    double speed = Single(ctx.f1.f64 * Real(objects::RawTagAddress(Load32(data)) + 720));
    GuestFrame frame(ctx, base, 64);
    uint32_t position = frame.Address(0), location = frame.Address(16);
    Call(ctx, base, object_get_velocities, object, position, location);
    // The way for one tick
    double step = Single(Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * speed);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(position + i, Single(Real(movement + 12 + i) * step + Real(position + i)));
    return Call(ctx, base, object_set_velocities_and_wake, object, position, location);
})

// Whether the session's mode comes with a map.
//   In:  nothing
//   Out: r3 = 1 or 0; also 1 as long as nothing is known
// (name unconfirmed)
H3_REPLACE_INT(823B2110, session_is_closed, {
    uint32_t session = EstablishedSession();
    if (session == 0 || (Load32(session + 20400) & 1) == 0)
        return 1;
    return Load32(session + 20408) != 0 || Load8(session + 20416) != 0 ? 1u : 0u;
})

// Whether an actor has come to the end of its path; if so, the path ends.
//   In:  r3 actor {+1828 kind of path, +1836 whether there is one, +1898 and +1899 last and present point}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82515A18, actor_path_check_end, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), result = 0;
    // It has no path, or doesn't walk on it now
    if (Load8(actor + 1836) == 0 || Load16(actor + 1828) != 1)
        return 0;
    // At the last point it is over; before that only when the actor is close enough to where it goes
    if (int8_t(Load8(actor + 1899)) >= int8_t(Load8(actor + 1898)))
        result = 1;
    else
    {
        Call(ctx, base, actor_get_destination_radius, handle);
        result = Call(ctx, base, actor_has_arrived, handle);
    }
    // It has arrived: end the path
    if (True(result))
        Call(ctx, base, actor_check_target_reached, handle, 1u);
    return result;
})
