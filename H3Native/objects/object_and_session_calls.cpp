// Small functions from many places: units, actors, the network session, animations, effects and the menus.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/variables_network.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208B8A0, party_session_find);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(82094818, network_game_get_session);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820CB690, actor_get_squad_role_value);
H3_GAME_FUNCTION(820CB910, actor_get_target_morph_form);
H3_GAME_FUNCTION(820CB988, actor_mobility_get);
H3_GAME_FUNCTION(820CBA08, firing_places_begin);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820EA4F8, function_evaluate);
H3_GAME_FUNCTION(82102240, object_get_definition_of_record);
H3_GAME_FUNCTION(821040B0, structure_surface_is_there);
H3_GAME_FUNCTION(821058A0, surface_shape_make);
H3_GAME_FUNCTION(82146870, effect_get_location_progress);
H3_GAME_FUNCTION(821A35D0, sound_fade_out);
H3_GAME_FUNCTION(821A8248, display_refresh_rate_get);
H3_GAME_FUNCTION(822372A0, effect_location_update);
H3_GAME_FUNCTION(822388A0, effect_part_next_phase);
H3_GAME_FUNCTION(822B2578, solid_tree_search_ball);
H3_GAME_FUNCTION(822FBD90, animation_frames_play);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(82347328, biped_weigh_down_vehicle);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82357E48, unit_start_animation);
H3_GAME_FUNCTION(82357FC0, object_apply_animation_request);
H3_GAME_FUNCTION(823B2060, session_get_privacy);
H3_GAME_FUNCTION(823B3110, network_session_get_class);
H3_GAME_FUNCTION(823C2C00, voice_players_may_speak);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(82448D70, frame_time_get_mean);
H3_GAME_FUNCTION(8245F090, texture_describe_largest);
H3_GAME_FUNCTION(82463A38, rasterizer_chain_delete);
H3_GAME_FUNCTION(82464A28, rasterizer_chain_delete2);
H3_GAME_FUNCTION(82484B50, menu_get_color);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8250B490, actor_change_form);
H3_GAME_FUNCTION(8251A178, actor_set_vehicle_seat);
H3_GAME_FUNCTION(8251A4F8, actor_choose_vehicle_seat);
H3_GAME_FUNCTION(8251AEF8, vehicle_seat_get_next_user);
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp

namespace
{
    using namespace h3::native::vars;
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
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

    // Takes an element off its list, with all those behind it. Each has 12 bytes: +4 and +8 are its neighbors
    uint32_t DeleteFrom(PPCContext& ctx, uint8_t* base, uint32_t slot, h3::native::GuestFunction self, h3::native::GuestFunction release)
    {
        uint32_t handle = ctx.r3.u32;
        if (handle == kNone)
            return handle;
        uint32_t element = TlsElement(ctx, slot, handle, 12);
        // Join the two neighbours, so that the list has no hole
        uint32_t before = Load32(element + 4);
        if (before != kNone)
            Store32(TlsElement(ctx, slot, before, 12) + 8, Load32(element + 8));
        uint32_t after = Load32(element + 8);
        if (after != kNone)
            Store32(TlsElement(ctx, slot, after, 12) + 4, Load32(element + 4));
        // Delete the ones behind it first (the function calls itself), then this one
        Call(ctx, base, self, Load32(element + 8), 1u);
        return Call(ctx, base, release, objects::TlsSlot(ctx, slot), handle);
    }

    // A property of a particle (size, color...): it can stay the same, or follow a curve by one or two inputs
    // (its age, a random number...)
    double EvaluateProperty(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction evaluate, uint32_t skip)
    {
        uint32_t property = ctx.r3.u32, inputs = ctx.r4.u32 + skip * 4;
        // Flag 0x20: it is always the same number
        if ((Load8(property + 28) & 0x20) != 0)
            return Real(property + 24);
        // Otherwise a curve gives the number, for two of the inputs (the property says which)
        ctx.f2.f64 = Real(inputs + Load8(property + 1) * 4);
        ctx.f1.f64 = Real(inputs + Load8(property) * 4);
        Call(ctx, base, evaluate, property + 4);
        double value = ctx.f1.f64;
        // A third input can be added (kind 1) or multiplied with it (kind 2)
        uint32_t kind = Load8(property + 2), other = inputs + Load8(property + 3) * 4;
        if (kind == 1)
            return Single(Real(other) + value);
        return kind == 2 ? Single(Real(other) * value) : value;
    }
}

