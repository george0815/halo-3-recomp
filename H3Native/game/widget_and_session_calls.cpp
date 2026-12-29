// More small functions: the menus ("widgets"), the network session, sounds, animations and collision.
//
// A menu is a tree of widgets: +8 is a widget's type (5 list, 7 screen, 8 text), +16 what is above it, +28 the first
// one below it, +40 the next one beside it. These links are kept three times in case one gets damaged;
// sub_82482A48<triple_value_get> reads the right one.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

H3_GAME_FUNCTION(82080608, system_milliseconds);
PPC_EXTERN_FUNC(sub_820846A8);  // lock_take
PPC_EXTERN_FUNC(sub_820847D0);  // lock_release
PPC_EXTERN_FUNC(sub_8208A3C0);  // ustrncpy
H3_GAME_FUNCTION(8208B7E8, current_session_get_membership);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
PPC_EXTERN_FUNC(sub_820AB8A0);  // hs_thread_return
H3_GAME_FUNCTION(820B7B98, actor_command_script_is_busy);
H3_GAME_FUNCTION(820DB468, animation_state_record_initialize);
H3_GAME_FUNCTION(820DBAD8, animation_state_record_clear_stopped);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(82102318, animation_choose_for_action);
H3_GAME_FUNCTION(82103258, placed_thing_get_transform);
H3_GAME_FUNCTION(82120B80, animation_state_apply_request);
H3_GAME_FUNCTION(82122200, animation_manager_start_named);
PPC_EXTERN_FUNC(sub_82187780);  // crt_wide_print
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(8222D878, cluster_part_iterator_next);
PPC_EXTERN_FUNC(sub_8224DAC0);  // script_arguments_evaluate
H3_GAME_FUNCTION(8225C1D8, shape_measure);
H3_GAME_FUNCTION(82290EE0, matrix_apply_scenario_camera_point);
H3_GAME_FUNCTION(82291A38, field_of_view_from_lens);
H3_GAME_FUNCTION(822B1EF8, cylinder_test_point);
H3_GAME_FUNCTION(82361D58, unit_get_animation_end);
H3_GAME_FUNCTION(823B08F8, life_cycle_is_matchmaking);
H3_GAME_FUNCTION(823B0980, network_squad_get_start_error);
H3_GAME_FUNCTION(823B0B28, session_get_player_limit);
H3_GAME_FUNCTION(823B5178, active_session_get_rules);
PPC_EXTERN_FUNC(sub_823B5238);  // active_session_get_film
PPC_EXTERN_FUNC(sub_82405210);  // web_cache_find_file
H3_GAME_FUNCTION(8244D4B0, texture_camera_set_view);
H3_GAME_FUNCTION(82482A48, triple_value_get);
PPC_EXTERN_FUNC(sub_82484760);  // time_print
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489A40, widget_get_controller);
H3_GAME_FUNCTION(8248B298, widget_is_loaded);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);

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

    // The first of widget and its parents (+16, next +16) of a type (+8), the parents first, or 0.
    uint32_t FindParent(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction resolve, uint32_t widget, uint32_t type)
    {
        for (uint32_t parent = Call(ctx, base, resolve, widget + 16); parent != 0; parent = Call(ctx, base, resolve, parent + 16))
        {
            if (Load32(parent + 8) == type)
                return parent;
        }
        return Load32(widget + 8) == type ? widget : 0;
    }
}

// Whether players can change their teams in the lobby now: the game has teams (the lowest bit at +260 of its rules), and none runs.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82479EE0, session_teams_can_be_changed, {
    // Not in these states or in mode 4
    if (True(Call(ctx, base, life_cycle_is_matchmaking)) || Call(ctx, base, network_session_get_mode) == 4)
        return 0;
    uint32_t session = Call(ctx, base, active_session_get_rules);
    return session != 0 ? Load8(session + 260) & 1 : 0u;
})

