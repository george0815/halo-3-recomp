// More small functions from many places: sounds that belong to an animation, network statistics, camouflage, scripts,
// particles, what units do next, physics shapes, the first-person weapons, the menus.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/speech_names.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

namespace motor_states = h3::native::motor_states;

namespace motor_tasks = h3::native::motor_tasks;
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820AC230, marker_volume_contains_point);
H3_GAME_FUNCTION(820C0CC8, mixing_board_get_weight);
H3_GAME_FUNCTION(820C2288, actor_test_danger);
H3_GAME_FUNCTION(820C8898, actor_get_morph_form);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E6368, short_to_real_scaled);
H3_GAME_FUNCTION(820F6988, physics_shapes_prepare);
H3_GAME_FUNCTION(8210B210, biped_update_on_ground);
H3_GAME_FUNCTION(8210EBD8, biped_get_tick_velocities);
H3_GAME_FUNCTION(8210EE80, biped_check_fall);
H3_GAME_FUNCTION(821634D0, see_through_list_add);
H3_GAME_FUNCTION(82189498, text_drawer_prepare);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(82189A10, text_draw);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(821981E8, ustrnlen_256);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821F0188, map_request_copy);
H3_GAME_FUNCTION(8221F888, object_definition_visit_permutation);
H3_GAME_FUNCTION(8221F9C0, object_definition_visit_variant);
H3_GAME_FUNCTION(8221FDB0, store_fill_if_needed);
H3_GAME_FUNCTION(8224DAC0, script_arguments_evaluate);
H3_GAME_FUNCTION(822FBBA0, effect_color_block_get);
H3_GAME_FUNCTION(82301B60, pose_mix_animation);
H3_GAME_FUNCTION(82302918, node_masks_combine);
H3_GAME_FUNCTION(82327BB0, unit_find_driver_and_gunner);
H3_GAME_FUNCTION(8232DAE0, object_begin_disappearing);
H3_GAME_FUNCTION(8232DB50, unit_fade_restart);
H3_GAME_FUNCTION(82347FC8, unit_align_bones_with_other);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8235CC78, weapon_update_owner_flags);
H3_GAME_FUNCTION(823846F8, animation_name_get_kind);
H3_GAME_FUNCTION(8238A860, flyer_choose_animation);
H3_GAME_FUNCTION(824202B0, voice_listeners_update);
H3_GAME_FUNCTION(82420500, voice_find_allowed);
H3_GAME_FUNCTION(82420658, voice_find_near);
H3_GAME_FUNCTION(82420988, voice_find_heard_by_dead);
H3_GAME_FUNCTION(82420B88, voice_update_who_hears);
H3_GAME_FUNCTION(824216B8, voice_find_heard_in_lobby);
H3_GAME_FUNCTION(82421840, voice_choose_listeners);
H3_GAME_FUNCTION(824219D8, voice_update_talkers);
H3_GAME_FUNCTION(82474178, first_person_try_to_start_movement);
H3_GAME_FUNCTION(82476988, first_person_set_body);
H3_GAME_FUNCTION(824932C8, text_replace_special_characters);
H3_GAME_FUNCTION(8250B490, actor_change_form);
H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(82564A18, clump_choose_line_for_change);
H3_GAME_FUNCTION(82564E60, actor_say);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp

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

    void Copy12(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // A script function's evaluated arguments, or 0 while it waits for them.
    uint32_t ScriptArguments(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction evaluate)
    {
        // The table of all script functions; its entry says how many arguments there are and of what types
        uint32_t definition = Load32(0x8273E758 + uint32_t(int32_t(int16_t(ctx.r3.u16)) * 4));
        uint32_t thread = ctx.r4.u32, first = ctx.r5.u32;
        return Call(ctx, base, evaluate, thread, uint32_t(Load16(definition + 12)), definition + 14, first);
    }

    // Effects that belong to what a unit does (hitting, for example), by the state that its animation is in
    uint32_t PlayEffects(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction isOn, h3::native::GuestFunction get,
        h3::native::GuestFunction choose,
                         h3::native::GuestFunction play, uint32_t kind, uint32_t mode)
    {
        uint32_t object = ctx.r3.u32, effects = ctx.r4.u32, place = ctx.r5.u32, scale = ctx.r6.u32;
        uint32_t data = Data(ctx, object), state = data + uint32_t(Short(data + 336));
        // Does the animation have events of this kind?
        uint32_t result = Call(ctx, base, isOn, state);
        if (!True(result) || effects == kNone)
            return result;
        GuestFrame frame(ctx, base, 112);
        uint32_t events = frame.Address(16), location = frame.Address(32);
        Call(ctx, base, get, events, state, kind, 1u);
        // How strong is each channel now? Without any there is nothing to play
        bool any = Short(events) > 0;
        result = Call(ctx, base, choose, events);
        if (!any)
            return result;
        // The function has more arguments than registers; the rest go over the stack
        Store32(frame.Address(4), scale);  // stack argument
        // An empty record for "where"
        Store32(location, kNone);
        Store32(location + 4, kNone);
        Store16(location + 8, kNone);
        Store16(location + 10, 0);
        Store32(location + 12, kNone);
        Store32(location + 16, kNone);
        return Call(ctx, base, play, object, effects, kNone, mode, 0u, state, location, place);
    }
}

