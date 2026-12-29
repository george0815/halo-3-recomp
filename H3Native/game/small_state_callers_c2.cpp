// Short functions from many parts of the game: network sessions, menus, effects, first person, drawing
// (docs/ROADMAP.md 6.4).
//
// Most of these find something, ask one question about it, and pass the answer on. They were ported together
// because they are small, not because they belong together.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"

#include <cstdint>
#include <optional>

namespace actions = h3::native::actions;
namespace motor_tasks = h3::native::motor_tasks;

H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82085690, device_is_busy_with);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208B7E8, current_session_get_membership);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820DB468, animation_state_record_initialize);
H3_GAME_FUNCTION(820ED798, animation_channel_start_playing);
H3_GAME_FUNCTION(82117F70, scenario_zone_set_fully_loaded);
H3_GAME_FUNCTION(82145C50, graphics_resource_lock_all);
H3_GAME_FUNCTION(82145FA0, vertex_buffer_unlock_memory);
H3_GAME_FUNCTION(8214D8E0, shader_set_numbers);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82152328, device_set_camera);
H3_GAME_FUNCTION(82162958, see_through_parts_collect);
H3_GAME_FUNCTION(821638F8, draw_list_add_collected_objects);
H3_GAME_FUNCTION(8217A188, device_set_pixel_constants);
H3_GAME_FUNCTION(821950C8, device_wait_for);
H3_GAME_FUNCTION(8219A540, csstricmp);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821EE360, stream_read);
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(82238D10, effect_step);
H3_GAME_FUNCTION(82239048, effect_update_attached);
H3_GAME_FUNCTION(82239350, effect_hidden_update);
H3_GAME_FUNCTION(8223CB78, shared_list_add_92);
H3_GAME_FUNCTION(8224E1F8, script_variable_read_from_game);
H3_GAME_FUNCTION(82282418, player_is_on_this_console);
H3_GAME_FUNCTION(8228E0E0, object_animation_state_initialize);
H3_GAME_FUNCTION(822B6638, light_volume_free);
H3_GAME_FUNCTION(822B6700, light_volume_part_free);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(823577D8, unit_begin_action);
H3_GAME_FUNCTION(823B2F20, group_session_get_countdown);
H3_GAME_FUNCTION(823B5178, active_session_get_rules);
H3_GAME_FUNCTION(823D1660, session_parameters_get_player_limit);
H3_GAME_FUNCTION(824639D8, light_volume_gpu_free);
H3_GAME_FUNCTION(82463A38, rasterizer_chain_delete);
H3_GAME_FUNCTION(8246CBE0, lobby_get_start_status);
H3_GAME_FUNCTION(8246DD68, squad_session_is_ready);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(824865F8, ui_find_child_by_key);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8258E090, memory_copy);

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
    using ppc::Load64;
    using objects::TlsSlot;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kZero = 0x8202251C;  // 0.0
    constexpr uint32_t kOne = 0x820221FC;   // 1.0

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    uint32_t Byte(uint32_t value) { return value & 0xFF; }
    // An element of a data array, `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size) { return Load32(array + 68) + (handle & 0xFFFF) * size; }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Element(TlsSlot(ctx, tls::kObjects), object, 16) + 12); }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void Store64(uint32_t address, uint64_t value) { h3::GuestRef<uint64_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }

    constexpr uint32_t kSessionState = 0x679F8;  // in the session that +88 points to

    // The address of a datum in the data array, or 0 for one that is gone.
    uint32_t TryElement(uint32_t array, uint32_t handle)
    {
        // NONE, or past the last place ever used
        if (handle == kNone || int32_t(handle & 0xFFFF) >= int32_t(Load32(array + 56)))
            return 0;
        uint32_t element = Load32(array + 68) + Load32(array + 36) * (handle & 0xFFFF);
        // The upper half of the handle has to be the same as the element's salt, or it was deleted since
        int32_t salt = Short(element);
        return salt != 0 && salt == int32_t(handle) >> 16 ? element : 0;
    }

    // The flags of a player in a network game, if there is one at this place
    uint32_t NetworkPlayerFlags(uint32_t index)
    {
        uint32_t entry = kVoices + index * 36;
        return (Load8(entry + 192) & 1) != 0 ? Load16(entry + 198) : 0;
    }
}