// Whether a widget listens to a controller.
//   In:  r3 widget; r4 controller, or 255 for any
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82489AF0, widget_takes_controller, {
    uint32_t widget = ctx.r3.u32, controller = ctx.r4.u32;
    // One of the two is "any"
    if (controller == 255 || Call(ctx, base, widget_get_controller, widget) == 255)
        return 1;
    return Call(ctx, base, widget_get_controller, widget) == controller ? 1u : 0u;
})

// Finds the list that a widget (such as a line) belongs to. A list is a widget of kind 7. See FindParent above.
//   In:  r3 the widget
//   Out: r3 = the list, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248B738, widget_find_own_list, {
    return FindParent(ctx, base, triple_value_get, ctx.r3.u32, 7);
})

// Finds the list that a widget is in. See FindParent above.
//   In:  r3 widget
//   Out: r3 = the list (type 5), or 0
// (name unconfirmed)
H3_REPLACE_INT(8248B7A0, widget_find_list, {
    return FindParent(ctx, base, triple_value_get, ctx.r3.u32, 5);
})

// Gives a widget, with everything below it, its other look (the official names of these animations are "Ambient-Focused-Alt" and
// "Ambient-Unfocused-Alt"), or the usual one again. Most menus use it for lines that can be seen but don't do anything just now.
//   In:  r3 widget; r4 1 for the other look, 0 for the usual one
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8248C258, widget_set_alternative_look, {
    uint32_t widget = ctx.r3.u32, isOther = ctx.r4.u32;
    Store8(widget + 15, isOther);
    // The function calls itself for each one below
    for (uint32_t child = Call(ctx, base, triple_value_get, widget + 28); child != 0; child = Call(ctx, base, triple_value_get, child + 40))
        Call(ctx, base, widget_set_alternative_look, child, isOther);
    return 0;
})

// Whether a text has pictures of buttons in it. They are letters in a range that no language uses.
//   In:  r3 text (16 bits per letter)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82493258, wide_text_has_symbols, {
    for (uint32_t text = ctx.r3.u32, letter = Load16(text); letter != 0; text += 2, letter = Load16(text))
    {
        // This is Unicode's "private use area"
        if (letter >= 0xE000 && letter <= 0xF8FF)
            return 1;
    }
    return 0;
})

// Whether a widget is below another one in the tree, or the same.
//   In:  r3 widget; r4 the other one
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8248BE98, widget_is_below, {
    uint32_t widget = ctx.r3.u32, other = ctx.r4.u32;
    if (widget == other)
        return 1;
    // Go up until we meet it, or are at the top
    for (uint32_t parent = Call(ctx, base, triple_value_get, widget + 16); parent != 0; parent = Call(ctx, base, triple_value_get,
        parent + 16))
    {
        if (parent == other)
            return 1;
    }
    return 0;
})

// Whether this console is the host: the one that runs the game for the others.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823A2748, network_session_is_host, {
    // The network code isn't up
    if (Load8(kLifeCycle) == 0)
        return 0;
    uint32_t session = Load32(kLifeCycle + 88);
    // There is no session, or our own place in it isn't known
    if (Load32(session + 0x679F8) == 0 || Load32(session + 40) == kNone)
        return 0;
    // Our number is the host's
    return Load32(session + 44) == Load32(session + 19092) ? 1u : 0u;
})

// Whether a player in a session is somebody with a certain id.
//   In:  r3 session; r4 player; r5 address of the id (8 bytes)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823D5A30, session_player_matches, {
    uint32_t session = ctx.r3.u32, player = ctx.r4.u32, id = ctx.r5.u32;
    // Is there such a player? One bit each; 32 and up gives 0
    uint32_t bit = (player & 0x20) != 0 ? 0u : 1u << (player & 31);
    if ((Load32(session + 136) & bit) == 0)
        return 0;
    // Compare both halves of the id
    uint32_t known = session + player * 304 + 144;
    return Load32(known) == Load32(id) && Load32(known + 4) == Load32(id + 4) && Load8(known + 8) == 0 ? 1u : 0u;
})