// Tells the online service which map is being played, in multiplayer.
//   In:  nothing
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(823DE7C0, online_presence_update_map, {
    uint32_t result = ctx.r3.u32, game = objects::TlsSlot(ctx, tls::kGameGlobals);
    // No game is running
    if (game == 0 || Load8(game + 0xF820) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return result;
    // Only in multiplayer (2)
    if (Load32(game + 16) != 2 || Load8(game + 0xF828) == 0)
        return result;
    GuestFrame frame(ctx, base, 144);
    uint32_t name = frame.Address(0);
    // Lock number 22, so that no other thread changes the name while it is copied
    Call(ctx, base, lock_take, 22u);
    Store8(name, 0);
    Call(ctx, base, csstrncpy, name, 0x8296E1B0u, 128u);
    Store8(name + 127, 0);
    Call(ctx, base, lock_release, 22u);
    return Call(ctx, base, map_request_copy, kNone, name, 1u);
})

// Plays the events (footsteps, sounds) an animation has between two moments.
//   In:  r3 channel {+0 graph, +12 flags}; r4 animation; r6, r8 the channels it is mixed from and to; r9 what to call
//        for each event, or 0; r10 passed on; f1 from; f2 to; one more argument on the stack
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822FBD90, animation_frames_play, {
    uint32_t channel = ctx.r3.u32, owner = ctx.r4.u32, to = ctx.r8.u32, events = ctx.r9.u32, out = ctx.r10.u32;
    // The last argument is on the caller's stack
    bool whole = Load8(ctx.r1.u32 + 103) != 0 || (Load16(channel + 12) & 0x40) != 0;  // stack argument
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64;
    GuestFrame frame(ctx, base, 128);
    uint32_t mask = frame.Address(32);
    // Which bones does it move? Only the events for those count
    uint32_t known = Call(ctx, base, effect_color_block_get, channel);
    uint32_t result = Call(ctx, base, node_masks_combine, known, to, mask);
    // Nobody wants to know
    if (events == 0)
        return result;
    double none = Real(0x8202251C);  // 0.0
    if (!True(result))
        mask = 0;
    // The function has more arguments than registers; the rest go over the stack
    Store8(frame.Address(7), 0);  // stack argument
    ctx.f1.f64 = f1;
    ctx.f2.f64 = f2;
    ctx.f3.f64 = none;
    ctx.f4.f64 = none;
    return Call(ctx, base, pose_mix_animation, Load32(channel), owner, events, 0u, 0u, mask, out, whole ? 1u : 0u);
})

// Plays the sounds of a unit's animation for its events of kind 5. See PlayEffects above.
//   In:  r3 unit; r4 effects, or NONE; r5 and r6 passed on
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(823481D0, unit_play_effects_5, {
    return PlayEffects(ctx, base, animation_state_keyframes_enabled, mixing_board_get_weight, short_to_real_scaled,
        unit_align_bones_with_other, 5, 1);
})

