// Small functions from many places: units, actors, object trees, the menus' lists, sessions, effects and sounds.
//
// They call other functions of the game or change its memory, in the same order as the original.
// How script functions work is explained at the top of game/script_and_session_calls.cpp.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081E90, map_get_load_state);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208B7E8, current_session_get_membership);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F4228, object_is_map_variant_placed);
H3_GAME_FUNCTION(82102A20, animation_record_pick_next_all);
H3_GAME_FUNCTION(82107DD8, matrix4x3_multiply_by_pose);
H3_GAME_FUNCTION(8210B210, biped_update_on_ground);
PPC_EXTERN_FUNC(sub_8219F058);  // sha1_make
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821F5280, loading_progress_get);
H3_GAME_FUNCTION(821F5D50, map_names_are_same);
H3_GAME_FUNCTION(822303D0, decal_system_decal_delete);
H3_GAME_FUNCTION(8224DAC0, script_arguments_evaluate);
H3_GAME_FUNCTION(82261998, object_damage_by_speed);
H3_GAME_FUNCTION(82261D50, object_collect_unit_tree);
H3_GAME_FUNCTION(8228E698, weapon_animation_start);
H3_GAME_FUNCTION(8228E980, object_find_damage_animation);
H3_GAME_FUNCTION(822AE1F8, resource_cache_end_use);
H3_GAME_FUNCTION(822AE338, resource_cache_unload);
H3_GAME_FUNCTION(822B42B0, effect_inputs_refresh);
H3_GAME_FUNCTION(822B5B08, contrail_emitter_step);
H3_GAME_FUNCTION(822FB350, animation_channel_sample_with_layers);
H3_GAME_FUNCTION(822FB4B0, animation_channel_process_events_with_layers);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(82314990, bitstream_read_byte);
H3_GAME_FUNCTION(8231A698, object_find_in_tree);
PPC_EXTERN_FUNC(sub_82329148);  // unit_has_weapon
H3_GAME_FUNCTION(8233DEA8, keyed_record_find_or_add);
H3_GAME_FUNCTION(8233DFF8, contact_batch_fill);
H3_GAME_FUNCTION(8233E100, contact_batch_add);
H3_GAME_FUNCTION(8233E1A0, damage_list_apply);
H3_GAME_FUNCTION(823556B0, unit_get_weapon_flags);
H3_GAME_FUNCTION(823557A8, unit_stimulus_is_active);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8236D598, motor_get_usual_state);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823D2188, object_get_network_kind);
H3_GAME_FUNCTION(823F7AE0, session_parameters_send_changes);
H3_GAME_FUNCTION(823F7DF0, session_parameters_send_requests);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B7A0, widget_find_list);
H3_GAME_FUNCTION(8248BE98, widget_is_below);
H3_GAME_FUNCTION(8250B490, actor_change_form);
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

    // A script function's evaluated arguments, or 0 while it waits for them.
    uint32_t ScriptArguments(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction evaluate)
    {
        // Look up the script function in the table of all of them
        uint32_t definition = Load32(0x8273E758 + uint32_t(int32_t(int16_t(ctx.r3.u16)) * 4));
        uint32_t thread = ctx.r4.u32, first = ctx.r5.u32;
        return Call(ctx, base, evaluate, thread, uint32_t(Load16(definition + 12)), definition + 14, first);
    }

    // A menu list's item (+272, 8 bytes {handle, type}, count +268) has an element: it is of type 2.
    bool ListHasElement(uint32_t list, uint32_t index)
    {
        return int32_t(index) >= 0 && int32_t(index) < int32_t(Load32(list + 268)) && Load32(list + index * 8 + 276) == 2;
    }
}

// Reads the next 4 bytes of a file as a number. The file has the lowest byte first, but the Xbox the highest.
//   In:  r3 reader {+6148 address of the next byte, +6152 how many are left in the buffer}
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(82314A50, byte_reader_next_long, {
    uint32_t reader = ctx.r3.u32;
    // Are there four in the buffer?
    int32_t left = int32_t(Load32(reader + 6152) - 4);
    Store32(reader + 6152, uint32_t(left));
    if (left >= 0)
    {
        uint32_t next = Load32(reader + 6148);
        // Turn the order of the bytes round
        uint32_t value = __builtin_bswap32(Load32(next));
        Store32(reader + 6148, next + 4);
        return value;
    }
    // Not enough: put them back, and take one byte at a time. That also fills the buffer again
    Store32(reader + 6152, uint32_t(left + 4));
    uint32_t value = Call(ctx, base, bitstream_read_byte, reader);
    for (uint32_t shift = 8; shift < 32; shift += 8)
        value |= Call(ctx, base, bitstream_read_byte, reader) << shift;
    return value;
})

