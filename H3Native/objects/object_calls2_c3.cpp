// More small functions from many places: the menus, seats, movement of units, the session, files, resources, grenades,
// weapons, landing after a fall.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "interface/widget_kinds.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/menu_names.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(8208B8A0, party_session_find);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(82094818, network_game_get_session);
H3_GAME_FUNCTION(820B5978, actor_can_use_seat);
H3_GAME_FUNCTION(820EA558, tag_function_evaluate);
H3_GAME_FUNCTION(820EAA18, function_interpolate_linear);
H3_GAME_FUNCTION(820F0D58, unit_update_boosting_flag);
H3_GAME_FUNCTION(820F0E68, vehicle_steer_towards);
H3_GAME_FUNCTION(8210B210, biped_update_on_ground);
H3_GAME_FUNCTION(821302F0, weapon_owner_play_animation);
H3_GAME_FUNCTION(822345B0, effect_stop);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(823A2908, session_describe_state);
H3_GAME_FUNCTION(823B08F8, life_cycle_is_matchmaking);
H3_GAME_FUNCTION(823C4A00, player_file_name);
H3_GAME_FUNCTION(8246CB28, session_get_menu_state);
H3_GAME_FUNCTION(8246DDD8, session_get_active);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(82568ED0, actor_random_delay_ticks);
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
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kZero = 0x8202251C;  // 0.0
    constexpr uint32_t kOne = 0x820221FC;  // 1.0
    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // Reads an 8-bit number that can be below 0
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void Store64(uint32_t address, uint64_t value) { h3::GuestRef<uint64_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }
    // An element of a data array of `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }
    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }
    uint32_t Actor(const PPCContext& ctx, uint32_t actor) { return TlsElement(ctx, tls::kActors, actor, 2700); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
}

// Shows a number in the lobby: ten less for each one that is taken away.
//   In:  r3 window; r4 the full number
//   Out: r3 is what the last function left, or 0 when the element isn't there
// (name unconfirmed)
H3_REPLACE_INT(824F1648, widget_set_profile_count, {
    uint32_t value = ctx.r4.u32, widget = Call(ctx, base, widget_find_child, ctx.r3.u32, widgets::kGroup, menu::kPrecaching), count = 0;
    if (widget == 0)
        return 0;
    {
        GuestFrame buffer(ctx, base, 48);
        uint32_t session = buffer.Address(0);
        Store32(session, 0);
        // In a session, once it is known (flag 1)
        if (Call(ctx, base, session_get_menu_state) == 2 && (Call(ctx, base, session_get_active, session) & 0xFF) != 0)
            if (uint32_t profile = Load32(session) + 20232 + 0x60860; (Load32(profile) & 1) != 0)
                count = Load16(profile + 4 + 10);
    }
    // Show it, or hide it when nothing is taken away
    Call(ctx, base, widget_start_animation, widget, 30u, value - count * 10, 1u);
    return Call(ctx, base, widget_set_visible, widget, count != 0 ? 1u : 0u);
})

// Whether an actor can use any seat of a vehicle.
//   In:  r3 actor; r4 vehicle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8251B100, actor_could_use_seat, {
    uint32_t actor = ctx.r3.u32, vehicle = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame buffer(ctx, base, 832);
    uint32_t counter = buffer.Address(0), seats = buffer.Address(16);
    Store16(counter, 0);
    // Make a list of the seats on the stack, 64 at most: {unit, seat, definition}
    Call(ctx, base, vehicle_list_seats, vehicle, seats, counter, 64u, 0u);
    int32_t count = Short(counter);
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t seat = seats + uint32_t(i) * 12;
        // Flag 11: not for the AI
        if ((Load32(Load32(seat + 8)) >> 11 & 1) == 0
            && (Call(ctx, base, actor_can_use_seat, actor, Load32(seat), uint32_t(Load16(seat + 4)), Short(data + 32)) & 0xFF) != 0)
            return 1;
    }
    return 0;
})

