// More small functions from many places: what actors know, the simulation, vehicles, sounds, physics, the first-person
// view, the GPU.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"
#include "types/menu_names.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(8208DFF0, menu_backdrop_choose);
H3_GAME_FUNCTION(8208E108, menu_loop_sound_update);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(820A08C0, player_is_forge_monitor);
H3_GAME_FUNCTION(820A1AD0, object_is_upended);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E68E8, unit_turn_aim_with_animation);
H3_GAME_FUNCTION(820F1820, object_involves_player);
H3_GAME_FUNCTION(820F4290, point_get_ground_material);
H3_GAME_FUNCTION(820FAA18, sound_data_request);
H3_GAME_FUNCTION(820FAB50, sound_hold_permutation);
H3_GAME_FUNCTION(821066C8, lightmap_sample_for_surface);
H3_GAME_FUNCTION(821067C0, surface_get_material);
H3_GAME_FUNCTION(82116BF8, color_function_get_color);
H3_GAME_FUNCTION(82120F60, animation_begin_interpolation);
H3_GAME_FUNCTION(82126A50, channel_next_used);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(8214C5C8, device_set_draw_area);
H3_GAME_FUNCTION(82195710, d3d_set_event_kind);
H3_GAME_FUNCTION(8219D018, quaternion_transform_vector);
H3_GAME_FUNCTION(8219F3B0, shared_state_begin_reading);
H3_GAME_FUNCTION(8219F408, stored_settings_release);
H3_GAME_FUNCTION(821B9F00, water_find_at);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(82235F80, effect_get_location_matrix);
H3_GAME_FUNCTION(82278020, game_engine_teams_are_enemies);
H3_GAME_FUNCTION(8236AC90, leaf_system_add_leaf);
H3_GAME_FUNCTION(8236B100, timed_flags_expire);
H3_GAME_FUNCTION(8236B208, leaf_system_update);
H3_GAME_FUNCTION(8236C5E0, ragdoll_check_rest);
H3_GAME_FUNCTION(8236CB40, drips_update);
H3_GAME_FUNCTION(823BDA30, simulation_send_tick);
H3_GAME_FUNCTION(823BDE18, session_send_player_states);
H3_GAME_FUNCTION(823BDF98, simulation_note_player_motions);
H3_GAME_FUNCTION(82418210, network_channel_update);
H3_GAME_FUNCTION(82445480, online_game_search_update);
H3_GAME_FUNCTION(82450BC0, loading_is_recent);
H3_GAME_FUNCTION(82515638, actor_path_step_unit_set);
H3_GAME_FUNCTION(825157B0, actor_path_direction_update);
H3_GAME_FUNCTION(825182D8, actor_check_target_reached);
H3_GAME_FUNCTION(8251B4B8, object_count_variables);
H3_GAME_FUNCTION(8251B568, vehicle_get_size_class);
H3_GAME_FUNCTION(82557400, actor_clump_delete_prop);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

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

    void Copy(uint32_t to, uint32_t from, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The handle of the array's next used element after `handle`, or none.
    uint32_t NextHandle(PPCContext& ctx, uint8_t* base, uint32_t array, uint32_t handle)
    {
        // A handle is the element's place, with its number in the upper half
        uint32_t index = Call(ctx, base, data_next_index, array, (handle + 1) & 0xFFFF);
        return index == kNone ? kNone : uint32_t(Load16(Load32(array + 68) + Load32(array + 36) * index)) << 16 | index;
    }
}