// Shows or hides a widget with everything below it. Parts of the kind 8, a screen in the screen, are left out.
//   In:  r3 widget; r4 1 to show it, 0 to hide it
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82489840, widget_set_visible, {
    uint32_t widget = ctx.r3.u32, isVisible = ctx.r4.u32;
    Store8(widget + 12, isVisible);
    // The function calls itself for each one below
    for (uint32_t child = Call(ctx, base, triple_value_get, widget + 28); child != 0; child = Call(ctx, base, triple_value_get, child + 40))
    {
        if (Load32(child + 8) != 8)
            Call(ctx, base, widget_set_visible, child, isVisible);
    }
    return 0;
})

// Whether a widget and everything below it is loaded.
//   In:  r3 widget {+14 whether it is itself}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8248B298, widget_is_loaded, {
    uint32_t widget = ctx.r3.u32, loaded = Load8(widget + 14);
    if (loaded == 0)
        return 0;
    for (uint32_t child = Call(ctx, base, triple_value_get, widget + 28); child != 0; child = Call(ctx, base, triple_value_get, child + 40))
        // `&=` keeps the 1 only as long as every answer is 1
        loaded &= Call(ctx, base, widget_is_loaded, child) & 0xFF;
    return loaded;
})

// Whether not much time has passed since something at 0x82833FE4 (a guess: since loading began).
//   In:  nothing
//   Out: r3 = 1 within the limit, else 0
// (name unconfirmed)
H3_REPLACE_INT(82450BC0, loading_is_recent, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t now = Call(ctx, base, system_milliseconds), since = Load32(0x82833FE4);
    // It has never happened
    if (since == kNone)
        return 0;
    // From milliseconds to seconds
    double seconds = Single(Single(double(int32_t(now - since))) * Real(0x8203AA78));  // 0.001
    return seconds > Real(0x820242D4) ? 0u : 1u;  // 3.0
})

// Whether everything below a widget is loaded, without looking at the widget itself or at texts (type 8).
//   In:  r3 widget
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8248B310, widget_children_are_loaded, {
    uint32_t widget = ctx.r3.u32, loaded = 1;
    for (uint32_t child = Call(ctx, base, triple_value_get, widget + 28); child != 0; child = Call(ctx, base, triple_value_get, child + 40))
    {
        if (Load32(child + 8) != 8)
            // `&=` keeps the 1 only as long as every answer is 1
            loaded &= Call(ctx, base, widget_is_loaded, child) & 0xFF;
    }
    return loaded;
})

// Gives why the group can't start a game.
//   In:  nothing
//   Out: r3 = 0 when it can, else the reason's number; 7 when the count of players is at its limit
// (name unconfirmed)
H3_REPLACE_INT(8246B330, squad_start_error_get, {
    // All other reasons
    uint32_t error = Call(ctx, base, network_squad_get_start_error);
    if (error != 0)
        return error;
    GuestFrame frame(ctx, base, 48);
    uint32_t count = frame.Address(16);
    Store32(count, 0);
    // How many players may there be?
    uint32_t limit = Call(ctx, base, session_get_player_limit);
    // The function has more arguments than registers; the rest go over the stack
    Store32(frame.Address(12), 0);  // stack arguments
    Store32(frame.Address(4), 0);
    Call(ctx, base, current_session_get_membership, 0u, 0u, 0u, 0u, 0u, 0u, 0u, count);
    return Load32(count) == limit ? 7u : 0u;
})

// Finds the animation for three names, without playing it.
//   In:  r3 where to put {graph, index}, 16 bits each; r4 animation state {+124 graph}; r5 mode; r6 weapon class;
//        r7 the animation's name
//   Out: r3 as it came; both are NONE when there is no such animation
// (name unconfirmed)
H3_REPLACE_INT(8228E7A8, animation_find, {
    uint32_t out = ctx.r3.u32, state = ctx.r4.u32, mode = ctx.r5.u32, weapon = ctx.r6.u32, name = ctx.r7.u32;
    bool graph = Load32(state + 124) != kNone;
    Store16(out, kNone);
    Store16(out + 2, kNone);
    // The object has no animations
    if (!graph)
        return out;
    GuestFrame frame(ctx, base, 80);
    // The search is done with a record on the stack: set it up, search, and clean it up again
    uint32_t found = frame.Address(0);
    Call(ctx, base, animation_state_record_initialize, found);
    if (True(Call(ctx, base, animation_manager_start_named, state, found, mode, weapon, name, 0u)))
        Store32(out, Load32(found + 8));
    Call(ctx, base, animation_state_record_clear_stopped, found);
    return out;
})