// Gives which controller a player of a network game uses, if they play at this console.
//   In:  r3 which of the 16 players {36 bytes each: +180 the controller, +192 bits: 1 in use, 2 at this console, 8 is talking}
//   Out: r3 = the controller, or NONE for a player at another console
// (name unconfirmed)
H3_REPLACE_INT(823C0B90, network_player_get_controller, {
    // +953 says whether there is a network game at all
    uint32_t entry = kVoices + ctx.r3.u32 * 36;
    if (Load8(kVoices + 953) == 0 || (Load8(entry + 192) & 2) == 0)
        return kNone;
    return Load32(entry + 180);
})

// Prepares the graphics device for a view that is drawn in pieces ("tiles"), or for one that isn't.
// The Xbox's fast graphics memory is too small for a whole picture, so large ones are drawn in parts.
//   In:  r3 view {+10756 bit 7: in pieces}
//   Out: r3 is what the last call left
// (name unconfirmed)
H3_REPLACE_INT(82466828, render_pass_set_tiling, {
    // Bit 7 says whether the view is drawn in pieces
    uint32_t tiled = Load32(ctx.r3.u32 + 10756) >> 7 & 1;
    Call(ctx, base, see_through_parts_collect, tiled);
    return Call(ctx, base, draw_list_add_collected_objects, tiled != 0 ? 3u : 0u);
})

// Starts something for an effect, unless too many were started already.
//   In:  r3 request {+17 which kind}
//   Out: r3 = the request when refused, else what sub_8223CB78 left
// (name unconfirmed)
H3_REPLACE_INT(8223C4E0, effect_budget_take, {
    // One more than were started so far
    uint32_t request = ctx.r3.u32, taken = Load32(kEffectMessageCount) + 1;
    // Every kind has its own limit (16 bytes each, the limit at +12)
    uint32_t kinds = Load32(Load32(Load32(kEffectLimits) + 4) + 92);
    if (taken > Load32(kinds + Load8(request + 17) * 16 + 12))
        return request;
    // Count this one, and start it
    Store32(kEffectMessageCount, taken);
    return Call(ctx, base, shared_list_add_92, TlsSlot(ctx, tls::kEffectMessages), request);
})

// Script function: gives the zone set (the part of the level that is loaded) once it is completely loaded.
//   In:  r4 the script thread
//   Out: the thread's result: the zone set, or NONE while it is still loading
// (name from the game's own list of script functions)
H3_REPLACE_INT(822D52E0, script_current_zone_set_fully_active, {
    // The zone set that is loaded or loading now
    uint32_t handle = ctx.r4.u32, current = Load32(kZoneSet);
    // Only when all of it is there; otherwise NONE
    uint32_t wanted = Byte(Call(ctx, base, scenario_zone_set_fully_loaded, current)) != 0 ? current : kNone;
    // Give the answer to the script
    return Call(ctx, base, hs_thread_return, handle, wanted);
})

// Gives the statistics of the last match, if they are complete and can be shown.
//   In:  nothing
//   Out: r3 = the statistics (kMatchStatistics), or 0
// (name unconfirmed)
H3_REPLACE_INT(824797A8, match_statistics_get, {
    // Three bytes all have to be on
    return Load8(kMatchStatistics) != 0 && Load8(kMatchStatistics + 1) != 0 && Load8(kMatchStatistics + 1060) != 0 ? kMatchStatistics : 0;
})

// Passes something on to the widget's part at +320, if there is one.
//   In:  r3 widget; r4 what (0 and NONE are ignored); r5 passed along
//   Out: r3 = 1 or 0
// (name unconfirmed: "sound" is a guess)
H3_REPLACE_INT(82486998, widget_play_sound, {
    uint32_t sound = ctx.r3.u32 + 320, which = ctx.r4.u32;
    // Nothing asked for, or no such part. Otherwise `sound` now is the part's handle
    if (which == 0 || which == kNone || (sound = Load32(sound)) == kNone)
        return 0;
    Call(ctx, base, text_list_read, sound, which, ctx.r5.u32);
    return 1;
})

// The same as widget_play_sound, for the part at +300.
// (name unconfirmed)
H3_REPLACE_INT(824E1868, widget_play_sound2, {
    uint32_t sound = ctx.r3.u32 + 300, which = ctx.r4.u32;
    // Nothing asked for, or no such part. Otherwise `sound` now is the part's handle
    if (which == 0 || which == kNone || (sound = Load32(sound)) == kNone)
        return 0;
    Call(ctx, base, text_list_read, sound, which, ctx.r5.u32);
    return 1;
})