// Makes a clump (a group of actors near each other) forget objects that are gone.
//   In:  r3 clump, a handle {+28 the first of what it knows}
//   Out: r3 is what the last function left, or the clump's handle
// (name unconfirmed)
H3_REPLACE_INT(820AC670, actor_clump_drop_dead_props, {
    uint32_t handle = ctx.r3.u32, clump = TlsElement(ctx, tls::kClumps, handle, 264), result = handle;
    for (uint32_t prop = Load32(clump + 28); prop != kNone;)
    {
        uint32_t element = TlsElement(ctx, tls::kProps, prop, 196), object = Load32(element + 8), next = Load32(element + 28);
        uint32_t all = objects::TlsSlot(ctx, tls::kObjects);
        // Does the object still exist?
        bool there = false;
        if (object != kNone && int32_t(object & 0xFFFF) < int32_t(Load32(all + 56)))
        {
            uint32_t header = Load32(all + 68) + Load32(all + 36) * (object & 0xFFFF);
            // The upper half of a handle has to be the element's number, or it is an old handle
            int32_t salt = Short(header);
            there = salt != 0 && salt == int32_t(object) >> 16 && objects::ShiftBit(Load8(header + 3)) != 0 && Load32(header + 12) != 0;
        }
        if (!there)
            result = Call(ctx, base, actor_clump_delete_prop, clump, prop);  // wants the clump's address, not its handle
        // Taken before, because the entry may be deleted now
        prop = next;
    }
    return result;
})

// Starts a smooth change from an object's present pose to the next animation.
//   In:  r3 object; r4 how long
//   Out: r3 = 1, or 0 when it can't be done
// (name unconfirmed)
H3_REPLACE_INT(82120E88, object_update_node_functions, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    // It has no room for the old pose, or no animations
    if (Load16(data + 312) == 0xFFFF || Load32(objects::RawTagAddress(Load32(data)) + 64) == kNone)
        return 0;
    // +310 is the size of the matrices in bytes; >> 5 divides by 32: how many bones
    uint32_t bits = uint32_t(Short(data + 310)) >> 5;
    if (!True(Call(ctx, base, animation_begin_interpolation, data + uint32_t(Short(data + 336)), ctx.r4.u32, bits,
        data + uint32_t(Short(data + 308)), data + uint32_t(Short(data + 312))))) return 0;
    Call(ctx, base, object_wake, object);
    return 1;
})

// Whether the multiplayer simulation runs and all is in step.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82098308, simulation_is_active, {
    // Not set up, or no game is running
    if (Load8(kSimulation) == 0 || !True(Call(ctx, base, game_in_progress)) || Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 4) == 0)
        return 0;
    // Stopped, or something has gone wrong
    if (Load8(kSimulation + 3) != 0 || Load8(kSimulation + 2) != 0)
        return 0;
    // State 4 is "running"
    uint32_t world = Load32(kSimulation + 20);
    return Load32(world + 8) != 0 && Load32(world + 24) == 4 ? 1u : 0u;
})

// Goes on with sending data to the other consoles. The one that goes first changes, so that each gets its turn.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82126978, file_transfers_update, {
    GuestFrame frame(ctx, base, 176);
    uint32_t list = frame.Address(0), result = 0;
    Store32(list, 0);
    // Make a list of all channels in use on the stack
    Call(ctx, base, memory_fill, list + 4, 0u, 124u);
    int32_t count = 0;
    while ((result = Call(ctx, base, channel_next_used, result)) != 0)
    {
        Store32(list + uint32_t(count) * 4, result);
        ++count;
    }
    if (count == 0)
        return result;
    uint32_t turn = Load32(kNetworkLinks) + 8;
    // Whose turn is it? The rest of a division keeps it within the list
    int32_t first = int32_t(Load32(turn)) % count, i = first;
    bool passed = false;
    do
    {
        result = Call(ctx, base, network_channel_update, Load32(list + uint32_t(i) * 4));
        if (True(result) && i == first)
            passed = true;
        i = (i + 1) % count;
    } while (i != first);
    // The one in front could send something: next time another begins
    if (passed)
        Store32(turn, Load32(turn) + 1);
    return result;
})

// Hands 14 values that a debugger or script has set to the render thread, once they are asked for.
//   In:  nothing
//   Out: r3 as it came, or what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821E74F0, render_thread_copy_states, {
    uint32_t result = ctx.r3.u32;
    if (Load8(kNextNumbersAreKnown) == 0)
        return result;
    GuestFrame frame(ctx, base, 80);
    uint32_t lock = frame.Address(0);
    for (uint32_t i = 0; i < 14; ++i)
    {
        uint32_t value = Load32(kNextFileNumbers + i * 4);
        // Only while there is a render thread (0x82949AF0), and not from that thread (3) itself
        if (Load32(kThreadsRun) == 0 || objects::TlsSlot(ctx, tls::kThreadIndex) == 3)
            continue;
        // Lock it, so that no two threads write at the same time
        Call(ctx, base, shared_state_begin_reading, lock);
        uint32_t states = objects::TlsSlot(ctx, tls::kPreferences), state = states + 0x2C174 + i * 4;
        Store8(states + 1, Load32(state) != value ? 1 : 0);
        Store32(state, value);
        result = Call(ctx, base, stored_settings_release, lock);
    }
    Store8(kNextNumbersAreKnown, 0);
    return result;
})