// The same for the events of kind 6.
//   In:  r3 unit; r4 effects, or NONE; r5 and r6 passed on
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(823482C0, unit_play_effects_6, {
    return PlayEffects(ctx, base, animation_state_keyframes_enabled, mixing_board_get_weight, short_to_real_scaled,
        unit_align_bones_with_other, 6, 0);
})

// Goes on with the statistics about the network connection, if they are on.
//   In:  nothing
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8241FA38, network_statistics_update, {
    if (Load8(kVoiceNotes) == 0)
        return ctx.r3.u32;
    uint32_t foundAllowed = Call(ctx, base, voice_find_allowed);
    bool up = Load8(kVoices + 953) != 0;
    int32_t state = int32_t(Load32(kVoices + 16));
    // In a session (states 1 and 2): one step after the other
    if (up && state > 0 && state <= 2)
    {
        Call(ctx, base, voice_listeners_update);
        Call(ctx, base, voice_find_near, kVoiceNotes);
        Call(ctx, base, voice_update_talkers);
        Call(ctx, base, voice_find_heard_by_dead);
        Call(ctx, base, voice_update_who_hears);
        Call(ctx, base, voice_find_heard_in_lobby);
        foundAllowed = Call(ctx, base, game_is_playback);
        return True(foundAllowed) ? Call(ctx, base, voice_choose_listeners) : foundAllowed;
    }
    // In a game (3 and 4) only the last step
    return up && state >= 3 && state <= 4 ? Call(ctx, base, voice_choose_listeners) : foundAllowed;
})

// Makes an actor invisible, or visible again.
//   In:  r3 actor; r4 1 to make it invisible
//   Out: r3 = 1, or 0 when it has no body
// (name unconfirmed)
H3_REPLACE_INT(82502F20, actor_set_active_camouflage, {
    uint32_t handle = ctx.r3.u32, on = ctx.r4.u32, actor = Actor(ctx, handle), unit = Load32(actor + 20);
    if (unit == kNone)
        return 0;
    // Fade back in
    if (!True(on))
    {
        ctx.f1.f64 = Real(0x8202A1A4);  // 4.0
        Call(ctx, base, unit_fade_restart, unit);
        return 1;
    }
    // It can still be seen. Somebody may say "He's going stealth again!"
    if ((Load32(Data(ctx, unit) + 372) & 8) == 0)
        Call(ctx, base, actor_say, handle, h3::native::speech::kHidesAgain, kNone);
    ctx.f1.f64 = Real(0x8202A1A4);
    Call(ctx, base, object_begin_disappearing, Load32(actor + 20), 0u, 0u);
    return 1;
})

// Whether an actor in a vehicle wants to avoid an enemy or a danger, because of which it can't stay where it is.
//   In:  r3 actor {+1488 the place it shoots from}; r4 passed on
//   Out: r3 = 0 (no), 1 (a little) or 3 (yes)
// (name from the game's own list of behaviors: "vehicle_avoid")
H3_REPLACE_INT(8252BB08, behavior_vehicle_avoid_wants, {
    uint32_t handle = ctx.r3.u32, target = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 64);
    // Three answers, one byte each
    uint32_t flags = frame.Address(0);
    ctx.f1.f64 = Real(0x82022DC0);  // 0.5
    if (!True(Call(ctx, base, actor_test_danger, handle, target, flags, flags + 1, flags + 2, 0u, 0u)))
        return 0;
    bool a = Load8(flags) != 0, b = Load8(flags + 1) != 0, c = Load8(flags + 2) != 0;
    uint32_t style = Load32(actor + 1488);
    // Remember that the place was no good, so that it isn't chosen again at once
    if ((a || (c && !b)) && style != Load32(0x8272D274))  // "none", as a place to shoot from
        Call(ctx, base, actor_recent_value_add, handle, style, 1u);
    return b || c ? 3u : 1u;
})