// Finds an object that a map variant (Forge) has placed: this one, or one attached to it.
//   In:  r3 object
//   Out: r3 = the object, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8231A698, object_find_in_tree, {
    uint32_t object = ctx.r3.u32;
    if (True(Call(ctx, base, object_is_map_variant_placed, object)))
        return object;
    // The function calls itself for each one attached to it
    for (uint32_t child = Load32(Data(ctx, object) + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
    {
        uint32_t found = Call(ctx, base, object_find_in_tree, child);
        if (found != kNone)
            return found;
    }
    return kNone;
})

// Moves an animation on, and reports what happens on the way (footsteps, for example).
//   In:  r3 its owner; r4 list for the events; r5 channel; r9 the functions to call for events; f1 to f3 how far
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82353DB8, animation_advance, {
    uint32_t owner = ctx.r3.u32, list = ctx.r4.u32, channel = ctx.r5.u32, events = ctx.r9.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64, f3 = ctx.f3.f64;
    uint32_t animation = 0;
    // 0x8000 and up is a negative index: no animation
    if (Load16(channel + 10) < 0x8000)
        animation = Call(ctx, base, animation_graph_get_animation, objects::RawTagAddress(Load32(channel)), Load32(channel + 8));
    // Does the animation itself move the body? 255 means that it doesn't
    uint32_t kind = Load8(animation + 12);
    const uint32_t callbacks[] = {Load32(events + 8), Load32(events), Load32(events + 4)};
    GuestFrame frame(ctx, base, 32);
    // The function has more arguments than registers; this one goes over the stack
    Store32(frame.Address(4), owner);  // stack argument
    ctx.f1.f64 = f1;
    ctx.f3.f64 = f3;
    if (kind != 255)
    {
        ctx.f2.f64 = f2;
        return Call(ctx, base, animation_channel_sample_with_layers, channel, 0u, 0u, 0u, callbacks[0], callbacks[1], callbacks[2]);
    }
    ctx.f2.f64 = f3;
    return Call(ctx, base, animation_channel_process_events_with_layers, channel, list, 0u, 0u, callbacks[0], callbacks[1], callbacks[2]);
})

// Whether a unit's body is reacting to something, such as a hit.
//   In:  r3 unit
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823559C8, unit_has_active_stimulus, {
    uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t flags = frame.Address(0), result = 0;
    Store8(flags, 0);
    Store8(flags + 1, 0);
    uint32_t data = Data(ctx, unit), entries = data + uint32_t(int32_t(int16_t(Load16(data + 354))));
    // What its weapon allows matters too
    Call(ctx, base, unit_get_weapon_flags, unit, flags + 1, flags);
    uint32_t first = Load8(flags + 1), second = Load8(flags);
    // It can have four such reactions at once (28 bytes each)
    for (uint32_t i = 0; i < 4; ++i)
    {
        result = Call(ctx, base, unit_stimulus_is_active, unit, entries + i * 28, i, first, second);
        if (True(result))
            break;
    }
    return result;
})

// Tells whether this console may make an object by itself. In a network game a client may not if it is an object that all consoles share:
// that one comes from the host.
//   In:  r3 what is to be made {the object's tag, or NONE, ..}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823A9430, object_may_be_made_here, {
    uint32_t tag = Load32(ctx.r3.u32);
    if (tag == kNone)
        return 0;
    // Everybody but a client may
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) != simulation::kClient)
        return 1;
    return Call(ctx, base, object_get_network_kind, tag, kNone, 0u) == kNone ? 1u : 0u;
})