// Finds in which cluster (a small area of the level) a point is, and the name of the ground's material below it.
//   In:  r3 point; r4 where to put the cluster, or 0; r5 where to put the material, or 0
//   Out: r3 = 1 when there is ground below it, else 0
// (name unconfirmed)
H3_REPLACE_INT(820ADFB8, scenario_point_get_cluster, {
    uint32_t point = ctx.r3.u32, cluster = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t found = frame.Address(0);
    // Set the register by hand; 65535 is "none"
    ctx.f1.f64 = Real(0x8202251C);  // 0.0
    Store16(found + 60, 0xFFFF);
    uint32_t foundAt = Call(ctx, base, water_find_at, 1u, point, out, found);
    if (cluster != 0)
        Store16(cluster, Load16(found + 60));
    if (!True(foundAt) || out == 0)
        return foundAt;
    // Which BSP was hit (108 bytes each), then its definition, and there the triangle's material
    uint32_t bsp = Load32(Load32(kScenario) + 24) + Load32(found + 52) * 108, datum = Load32(bsp + 28);
    uint32_t definition = datum != kNone ? objects::RawTagAddress(datum) : 0;
    int32_t index = Short(Load32(definition + 56) + Load32(found + 56) * 44);
    Store32(out, Load32(Load32(definition + 44) + uint32_t(index) * 4));
    return foundAt;
})

// Whether an actor should help to turn over a vehicle that lies on its back. That needs enough of them.
//   In:  r3 actor {+32 its team, +1360 the vehicle, +1372 flags: 2 = too few}
//   Out: r3 = 121 (vehicle_flip), or NONE
// (name from the game's own list of behaviors: "vehicle_flip_impulse")
H3_REPLACE_INT(820D1CD8, impulse_vehicle_flip, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (Load8(actor + 834) != 0)
        return kNone;
    uint32_t vehicle = Load32(actor + 1360);
    if (vehicle == kNone)
        return kNone;
    // 148 is bits 2, 4 and 7: kinds of vehicles that can't
    if ((objects::ShiftBit(Call(ctx, base, vehicle_get_physics_type, vehicle)) & 148) != 0)
        return kNone;
    if (!True(Call(ctx, base, object_is_upended, vehicle)))
        return kNone;
    // How many are near it, and how many does it take for this size?
    uint32_t inside = Call(ctx, base, object_count_variables, Load32(actor + 1360), uint32_t(Short(actor + 32)));
    uint32_t least = Call(ctx, base, vehicle_get_size_class, Load32(actor + 1360));
    if (int16_t(inside) >= int16_t(least))
        return behaviors::kVehicleFlip;
    Store16(actor + 1372, Load16(actor + 1372) | 2);
    return kNone;
})

// Lets dead bodies come to rest: every so often each is looked at whether it still moves.
//   In:  f1 seconds
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_INT(82126EA0, ragdolls_update, {
    const double seconds = ctx.f1.f64, limit = Real(0x8202AED4), none = Real(0x8202251C);  // 1 / 30; 0.0
    uint32_t handle = Call(ctx, base, data_next_handle, objects::TlsSlot(ctx, tls::kMuffins), kNone);
    while (handle != kNone)
    {
        uint32_t clock = TlsElement(ctx, tls::kMuffins, handle, 6288) + 6284;
        // Each body has its own clock
        double time;
        {
            ppc::FlushModeOff flushModeOff(ctx);
            time = Single(Real(clock) + seconds);
            StoreFloat(clock, time);
        }
        // It is time to look
        if (!(time < limit))
        {
            ctx.f1.f64 = time;
            Call(ctx, base, drips_update, handle);
            StoreFloat(clock, none);
            Call(ctx, base, ragdoll_check_rest, handle);
        }
        handle = NextHandle(ctx, base, objects::TlsSlot(ctx, tls::kMuffins), handle);
    }
    return kNone;
})