// Steers a jeep (the Warthog, the Mongoose): how far to turn the wheels, and how fast to go.
//   In:  r3 its state {+12, +52, +58}; r4 the vehicle
//   Out: r3 is what sub_820F0E68 left
// (name unconfirmed)
H3_REPLACE_INT(823705B0, jeep_update_steering, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t input = ctx.r3.u32, vehicle = ctx.r4.u32, data = Data(ctx, vehicle);
    // How far does the driver push the stick, forward and to the side?
    double forward = Single(Real(data + 496) * Real(data + 684)), side = Single(Real(data + 500) * Real(data + 684));
    uint32_t definition = Load32(objects::RawTagAddress(Load32(data)) + 800);
    GuestFrame buffer(ctx, base, 96);
    ctx.f1.f64 = forward;
    ctx.f2.f64 = side;
    Call(ctx, base, unit_update_boosting_flag, vehicle, 0u);
    // The function has more arguments than registers; the rest go over the stack
    Store32(buffer.Address(28), input + 52);
    Store32(buffer.Address(44), 0);
    Store32(buffer.Address(36), 0);
    Store8(buffer.Address(23), 0);
    Store32(buffer.Address(4), 0);
    // While it goes backwards, it steers the other way around
    Store8(buffer.Address(15), Load8(input + 12) == 0 ? 1 : 0);
    ctx.f1.f64 = forward;
    ctx.f2.f64 = side;
    uint32_t result = Call(ctx, base, vehicle_steer_towards, vehicle, data + 96, data + 108, vehicle, data, definition, definition + 8, 0u);
    // The driver pulls the handbrake: flag 11
    Store8(input + 58, Load32(Data(ctx, vehicle) + 392) >> 11 & 1);
    return result;
})

// Gives who leads the session, and which console.
//   In:  r3 and r4 where to put them
//   Out: r3 = 1 or 0; both are NONE when it isn't known
// (name unconfirmed)
H3_REPLACE_INT(823C2400, session_get_leader_values, {
    uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    Store32(second, kNone);
    Store32(first, kNone);
    if (Load8(kVoices + 953) == 0)
        return 0;
    GuestFrame buffer(ctx, base, 16);
    uint32_t out = buffer.Address(0), kind = Load32(kVoices + 20), found = 0;
    Store32(out, 0);
    // There are two sessions: the group's, and the one it is about to join
    if (kind == 1)
        found = Call(ctx, base, party_session_find, out);
    else if (kind == 2)
        found = Call(ctx, base, network_game_get_session, out);
    if ((found & 0xFF) == 0)
        return 0;
    uint32_t session = Load32(out);
    // It has to be a session that is alive
    if (Load32(session + 0x679F8) == 0 || Load32(session + 40) == kNone)
        return 0;
    uint32_t value = Load32(session + 48);
    Store32(first, Load32(session + 32 + 19060));
    Store32(second, value);
    return 1;
})

// Goes on with fetching a player's file from Xbox Live.
//   In:  r3 request {+0 state, +4 the transfer, +4456 the player's id, +4464 when, +4472 the data, +4476 its size}
//   Out: r3 is what the last function left, or the request
// (name unconfirmed)
H3_REPLACE_INT(823D3428, user_file_request_update, {
    uint32_t request = ctx.r3.u32;
    uint64_t user = ppc::Load64(request + 4456);
    // Nobody, or it is done
    if (user == 0 || Load32(request) > 1)
        return request;
    GuestFrame buffer(ctx, base, 320);
    // Write down on the stack which file; 600 is how many seconds it stays good
    uint32_t spec = buffer.Address(16), data = buffer.Address(4), size = buffer.Address(0);
    Store8(spec, 0);
    Store32(spec + 256, 0);
    Store32(spec + 260, 0);
    Store32(spec + 264, 600);
    Store32(spec + 268, 0);
    // Where the file will be and how large it is: not known yet
    Store32(data, 0);
    Store32(size, 0);
    ctx.r4.u64 = user;
    // Fill in the rest for this user, and ask for the file
    Call(ctx, base, player_file_name, spec);
    Call(ctx, base, wanted_file_set, request + 4, spec);
    // How is it going?
    uint32_t state = Call(ctx, base, wanted_file_get_state, request + 4, data, size), result = state;
    // 2 is "done": note the data and the time
    if (state == 2 && Load32(data) != 0 && Load32(request) != 2)
    {
        Store32(request + 4472, Load32(data));
        Store32(request + 4476, Load32(size));
        result = Call(ctx, base, system_milliseconds);
        Store64(request + 4464, result);
    }
    Store32(request, state);
    return result;
})