// Goes through all that a kind of thing can look like, so that its shaders are loaded before they are needed.
//   In:  r3 who collects them; r4 the tag of the thing, or NONE
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8221FCC0, object_definition_visit, {
    uint32_t visitor = ctx.r3.u32, thing = ctx.r4.u32;
    if (thing == kNone)
        return visitor;
    // The thing's model (+64) has a list with all forms for each of its parts
    uint32_t model = Load32(objects::RawTagAddress(thing) + 64);
    if (model != kNone)
    {
        uint32_t definition = objects::RawTagAddress(model);
        for (int32_t region = 0; region < int32_t(Load32(definition + 160)); ++region)
        {
            uint32_t entry = Load32(definition + 164) + uint32_t(region) * 20;
            for (int32_t i = 0; i < int32_t(Load32(entry + 8)); ++i)
                Call(ctx, base, object_definition_visit_permutation, visitor, thing, uint32_t(region), uint32_t(i));
        }
        // Then its variants
        for (int32_t i = 0; i < int32_t(Load32(definition + 100)); ++i)
            Call(ctx, base, object_definition_visit_variant, visitor, thing, uint32_t(i));
    }
    // And at last what the thing has besides its model
    return Call(ctx, base, store_fill_if_needed, visitor, thing);
})

// Puts the particles of a system into the list of see-through things. Those are drawn from back to front.
//   In:  r3 system {+12 the first emitter}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822B5200, particle_emitters_submit, {
    uint32_t result = ctx.r3.u32;
    for (uint32_t handle = Load32(result + 12); handle != kNone;)
    {
        // From the emitter to its place, from there to the system, and from that to the definition
        uint32_t emitter = TlsElement(ctx, tls::kContrailsSecond, handle, 76);
        uint32_t location = TlsElement(ctx, tls::kContrails, Load32(emitter + 20), 96), system = TlsElement(ctx, tls::kContrailSystems,
            Load32(location + 8), 48);
        uint32_t definition = Load32(objects::RawTagAddress(Load32(system + 16)) + 4) + Load32(emitter + 16) * 620;
        ctx.f1.f64 = ctx.f2.f64 = Real(0x8202251C);  // 0.0
        // 0x822B5D00 is the function that will draw them when it is their turn
        result = Call(ctx, base, see_through_list_add, location + 60, 0u, 0u, uint32_t(Load8(definition + 358)), 0x822B5D00u, emitter,
            kNone);
        handle = Load32(emitter + 4);
    }
    return result;
})

// The script function (volume_test_players): whether any player is inside a trigger volume.
//   In:  r3 number of the script function; r4 the script's thread; r5 1 for the first call
//   Out: r3 is what sub_820AB8A0<hs_thread_return> left, or 0 while the arguments aren't ready
// (name from the game's own list of script functions)
H3_REPLACE_INT(822BCA08, script_volume_test_players, {
    uint32_t thread = ctx.r4.u32, arguments = ScriptArguments(ctx, base, script_arguments_evaluate);
    if (arguments == 0)
        return 0;
    uint32_t volume = uint32_t(Short(arguments)), found = 0;
    GuestFrame frame(ctx, base, 80);
    // Set up a cursor over all players on the stack
    uint32_t iterator = frame.Address(20);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, tls::kPlayers));
    for (uint32_t player = Call(ctx, base, data_iterator_next, iterator); player != 0; player = Call(ctx, base, data_iterator_next,
        iterator))
    {
        // +40 is the player's body; its middle point (+32) counts
        uint32_t object = Load32(player + 40);
        if (object != kNone && True(Call(ctx, base, marker_volume_contains_point, volume, Data(ctx, object) + 32)))
        {
            found = 1;
            break;
        }
    }
    // A yes / no result is in the upper 8 bits of the word
    return Call(ctx, base, hs_thread_return, thread, found << 24);
})