// Decides whether controllers may shake now.
//   In:  r3 state {+4 the answer, +8 whether it is wanted}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8208DF10, rumble_update_enabled, {
    uint32_t state = ctx.r3.u32;
    Call(ctx, base, menu_backdrop_choose, state);
    uint32_t on = Load32(state + 8);
    // Five things can forbid it: a setting, two switches, a request, loading, or the console's own menu
    if (Load8(0x8272C4E1) == 0)
        on = 0;
    if (Load8(kMoviesAreReady) != 0 && Load8(kMovieRuns) != 0)  // whether something waits to be saved
        on = 0;
    if (Load32(kMainMenuChoice) != kNone)
        on = 0;
    if (True(Call(ctx, base, loading_is_recent)))
        on = 0;
    if (Call(ctx, base, slot_list_find_last, kMenus, 4u, menu::kAlphaLegal) != 0)  // lists of what the menu shows
        on = 0;
    Store32(state + 4, on);
    return Call(ctx, base, menu_loop_sound_update, state);
})

// Finds in which cluster (a small area of the level) an effect is.
//   In:  r3 where to put it; r4 the effect's location {+0 on what it is, +14 the last one, +24 point, +67 surface}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82106F78, effect_location_get_cluster, {
    uint32_t out = ctx.r3.u32, location = ctx.r4.u32, handle = Load32(location);
    Store16(out, Load16(location + 14));
    GuestFrame frame(ctx, base, 32);
    // The upper 3 bits of the handle say on what it is: 1 a piece of the level, 3 an instance. The other bits say
    // which
    uint32_t kind = handle >> 29, marker = uint32_t(int32_t(objects::LoadS8(location + 67)));
    if (handle != kNone && kind == 1)
    {
        uint32_t entry = (objects::TlsSlot(ctx, tls::kThreadIndex) * 64 + marker) * 4;
        Call(ctx, base, surface_get_material, frame.Address(0), marker, Load32(kStructureTable + entry), location + 24, handle & 0xFFFF,
            kNone);
        Store16(out, Load16(frame.Address(0)));
    }
    else if (handle != kNone && kind == 3)
        Store16(out, Load16(Call(ctx, base, lightmap_sample_for_surface, frame.Address(2), marker, location + 24, (handle >> 16) & 0x1FFF,
            handle & 0xFFFF)));
    // Look there first: most of the time it is still in the same one
    Store16(out, Load16(Call(ctx, base, point_get_ground_material, frame.Address(2), uint32_t(Load16(out)), location + 24)));
    return out;
})

// Works out a colour that changes with some value (a shield's colour with its strength, for example).
//   In:  r3 function {+0 size, +12 its data}; r4 passed on; r5 where to put red, green and blue; f1 the value
//   Out: r3 = the packed colour, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82116B10, color_function_evaluate, {
    uint32_t function = ctx.r3.u32, out = ctx.r5.u32;
    // There is none: white, or whatever the fixed colour is
    if (Load32(function + 12) == 0 || int32_t(Load32(function)) <= 0)
    {
        Copy(out, 0x8203AC94, 12);  // white: the color when there is none
        return function;
    }
    uint32_t color = Call(ctx, base, color_function_get_color, function);
    ppc::FlushModeOff flushModeOff(ctx);
    const double scale = Real(0x82039294);  // 1 / 255
    // Eight bits for each part: >> moves them down, & 0xFF keeps them, and dividing by 255 gives 0 to 1
    StoreFloat(out, Single(double((color >> 16) & 0xFF) * scale));
    StoreFloat(out + 4, Single(double((color >> 8) & 0xFF) * scale));
    StoreFloat(out + 8, Single(double(color & 0xFF) * scale));
    return color;
})