// Tests the straight way between two points for the AI, over the ground it can walk on.
//   In:  r3 from; r4 where in the level that is; r5 to; r6 where that is; r7 something to leave out
//   Out: r3 is what sub_820C9B58<ai_sector_path_test> left, or 0 when both points are the same
// (name unconfirmed)
H3_REPLACE_INT(8251B5C0, ai_straight_path_between_points, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t from = ctx.r3.u32, location = ctx.r4.u32, to = ctx.r5.u32, target = ctx.r6.u32, ignored = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t direction = frame.Address(0);
    // The direction is the difference, made one long
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(to + i) - Real(from + i)));
    Call(ctx, base, vector3d_normalize, direction);
    // The length comes back in f1; 0 means the same point
    if (!(ctx.f1.f64 > Real(0x8202251C)))  // 0.0
        return 0;
    return Call(ctx, base, ai_sector_path_test, from, location, target, direction, ignored, ignored, frame.Address(16));
})

// Gives how alert an actor is.
//   In:  r3 actor {+20 unit, +1672 state}
//   Out: r3 = 2 in state 5 or while its body reacts to something, else 0
// (name unconfirmed)
H3_REPLACE_INT(82566CF0, actor_alert_level_get, {
    uint32_t actor = TlsElement(ctx, tls::kActors, ctx.r3.u32, 2700);
    if (Load32(actor + 1672) == 5)
        return 2;
    uint32_t unit = Load32(actor + 20);
    return unit != kNone && True(Call(ctx, base, unit_has_active_stimulus, unit)) ? 2u : 0u;
})

// Gives how much of a map's sound file is loaded.
//   In:  r3 name of the file
//   Out: f1 = 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(821F5390, sound_file_progress_get, {
    uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t progress = frame.Address(0);
    StoreFloat(progress, Real(0x8202251C));  // 0.0
    uint32_t state = Call(ctx, base, map_get_load_state, name);
    // It is loaded
    if (state == 3)
        return objects::LoadFloat(0x820221FC);
    // Nothing is loading, or another file is
    if (state != 2 || !True(Call(ctx, base, map_names_are_same, 0x829DF245u, name)))
        return objects::LoadFloat(0x8202251C);
    Call(ctx, base, loading_progress_get, progress);
    return objects::LoadFloat(progress);
})

// Whether a place for a player at one console of a session is taken, by a certain player if wanted.
//   In:  r3 session; r4 address of the player's id (8 bytes), or 0 for anybody; r5 console; r6 which of its places
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823CABF8, session_player_is_on_peer, {
    uint32_t session = ctx.r3.u32, id = ctx.r4.u32, peer = ctx.r5.u32, slot = ctx.r6.u32;
    // Is there such a console? One bit for each (>> 5 picks the word, & 31 the bit)
    if ((Load32(session + (uint32_t(int32_t(peer) >> 5) + 9) * 4) & (1u << (peer & 31))) == 0)
        return 0;
    // Which player has that place?
    uint32_t player = Load32(session + (peer * 70 + slot + 75) * 4);
    if (player == kNone)
        return 0;
    if (id == 0)
        return 1;
    uint32_t known = session + player * 312 + 4532;
    return Load32(known) == Load32(id) && Load32(known + 4) == Load32(id + 4) ? 1u : 0u;
})

// Takes an entry of a cache out of its lists.
//   In:  r3 cache; r4 the entry
//   Out: r3 is what sub_822AE338 left
// (name unconfirmed)
H3_REPLACE_INT(822AE5B0, cache_entry_unlink, {
    uint32_t groups = ctx.r3.u32, group = ctx.r4.u32, index = group & 0xFFFF;
    Call(ctx, base, resource_cache_end_use, groups, group);
    uint32_t result = Call(ctx, base, resource_cache_unload, groups, group);
    uint32_t entry = Load32(Load32(groups + 8) + 68) + index * 8, kind = Load8(entry + 3);
    // It has no state any more
    Store8(entry + 3, 0);
    // In state 4 it had a bit of its own as well (32 to a word)
    if (kind == 4)
    {
        uint32_t word = Load32(Load32(groups + 80) + 20) + (index >> 5) * 4;
        Store32(word, Load32(word) & ~(1u << (index & 31)));
    }
    return result;
})