// Lets a creature leap: gives it the push that was put aside for that.
//   In:  r3 the creature
//   Out: r3 = 1, or 0 when nothing waits
// (name unconfirmed)
H3_REPLACE_INT(82392C60, creature_begin_leap, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    // Flags say whether it may; +368 is somebody who holds it
    if ((Load16(data + 384) & 0x10) == 0 || (Load16(data + 364) & 0x20) != 0 || Load32(data + 368) != 0)
        return 0;
    // Its own part of the record, where the push waits (+87 whether, +88 the vector)
    uint32_t part = data + uint32_t(Short(data + 374));
    if (part == 0 || Load8(part + 87) == 0)
        return 0;
    GuestFrame frame(ctx, base, 32);
    uint32_t position = frame.Address(0);
    // It is used up now, so that it isn't done twice. Then push the object
    Store8(part + 87, 0);
    Copy12(position, part + 88);
    Call(ctx, base, object_set_velocities_and_wake, object, position, 0u);
    return 1;
})

// Whether a player in the network simulation has the flag at +181.
//   In:  r3 player
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823C0BD8, network_player_is_flagged, {
    uint32_t player = ctx.r3.u32 & 0xFFFF;
    // The network code isn't up, or no game is running
    if (Load8(kVoices + 953) == 0 || !True(Call(ctx, base, game_in_progress)))
        return 0;
    uint32_t game = Load32(kSimulationWorld);
    // 160 bytes for each of the 16 players
    if (game == 0 || player >= 16 || Load32(game + player * 160 + 148) == kNone)
        return 0;
    return Load8(game + player * 160 + 181) != 0 ? 1u : 0u;
})

// Notes that an actor has a reason to look at or care about something for some seconds.
//   In:  r3 actor; r4 what it is about (a prop reference); r5 how much; r6 kind, or -1; f1 seconds
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82564B68, actor_prop_raise_awareness, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t level = ctx.r5.u32, kind = ctx.r6.u32, actor = Actor(ctx, ctx.r3.u32), prop = TlsElement(ctx, tls::kPropReferences, ctx.r4.u32, 60);
    double seconds = ctx.f1.f64;
    GuestFrame frame(ctx, base, 64);
    uint32_t found = frame.Address(0);
    uint32_t result = Call(ctx, base, clump_choose_line_for_change, Load32(actor + 108), Load32(prop + 12), 1u, level, found, 0u);
    // Only when it matters more than what is noted already
    if (!True(result) || int32_t(level) <= int8_t(Load8(prop + 3)))
        return result;
    double rate = Single(double(Short(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4)));
    // Seconds times ticks per second, plus a half to round to the nearest
    int32_t ticks = ppc::Fctiwz(Single(rate * seconds + Real(0x82022DC0)));  // 0.5
    if (int16_t(kind) == -1)
        kind = Load16(found);
    Store8(prop + 3, level);
    Store8(prop + 4, kind);
    Store8(prop + 5, uint32_t(ticks));
    return result;
})

// Works out whether a unit is active (somebody controls it), and tells its weapons.
//   In:  r3 unit; r4 1 to make it active anyway
//   Out: r3 is what sub_82327BB0 left
// (name unconfirmed)
H3_REPLACE_INT(823272C8, unit_update_held_flags, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    bool on = True(ctx.r4.u32);
    // An actor or a player controls it
    if (Load32(data + 364) != kNone || Load32(data + 368) != kNone || Load32(data + 380) != kNone)
        on = true;
    // Flag 4: it is dead
    if ((Load32(data + 276) & 4) != 0)
        on = false;
    uint32_t flags = Load32(data + 372);
    Store32(data + 372, on ? flags | 3 : flags & ~3u);
    // The four weapons
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t held = Load32(data + 608 + i * 4);
        if (held != kNone)
            Call(ctx, base, weapon_update_owner_flags, held);
    }
    return Call(ctx, base, unit_find_driver_and_gunner, object);
})