// Notes that a player wants to change a weapon's place or pick something up; the tick will do it.
//   In:  r3 player {+764 whether, +768 to +780 what}; r4 input {+20, +24 what, +44 how hard}
//   Out: r3 is what sub_820A08C0<player_is_forge_monitor> left
// (name unconfirmed)
H3_REPLACE_INT(821E0650, player_set_pending_input, {
    uint32_t player = ctx.r3.u32, input = ctx.r4.u32, element = TlsElement(ctx, tls::kPlayers, player, 880);
    GuestFrame frame(ctx, base, 32);
    uint32_t found = frame.Address(0);
    Store32(found, kNone);
    uint32_t isForgeMonitor = Call(ctx, base, player_is_forge_monitor, player, found, 0u);
    // There is nothing to choose, or the button isn't pressed far enough
    if (!True(isForgeMonitor) || Load32(found) == kNone || !(Real(input + 44) > Real(0x82022DBC)))  // 0.1
    {
        Store8(element + 764, 0);
        return isForgeMonitor;
    }
    if (Load8(input + 28) != 0)
        Copy(element + 776, input + 32, 8);
    Store32(element + 768, Load32(input + 20));
    uint32_t second = Load32(input + 24);
    Store8(element + 764, 1);
    Store32(element + 772, second);
    // Used up: don't do it twice
    Store32(input + 20, 0);
    Store32(input + 24, 0);
    return isForgeMonitor;
})

// Moves an actor on to the next point of its path, or ends the path.
//   In:  r3 actor {+1828 kind, +1898 how many points, +1899 the present one}
//   Out: r3 = 1 when there is another point, else 0
// (name unconfirmed)
H3_REPLACE_INT(820B7DD0, actor_path_next_step, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    // It has no path, or isn't walking on it
    if (Load8(actor + 1836) == 0 || Load16(actor + 1828) != 1)
        return 0;
    Call(ctx, base, actor_path_step_unit_set, handle, uint32_t(int32_t(objects::LoadS8(actor + 1899))));
    int32_t step = objects::LoadS8(actor + 1899);
    // There is another point: look at it
    if (step < objects::LoadS8(actor + 1898) - 1)
    {
        Store8(actor + 1899, uint32_t(step) + 1);
        Call(ctx, base, actor_path_direction_update, handle);
        return 1;
    }
    // That was the last one
    if (Load8(actor + 1837) == 0)
        Store16(actor + 1828, 4);
    else
        Call(ctx, base, actor_check_target_reached, handle, 1u);
    Store32(actor + 1720, Load32(actor + 1720) & ~1u);
    return 0;
})

// Makes a biped look, aim and face in the direction its body points to.
//   In:  r3 biped
//   Out: r3 = 1, or 0 when there is no such direction
// (name unconfirmed)
H3_REPLACE_INT(820E6800, biped_reset_aiming, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    if (!True(Call(ctx, base, unit_turn_aim_with_animation, object, data + 424)))
        return 0;
    // All of its directions at once
    for (uint32_t to : {400u, 412u, 448u, 460u})
        Copy(data + to, data + 424, 12);
    // Tell the network that this part of the object has changed
    Call(ctx, base, object_changed, object, 0x10000u);
    Store16(data + 1096, Load16(data + 1096) | 1);
    return 1;
})

// Lets the damage of vehicles go on for a tick: burning, parts falling off, flags that end.
//   In:  f1 seconds
//   Out: r3 = NONE
// (name unconfirmed: what the records in TLS 380 are is a guess)
H3_REPLACE_INT(82126DB8, vehicle_effects_update, {
    const double seconds = ctx.f1.f64, least = Real(0x8202490C), tick = Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8);  // 0.0001
    // At least one tick
    double time = seconds > least ? seconds : least;
    if (!(time < tick))
        time = tick;
    // Go through all records
    uint32_t handle = Call(ctx, base, data_next_handle, objects::TlsSlot(ctx, tls::kLeafSystems), kNone);
    while (handle != kNone)
    {
        // Three steps for each. The time has to be given again each time, because a call can change
        // that register
        ctx.f1.f64 = time;
        Call(ctx, base, leaf_system_add_leaf, handle);
        ctx.f1.f64 = time;
        Call(ctx, base, leaf_system_update, handle);
        ctx.f1.f64 = time;
        Call(ctx, base, timed_flags_expire, handle);
        handle = NextHandle(ctx, base, objects::TlsSlot(ctx, tls::kLeafSystems), handle);
    }
    return kNone;
})