// Wants a character to put its weapon away. Whether it does is up to the task for that (motor_task_weapon_stow_begin).
//   In:  r3 the character
//   Out: r3 = 1 when it will, else 0
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(82382020, action_stow_begin, {
    // Fill in a wish on the stack: which action it is, and the task for it
    GuestFrame buffer(ctx, base, 80);
    uint32_t request = buffer.Address(0);
    Store8(request + 1, 0);
    Store32(request + 8, actions::kStow);
    Store32(request + 4, motor_tasks::kWeaponStow);
    Store8(request, 1);
    return Call(ctx, base, motor_submit_task, ctx.r3.u32, request) != 0 ? 1 : 0;
})

// Gives flag 1 of a player in a network game (+198). See network_player_get_controller.
// (name unconfirmed)
H3_REPLACE_INT(823C0968, network_player_flag_1, {
    return Load8(kVoices + 953) != 0 ? NetworkPlayerFlags(ctx.r3.u32) >> 1 & 1 : 0;
})

// Gives flag 2 of a player in a network game (+198). See network_player_get_controller.
// (name unconfirmed)
H3_REPLACE_INT(823C09B8, network_player_flag_2, {
    return Load8(kVoices + 953) != 0 ? NetworkPlayerFlags(ctx.r3.u32) >> 2 & 1 : 0;
})

// Gives how many players may join the current network session.
//   In:  nothing
//   Out: r3 = the number; 16 without a session
// (name unconfirmed)
H3_REPLACE_INT(823B0B28, session_get_player_limit, {
    // There is no session: 16 is the most Halo 3 allows
    if (Load8(kLifeCycle) == 0)
        return 16;
    // There is one: ask it, unless its state is 0
    uint32_t session = Load32(kLifeCycle + 88);
    return Load32(session + kSessionState) != 0 ? Call(ctx, base, session_parameters_get_player_limit, session) : 16u;
})

// Gives how many players there are, one of the many numbers sub_8208B7E8 works out.
//   In:  nothing
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(8246B890, session_get_player_count, {
    // sub_8208B7E8 can give many numbers, each to a place the caller chooses. All but one get no place (0)
    GuestFrame buffer(ctx, base, 32);
    uint32_t count = buffer.Address(16);
    Store32(buffer.Address(12), 0);  // the arguments on the stack
    Store32(buffer.Address(4), 0);
    Store32(count, 0);
    Call(ctx, base, current_session_get_membership, 0u, 0u, 0u, 0u, 0u, 0u, 0u, count);
    return Load32(count);
})

// Tells in which hand a player holds something in first person.
//   In:  r3 which player at this console, or NONE; r4 the object handle
//   Out: r3 = 0 or 1, or NONE when it is in neither
// (name unconfirmed)
H3_REPLACE_INT(82473B48, first_person_weapon_find, {
    if (ctx.r3.u32 == kNone)
        return kNone;
    // Each player has 9264 bytes in slot 728, with two weapons of 4540 bytes
    uint32_t entry = TlsSlot(ctx, tls::kFirstPersonWeapons) + ctx.r3.u32 * 9264 + 60;
    for (uint32_t i = 0; i < 2; i++, entry += 4540)
        if (Load32(entry) == ctx.r4.u32)
            return i;
    return kNone;
})

// Finds a part of a widget by its type, in the list at +28.
//   In:  r3 widget; r4 the type (+8 of a part)
//   Out: r3 = the part, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248C070, widget_find_child_by_type, {
    // The addresses in these lists are kept in a protected way; sub_82482A48 reads one (see triple_value_get)
    uint32_t type = ctx.r4.u32, child = Call(ctx, base, triple_value_get, ctx.r3.u32 + 28);
    // Go from part to part until one has the right type
    while (child != 0 && Load32(child + 8) != type)
        child = Call(ctx, base, triple_value_get, child + 40);
    return child;
})

// Finds a part of a widget by its type, in the list at +40.
//   In:  r3 widget; r4 the type (+8 of a part)
//   Out: r3 = the part, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248C120, widget_find_child_by_type_second_list, {
    // The addresses in these lists are kept in a protected way; sub_82482A48 reads one (see triple_value_get)
    uint32_t type = ctx.r4.u32, child = Call(ctx, base, triple_value_get, ctx.r3.u32 + 40);
    // Go from part to part until one has the right type
    while (child != 0 && Load32(child + 8) != type)
        child = Call(ctx, base, triple_value_get, child + 40);
    return child;
})