// Each tick while a character gets into a vehicle: during the first fifth of a second, its weight pushes the vehicle.
//   In:  r3 unit
//   Out: r3 = 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(82378C68, action_vehicle_enter_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), data = Load32(header + 12);
    // Type 0 is a biped; others don't have the timer
    if (Load8(header + 3) != 0)
        return 1;
    // Ticks times the length of a tick is the time in seconds. After the limit nothing happens any more
    double ticks = Single(double(int8_t(Load8(data + 682))));
    if (Single(Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * ticks) < Real(0x8203385C))  // 0.2
    {
        Call(ctx, base, biped_weigh_down_vehicle, object, 1u);
        Store8(data + 682, Load8(data + 682) + 1);
    }
    return 1;
})

// Chooses how an actor treats its target: 0 without a target, else 1 or 2.
//   In:  r3 actor {+48 target}
//   Out: r3 is what sub_820CBA08 (which chooses) left; +1448 = the choice
// (name unconfirmed: what is chosen isn't known)
H3_REPLACE_INT(82505078, actor_choice_update, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), target = Load32(actor + 48);
    // Start without a choice
    Store16(actor + 1448, 0);
    Store8(actor + 1446, 0);
    if (target == kNone)
        return handle;
    // What the choice depends on: the target's form, how the actor can move, and its place in the squad
    uint32_t a = Call(ctx, base, actor_get_target_morph_form, handle), b = Call(ctx, base, actor_mobility_get, handle),
        c = Call(ctx, base, actor_get_squad_role_value, handle);
    GuestFrame frame(ctx, base, 80);
    uint32_t choice = frame.Address(0);
    uint32_t result = Call(ctx, base, firing_places_begin, choice, uint32_t(int32_t(int16_t(target))), c, b, 1u, a);
    // 2 only for an answer of kind 2 that has the byte at +20 set. Everything else is 1
    Store16(actor + 1448, Load16(choice) == 2 && Load8(choice + 20) != 0 ? 2 : 1);
    return result;
})

// Tests what a line or shape touches in the level.
//   In:  r3 to r7 and f1 what to test with; r9 where to put the results (three lists: +0, +2052 and +4104)
//   Out: r3 = 1 when anything was found, else 0
// (name unconfirmed)
H3_REPLACE_INT(822B24C8, collision_tree_test, {
    uint32_t out = ctx.r9.u32;
    GuestFrame frame(ctx, base, 592);
    // Put it all together in a record on the stack
    uint32_t query = frame.Address(0);
    StoreFloat(query + 20, ctx.f1.f64);
    Store16(query + 8, ctx.r5.u32);
    Store32(query + 12, ctx.r6.u32);
    Store32(query + 16, ctx.r7.u32);
    Store32(query + 24, out);
    // The lists start empty
    Store32(out + 6156, 0);
    Store32(out, 0);
    Store32(query, ctx.r4.u32);
    Store32(query + 4, ctx.r3.u32);
    Store32(out + 2052, 0);
    Store32(out + 4104, 0);
    Store32(query + 28, 0);
    // Start at the root (0) of the tree
    Call(ctx, base, solid_tree_search_ball, query, 0u);
    return int32_t(Load32(out)) > 0 || int32_t(Load32(out + 2052)) > 0 || int32_t(Load32(out + 4104)) > 0 ? 1u : 0u;
})

// The usual animation of a character on the ground is over. If it was that of landing: it has landed now.
//   In:  r3 unit
//   Out: r3 = 1 when that was done, else 0
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(82382198, motor_task_biped_ground_default_ended, {
    uint32_t unit = ctx.r3.u32, state = Load32(Call(ctx, base, object_get_definition_of_record, unit) + 4);
    // 32 "land_soft", 33 "land_hard", 712 "leap_land". With others there is nothing to do
    if (state != 32 && state != 33 && state != 712)
        return 0;
    uint32_t data = Data(ctx, unit), part = data + uint32_t(Short(data + 358));
    Store16(part + 32, kNone);
    Store8(part + 34, 0);
    Store8(part + 35, 0);
    StoreFloat(data + 1684, Real(0x8202251C));  // 0.0
    return 1;
})