// Whether the "saving" sign is on the screen.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82478FD0, saving_indicator_is_shown, {
    // Something keeps it on
    if (Load8(kGuideIsOpen) != 0)  // whether the copy can be used
        return 1;
    // Or the last save is less than half a second ago
    uint32_t since = Load32(0x828975C4);
    // The time can be stopped; then the clock's own copy counts
    uint32_t now = Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    return int32_t(now - since) < 500 ? 1u : 0u;
})

// Finds a map in the short list of those that couldn't be copied from the disc to the hard disk. After three failures the game
// gives up.
//   In:  r3 path of the map's file
//   Out: r3 = its entry {+0 the name, +256 when it failed last, +260 how often}, or 0
// (name unconfirmed)
H3_REPLACE_INT(821F46E8, map_copy_failure_find, {
    uint32_t path = ctx.r3.u32;
    GuestFrame frame(ctx, base, 272);
    // Get the name out of the path, on the stack
    uint32_t name = frame.Address(0);
    Store8(name, 0);
    Call(ctx, base, map_name_make_path, path, name);
    for (uint32_t entry = kLevelsNotCopied; entry != kLevelsNotCopied + 8 * 264; entry += 264)
    {
        uint32_t i = 0;
        // Compare letter by letter, up to the first difference or the end (0)
        while (Load8(name + i) != 0 && Load8(name + i) == Load8(entry + i))
            ++i;
        if (Load8(name + i) == Load8(entry + i))
            return entry;
    }
    return 0;
})

// Goes on to the next thing in the level that is near a view.
//   In:  r3 cursor {+0 the present thing, +564 the view}
//   Out: r3 = 1 when there is one, else 0
// (name unconfirmed)
H3_REPLACE_INT(8222D6C8, structure_iterator_next_near, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t iterator = ctx.r3.u32;
    double scale = Real(0x820242D8);  // 2.0
    uint32_t result = Call(ctx, base, cluster_part_iterator_next, iterator);
    // Skip all that are too far away
    while (True(result))
    {
        uint32_t view = Load32(iterator + 564), item = Load32(iterator);
        double radius = Real(view + 76);
        // The view is a cylinder; make it larger by how large the thing is
        ctx.f2.f64 = Single(radius * scale + Real(item + 56));
        ctx.f1.f64 = Single(Real(item + 52) + radius);
        result = Call(ctx, base, cylinder_test_point, view + 64, item, 0u, 0u, 0u);
        if (True(result))
            break;
        result = Call(ctx, base, cluster_part_iterator_next, iterator);
    }
    return result;
})

// Finds an animation by its names and starts it.
//   In:  r3 animation state; r4 to r9 the names and how to play it
//   Out: r3 = 1 when it plays, 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(8228FF10, animation_start_by_name, {
    const uint32_t a[] = {ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32, ctx.r9.u32};
    GuestFrame frame(ctx, base, 128);
    // A request on the stack with room for two animations (44 bytes each), so that one can be blended into the other
    uint32_t request = frame.Address(0);
    Call(ctx, base, record44_reset, request + 16);
    Call(ctx, base, record44_reset, request + 60);
    Store16(request + 104, 0);
    if (!True(Call(ctx, base, animation_choose_for_action, a[0], a[1], a[2], a[3], a[4], a[5], a[6], request)))
        return 0;
    return Call(ctx, base, animation_state_apply_request, a[0], request);
})