// Gives the value of a script's global variable. "hs" is HaloScript, the language of the campaign's scripts.
//   In:  r3 the variable; bit 15 on for one of the game's own, off for one of the map's
//   Out: r3 = the value
// (name unconfirmed)
H3_REPLACE_INT(8224D2F0, hs_global_get_value, {
    uint32_t global = ctx.r3.u32;
    // The game's own variables may have changed since: this brings the table up to date
    Call(ctx, base, script_variable_read_from_game, global);
    // They are first in the table, 1262 of them, and the map's come after. The value is at +4 of 8 bytes
    uint32_t index = (global & 0x7FFF) + ((global & 0x8000) != 0 ? 0 : 1262);
    return Load32(Load32(TlsSlot(ctx, tls::kHsGlobals) + 68) + index * 8 + 4);
})

// Gives how many seconds are left until the lobby's game begins.
//   In:  nothing
//   Out: r3 = that, or NONE while there is no countdown
// (name unconfirmed)
H3_REPLACE_INT(8246B7D8, session_get_countdown_seconds, {
    return Call(ctx, base, lobby_get_start_status, 0u, 0u) == 6 ? Call(ctx, base, group_session_get_countdown) : kNone;
})

// Gives numbers to the shaders, and notes which ones have to be sent to the GPU again.
//   In:  r3 the first constant; r4 how many; r5 the numbers
//   Out: r3 is what the call left
// (name unconfirmed)
H3_REPLACE_INT(8220ECA0, shader_set_constants, {
    // The first constant, how many, and where the numbers are
    uint32_t first = ctx.r3.u32, count = ctx.r4.u32, values = ctx.r5.u32, device = Load32(kGraphicsDevice);
    // Four constants share one "changed" bit. Which bit is the first, and how many more are there after it?
    uint32_t group = first >> 2, extent = ((first + count - 1) >> 2) - group;
    GuestFrame buffer(ctx, base, 16);
    Store32(buffer.Address(0), device);
    // A trick to get that many bits in a row: start with only the top bit on, and move it down as a signed number,
    // which fills in ones behind it. Then move the row to the right place
    uint64_t dirty = uint64_t(int64_t(0x8000000000000000ull) >> ((extent & 64) != 0 ? 63 : extent & 63));
    ctx.r7.u64 = (group & 64) != 0 ? 0 : dirty >> (group & 63);
    return Call(ctx, base, device_set_pixel_constants, device, first, values, count);
})

// Reads from a file, and tells whether everything asked for was there.
//   In:  r3 stream; r4 where to; r5 how many bytes
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8227F118, file_stream_read_all, {
    uint32_t size = ctx.r5.u32;
    // The reading function says how many bytes there were, in a word on the stack
    GuestFrame buffer(ctx, base, 32);
    uint32_t read = buffer.Address(0);
    Store32(read, 0);
    Call(ctx, base, stream_read, ctx.r3.u32 + 0x10010, ctx.r4.u32, size, read);
    return Load32(read) == size ? 1 : 0;
})

// Starts the animation a tag names (+124), if it names one.
//   In:  r3 the tag's data; r4 animation channel
//   Out: r5 the animation; r3 = 1 when it started
// (name unconfirmed)
H3_REPLACE_INT(8228E698, weapon_animation_start, {
    uint32_t animation = Load32(ctx.r3.u32 + 124), out = ctx.r5.u32;
    // The tag doesn't name one
    if (animation == kNone)
        return 0;
    Store32(out, animation);
    return Byte(Call(ctx, base, animation_channel_start_playing, ctx.r4.u32, out)) != 0 ? 1 : 0;
})

// Tells whether a session has received all of the settings asked for.
//   In:  r3 session; r4 which settings, one bit for each of the 47
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823F8AC0, session_parameters_ready, {
    // A list with the address of each setting
    uint32_t parameter = ctx.r3.u32 + 0x62A28;
    uint64_t mask = ctx.r4.u64;
    for (uint32_t i = 0; i < 47; i++, parameter += 4)
        // Is it asked for, but not there yet?
        if ((mask >> i & 1) != 0 && (Load32(Load32(parameter) + 40) & 1) == 0)
            return 0;
    return 1;
})