// Tells in which way the lobby begins its match, for example at once or with a countdown.
//   In:  nothing
//   Out: r3 = the number that the session shares, or 0 without a session or when it isn't known
// (name unconfirmed)
H3_REPLACE_INT(823B1E60, network_session_get_start_mode, {
    uint32_t session = EstablishedSession();
    // Flag 1 of the word before it says that it is known
    return session != 0 && (Load32(session + 31452) & 1) != 0 ? Load32(session + 31456) : 0u;
})

// Gives the session's setting at +20404. What it means isn't known.
//   In:  nothing
//   Out: r3 = the setting, or 0 when there is no game or it isn't known
// (name unconfirmed)
H3_REPLACE_INT(823B2060, session_get_privacy, {
    uint32_t session = EstablishedSession();
    // Flag 1 of the word before it says that it is known
    return session != 0 && (Load32(session + 20400) & 1) != 0 ? Load32(session + 20404) : 0u;
})

// Whether one of the network's 16 connections can be used to reach another console.
//   In:  r3 the console
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823C0E60, network_peer_is_usable, {
    uint32_t peer = ctx.r3.u32;
    // Is the network code up at all?
    bool up = Load8(kVoices + 953) != 0;
    for (uint32_t i = 0; i < 16; ++i)
    {
        // Both flags (3 is 1 and 2 together) have to be on: it is in use and ready
        if (up && (Load8(kVoices + 192 + i * 36) & 3) == 3 && True(Call(ctx, base, voice_players_may_speak, i, peer)))
            return 1;
    }
    return 0;
})

// Gives which controller a widget listens to.
//   In:  r3 widget {+72 64 flags; the lowest four are the controllers}
//   Out: r3 = the controller, 255 for all four, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82489A40, widget_get_controller, {
    uint32_t widget = ctx.r3.u32;
    // How many of the four bits are on?
    int count = __builtin_popcount(Load32(widget + 76) & 0xF);
    if (count == 1)
        return Call(ctx, base, widget_get_first_controller, widget);
    return count == 4 ? 255u : kNone;
})

// Counts the parts of a vehicle (guns, for example) that have a value of a certain kind.
//   In:  r3 object; r4 kind
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(8251B4B8, object_count_variables, {
    uint32_t object = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 832);
    uint32_t count = frame.Address(0), parts = frame.Address(16);
    Store16(count, 0);
    // List its parts on the stack, 64 at most: {object, index, definition}, 12 bytes each
    Call(ctx, base, vehicle_list_seats, object, parts, count, 64u, 0u);
    int32_t total = Short(count), found = 0;
    for (int32_t i = 0; i < total; ++i)
    {
        uint32_t part = parts + uint32_t(i) * 12;
        // Its definition says to leave this one out
        if ((Load32(Load32(part + 8)) & 0x800) != 0)
            continue;
        if (Call(ctx, base, vehicle_seat_get_next_user, Load32(part), uint32_t(Short(part + 4)), kind) != kNone)
            ++found;
    }
    return uint32_t(found);
})

// Plays an animation on for one tick.
//   In:  r3 channel {+12 flags, +20 speed}; r4 to r10 passed on
//   Out: r3 is what sub_822FBD90<animation_frames_play> left
// (name unconfirmed)
H3_REPLACE_INT(822FB608, animation_frames_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t channel = ctx.r3.u32, flags = Load16(channel + 12), events = Load32(ctx.r1.u32 + 92);  // stack argument
    // Flag 0x40: jump from frame to frame, instead of mixing two frames
    uint32_t whole = (flags >> 6) & 1;
    double speed = Real(channel + 20);
    if ((flags & 1) != 0 && speed != Real(0x8202251C))  // 0.0
    {
        // Do the same when it runs at another speed than 30 frames in a second. (`off` is how far away from that it
        // is)
        double rate = Single(double(Short(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4)));
        double off = Single(-(speed * Real(0x8202AF7C) - rate));  // 30.0
        if (!(std::fabs(off) < Real(0x8202490C)))                        // the same - 26224
            whole = 1;
    }
    const uint32_t a[] = {ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r8.u32, ctx.r9.u32, ctx.r10.u32};
    GuestFrame frame(ctx, base, 64);
    // The function has more arguments than registers; the rest go over the stack
    Store8(frame.Address(23), whole);  // stack arguments
    Store32(frame.Address(4), 0);
    Store32(frame.Address(12), events);
    return Call(ctx, base, animation_frames_play, channel, a[0], a[1], a[2], 0u, a[3], a[4], a[5]);
})