// Moves a particle system on: each of its emitters makes new particles.
//   In:  r3 system; r5 1 to fix a trail's last point, 0 to let it move along; r6 state (the inputs for the effect's numbers);
//        f1 seconds that have passed
//   Out: r3 is what the last call left
// (name unconfirmed)
H3_REPLACE_INT(822B5090, particle_system_emitters_update, {
    uint32_t system = ctx.r3.u32, isFixed = ctx.r5.u32, state = ctx.r6.u32, result = system;
    double delta = ctx.f1.f64;
    GuestFrame frame(ctx, base, 64);  // the callees leave stack addresses in r3
    // The inputs still belong to another system: work out again what depends on that
    if (system != Load32(state + 4))
    {
        uint32_t known = Load32(state + 80);
        Store32(state + 4, system);
        Store32(state + 80, known & ~0x800u);
        result = Call(ctx, base, effect_inputs_refresh, state, 2048u);
    }
    // The emitters are a linked list: each has the handle of the next one at +4
    for (uint32_t handle = Load32(system + 12); handle != kNone;)
    {
        uint32_t emitter = TlsElement(ctx, tls::kContrailsSecond, handle, 76);
        ctx.f1.f64 = delta;
        result = Call(ctx, base, contrail_emitter_step, emitter, 0u, isFixed, state);
        handle = Load32(emitter + 4);
    }
    return result;
})

// The script function that gives how far a machine (a door, a lift) has moved: 0 at one end, 1 at the other. That is
// the number at +372 of its data.
// (name from the game's own list of script functions)
H3_REPLACE_INT(822C3D90, script_device_get_position, {
    uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, script_arguments_evaluate);
    // They aren't worked out yet: come back later
    if (arguments == 0)
        return 0;
    uint32_t object = Load32(arguments);
    // 0 for NONE
    uint32_t value = object != kNone ? Load32(Data(ctx, object) + 372) : Load32(0x8202251C);  // 0.0
    return Call(ctx, base, hs_thread_return, thread, value);
})

// Adds a contact (two things that touch) to a batch, which is sent to the physics as a whole.
//   In:  r3 batch {+2980 how many it has}; r4 contact
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8233E100, contact_batch_add, {
    uint32_t batch = ctx.r3.u32, contact = ctx.r4.u32;
    int32_t count = int32_t(Load32(batch + 2980));
    // There is room for 128
    if (count < 128)
    {
        Store32(batch + 2980, uint32_t(count + 1));
        if (count != -1)
        {
            // It also needs a place for its material. If there is none, take back the count
            uint32_t foundOrAdd = Call(ctx, base, keyed_record_find_or_add, batch, contact);
            if (foundOrAdd != kNone)
            {
                Call(ctx, base, contact_batch_fill, batch, uint32_t(count), foundOrAdd, contact);
                return 1;
            }
            Store32(batch + 2980, Load32(batch + 2980) - 1);
        }
    }
    // Full: send the batch, and then try again with an empty one
    Call(ctx, base, damage_list_apply, batch);
    return Call(ctx, base, contact_batch_add, batch, contact);
})

// Tells the other consoles who is in the session.
//   In:  r3 owner {+0x62A20 session}
//   Out: r3 is what the last function left, or the session
// (name unconfirmed)
H3_REPLACE_INT(823F79C8, session_membership_send, {
    uint32_t owner = ctx.r3.u32, session = Load32(owner + 0x62A20), state = Load32(session + 0x679F8);
    // Only while a game is on
    if (state < 4 || state >= 9)
        return session;
    // The console that runs the session tells all others; the rest only tell that one
    if (True(Call(ctx, base, session_is_host, session)))
        return Call(ctx, base, session_parameters_send_changes, owner);
    return Call(ctx, base, session_parameters_send_requests, owner);
})

// Gives the short name (30 bytes) of a player in one of the menus' lists.
//   In:  r3 list; r4 which entry; r5 where to put it
//   Out: r3 = 1, or 0 when the entry isn't a player
// (name unconfirmed)
H3_REPLACE_INT(824894C8, list_item_get_label, {
    uint32_t list = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32;
    if (!ListHasElement(list, index))
        return 0;
    // The entry has the player's handle
    uint32_t element = Call(ctx, base, datum_try_and_get, objects::TlsSlot(ctx, tls::kPlayers), Load32(list + (index + 34) * 8));
    if (element == 0)
        return 0;
    Call(ctx, base, memory_copy, out, element + 112, 30u);
    return 1;
})