// Chooses which animation a unit goes to next.
//   In:  r3 unit; r4 where to put it {+0, +4, +8}; r6 input {+4, +8}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8238A968, unit_choose_next_state, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t unit = ctx.r3.u32, out = ctx.r4.u32, input = ctx.r6.u32;
    uint32_t data = Data(ctx, unit), part = data + uint32_t(Short(data + 358)), animation = data + uint32_t(Short(data + 336));
    uint32_t result = Call(ctx, base, flyer_choose_animation, unit, Load32(input + 4), uint32_t(Load8(input + 8)), out, out + 4, out + 8);
    // The rest is only for players
    if (Load32(data + 380) == kNone)
        return result;
    uint32_t state = Load32(out + 4);
    // Coming to a halt: keep the old animation for a moment, so that short stops can't be seen
    if (state == 12 && Load8(part + 10) == 1)
    {
        uint32_t ticks = 0;
        if (Load8(part + 11) == 0)
            ticks = (Load8(part + 12) + 1) & 0xFF;
        Store8(part + 12, ticks);
        if (Single(Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * Single(double(ticks))) < Real(0x82022DBC))  // 0.1
            Store32(out + 4, Load32(animation + 144));
    }
    result = Call(ctx, base, animation_name_get_kind, animation, state);
    Store8(part + 11, result);
    return result;
})

// Sets up the record that is needed to draw a part of the player's display.
//   In:  r3 record (152 bytes); r4 which skin of the display, or NONE
//   Out: r3 is what the first function left
// (name unconfirmed)
H3_REPLACE_INT(8249F1B8, chud_draw_state_initialize, {
    uint32_t out = ctx.r3.u32, index = ctx.r4.u32;
    uint32_t result = Call(ctx, base, memory_fill, out, 0u, 152u);
    // The skins have 32 bytes each
    uint32_t list = Load32(kDisplaySettings), element = 0;  // what the players at this console see, 520 bytes for each kind
    if (int32_t(index) >= 0 && int32_t(index) < int32_t(Load32(list + 12)))
        element = Load32(list + 16) + index * 32;
    Store32(out, element != 0 ? Load32(element + 12) : kNone);
    Store32(out + 4, element != 0 ? Load32(element + 28) : kNone);
    // Not made larger, and not moved
    double one = Real(0x820221FC), none = Real(0x8202251C);  // 1.0; 0.0
    StoreFloat(out + 132, Real(0x82897840));
    StoreFloat(out + 136, one);
    StoreFloat(out + 140, one);
    StoreFloat(out + 144, none);
    StoreFloat(out + 148, none);
    return result;
})

// Has a flood creature that just arrived somewhere change its form.
//   In:  r3 actor {+1168 into which form, +1170 how important that is}
//   Out: r3 = NONE
// (name from the game's own list of behaviors: "arrival_morph_impulse")
H3_REPLACE_INT(8250C2B8, impulse_arrival_morph, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), form = uint32_t(Short(actor + 1168)), unit = Load32(actor + 20);
    // It doesn't want to, or is busy changing
    if (form == kNone || Load16(actor + 1170) != 1 || True(Call(ctx, base, unit_has_active_stimulus, unit)) || Load8(actor + 822) == 0)
        return kNone;
    // It has that form already
    if (Call(ctx, base, actor_get_morph_form, handle) == form)
        return kNone;
    uint32_t data = Data(ctx, unit);
    // On a wall or a ceiling it can't take the first form
    if (Load32(data + uint32_t(Short(data + 358))) == motor_states::kClimb && form == 1)
        return kNone;
    // Its definition says into what it can change (16 bytes for each form)
    uint32_t character = Load32(actor + 92), definition = Call(ctx, base, character_get_morph_properties, character);
    if (definition == 0 || Load32(definition + form * 16 + 12) == character)
        return kNone;
    Call(ctx, base, actor_change_form, handle, form, 0u, 1u);
    return kNone;
})