// Points the texture camera from a place, with the player's camera shake.
//   In:  r3 place {+0 position, +12 forward, +24 up, +44 field of view}
//   Out: r3 is what sub_8244D4B0<texture_camera_set_view> left
// (name unconfirmed)
H3_REPLACE_INT(82291AB0, texture_camera_set_from_scripted_view, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t place = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // Make a matrix out of the place...
    uint32_t matrix = frame.Address(0);
    Call(ctx, base, matrix4x3_from_forward_and_up, matrix, place + 12, place + 24);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(matrix + 40 + i, Load32(place + i));
    // ... shake it...
    Call(ctx, base, matrix_apply_scenario_camera_point, matrix, Load32(objects::TlsSlot(ctx, tls::kScriptedCamera) + 80));
    // ... turn the field of view into the camera's units...
    ctx.f1.f64 = Real(place + 44);
    Call(ctx, base, field_of_view_from_lens);
    ctx.f1.f64 = Single(ctx.f1.f64 * Real(0x8202867C));  // 57.29578
    // ... and take the matrix apart again: position, forward and up
    return Call(ctx, base, texture_camera_set_view, 1u, matrix + 40, matrix + 4, matrix + 28);
})

// Gives where a unit's body ends up after an animation that starts at a certain place.
//   In:  r3, r4 and r5 unit and animation; r6 position; r7 forward; r8 where to put the matrix
//   Out: r3 = 1, or 0 when there is no such animation
// (name unconfirmed)
H3_REPLACE_INT(8252A068, surface_matrix_get, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32, position = ctx.r6.u32, forward = ctx.r7.u32, out = ctx.r8.u32;
    GuestFrame frame(ctx, base, 160);
    uint32_t matrix = frame.Address(0), found = frame.Address(64);
    // How far does the animation move the body?
    if (!True(Call(ctx, base, unit_get_animation_end, a, b, c, 0u, 3u, found)))
        return 0;
    // A matrix for where it starts, with "up" from the game's data
    Call(ctx, base, matrix4x3_from_forward_and_up, matrix, forward, 0x8203AAE4u);  // (0, 0, 1): up
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(matrix + 40 + i, Load32(position + i));
    // The two multiplied are where it ends
    Call(ctx, base, matrix4x3_multiply, matrix, found, out);
    return 1;
})

// Whether an actor no longer has to follow its command script (+2692).
//   In:  r3 actor
//   Out: r3 = 0 while the script (392 bytes) still keeps it busy, else 1
// (name unconfirmed)
H3_REPLACE_INT(825484D8, actor_command_script_is_done, {
    uint32_t actor = ctx.r3.u32;
    uint32_t prop = Load32(Element(objects::TlsSlot(ctx, tls::kActors), actor, 2700) + 2692);
    // It has none, or the script is in another state than 0
    if (prop == kNone || Load16(Element(objects::TlsSlot(ctx, tls::kCommandScripts), prop, 392) + 2) != 0)
        return 1;
    return True(Call(ctx, base, actor_command_script_is_busy, actor, prop, 3u)) ? 0u : 1u;
})

// Measures how deep something is inside something else.
//   In:  r3 query; r4 and r5 where to put the nearest and the farthest distance; r6 where to put what was hit first;
//        r7 others: the position, and afterwards what was hit second
//   Out: f1 = the depth, or 0 when they don't touch
// (name unconfirmed)
H3_REPLACE_FLOAT(8225C140, collision_depth_get, {
    uint32_t query = ctx.r3.u32, nearest = ctx.r4.u32, farthest = ctx.r5.u32, first = ctx.r6.u32, others = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    // A matrix for the position
    uint32_t matrix = frame.Address(0);
    // a matrix that changes nothing: size 1, not turned, not moved
    Call(ctx, base, placed_thing_get_transform, matrix, 0x8203AAC8u);
    // Start with the largest and the smallest number, so that the first distance found replaces both
    StoreFloat(nearest, Real(0x82021694));
    StoreFloat(farthest, Real(0x82022024));
    Store32(first, 0);
    Store32(others, 0);
    double none = Real(0x8202251C);  // 0.0
    ctx.f1.f64 = none;
    Call(ctx, base, shape_measure, query, 0u, matrix, nearest, farthest, first, others);
    // They don't touch
    if (ctx.f1.f64 == none)
    {
        StoreFloat(nearest, none);
        StoreFloat(farthest, none);
    }
    return float(ctx.f1.f64);
})