// Tells whether a meter on the HUD (ammunition, a battery...) has nothing left to show.
//   In:  r3 its state
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8247B7D8, hud_meter_is_empty, {
    uint32_t state = ctx.r3.u32;
    // There should be something to show, but every count is 0
    bool empty = Short(state + 40) > 0 && Load16(state + 46) != 0 && Load16(state + 44) == 0 && Load16(state + 48) == 0;
    // Or the amount itself is 0
    return empty || Real(state + 4) == Real(kZero) ? 1 : 0;
})

// Gives how much to scale the menus, for one of several sizes of screen.
//   In:  r3 which size
//   Out: r3 (64-bit) = two floats, for left to right and top to bottom; 1 and 1 when not known
// (name unconfirmed)
H3_REPLACE_INT64(82488AB0, interface_get_scale, {
    uint32_t which = ctx.r3.u32, globals = Call(ctx, base, user_interface_shared_globals_get);
    // The sizes start at +176 (22 * 8), 8 bytes each: both floats are read at once
    if (globals != 0)
        return Load64((which + 22) * 8 + globals);
    // No data yet: the bits of 1.0, twice
    uint64_t one = Load32(kOne);
    return one << 32 | one;
})

// (name unconfirmed)
H3_REPLACE_INT(824E2A98, list_widget_get_data, {
    uint32_t widget = ctx.r3.u32;
    GuestFrame buffer(ctx, base, 32);
    Store32(buffer.Address(0), kNone);
    // The data are kept by the screen, under their name (+284)
    uint32_t list = Call(ctx, base, widget_find_own_screen, widget);
    return list != 0 ? Call(ctx, base, ui_find_child_by_key, list, Load32(widget + 284), buffer.Address(0)) : 0u;
})

// Gives the rules of the match, but only while the session is in a lobby (its modes 2, 3 and 4).
//   Out: r3 = the rules, or 0
// (name unconfirmed)
H3_REPLACE_INT(824F2BC8, session_get_rules_if_lobby, {
    // The original asks for the mode again each time, so we do too
    for (uint32_t state = 2; state <= 4; state++)
        if (Call(ctx, base, network_session_get_mode) == state)
            return Call(ctx, base, active_session_get_rules);
    return 0;
})

// Gives the timers that keep characters from talking too often. There is one set for the players' side and one
// for its enemies.
//   In:  r3 the team
//   Out: r3 = the set (2012 bytes)
// (name unconfirmed)
H3_REPLACE_INT(82523068, vocalization_timers_get_for_team, {
    int32_t team = int16_t(ctx.r3.u16);
    // Team 1 is the players'. Its allies share the first set, everybody else uses the second
    uint32_t index = team != 1 && Byte(Call(ctx, base, teams_are_allied, team, 1u)) == 0 ? 1 : 0;
    return TlsSlot(ctx, tls::kSpeechTimers) + index * 2012;
})

// Tells whether a player fired a projectile (a bullet, grenade...).
//   In:  r3 object handle {+380 who fired it}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822824A0, projectile_owner_is_player, {
    // Nobody fired it (a trap in the map, for example), or ask about the one who did
    uint32_t owner = Load32(Data(ctx, ctx.r3.u32) + 380);
    return owner != kNone && Byte(Call(ctx, base, player_is_on_this_console, owner)) != 0 ? 1 : 0;
})

// Deletes a light volume (a beam of light you can see, as from a torch in fog), with its parts and all that come
// after it in the list.
//   In:  r3 handle
//   Out: r3 is what the deletion left
// (name unconfirmed)
H3_REPLACE_INT(822B6638, light_volume_free, {
    // Find its record (44 bytes)
    uint32_t system = ctx.r3.u32, element = Element(TlsSlot(ctx, tls::kLightVolumes), system, 44);
    // First its parts...
    if (uint32_t location = Load32(element + 12); location != kNone)
        Call(ctx, base, light_volume_part_free, location);
    // ... then the light volume after it, which does the same for the ones after that
    if (uint32_t next = Load32(element + 4); next != kNone)
        Call(ctx, base, light_volume_free, next);
    // Now it can go itself
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kLightVolumes), system);
})