// Builds a shape for the physics engine in some memory: one part of a model.
//   In:  r3 memory, or 0; r4 which shape (64 bytes each); r5 all shapes; r6 the model {+60 how many}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82262D90, physics_shape_make, {
    uint32_t memory = ctx.r3.u32, index = ctx.r4.u32, shapes = ctx.r5.u32, model = ctx.r6.u32;
    if (int32_t(Load32(model + 60)) <= 0)
        return 0;
    uint32_t source = Load32(Call(ctx, base, physics_shapes_prepare, shapes) + 4) + index * 64;
    if (memory == 0)
        return 0;
    // A C++ object begins with the address of its table of functions. This one is two objects in one
    Store32(memory, 0x820405E4);
    Store32(memory + 16, 0x82040604);
    Store32(memory + 12, 2);
    Store32(memory + 68, model);
    Store16(memory + 6, 128);
    Store32(memory + 8, 0);
    Store16(memory + 4, 0);
    Store8(memory + 20, 0);
    // A third object lies inside it
    uint32_t shape = memory + 80;
    if (shape == 0)
        return 0;
    // Its vtable, its kind (27), and what it points to
    Store32(shape + 16, 0x820150F8);
    Store32(shape, 0x8200139C);
    // 27 is the kind
    Store32(shape + 12, 27);
    Store32(shape + 24, source);
    Store32(shape + 20, memory);
    Store16(shape + 6, 128);
    Store32(shape + 8, 0);
    Store16(shape + 4, 0);
    return 1;
})

// Turns the direction of one of several shots that are fired at once, so that they form a fan.
//   In:  r3 direction, which is changed; r4 axis; r5 how many rows; r7 which shot; r8 whether there is an odd number
//        of shots; f1 angle between two of them
//   Out: r3 is what the last function left, or the direction
// (name unconfirmed)
H3_REPLACE_INT(82350250, projectile_spread_rotate, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t direction = ctx.r3.u32, axis = ctx.r4.u32;
    int32_t count = int16_t(ctx.r5.u16), index = int16_t(ctx.r7.u16);
    double angle = ctx.f1.f64, steps;
    // An odd number: the first flies straight on, the others to the left and right of it in turn
    if ((ctx.r8.u32 & 1) == 0)
    {
        // An even number: none flies straight on, so begin half a step from the middle
        steps = Single(Single(double(index >> 1)) - Real(0x82022DC0));  // 0.5
        if ((index & 1) != 0)
            steps = ppc::Neg(steps);
    }
    else if (index == 0)
        steps = Real(0x8202251C);  // 0.0
    else
    {
        int32_t rest = int16_t(index - 1), half = rest >> 1;
        steps = Single(double((rest & 1) != 0 ? half : int16_t(-half)));
    }
    // The cosine and sine of how far this one is turned
    angle = Single(steps * angle);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    if (count != 1)
        return direction;
    // Only if there is one: turn the direction around the axis
    ctx.f1.f64 = Single(ctx.f1.f64);
    ctx.f2.f64 = cosine;
    return Call(ctx, base, vector3d_rotate_about_axis, direction, axis);
})

// Is a character in the air back on the ground? Then it lands. If not, it may be that it falls too deep.
//   In:  r3 biped; r4 where to put the wish that follows {+0 there is one, +4 task, +40 how hard it lands}
//   Out: r3 = 0 (on the ground), or NONE: it stays in the air
// (name unconfirmed)
H3_REPLACE_INT(823864B8, motor_airborne_choose_next, {
    uint32_t biped = ctx.r3.u32, out = ctx.r4.u32, data = Data(ctx, biped);
    GuestFrame frame(ctx, base, 96);
    uint32_t direction = frame.Address(0), ground = frame.Address(16);
    // What is below it? State 1 is "in the air"
    if (True(Call(ctx, base, biped_update_on_ground, biped, 1u, 0u, 0u, 0u, ground)) && Load8(data + 1218) == 1
        && (Load32(ground + 4) & 2) != 0)
    {
        double speed = Real(data + 1336);
        Call(ctx, base, biped_get_tick_velocities, biped, ground, direction);
        StoreFloat(out + 40, speed);
        Store32(out + 8, kNone);
        Store8(out + 12, 0);
        // The task: land
        Store32(out + 4, motor_tasks::kBipedGroundLand);
        Store8(out, 1);
        return 0;
    }
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) != simulation::kClient)
        Call(ctx, base, biped_check_fall, biped);
    return kNone;
})