// Whether a widget is the one that is selected now, or part of it.
//   In:  r3 widget
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8248BDF8, widget_has_focus, {
    uint32_t widget = ctx.r3.u32;
    // Find its screen (type 8). +216 of that is what is selected; +220 switches it off
    uint32_t screen = Load32(widget + 8) == 8 ? widget : Call(ctx, base, widget_find_own_screen, widget);
    if (screen == 0 || Load8(screen + 220) != 0)
        return 0;
    uint32_t focused = Load32(screen + 216);
    if (focused == 0)
        return 0;
    // Everything in a list counts as the list
    uint32_t list = Load32(widget + 8) == 5 ? 0u : Call(ctx, base, widget_find_list, widget);
    return Call(ctx, base, widget_is_below, focused, list != 0 ? list : widget);
})

// Whether a flood creature that shoots wants to become something else.
// The three forms are 0 (shoots), 1 (tank) and 2 (sneaks). Changing into 2 begins right here.
//   In:  r3 actor {+20 unit, +60 it is time to decide, +1166 passed on, +1168 into which form, or -1}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "ranged_morph")
H3_REPLACE_INT(82573028, behavior_ranged_morph_wants, {
    uint32_t handle = ctx.r3.u32, actor = TlsElement(ctx, tls::kActors, handle, 2700);
    uint32_t form = uint32_t(Short(actor + 1168));
    // It doesn't want to change, or its body is busy with something else
    if (form == kNone || True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
        return 0;
    if (form < 2)
        return Load8(actor + 60) != 0 ? 3u : 0u;
    // Into one that sneaks: this needs no behavior of its own
    if (form == 2)
        Call(ctx, base, actor_change_form, handle, 2u, uint32_t(Load8(actor + 1166)), 1u);
    return 0;
})

// Turns and moves a matrix by one of the scenario's camera positions.
//   In:  r3 matrix, which is changed; r4 which camera position (28 bytes each), or NONE
//   Out: r3 is what the multiplication left, or the matrix
// (name unconfirmed)
H3_REPLACE_INT(82290EE0, matrix_apply_scenario_camera_point, {
    uint32_t matrix = ctx.r3.u32, player = ctx.r4.u32;
    if (player == kNone)
        return matrix;
    uint32_t shake = Load32(Load32(kScenario) + 1076) + player * 28;  // the level's definition (the "scenario")
    GuestFrame frame(ctx, base, 112);
    // Build a matrix for it: forward from two angles, up from forward
    uint32_t forward = frame.Address(0), up = frame.Address(16), rotation = frame.Address(32);
    Call(ctx, base, vector3d_from_angles, forward, shake + 20);
    Call(ctx, base, vector3d_up_perpendicular, forward, up);
    Call(ctx, base, matrix4x3_from_forward_and_up, rotation, forward, up);
    // Its position goes to +40
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(rotation + 40 + i, Load32(shake + 8 + i));
    // Multiply the two
    return Call(ctx, base, matrix4x3_multiply, rotation, matrix, matrix);
})

// Is the animation over that a unit was told to play? Then it goes back to its usual state, one tick later.
//   In:  r3 unit
//   Out: r3 the state that follows, or NONE: it goes on
// (name unconfirmed)
H3_REPLACE_INT(82391EE0, motor_custom_animation_choose_next, {
    uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    uint32_t state = data + uint32_t(Short(data + 358));
    // A biped first lets go of what it holds
    if (Load8(data + 154) == 0)
    {
        GuestFrame frame(ctx, base, 64);
        Call(ctx, base, biped_update_on_ground, unit, 0u, 0u, 0u, 0u, frame.Address(0));
    }
    // It isn't over
    if (Load8(state + 8) == 0)
        return kNone;
    // Wait for one more tick
    int32_t times = int16_t(Load16(state + 10) + 1);
    Store16(state + 10, uint32_t(times));
    return times > 1 ? Call(ctx, base, motor_get_usual_state, unit) : kNone;
})

// Tells which AI character is on its way to a seat of a vehicle, so that no other one of its side takes it. A vehicle has
// two lists of 64 seats: one for the players' friends and one for all others.
//   In:  r3 vehicle; r4 which seat, 0 to 63; r5 the team that asks
//   Out: r3 = the character, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8251AEF8, vehicle_seat_get_next_user, {
    uint32_t vehicle = ctx.r3.u32, seat = ctx.r4.u32, team = ctx.r5.u32;
    if (seat > 63)
        return kNone;
    // Team 1 is the player's
    bool first = team == 1 || True(Call(ctx, base, teams_are_allied, team, 1u));
    return Load32(Data(ctx, vehicle) + (seat + (first ? 0 : 64) + 326) * 4);
})