// Gives a grade for how smoothly the game runs.
//   In:  nothing
//   Out: r3 = 1 (28 frames in a second or more), 2 (24 or more), 3 (fewer), or 0 when it isn't known
// (name unconfirmed)
H3_REPLACE_INT(823B53B8, frame_rate_quality_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    Call(ctx, base, frame_time_get_mean);
    double time = ctx.f1.f64, rate = Real(0x8202251C);  // 0.0
    // How many refreshes of the screen a frame takes gives how many frames there are in a second
    if (time > Real(0x820334A8))  // 0.01
    {
        int32_t frames = int32_t(Call(ctx, base, display_refresh_rate_get));
        rate = Single(Single(double(frames)) / time);
    }
    // Drop what is after the point
    int32_t whole = ppc::Fctiwz(rate);
    if (whole >= 28)
        return 1;
    if (whole >= 24)
        return 2;
    return whole == -1 ? 0u : 3u;
})

// Finds a file in the web cache (files from the internet that are kept on the disk) by its name, and by its check number if there is one.
//   In:  r3 cache (128 entries, 180 bytes each); r4 name; r5 address of the check number (20 bytes), or 0
//   Out: r3 = the number of the last one that fits, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82405210, web_cache_find_file, {
    uint32_t list = ctx.r3.u32, text = ctx.r4.u32, id = ctx.r5.u32, found = kNone;
    GuestFrame frame(ctx, base, 128);
    uint32_t name = frame.Address(0);
    Call(ctx, base, csstrncpy, name, text, 80u);
    // The copy can be cut off, so put a 0 at its end
    Store8(name + 79, 0);
    for (uint32_t i = 0; i < 128; ++i)
    {
        uint32_t entry = list + 44 + i * 180;
        // It isn't in use, or has another name
        if (Load32(entry - 32) != 1 || Call(ctx, base, game_strncmp, name, entry, 80u) != 0)
            continue;
        // Compare the ids, four bytes at a time
        bool same = true;
        for (uint32_t j = 0; id != 0 && same && j < 20; j += 4)
            same = Load32(entry + 80 + j) == Load32(id + j);
        if (same)
            found = i;
    }
    return found;
})

// Multiplies a text's or picture's colour by the one of the present theme.
//   In:  r3 widget {+8 type, +112 its colour}; r4 theme; r5 1 while it is selected
//   Out: r3 = the theme's colour, or the widget when there was nothing to do
// (name unconfirmed)
H3_REPLACE_INT(824842C0, widget_color_apply, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t widget = ctx.r3.u32, theme = ctx.r4.u32, focused = True(ctx.r5.u32) ? 1 : 0;
    // Only types 0 and 1 have a colour
    if (widget == 0 || Load32(widget + 8) > 1)
        return widget;
    GuestFrame frame(ctx, base, 32);
    uint32_t color = Call(ctx, base, menu_get_color, focused + Load32(widget + 8) * 2, theme, frame.Address(0));
    // Alpha, red, green and blue
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(widget + 112 + i, Single(Real(widget + 112 + i) * Real(color + i)));
    return color;
})

// Moves a part of an effect on, and notes whether there is anything to see.
//   In:  r3 part {+4 effect, +8 and +10 which one, +28 flags, +32 how strong it is}; f1 seconds that have passed
//   Out: r3 = what sub_82146870<effect_get_location_progress> says
// (name unconfirmed)
H3_REPLACE_INT(822B4A98, effect_scale_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t effect = ctx.r3.u32;
    double none = Real(0x8202251C);  // 0.0
    // Only when time has passed
    if (ctx.f1.f64 > none)
        Call(ctx, base, effect_location_update, effect);
    uint32_t locationProgress = Call(ctx, base, effect_get_location_progress, Load32(effect + 4), uint32_t(Load8(effect + 8)),
        uint32_t(Load16(effect + 10)), effect + 32);
    uint32_t flags = Load16(effect + 28);
    // Flag 2: nothing to see, as it is over or has no strength
    if (locationProgress == 0 || (locationProgress == 1 && Real(effect + 32) == none))
        flags |= 2;
    else
        // Turn that flag off, and flag 1 as well when there is more than one
        flags &= locationProgress == 1 ? ~2u : ~3u;
    Store16(effect + 28, flags);
    return locationProgress;
})