// Finds an entry by its key in the renderer's table of resources.
//   In:  r4 key
//   Out: r3 = the entry's number (20 bytes each), or NONE
// (name unconfirmed)
H3_REPLACE_INT(82454E40, resource_table_find, {
    uint32_t key = ctx.r4.u32;
    // The table isn't set up
    if (Load8(kLetterStore) == 0)
        return kNone;
    // Look through all 512 entries
    if (Load8(kUsesEmergencyFont) != 0)
    {
        for (uint32_t i = 0; i < 512; i++)
        {
            uint32_t entry = kLetterStore + 1064 + i * 20;
            if (Load32(entry + 8) != 0 && Load32(entry) == key && Load32(entry + 4) == kNone)
                return i;
        }
        return kNone;
    }
    // A hash table: work out a number from the key, begin there, and follow the links to the right entry
    int32_t index = Short(kLetterStore + 40 + (((key >> 16) + key * 59) & 0x1FF) * 2);
    while (index != -1 && Load32(kLetterStore + 1064 + uint32_t(index) * 20) != key)
        index = Short(kLetterStore + 1064 + uint32_t(index) * 20 + 14);
    return uint32_t(index);
})

// Whether a setting of the game that is chosen in the lobby is on (guests, or something like it).
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82479F48, lobby_variant_flag, {
    GuestFrame buffer(ctx, base, 368);
    if ((Call(ctx, base, life_cycle_is_matchmaking) & 0xFF) != 0)
    {
        // In a lobby of one's own: the chosen rules. Keep a copy of them
        uint32_t variant = buffer.Address(96);
        Call(ctx, base, session_describe_state, variant);
        Call(ctx, base, memory_copy, kSearchDescription, variant, 248u);  // the lobby's state, as far as we know it
        return Load8(variant + 76);
    }
    // In matchmaking: the chosen playlist (a "hopper")
    if ((Call(ctx, base, session_is_active) & 0xFF) == 0 || Call(ctx, base, network_session_get_mode) != 1)
        return 0;
    uint32_t hopper = Call(ctx, base, session_get_game_list_number);
    if ((hopper & 0xFFFF) == 0xFFFF || (Call(ctx, base, session_find_game_list, hopper, buffer.Address(0)) & 0xFF) == 0)
        return 0;
    return Load8(buffer.Address(82)) != 0 ? 1u : 0u;
})

// Gives which function of a menu element takes care of a kind of input.
//   In:  r3 element {+80 to +96 five functions}; r4 kind, 0 to 127
//   Out: r3 = the function, or 0
// (name unconfirmed)
H3_REPLACE_INT(8248C890, widget_get_event_handler, {
    uint32_t widget = ctx.r3.u32, event = ctx.r4.u32 & 127;
    // A set of kinds is a number with one bit for each
    uint64_t bit = event < 64 ? uint64_t(1) << event : 0;
    if ((bit & 0x300C003Full) != 0)
        return Load32(widget + 80);
    // These go to the text inside the element, if it isn't one itself (8 is a text)
    if ((bit & 0xF00003FC0ull) != 0)
        return Load32((Load32(widget + 8) != 8 ? Call(ctx, base, widget_find_own_screen, widget) : widget) + 84);
    if ((bit & 0xCFC0C000ull) != 0)
        return Load32(widget + 88);
    return Load32(widget + ((bit & 0x30000) != 0 ? 92 : 96));
})