// Throws out answers from Xbox Live that are older than ten seconds.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82090738, online_cache_expire_entries, {
    uint32_t result = ctx.r3.u32;
    // It isn't in use
    if (Load8(kOnlineCache + 50872) == 0)
        return result;
    // Start the next question, unless one is on its way
    if ((Load8(kOnlineCache + 8) & 0x20) == 0)
        result = Call(ctx, base, online_game_search_update, kOnlineCache + 8);
    for (int32_t i = 0; i < int32_t(Load32(kOnlineCache + 50876)); ++i)
    {
        uint32_t entry = Load32(kOnlineCache + 50880) + uint32_t(i) * 5120;
        if (Load8(entry) == 0)
            continue;
        uint32_t time = Load32(entry + 4);
        // The time now, in thousandths of a second (one fixed time can be set for a whole frame)
        result = Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
        if (int32_t(result - time) > 10000)
        {
            result = Call(ctx, base, memory_fill, entry, 0u, 5120u);
            Store8(kOnlineCache + 50873, 1);
        }
    }
    return result;
})

// Asks for the data of a sound to be loaded, and says whether it is there.
//   In:  r3 sound {+12 definition, +164 pitch range, +165 permutation, +166 which piece}; r4 where to put 1 if the
//        data couldn't be loaded, or 0
//   Out: r3 = 1 when it is there, else 0
// (name unconfirmed)
H3_REPLACE_INT(820FA928, cached_tag_resource_request, {
    uint32_t request = ctx.r3.u32, out = ctx.r4.u32, tables = Load32(kSoundTags), datum = Load32(request + 12);
    uint32_t a = uint32_t(int32_t(objects::LoadS8(request + 164))), b = uint32_t(int32_t(objects::LoadS8(request + 165)));
    uint32_t c = uint32_t(Short(request + 166)), first = Load32(tables + 64), second = Load32(tables + 76), third = Load32(tables + 152);
    uint32_t index = uint32_t(Short(objects::RawTagAddress(datum) + 6)) + a;
    // From table to table: definition -> pitch range (12 bytes) -> permutation (16 bytes) -> piece (20 bytes)
    index = uint32_t(int32_t(Load32(first + index * 12 + 8) << 12) >> 12) + b;
    index = Load32(second + index * 16 + 8) + c;
    uint32_t state = Call(ctx, base, sound_data_request, datum, third + index * 20, 1u);
    // It is there or coming: hold on to it
    if ((state & 3) != 0)
        Call(ctx, base, sound_hold_permutation, request);
    // Bit 3 says that it failed. Bit 1 says that it is there; while it is still on the way both are 0
    if (out != 0)
        Store8(out, (state >> 3) & 1);
    return (state >> 1) & 1;
})

// Turns a bone's placement around: from "bone to world" into "world to bone".
//   In:  r3 {+0 rotation, +16 position, +28 scale}; r4 where to put the result
//   Out: r3 is what sub_8219D018<quaternion_transform_vector> left
// (name unconfirmed)
H3_REPLACE_INT(8219D1F8, orientation_scale_from_node, {
    uint32_t node = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // This number is -1: a rotation is turned around by changing the sign of its angle
    const double half = Real(0x82032938);  // -1.0
    Copy(out, node, 16);
    StoreFloat(out + 12, Single(Real(out + 12) * half));
    uint32_t result = Call(ctx, base, quaternion_transform_vector, out, node + 16, out + 16);
    // The scale becomes 1 / scale. A scale of 0 can't be turned around: take a very large number
    double scale = Real(node + 28), inverse = Real(0x820221FC);  // 1.0
    if (scale == Real(0x8202251C))  // 0.0
        inverse = Real(0x82000994);  // 10000.0
    else if (scale != inverse)
        inverse = Single(inverse / scale);
    // The position has to be turned, scaled, and its sign changed
    for (uint32_t i = 16; i < 28; i += 4)
        StoreFloat(out + i, Single(Real(out + i) * inverse));
    StoreFloat(out + 28, inverse);
    for (uint32_t i = 16; i < 28; i += 4)
        StoreFloat(out + i, Single(Real(out + i) * half));
    return result;
})