// Ends what a unit is saying.
//   In:  r3 unit {+636 its present line, +644 the sound, +648 the sound's line}; r5 1 to do it in any case
//   Out: r3 is what the last function left, or the sound when it goes on
// (name unconfirmed)
H3_REPLACE_INT(823508A0, unit_sound_stop, {
    uint32_t data = Data(ctx, ctx.r3.u32), sound = Load32(data + 644);
    // It isn't saying anything
    if (sound == kNone)
        return sound;
    if (!True(ctx.r5.u32))
    {
        // Some lines may finish: the present one, and four kinds
        uint32_t line = Load32(data + 648);
        if (line == Load32(data + 636) || (line >= 585 && line <= 587) || line == 113)
            return sound;
    }
    uint32_t result = Call(ctx, base, sound_fade_out, sound);
    Store32(data + 644, kNone);
    Store32(data + 648, kNone);
    return result;
})

// Starts an animation on a unit, and then tells sub_82357FC0 about it.
//   In:  r3 unit; r4 to r7 which animation; r9, r10 and f1 passed on; a byte on the caller's stack
//   Out: r3 = 0 when it didn't start, else what sub_82357FC0 left
// (name unconfirmed)
H3_REPLACE_INT(82355E10, unit_request_animation, {
    const uint32_t a[] = {ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r9.u32, ctx.r10.u32};
    // An argument that comes over the caller's stack
    uint32_t mode = Load8(ctx.r1.u32 + 87);  // stack argument
    double blend = ctx.f1.f64;
    GuestFrame frame(ctx, base, 208);
    // A request on the stack with room for two animations (44 bytes each), so that one can be blended into the other
    uint32_t request = frame.Address(16);
    Call(ctx, base, record44_reset, request + 16);
    Call(ctx, base, record44_reset, request + 60);
    Store16(request + 104, 0);
    // The function has more arguments than registers; the rest go over the stack
    Store8(frame.Address(7), mode);  // stack arguments
    Store32(frame.Address(12), request);
    ctx.f1.f64 = blend;
    if (!True(Call(ctx, base, unit_start_animation, a[0], a[1], a[2], a[3], a[4], 0u, a[5], a[6])))
        return 0;
    return Call(ctx, base, object_apply_animation_request, a[0], request, mode);
})

// Gives the id of the session this console is in.
//   In:  nothing
//   Out: r3 = the id's address, or 0 without a session
// (name unconfirmed)
H3_REPLACE_INT(823C24E0, network_peer_get_session_id, {
    // The network code isn't up
    if (Load8(kVoices + 953) == 0)
        return 0;
    uint32_t kind = Load32(kVoices + 20), result = 0;
    GuestFrame frame(ctx, base, 16);
    uint32_t found = frame.Address(0);
    Store32(found, 0);
    // There are two kinds of session, and a function to get each. It writes the session's address to the stack
    if (kind == 1)
        result = Call(ctx, base, party_session_find, found);
    else if (kind == 2)
        result = Call(ctx, base, network_game_get_session, found);
    if (!True(result))
        return 0;
    uint32_t session = Load32(found);
    // The session has to be up, and our own place in it known
    return Load32(session + 0x679F8) != 0 && Load32(session + 40) != kNone ? session + 32 : 0u;
})