// Moves an element of the menu between two points of its animation.
//   In:  r3 element {+96 x, +100 y}; r5 1 to add it to the old position; r6 from {+4 x, +8 y, +12 1 for a curve of
//        its own}; r7 to; r8 curve; f1 how far, 0 to 1
//   Out: r3 is what the last function left, or the element
// (name unconfirmed)
H3_REPLACE_INT(8248D2E0, widget_animate_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t widget = ctx.r3.u32, from = ctx.r6.u32, to = ctx.r7.u32, curve = ctx.r8.u32, result = widget;
    bool adds = (ctx.r5.u32 & 0xFF) != 0;
    if (Load32(from + 12) == 1)
        curve = Load32(from + 16);
    double zero = Real(kZero), part = zero;
    // A curve lets it start slowly and end slowly, for example
    if (Load32(curve + 12) != 0 && int32_t(Load32(curve)) > 0)
    {
        ctx.f2.f64 = Real(kOne);
        Call(ctx, base, tag_function_evaluate, curve);
        result = Call(ctx, base, function_interpolate_linear, curve);
        part = ctx.f1.f64;
    }
    for (uint32_t i = 0; i < 8; i += 4)
    {
        // From the start, that part of the way
        double before = adds ? Real(widget + 96 + i) : zero, start = Real(from + 4 + i);
        double value = Single(Single(Real(to + 4 + i) - start) * part + start);
        StoreFloat(widget + 96 + i, Single(value + before));
    }
    return result;
})

// Whether an actor may throw a grenade now.
//   In:  r3 actor; r4 passed on
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(825694C8, actor_may_throw_grenade, {
    uint32_t actor = ctx.r3.u32, isOther = ctx.r4.u32, data = Actor(ctx, actor);
    // It is busy
    if (Load8(data + 896) != 0)
        return 0;
    uint32_t unit = Load32(data + 20), body = Data(ctx, unit);
    // A biped (type 0) in state 5
    if (Load8(body + 154) == 0 && Load8(body + 1218) == 5)
        return 0;
    // It has to know that there is a fight; when it looks for somebody it doesn't
    int32_t alertness = Short(data + 768);
    if ((alertness >= 4 && (Load32(data + 1720) & 1) != 0) || alertness <= 1)
        return 0;
    if ((Call(ctx, base, unit_has_active_stimulus, unit) & 0xFF) != 0)
        return 0;
    // Has enough time gone by since the last one?
    return Call(ctx, base, actor_random_delay_ticks, actor, 1u, isOther) != 0 ? 1u : 0u;
})

// Lets a weapon's trigger go: nothing is charged any more, and the effect of charging ends.
//   In:  r3 weapon; r4 trigger; r5 1 to clear flags 3 and 4 as well
//   Out: r3 is what the last function left, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8234E2F8, weapon_trigger_reset, {
    uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon);
    uint32_t trigger = data + 540 + uint32_t(int32_t(int16_t(uint16_t(ctx.r4.u32)))) * 12;
    bool clears = (ctx.r5.u32 & 0xFF) != 0;
    uint32_t tag = objects::RawTagAddress(Load32(data));
    Store16(trigger + 4, 0);
    Store8(trigger, 0);
    // Kind 7 has one more thing to stop
    if (Load16(tag + 1030) == 7)
        Call(ctx, base, weapon_owner_play_animation, weapon, 0u);
    // 65511 is 0xFFE7: all but bits 3 and 4
    if (clears)
        Store16(trigger + 6, Load16(trigger + 6) & 65511u);
    // Stop the effect
    uint32_t effect = Load32(trigger + 8);
    if (effect == kNone)
        return kNone;
    uint32_t result = Call(ctx, base, effect_stop, effect, 1u);
    Store32(trigger + 8, kNone);
    return result;
})

// Does a character that climbs on a wall lose its hold? Then it stands on the ground or falls.
//   In:  r3 biped
//   Out: r3 the state that follows: 0 (on the ground), 1 (in the air), or NONE: it climbs on
// (name unconfirmed)
H3_REPLACE_INT(8238C998, motor_climb_choose_next, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t biped = ctx.r3.u32, data = Data(ctx, biped);
    GuestFrame buffer(ctx, base, 48);
    // What is below it?
    Call(ctx, base, biped_update_on_ground, biped, 0u, 0u, 0u, 1u, buffer.Address(0));
    // It isn't in the air (state 1)
    if (Load8(data + 1218) != 1)
        return kNone;
    // What it is on is as good as level: it can stand there
    if (Real(data + 1332) > Real(0x82058C50))  // 0.71
        return 0;
    // How long has it been going on? Seconds times ticks per second, plus a half to round to the nearest
    double ticks = double(Short(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
    ticks = Single(ticks * Real(0x82033BC0) + Real(0x82022DC0));  // 0.25; 0.5
    return Byte(data + uint32_t(Short(data + 358)) + 13) > objects::TruncateToInt32(ticks) ? 1u : kNone;
})