// Hides or shows the weapon and arms in the first-person view of whoever plays a unit.
//   In:  r3 unit; r4 1 to hide them
//   Out: r3 is what the last function left, or the unit
// (name unconfirmed)
H3_REPLACE_INT(824738C0, first_person_weapons_set_hidden, {
    uint32_t unit = ctx.r3.u32, hidden = ctx.r4.u32 & 0xFF, result = unit;
    for (uint32_t user = 0; user < 4; ++user)
    {
        uint32_t weapons = objects::TlsSlot(ctx, tls::kFirstPersonWeapons) + user * 9264, flags = Load32(weapons);
        // Not this player's, or no change. (Flag 4; >> 2 moves it to the lowest bit)
        if (Load32(weapons + 4) != unit || hidden == ((flags >> 2) & 1))
            continue;
        flags = hidden != 0 ? flags | 4 : flags & ~4u;
        Store32(weapons, flags);
        if (hidden != 0)
            continue;
        // Shown again: do what has waited in the meantime
        if ((flags & 8) != 0)
        {
            result = Call(ctx, base, first_person_set_body, user, unit, 0u);
            Store32(weapons, Load32(weapons) & ~8u);
        }
        // And start the animations that were put aside, for both hands
        for (uint32_t i = 0; i < 2; ++i)
        {
            uint32_t waiting = weapons + 4580 + i * 4540, animation = Load32(waiting);
            if (animation == kNone)
                continue;
            result = Call(ctx, base, first_person_try_to_start_movement, user, i, animation, uint32_t(Load8(waiting + 4)));
            Store32(waiting, kNone);
            Store8(waiting + 4, 0);
        }
    }
    return result;
})

// Gives the first controller that may use an element of the menu.
//   In:  r3 element {+72 the controllers, one bit each}
//   Out: r3 = 0 to 3
// (name unconfirmed)
H3_REPLACE_INT(82489948, widget_get_first_controller, {
    uint32_t bits = Load32(ctx.r3.u32 + 76) & 0xF;
    // The first one with a player who is there
    for (uint32_t i = 0; i < 4; ++i)
    {
        if ((bits & (1u << i)) != 0 && True(Call(ctx, base, user_is_present, kConsoleUsers + i * 2512)))
            return i;
    }
    // Otherwise simply the first one. (__builtin_ctz counts the zeros at the lower end)
    return bits != 0 ? uint32_t(__builtin_ctz(bits)) : 0u;
})

// Lets a text element of the menu show its new text.
//   In:  r3 element {+4 flags, +92 the text it shows, +604 the new one}; r4 owner
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8248D940, text_widget_update, {
    uint32_t widget = ctx.r3.u32, owner = ctx.r4.u32, next = widget + 604;
    uint32_t result = Call(ctx, base, ustrnlen_256, next);
    // There is no new text
    if (int32_t(result) <= 0)
        return result;
    GuestFrame frame(ctx, base, 816);
    uint32_t lock = frame.Address(0), parser = frame.Address(16), text = frame.Address(272);
    result = Call(ctx, base, ustrncpy, text, next, 256u);
    // Flag 0x10: it has places that have to be filled in, such as a name
    if ((Load32(widget + 4) & 0x10) != 0)
    {
        result = Call(ctx, base, text_replace_special_characters, owner, text, 256u);
        if (!True(result))
            return result;
    }
    result = Call(ctx, base, game_wcsncmp, widget + 92, text, 256u);
    // It is the same text
    if (result == 0)
        return 0;
    Call(ctx, base, text_drawer_prepare, parser);
    // Read it once to see whether every tag in it is right. (The numbers are the C++ objects' tables of functions)
    Store32(parser, 0x8204AE58);
    Call(ctx, base, font_lock_holder_create, lock);
    if (True(Call(ctx, base, text_draw, parser, lock, text, Load32(widget + 12))))
        Call(ctx, base, wide_string_copy_256, widget + 92, text);
    Store32(lock, 0x820010B0);
    return Call(ctx, base, font_lock_release, lock + 4);
})