// Finds a player in a session by their id.
//   In:  r3 the session's members; r4 address of the id (8 bytes)
//   Out: r3 = the player's number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(823CA610, session_find_player, {
    uint32_t session = ctx.r3.u32, id = ctx.r4.u32, owner = Load32(session);
    // The session isn't up, or our own place in it isn't known
    if ((owner != 0 && Load32(owner + 0x679F8) == 0) || Load32(session + 8) == kNone)
        return kNone;
    uint32_t player = Call(ctx, base, bit_vector16_first_set_4524, session);
    // Go through the players that are there, one bit for each, and compare both halves of the id
    while (player != kNone)
    {
        uint32_t known = session + player * 312 + 4532;
        if (Load32(known) == Load32(id) && Load32(known + 4) == Load32(id + 4))
            break;
        player = Call(ctx, base, bit_vector16_next_set_4524, session, player);
    }
    return player;
})

// Gives a texture's width and height.
//   In:  r3 address of the texture; r5 and r6 where to put width and height
//   Out: r3 = 1, or 0 (and both sizes 0) without a texture
// (name unconfirmed)
H3_REPLACE_INT(8245F0F0, texture_get_size, {
    uint32_t outs[] = {ctx.r5.u32, ctx.r6.u32}, texture = Load32(ctx.r3.u32);
    // Start with 0, for the case that there is none
    Store32(outs[0], 0);
    Store32(outs[1], 0);
    if (texture == 0 || texture == kNone)
        return 0;
    GuestFrame frame(ctx, base, 64);
    // Ask for the texture's description, on the stack
    uint32_t description = frame.Address(0);
    if (!True(Call(ctx, base, texture_describe_largest, texture, 0u, description)))
        return 0;
    uint32_t width = Load32(description + 24), height = Load32(description + 28);
    Store32(outs[0], width);
    Store32(outs[1], height);
    return 1;
})

// Deletes one entry of a list the renderer keeps, with all behind it. See DeleteFrom above.
//   In:  r3 handle, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82463A38, rasterizer_chain_delete, {
    return DeleteFrom(ctx, base, 564, rasterizer_chain_delete, datum_delete);
})

// The same for the list in TLS 568.
//   In:  r3 handle, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82464A28, rasterizer_chain_delete2, {
    return DeleteFrom(ctx, base, 568, rasterizer_chain_delete2, datum_delete);
})

// Whether a flood creature that is a tank wants to become something else. Not while it is about to hit somebody.
// The three forms are 0 (shoots), 1 (tank) and 2 (sneaks). Changing into 2 begins right here.
//   In:  r3 actor {+20 unit, +60 it is time to decide, +1166 passed on, +1168 into which form, or -1}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "tank_morph")
H3_REPLACE_INT(82573A60, behavior_tank_morph_wants, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), form = uint32_t(Short(actor + 1168));
    // It doesn't want to change, or its body is busy with something else
    if (form == kNone || True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
        return 0;
    // It is about to hit somebody
    if (int16_t(Call(ctx, base, actor_find_behavior_depth, handle, behaviors::kMeleeCharge)) != -1)
        return 0;
    if (form < 2)
        return Load8(actor + 60) != 0 ? 3u : 0u;
    // Into one that sneaks: this needs no behavior of its own
    if (form == 2)
        Call(ctx, base, actor_change_form, handle, 2u, uint32_t(Load8(actor + 1166)), 1u);
    return 0;
})

// Works out a number of an effect, such as its size. See EvaluateProperty above.
//   In:  r3 property; r4 state {+16 on: the inputs, such as age and speed}
//   Out: f1 = the number
// (name unconfirmed)
H3_REPLACE_FLOAT(822B6018, effect_property_evaluate, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    return float(EvaluateProperty(ctx, base, function_evaluate, 4));
})

// The same for a beam, whose inputs begin at +12.
//   In:  r3 property; r4 state
//   Out: f1 = the number
// (name unconfirmed)
H3_REPLACE_FLOAT(822B7830, beam_property_evaluate, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    return float(EvaluateProperty(ctx, base, function_evaluate, 3));
})

// Gives one number for what kind of session there is and what it does.
//   In:  nothing
//   Out: r3 = 0 to 2 the setting of a session of kind 2; 3 kind 1 with setting 0; 4 anything else
// (name unconfirmed)
H3_REPLACE_INT(824795F8, session_kind_get, {
    if (!True(Call(ctx, base, session_is_active)))
        return 4;
    uint32_t kind = Call(ctx, base, network_session_get_class), mode = Call(ctx, base, session_get_privacy);
    if (kind == 2)
        return mode <= 2 ? mode : 4u;
    return kind == 1 && mode == 0 ? 3u : 4u;
})