// Deletes a part of a light volume, with what the GPU keeps for it and all the parts after it.
//   In:  r3 handle
//   Out: r3 is what the deletion left
// (name unconfirmed)
H3_REPLACE_INT(822B6700, light_volume_part_free, {
    // Find its record (52 bytes)
    uint32_t location = ctx.r3.u32, element = Element(TlsSlot(ctx, tls::kLightVolumesSecond), location, 52);
    // First what the GPU keeps for it...
    if (uint32_t particles = Load32(element + 8); particles != kNone)
        Call(ctx, base, light_volume_gpu_free, particles);
    // ... then the part after it, which does the same for the ones after that
    if (uint32_t next = Load32(element + 4); next != kNone)
        Call(ctx, base, light_volume_part_free, next);
    // Now it can go itself
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kLightVolumesSecond), location);
})

// Lets a unit play an animation of its weapon, such as the recoil of a shot.
//   In:  r3 unit handle; r4 the wish {+1, +8 action, +12, +16 and +20 are passed along}
//   Out: r3 = 2 when it started, or 0
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(823963D0, motor_task_weapon_animation_begin, {
    uint32_t action = ctx.r4.u32;
    GuestFrame buffer(ctx, base, 32);
    // Arguments that don't fit in registers go on the stack
    Store8(buffer.Address(7), Load8(action + 1));  // the ninth argument
    ctx.f1.f64 = Real(action + 20);
    // 226 means "any" for this part of the name
    return Call(ctx, base, unit_begin_action, ctx.r3.u32, 27u, Load32(action + 8), Load32(action + 12), 226u, Load32(action + 16), 0u) != 0
        ? 2 : 0;
})

// Copies this console's network address.
//   In:  r3 where to (36 bytes), or 0
//   Out: r3 = 1 when it is known, else 0
// (name unconfirmed)
H3_REPLACE_INT(823A0E00, network_get_local_address, {
    // Copy it when the caller wants it
    if (ctx.r3.u32 != 0)
        Call(ctx, base, memory_copy, ctx.r3.u32, kTransportIsReady + 2, 36u);
    return Load8(kTransportIsReady + 1);
})

// Tells whether a session is in one of the states 6 to 9.
//   In:  r3 session
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823A1600, session_is_host, {
    uint32_t state = Load32(ctx.r3.u32 + kSessionState);
    return state >= 6 && state <= 9 ? 1 : 0;
})

// Finds an element of TLS slot 464 by its handle, if it still exists.
//   In:  r3 handle
//   Out: r3 = its address, or 0
// (name unconfirmed: "particle emitter" is a guess)
H3_REPLACE_INT(8245F268, particle_emitter_try_get, { return TryElement(TlsSlot(ctx, tls::kParticleGpuRows), ctx.r3.u32);
})

// Finds an element of TLS slot 544 by its handle, if it still exists.
//   In:  r3 handle
//   Out: r3 = its address, or 0
// (name unconfirmed: "contrail profile" is a guess)
H3_REPLACE_INT(82460FF8, contrail_profile_try_get, { return TryElement(TlsSlot(ctx, tls::kContrailGpuRows), ctx.r3.u32);
})

// Frees what the GPU keeps for a light volume.
//   In:  r3 handle ("c_light_volume_gpu"), or NONE
//   Out: r3 is what the deletion left
// (name unconfirmed)
H3_REPLACE_INT(824639D8, light_volume_gpu_free, {
    uint32_t list = ctx.r3.u32;
    if (list == kNone)
        return list;
    // Delete everything that hangs from it, then note that it has nothing left
    uint32_t element = Element(TlsSlot(ctx, tls::kLightVolumeGpu), list, 16);
    Call(ctx, base, rasterizer_chain_delete, Load32(element + 8));
    Store32(element + 8, kNone);
    Store16(element + 12, 0);
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kLightVolumeGpu), list);
})

// Tells whether the session's game is of type 1.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed: type 1 is probably campaign, as elsewhere)
H3_REPLACE_INT(8246DC18, session_variant_is_type_1, {
    // The address of the game's settings is written to the stack
    GuestFrame buffer(ctx, base, 16);
    uint32_t variant = buffer.Address(0);
    Store32(variant, 0);
    return Byte(Call(ctx, base, squad_session_is_ready, variant)) != 0 && Load32(Load32(variant) + 20) == 1 ? 1 : 0;
})