// Deletes a system of decals (pictures on surfaces, such as bullet holes) with all of its decals.
//   In:  r3 system, or NONE
//   Out: r3 is what sub_82085528<datum_delete> left
// (name unconfirmed)
H3_REPLACE_INT(8222F760, decal_system_delete, {
    uint32_t handle = ctx.r3.u32;
    if (handle == kNone)
        return handle;
    uint32_t element = TlsElement(ctx, tls::kDecalSystems, handle, 80);
    for (uint32_t child = Load32(element + 8); child != kNone;)
    {
        // Read the next one's handle before this one is gone
        uint32_t next = Load32(TlsElement(ctx, tls::kDecals, child, 196) + 12);
        Call(ctx, base, decal_system_decal_delete, child);
        child = next;
    }
    // There are two kinds, and a count for each (16 bytes apart): one less
    uint32_t count = objects::TlsSlot(ctx, tls::kDecalCounts) + ((Load32(element + 12) << 4) & 0x10);
    Store32(count, Load32(count) - 1);
    return Call(ctx, base, datum_delete, objects::TlsSlot(ctx, tls::kDecalSystems), handle);
})

// Finds an animation and gives where a marker (a named place on the body) is when it starts.
//   In:  r3 animation state {+124 graph, +132 mode}; r4 where to put it; r5 mode; r6 the animation's name; r7 to r10
//        the rest of its description
//   Out: r3 is what sub_8228E698<weapon_animation_start> left, or 0 without such an animation
// (name unconfirmed)
H3_REPLACE_INT(8228EB20, animation_get_marker, {
    uint32_t state = ctx.r3.u32, out = ctx.r4.u32, mode = ctx.r5.u32, name = ctx.r6.u32;
    const uint32_t rest[] = {ctx.r7.u32, ctx.r8.u32, ctx.r9.u32, ctx.r10.u32};
    // 226 is "any": use the present mode
    if (mode == names::kCurrent)
        mode = Load32(state + 132);
    GuestFrame frame(ctx, base, 96);
    uint32_t chosen = frame.Address(0), channel = frame.Address(16);
    Call(ctx, base, object_find_damage_animation, chosen, state, mode, name, rest[0], rest[1], rest[2], rest[3]);
    // A negative index means none
    if (Short(chosen + 2) < 0)
        return 0;
    // Start it on a channel of its own, on the stack, so that the object itself doesn't change
    Call(ctx, base, record44_reset, channel);
    Store32(channel + 4, name);
    Store32(channel, Load32(state + 124));
    Store32(channel + 8, Load32(chosen));
    Store8(channel + 14, 3);
    Store16(channel + 12, 29);
    Call(ctx, base, animation_record_pick_next_all, state, channel);
    return Call(ctx, base, weapon_animation_start, state, out, channel);
})

// Works out where each bone of a model is in the world. A bone is described relative to its parent bone.
//   In:  r3 model {+24 the bones, 32 bytes each: +8 the parent}; r4 the first bone; r5 how many; r6 where to put the
//        matrices (52 bytes each); r7 the bones' own rotations and positions (32 bytes each); r8 the matrix for the
//        whole model
//   Out: r3 is what the last multiplication left
// (name unconfirmed)
H3_REPLACE_INT(822FC828, nodes_compose, {
    uint32_t nodes = ctx.r3.u32, first = ctx.r4.u32, out = ctx.r6.u32, in = ctx.r7.u32, root = ctx.r8.u32, result = nodes;
    int32_t count = int32_t(ctx.r5.u32);
    if (count <= 0)
        return result;
    // The first bone has no parent: it goes by the matrix for the whole model
    if (first == 0)
    {
        result = Call(ctx, base, matrix4x3_multiply_by_pose, root, in, out);
        first = 1;
        --count;
    }
    if (count <= 0)
        return result;
    uint32_t node = Load32(nodes + 24) + first * 32;
    // A parent always comes before its children, so its matrix is ready
    for (uint32_t i = first; count > 0; ++i, --count, node += 32)
        result = Call(ctx, base, matrix4x3_multiply_by_pose, out + uint32_t(Short(node + 8)) * 52, in + i * 32, out + i * 52);
    return result;
})