// Whether two teams are friends.
//   In:  r3 and r4 the teams
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8209CA90, teams_are_allied, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, kind = Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 16);
    // In multiplayer the kind of game decides (the function answers "enemy")
    if (kind == 2)
        return True(Call(ctx, base, game_engine_teams_are_enemies, a, b)) ? 0u : 1u;
    if (a == kNone || b == kNone)
        return 0;
    // Outside the campaign only a team with itself
    if (kind != 1)
        return a == b ? 1u : 0u;
    if (a > 15 || b > 15)
        return 0;
    // In the campaign there is a table with one bit for each pair of 16 teams
    uint32_t bit = a * 16 + b;
    return (Load32(objects::TlsSlot(ctx, tls::kAllegiances) + ((bit >> 5) + 81) * 4) & (1u << (bit & 31))) != 0 ? 1u : 0u;
})

// Gives how fast a point of a body moves: the body's own movement, and that from turning.
//   In:  r3 physics {+32 parts, 72 bytes each}; r4 which part; r5 where to put it; r6 point
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82113E10, physics_part_get_point_velocity, {
    uint32_t physics = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32, point = ctx.r6.u32;
    // Motion 7 never moves
    if (Load8(Load32(Load32(physics + 32) + index * 72 + 64) + 168) == 7)
    {
        Copy(out, 0x8203AA90, 12);  // (0, 0, 0)
        return physics;
    }
    uint32_t part = Load32(physics + 32) + index * 72;
    GuestFrame frame(ctx, base, 48);
    uint32_t center = frame.Address(0), result = Call(ctx, base, body_get_center, physics, index, center);
    ppc::FlushModeOff flushModeOff(ctx);
    // From the middle of the part to the point
    double x = Single(Real(point) - Real(center)), y = Single(Real(point + 4) - Real(center + 4)), z = Single(Real(point + 8) - Real(center + 8));
    // The cross product of the rotation with that: points farther out move faster
    double i = Real(part + 52), j = Real(part + 56), k = Real(part + 60);
    double c = Single(i * y - Single(j * x)), a = Single(j * z - Single(k * y)), b = Single(k * x - Single(i * z));
    StoreFloat(out + 8, c);
    StoreFloat(out, a);
    StoreFloat(out + 4, b);
    // Add the movement of the part as a whole
    StoreFloat(out, Single(Real(part + 40) + a));
    StoreFloat(out + 4, Single(Real(part + 44) + b));
    StoreFloat(out + 8, Single(Real(part + 48) + c));
    return result;
})

// Whether a player is involved in all objects of a group of the physics.
//   In:  r3 group {+76 bodies, +80 how many}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821BCF20, havok_group_all_ready, {
    uint32_t group = ctx.r3.u32, list = Load32(group + 76);
    int32_t count = int32_t(Load32(group + 80));
    // There are none
    if (count <= 0)
        return 0;
    uint32_t components = Load32(kPhysicsBodies);  // the physics bodies, 144 bytes each
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t body = Load32(list + uint32_t(i) * 4), properties = Load32(body + 76), component = 0;
        // A body has a list of properties (16 bytes each); 0x2001 leads to the game's object
        for (int32_t j = 0; j < int32_t(Load32(body + 80)); ++j)
        {
            if (Load32(properties + uint32_t(j) * 16) == 0x2001)
            {
                component = Load32(properties + uint32_t(j) * 16 + 12);
                break;
            }
        }
        if (component == 0 || component == kNone)
            return 0;  // no component: the original skips the call and answers false
        uint32_t object = Load32(Element(components, component, 144) + 8);
        if (!True(Call(ctx, base, object_involves_player, object)))
            return 0;
    }
    return 1;
})