// Gives how important a map is that is being copied from the disc to the hard disk now.
//   In:  r3 the map's path
//   Out: r3 = how important (0 to 6, see map_choose_to_copy), or NONE if another map or none is being copied
// (name unconfirmed)
H3_REPLACE_INT(821F4460, map_get_importance_of_copy, {
    // What the game copies: +12357 the path of the map now, +12872 how important it is
    // Take the map's name out of both paths, in small letters
    GuestFrame buffer(ctx, base, 544);
    uint32_t name = buffer.Address(256), current = buffer.Address(0);
    Store8(name, 0);
    Call(ctx, base, map_name_make_path, ctx.r3.u32, name);
    Store8(current, 0);
    Call(ctx, base, map_name_make_path, kLevelCopying + 12357, current);
    // Compare the two names without caring about capitals; 0 means that they are the same
    return Call(ctx, base, csstricmp, name, current) == 0 ? Load32(kLevelCopying + 12872) : kNone;
})

// Gives how important a map is that waits to be copied from the disc to the hard disk. See map_get_importance_of_copy.
//   In:  r3 the map's path
//   Out: r3 = how important, or NONE if it doesn't wait
// (name unconfirmed)
H3_REPLACE_INT(821F44C8, map_get_importance_of_waiting, {
    // What the game copies: +12876 the path of the map that comes next, +13132 how important it is
    // Take the map's name out of both paths, in small letters
    GuestFrame buffer(ctx, base, 544);
    uint32_t name = buffer.Address(256), current = buffer.Address(0);
    Store8(name, 0);
    Call(ctx, base, map_name_make_path, ctx.r3.u32, name);
    Store8(current, 0);
    Call(ctx, base, map_name_make_path, kLevelCopying + 12876, current);
    // Compare the two names without caring about capitals; 0 means that they are the same
    return Call(ctx, base, csstricmp, name, current) == 0 ? Load32(kLevelCopying + 13132) : kNone;
})

// Moves an effect on in time: the first of three functions that can handle it does.
//   In:  r3 effect; f1 how many seconds
//   Out: r3 is what that function answered
// (name unconfirmed)
H3_REPLACE_INT(82239528, effect_update, {
    uint32_t effect = ctx.r3.u32;
    double seconds = ctx.f1.f64;
    // Try the first, then the second
    uint32_t result = Call(ctx, base, effect_update_attached, effect);
    if (Byte(result) == 0)
        result = Call(ctx, base, effect_hidden_update, effect);
    if (Byte(result) != 0)
        return result;
    // Neither did: the third one gets the time as well
    ctx.f1.f64 = seconds;
    return Call(ctx, base, effect_step, effect);
})

// Makes the record of an animation with another laid over it ready for use: both empty.
//   In:  r3 record
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(8228E078, weapon_animation_state_initialize, {
    uint32_t state = ctx.r3.u32;
    // The two animation channels are 52 bytes each
    Call(ctx, base, animation_state_record_initialize, state);
    Call(ctx, base, animation_state_record_initialize, state + 52);
    // Then how the two are mixed: two floats and two counts, all 0
    StoreFloat(state + 104, Real(kZero));
    Store16(state + 112, 0);
    StoreFloat(state + 108, Real(kZero));
    Store16(state + 114, 0);
    Call(ctx, base, object_animation_state_initialize, state, kNone, kNone);
    return state;
})

// Tells whether a request is done, and can wait until it is.
//   In:  r3 {+40 the request, 64-bit}; r4 whether to wait
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822AA9D8, simulation_request_is_done, {
    // Without a request there is nothing to wait for
    uint64_t request = Load64(ctx.r3.u32 + 40);
    if (uint32_t(request >> 32) == 0)
        return 1;
    bool wait = Byte(ctx.r4.u32) != 0;
    // The request is a 64-bit value, so it is put in the register by hand
    ctx.r3.u64 = request;
    if (wait)
    {
        Call(ctx, base, device_wait_for);
        return 1;
    }
    Call(ctx, base, device_is_busy_with);
    return ctx.r3.u32 == 0 ? 1 : 0;
})

// Gives the number at +196 of the player who uses a controller of this console. See network_player_get_controller.
//   In:  r3 which controller
//   Out: r3 = the number, or 0 when nobody plays with it
// (name unconfirmed)
H3_REPLACE_INT(823C0F48, controller_get_network_value, {
    // Each controller has 20 bytes, which start with the player who uses it
    uint32_t entry = kVoices + 740 + ctx.r3.u32 * 20;
    if (Load8(kVoices + 953) == 0 || (Load8(entry + 16) & 1) == 0)
        return 0;
    // Then find that player's own entry (36 bytes)
    uint32_t player = Load32(entry);
    return player != kNone ? Load32(kVoices + 196 + player * 36) : 0;
})