// Puts back to the start what is known about the light that falls on an object (see object_get_render_state).
//   In:  r3 the light's state (592 bytes): {+0 the object, .., +28 the light itself, 504 bytes, .., +532 rooms of the map}
//   Out: r3 is what the copy left
// (name unconfirmed)
H3_REPLACE_INT(8244A218, object_light_state_reset, {
    uint32_t light = ctx.r3.u32;
    Call(ctx, base, memory_fill, light, 0u, 592u);
    // Belongs to no object yet
    Store32(light, kNone);
    Store32(light + 8, kNone);
    // The usual light, until it is known better
    uint32_t result = Call(ctx, base, memory_copy, light + 28, kUsualLight, 504u);  // how bright usually
    double level = Real(0x82000AA8);  // -0.0
    StoreFloat(light + 16, level);
    StoreFloat(light + 20, level);
    StoreFloat(light + 24, Real(0x82032938));  // -1.0
    Store32(light + 548, kNone);
    StoreFloat(light + 544, Real(0x820221FC));  // 1.0
    // Six numbers of 16 bits: "none"
    for (uint32_t i = 532; i < 544; i += 2)
        Store16(light + i, kNone);
    return result;
})

// Gives the record of one of the group's players.
//   In:  r3 player
//   Out: r3 = the record, or 0 when there is no such player
// (name unconfirmed)
H3_REPLACE_INT(8246C928, squad_player_get, {
    uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t known = frame.Address(16), players = frame.Address(20);
    // The function has more arguments than registers; these two go over the stack. They say where to put the answers
    Store32(frame.Address(4), known);  // stack arguments
    Store32(frame.Address(12), players);
    if (!True(Call(ctx, base, current_session_get_membership, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u)))
        return 0;
    // Is there such a player? One bit each; 32 and up gives 0
    uint32_t bit = (player & 0x20) != 0 ? 0u : 1u << (player & 31);
    return (Load32(known) & bit) != 0 ? Load32(players) + player * 312 + 32 : 0u;
})

// Gives the text of a player in one of the menus' lists.
//   In:  r3 list; r4 which entry; r6 where to put it (16 bits per letter)
//   Out: r3 = 1, or 0 when the entry isn't a player
// (name unconfirmed)
H3_REPLACE_INT(82489420, list_item_get_text, {
    uint32_t list = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r6.u32;
    if (!ListHasElement(list, index))
        return 0;
    // The entry has the player's handle
    uint32_t handle = Load32(list + (index + 34) * 8), array = objects::TlsSlot(ctx, tls::kPlayers);
    if (Call(ctx, base, datum_try_and_get, array, handle) == 0)
        return 0;
    Call(ctx, base, wchar_string_copy_1024, out, Element(array, handle, 880) + 280);
    return 1;
})

// Tests something against a unit and everything attached to it.
//   In:  r3, r4, r7, r10 and f1 to f3 what to test with; r5 object
//   Out: r3 is what the last test left
// (name unconfirmed)
H3_REPLACE_INT(822618F0, object_tree_collide, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, object = ctx.r5.u32, c = ctx.r7.u32, d = ctx.r10.u32;
    const double reals[] = {ctx.f1.f64, ctx.f2.f64, ctx.f3.f64};
    GuestFrame frame(ctx, base, 2096);
    uint32_t list = frame.Address(16);
    Store32(list, 0);
    // List the unit and what is attached to it, on the stack
    uint32_t result = Call(ctx, base, object_collect_unit_tree, object, list);
    for (int32_t i = 0; i < int32_t(Load32(list)); ++i)
    {
        // Set the registers again for each one: the call before has changed them
        Store32(frame.Address(4), d);  // stack argument
        ctx.f1.f64 = reals[0];
        ctx.f2.f64 = reals[1];
        ctx.f3.f64 = reals[2];
        result = Call(ctx, base, object_damage_by_speed, a, b, Load32(list + 4 + uint32_t(i) * 4), 0u, c, 0u, 0u, 0u);
    }
    return result;
})