// Hands the update for a tick to the players and actors, before the tick runs. That is how all consoles play the
// same.
//   In:  r3 update {+0 tick, +8 and +16 players, +1872 and +1940 actors}; r4 more about it
//   Out: r3 = the simulation's world
// (name unconfirmed)
H3_REPLACE_INT(82098160, simulation_apply_before_game, {
    uint32_t update = ctx.r3.u32, metadata = ctx.r4.u32, global = kSimulationWorld;
    uint32_t world = Load32(global), kind = Load32(world + 8);
    // What the world does depends on its kind: some of them record or send the update...
    if (!h3::native::simulation_world::IsClient(kind))
    {
        uint32_t first = world;
        if (kind == h3::native::simulation_world::kSynchronousHost || kind == h3::native::simulation_world::kFilmHost)
        {
            Call(ctx, base, simulation_send_tick, world, update, metadata);
            world = Load32(global);
        }
        kind = Load32(first + 8);
        // ... and others take it from a film
        if (h3::native::simulation_world::IsDistributed(kind))
        {
            Call(ctx, base, session_send_player_states, first, Load32(update + 8), update + 16);
            Call(ctx, base, simulation_note_player_motions, first, Load32(update + 1872), update + 1940);
            world = Load32(global);
        }
    }
    // The tick that has to come next
    Store32(world + 40, Load32(update) + 1);
    return world;
})

// Whether a new effect would be too close to one that is there already.
//   In:  r3 {+4 definition, +8 part, +40 the new one's point}; r4 effect
//   Out: r3 = 1 very close, 2 close, 0 neither
// (name unconfirmed)
H3_REPLACE_INT(820F75E8, decal_test_overlap, {
    uint32_t query = ctx.r3.u32, element = TlsElement(ctx, tls::kEffects, ctx.r4.u32, 156), datum = Load32(query + 4);
    // Only the same effect counts
    if (datum != Load32(element + 8) || Load32(element + 48) != Load32(query + 8))
        return 0;
    uint32_t definition = objects::RawTagAddress(datum);
    GuestFrame frame(ctx, base, 80);
    // Where is the old one?
    uint32_t locationMatrix = Call(ctx, base, effect_get_location_matrix, element, frame.Address(0));
    if (locationMatrix == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t point = Load32(query + 40);
    double near = Real(definition + 12), far = Real(definition + 8);
    double x = Single(Real(point) - Real(locationMatrix + 40)), y = Single(Real(point + 4) - Real(locationMatrix + 44)),
        z = Single(Real(point + 8) - Real(locationMatrix + 48));
    // Compare the squares: that saves a square root
    double distance = Single(y * y + Single(x * x + Single(z * z)));
    if (distance < Single(near * near))
        return 1;
    return distance < Single(far * far) ? 2u : 0u;
})

// Sets the renderer back to normal after it has drawn the picture in several parts ("tiling").
//   In:  r3 device; r4 0 to write the commands for the GPU
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82195618, d3d_device_reset_window, {
    uint32_t device = ctx.r3.u32;
    if (ctx.r4.u32 == 0)
    {
        uint32_t cursor = Load32(device + 48);
        // The buffer for commands is full: send it off and take a new one
        if (cursor > Load32(device + 56))
            cursor = Call(ctx, base, device_begin_command_part, device);
        // Commands for the GPU: 0xC000.... is the kind of command, followed by one number
        const uint32_t commands[] = {0xC0006000, Load32(device + 12700), 0xC0006200, kNone, 0xC0006100, 0, 0xC0006300, 0};
        for (uint32_t i = 0; i < 8; ++i)
            Store32(cursor + 4 + i * 4, i == 5 ? Load32(device + 12704) : commands[i]);
        Store32(device + 48, cursor + 32);
    }
    uint32_t end = Load32(device + 10440), start = Load32(device + 10436);
    // Two numbers of 15 bits with a sign are packed in one word
    auto low = [](uint32_t value) { return uint32_t(int32_t(value << 17) >> 17); };
    auto high = [](uint32_t value) { return uint32_t(int32_t(value << 1) >> 17); };
    Call(ctx, base, device_set_draw_area, device, low(start), high(start), low(end), high(end));
    uint32_t result = Call(ctx, base, d3d_set_event_kind, device, (Load32(device + 10916) >> 12) & 3);
    // Turn all bits on: everything has to be sent to the GPU again
    for (uint32_t i = 0; i < 40; i += 4)
        Store32(device + i, kNone);
    return result;
})