// Chooses which gun of its vehicle an actor uses.
//   In:  r3 actor {+1360 vehicle, +1374 the gun it uses now}
//   Out: r3 = 1 when there is one, else 0
// (name unconfirmed)
H3_REPLACE_INT(8251A2D0, actor_vehicle_part_choose, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 864);
    uint32_t count = frame.Address(0), choice = frame.Address(16), parts = frame.Address(64);
    uint32_t vehicle = Load32(actor + 1360);
    Store16(count, 0);
    // List the vehicle's guns on the stack, 64 at most
    Call(ctx, base, vehicle_list_seats, vehicle, parts, count, 64u, 0u);
    uint32_t result = Call(ctx, base, actor_choose_vehicle_seat, handle, Load32(actor + 1360), parts, uint32_t(Load16(count)), choice);
    // Use the one that was chosen
    if (True(result))
    {
        ctx.f1.f64 = Real(choice + 36);
        Call(ctx, base, actor_set_vehicle_seat, handle, Load32(choice), uint32_t(Load16(choice + 4)), 0u, 0u);
    }
    // None fits, but it still uses one: let go of it
    else if (Load16(actor + 1374) != 0xFFFF)
    {
        ctx.f1.f64 = Real(0x8202251C);  // 0.0
        Call(ctx, base, actor_set_vehicle_seat, handle, kNone, kNone, 0u, 0u);
    }
    return result;
})

// Notes for each part of an effect that it has to be told about again.
//   In:  r3 effect
//   Out: r3 is what the last sub_822388A0 left
// (name unconfirmed)
H3_REPLACE_INT(82238A60, effect_parts_mark, {
    uint32_t handle = ctx.r3.u32, array = objects::TlsSlot(ctx, tls::kEffects), effect = 0, index = handle & 0xFFFF, result = handle;
    // Find the effect, and check that it is still the same one (both have the same "salt" in the upper 16 bits)
    if (handle != kNone && int32_t(index) < int32_t(Load32(array + 56)))
    {
        uint32_t element = Load32(array + 68) + Load32(array + 36) * index;
        int32_t salt = Short(element);
        if (salt != 0 && salt == int32_t(handle) >> 16)
            effect = element;
    }
    GuestFrame frame(ctx, base, 48);  // sub_822388A0 sends what is on the stack
    // The parts are a linked list: each has the handle of the next one at +8
    for (uint32_t part = Load32(effect + 72); part != kNone;)
    {
        uint32_t element = TlsElement(ctx, tls::kEffectEvents, part, 20);
        Store8(element + 2, Load8(element + 2) | 1);
        result = Call(ctx, base, effect_part_next_phase, handle, part);
        part = Load32(element + 8);
    }
    return result;
})

// Starts to look for a surface that an effect can be put on.
//   In:  r3 where from {+48 to +63 what to look for}; r4 index; r5 where to put the request
//   Out: r3 is what sub_821058A0 (which fills the request in) left, or 0
// (name unconfirmed)
H3_REPLACE_INT(8225F738, surface_query_start, {
    uint32_t source = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32, known = 1;
    // Kind 2 is known already if there is something with this key
    if (Load8(source + 57) == 2 && index < 8192)
    {
        // The key: the index in the upper 16 bits, with a kind (6), and a number below
        uint32_t key = (index << 16) | 0x60000000 | uint32_t(Short(source + 58));
        known = Call(ctx, base, structure_surface_is_there, uint32_t(int32_t(int8_t(Load8(source + 56)))), kNone, 0u, key);
    }
    if (out == 0)
        return 0;
    GuestFrame frame(ctx, base, 64);
    // The function has more arguments than registers; the rest go over the stack
    Store32(frame.Address(4), index);  // stack arguments
    Store32(frame.Address(20), 0);
    Store32(frame.Address(12), 0);
    ctx.f1.f64 = Real(source + 60);
    ctx.f2.f64 = Real(0x8202251C);  // 0.0
    return Call(ctx, base, surface_shape_make, out, kNone, uint32_t(int32_t(int8_t(Load8(source + 56)))), Load32(source + 52), 0u, 0u,
        True(known) ? 0u : 1u, Load32(source + 48));
})