// Works out how many players may join a session, from two of its settings.
//   In:  r3 session
//   Out: r3 = the lower of the two; 16 when the first isn't set
// (name unconfirmed)
H3_REPLACE_INT(823D1660, session_parameters_get_player_limit, {
    // Bit 0 says whether a setting has been filled in
    uint32_t parameters = ctx.r3.u32 + 20232, limit = (Load32(parameters + 108) & 1) != 0 ? Load32(parameters + 116) : 16;
    // No second setting
    if ((Load32(parameters + 168) & 1) == 0)
        return limit;
    // There is one: use the lower of the two (0 means no limit)
    uint32_t most = Load32(parameters + 180);
    return most != 0 && int32_t(limit) >= int32_t(most) ? most : limit;
})

// Gives the address of a vertex buffer's memory (the corner points of 3D shapes), so it can be filled.
//   In:  r3 buffer {+1 how many bytes per point, +2 how many points, +4 resource}
//   Out: r3 = the address, or 0
// (name unconfirmed)
H3_REPLACE_INT(8245A200, vertex_buffer_lock, {
    uint32_t buffer = ctx.r3.u32, count = Load16(buffer + 2);
    // No graphics device, or no points
    if (Load32(kGraphicsDevice) == 0 || count == 0)
        return 0;
    uint32_t resource = Load32(buffer + 4);
    // This thread doesn't own the device: the memory can be used as it is. The lowest two bits aren't part of the
    // address
    if (TlsSlot(ctx, tls::kDrawState) == 0)
        return Load32(resource + 24) & ~3u;
    // It does: ask the device, which may have to wait until the GPU is done with it
    return Call(ctx, base, graphics_resource_lock_all, resource, 0u, Load8(buffer + 1) * count, 0u);
})

// Says that filling a vertex buffer is finished. See vertex_buffer_lock.
//   In:  r3 buffer
//   Out: r3 = 1, or 0 for an empty buffer
// (name unconfirmed)
H3_REPLACE_INT(8245A268, vertex_buffer_unlock, {
    uint32_t buffer = ctx.r3.u32;
    if (Load32(kGraphicsDevice) == 0 || Load16(buffer + 2) == 0)
        return 0;
    // Only the thread that owns the device has anything to unlock. See vertex_buffer_lock
    if (TlsSlot(ctx, tls::kDrawState) != 0)
        Call(ctx, base, vertex_buffer_unlock_memory, Load32(buffer + 4));
    return 1;
})

// Tells the GPU where on the screen to draw, and from which camera.
//   In:  r3 view {+4 camera, +72 rectangle, +140 projection}
//   Out: r3 is what the last call left
// (name unconfirmed)
H3_REPLACE_INT(8245DB10, render_view_apply_window, {
    uint32_t view = ctx.r3.u32;
    // The rectangle: four 16-bit numbers, read at once
    uint64_t window = Load64(view + 72);
    GuestFrame buffer(ctx, base, 64);
    Store64(buffer.Address(8), window);
    Store64(buffer.Address(0), window);
    // Depth goes from 0 to 1
    ctx.f2.f64 = Real(kOne);
    ctx.f1.f64 = Real(kOne + 800);
    Call(ctx, base, render_set_view_part, buffer.Address(0));
    // Remember what is set now, so it isn't set again for nothing
    Store64(kDrawnArea + 8, window);
    Call(ctx, base, device_set_rectangle, buffer.Address(8));
    Store64(kDrawnArea, window);
    // Then the camera and the projection
    return Call(ctx, base, device_set_camera, view + 4, view + 140);
})

// Gives one of a geometry's parts to the shaders, with another starting place.
//   In:  r3 geometry {+4 the parts, 12 bytes each}; r4 which part; r5 where it starts; r6 passed along
//   Out: r3 is what the call left
// (name unconfirmed)
H3_REPLACE_INT(82460F78, render_geometry_set_stream, {
    // Copy the part, because its starting place changes
    uint32_t part = Load32(ctx.r3.u32 + 4) + ctx.r4.u32 * 12, offset = ctx.r5.u32 * 4, last = ctx.r6.u32;
    GuestFrame buffer(ctx, base, 32);
    uint32_t copy = buffer.Address(0);
    Store32(copy + 4, Load32(part + 4));
    Store8(copy + 6, offset);
    Store32(copy, Load32(part));
    Store32(copy + 8, Load32(part + 8));
    return Call(ctx, base, shader_set_numbers, ctx.r3.u32, copy, last);
})
