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

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_82080608);  // system_milliseconds
PPC_EXTERN_FUNC(sub_82080618);  // game_can_use_flashlights
PPC_EXTERN_FUNC(sub_8208DBD0);  // slot_list_find_last
PPC_EXTERN_FUNC(sub_8208DFF0);
PPC_EXTERN_FUNC(sub_8208E108);
PPC_EXTERN_FUNC(sub_8209FDE0);
PPC_EXTERN_FUNC(sub_820A08C0);  // player_is_forge_monitor
PPC_EXTERN_FUNC(sub_820A1AD0);  // object_is_upended
PPC_EXTERN_FUNC(sub_820A8988);  // object_changed
PPC_EXTERN_FUNC(sub_820A9548);  // vehicle_get_physics_type
PPC_EXTERN_FUNC(sub_820D04C8);  // data_next_handle
PPC_EXTERN_FUNC(sub_820E2C20);  // object_wake
PPC_EXTERN_FUNC(sub_820E68E8);
PPC_EXTERN_FUNC(sub_820F1820);  // object_involves_player
PPC_EXTERN_FUNC(sub_820F4290);  // point_get_ground_material
PPC_EXTERN_FUNC(sub_820FAA18);
PPC_EXTERN_FUNC(sub_820FAB50);  // sound_hold_permutation
PPC_EXTERN_FUNC(sub_821066C8);  // lightmap_sample_for_surface
PPC_EXTERN_FUNC(sub_821067C0);
PPC_EXTERN_FUNC(sub_82116BF8);
PPC_EXTERN_FUNC(sub_82120F60);  // animation_begin_interpolation
PPC_EXTERN_FUNC(sub_82126A50);  // channel_next_used
PPC_EXTERN_FUNC(sub_82147618);  // device_begin_command_part
PPC_EXTERN_FUNC(sub_8214C5C8);
PPC_EXTERN_FUNC(sub_82195710);  // d3d_set_event_kind
PPC_EXTERN_FUNC(sub_8219D018);  // quaternion_transform_vector
PPC_EXTERN_FUNC(sub_8219F3B0);
PPC_EXTERN_FUNC(sub_8219F408);
PPC_EXTERN_FUNC(sub_821B9F00);
PPC_EXTERN_FUNC(sub_821EC7B0);  // data_next_index
PPC_EXTERN_FUNC(sub_82235F80);  // effect_get_location_matrix
PPC_EXTERN_FUNC(sub_82278020);
PPC_EXTERN_FUNC(sub_8236AC90);
PPC_EXTERN_FUNC(sub_8236B100);  // timed_flags_expire
PPC_EXTERN_FUNC(sub_8236B208);
PPC_EXTERN_FUNC(sub_8236C5E0);  // ragdoll_check_rest
PPC_EXTERN_FUNC(sub_8236CB40);
PPC_EXTERN_FUNC(sub_823BDA30);
PPC_EXTERN_FUNC(sub_823BDE18);
PPC_EXTERN_FUNC(sub_823BDF98);
PPC_EXTERN_FUNC(sub_82418210);
PPC_EXTERN_FUNC(sub_82445480);
PPC_EXTERN_FUNC(sub_82450BC0);  // loading_is_recent
PPC_EXTERN_FUNC(sub_82515638);  // actor_path_step_unit_set
PPC_EXTERN_FUNC(sub_825157B0);  // actor_path_direction_update
PPC_EXTERN_FUNC(sub_825182D8);
PPC_EXTERN_FUNC(sub_8251B4B8);  // object_count_variables
PPC_EXTERN_FUNC(sub_8251B568);  // vehicle_get_size_class
PPC_EXTERN_FUNC(sub_82557400);  // actor_clump_delete_prop
PPC_EXTERN_FUNC(sub_8258E5C0);  // memset

namespace
{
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
    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, 92, handle, 2700); }

    void Copy(uint32_t to, uint32_t from, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The handle of the array's next used element after `handle`, or none.
    uint32_t NextHandle(PPCContext& ctx, uint8_t* base, uint32_t array, uint32_t handle)
    {
        // A handle is the element's place, with its number in the upper half
        uint32_t index = Call(ctx, base, sub_821EC7B0, array, (handle + 1) & 0xFFFF);
        return index == kNone ? kNone : uint32_t(Load16(Load32(array + 68) + Load32(array + 36) * index)) << 16 | index;
    }
}

// Makes a clump (a group of actors near each other) forget objects that are gone.
//   In:  r3 clump, a handle {+28 the first of what it knows}
//   Out: r3 is what the last function left, or the clump's handle
// (name unconfirmed)
H3_REPLACE_INT(820AC670, actor_clump_drop_dead_props, {
    uint32_t handle = ctx.r3.u32, clump = TlsElement(ctx, 160, handle, 264), result = handle;
    for (uint32_t prop = Load32(clump + 28); prop != kNone;)
    {
        uint32_t element = TlsElement(ctx, 144, prop, 196), object = Load32(element + 8), next = Load32(element + 28);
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
            result = Call(ctx, base, sub_82557400, clump, prop);  // wants the clump's address, not its handle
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
    if (!True(Call(ctx, base, sub_82120F60, data + uint32_t(Short(data + 336)), ctx.r4.u32, bits, data + uint32_t(Short(data + 308)),
            data + uint32_t(Short(data + 312)))))
        return 0;
    Call(ctx, base, sub_820E2C20, object);
    return 1;
})

// Whether the multiplayer simulation runs and all is in step.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82098308, simulation_is_active, {
    constexpr uint32_t kSimulation = 0x82808560;  // the state of the network game; its first byte says whether it is up
    // Not set up, or no game is running
    if (Load8(kSimulation) == 0 || !True(Call(ctx, base, sub_82080618)) || Load32(objects::TlsSlot(ctx, 128) + 4) == 0)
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
    Call(ctx, base, sub_8258E5C0, list + 4, 0u, 124u);
    int32_t count = 0;
    while ((result = Call(ctx, base, sub_82126A50, result)) != 0)
    {
        Store32(list + uint32_t(count) * 4, result);
        ++count;
    }
    if (count == 0)
        return result;
    uint32_t turn = Load32(0x828C444C) + 8;
    // Whose turn is it? The rest of a division keeps it within the list
    int32_t first = int32_t(Load32(turn)) % count, i = first;
    bool passed = false;
    do
    {
        result = Call(ctx, base, sub_82418210, Load32(list + uint32_t(i) * 4));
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
    constexpr uint32_t kAsked = 0x828A1F75;  // whether it was asked for
    uint32_t result = ctx.r3.u32;
    if (Load8(kAsked) == 0)
        return result;
    GuestFrame frame(ctx, base, 80);
    uint32_t lock = frame.Address(0);
    for (uint32_t i = 0; i < 14; ++i)
    {
        uint32_t value = Load32(0x828C297C + i * 4);
        // Not from thread 3
        if (Load32(0x82949AF0) != 0 && objects::TlsSlot(ctx, 116) == 3)  // whether only the main thread may do this
            continue;
        // Lock it, so that no two threads write at the same time
        Call(ctx, base, sub_8219F3B0, lock);
        uint32_t states = objects::TlsSlot(ctx, 152), state = states + 0x2C174 + i * 4;
        Store8(states + 1, Load32(state) != value ? 1 : 0);
        Store32(state, value);
        result = Call(ctx, base, sub_8219F408, lock);
    }
    Store8(kAsked, 0);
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
    uint32_t result = Call(ctx, base, sub_821B9F00, 1u, point, out, found);
    if (cluster != 0)
        Store16(cluster, Load16(found + 60));
    if (!True(result) || out == 0)
        return result;
    // Which BSP was hit (108 bytes each), then its definition, and there the triangle's material
    uint32_t bsp = Load32(Load32(0x827CFF08) + 24) + Load32(found + 52) * 108, datum = Load32(bsp + 28);
    uint32_t definition = datum != kNone ? objects::RawTagAddress(datum) : 0;
    int32_t index = Short(Load32(definition + 56) + Load32(found + 56) * 44);
    Store32(out, Load32(Load32(definition + 44) + uint32_t(index) * 4));
    return result;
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
    if ((objects::ShiftBit(Call(ctx, base, sub_820A9548, vehicle)) & 148) != 0)
        return kNone;
    if (!True(Call(ctx, base, sub_820A1AD0, vehicle)))
        return kNone;
    // How many are near it, and how many does it take for this size?
    uint32_t inside = Call(ctx, base, sub_8251B4B8, Load32(actor + 1360), uint32_t(Short(actor + 32)), 0u);
    uint32_t least = Call(ctx, base, sub_8251B568, Load32(actor + 1360));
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
    uint32_t handle = Call(ctx, base, sub_820D04C8, objects::TlsSlot(ctx, 512), kNone);
    while (handle != kNone)
    {
        uint32_t clock = TlsElement(ctx, 512, handle, 6288) + 6284;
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
            Call(ctx, base, sub_8236CB40, handle);
            StoreFloat(clock, none);
            Call(ctx, base, sub_8236C5E0, handle);
        }
        handle = NextHandle(ctx, base, objects::TlsSlot(ctx, 512), handle);
    }
    return kNone;
})

// Decides whether controllers may shake now.
//   In:  r3 state {+4 the answer, +8 whether it is wanted}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8208DF10, rumble_update_enabled, {
    uint32_t state = ctx.r3.u32;
    Call(ctx, base, sub_8208DFF0, state);
    uint32_t on = Load32(state + 8);
    // Five things can forbid it: a setting, two switches, a request, loading, or the console's own menu
    if (Load8(0x8272C4E1) == 0)
        on = 0;
    if (Load8(0x829E7981) != 0 && Load8(0x829E7980) != 0)  // whether something waits to be saved
        on = 0;
    if (Load32(0x827C1AC0) != kNone)
        on = 0;
    if (True(Call(ctx, base, sub_82450BC0)))
        on = 0;
    if (Call(ctx, base, sub_8208DBD0, 0x83142940u, 4u, 0x100B6u) != 0)  // lists of what the menu shows
        on = 0;
    Store32(state + 4, on);
    return Call(ctx, base, sub_8208E108, state);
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
        uint32_t entry = (objects::TlsSlot(ctx, 116) * 64 + marker) * 4;
        Call(ctx, base, sub_821067C0, frame.Address(0), marker, Load32(0x827CF608 + entry), location + 24, handle & 0xFFFF, kNone);
        Store16(out, Load16(frame.Address(0)));
    }
    else if (handle != kNone && kind == 3)
        Store16(out, Load16(Call(ctx, base, sub_821066C8, frame.Address(2), marker, location + 24, (handle >> 16) & 0x1FFF, handle & 0xFFFF)));
    // Look there first: most of the time it is still in the same one
    Store16(out, Load16(Call(ctx, base, sub_820F4290, frame.Address(2), uint32_t(Load16(out)), location + 24)));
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
    uint32_t color = Call(ctx, base, sub_82116BF8, function, ctx.r4.u32, out);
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
    uint32_t player = ctx.r3.u32, input = ctx.r4.u32, element = TlsElement(ctx, 96, player, 880);
    GuestFrame frame(ctx, base, 32);
    uint32_t found = frame.Address(0);
    Store32(found, kNone);
    uint32_t result = Call(ctx, base, sub_820A08C0, player, found, 0u);
    // There is nothing to choose, or the button isn't pressed far enough
    if (!True(result) || Load32(found) == kNone || !(Real(input + 44) > Real(0x82022DBC)))  // 0.1
    {
        Store8(element + 764, 0);
        return result;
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
    return result;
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
    Call(ctx, base, sub_82515638, handle, uint32_t(int32_t(objects::LoadS8(actor + 1899))));
    int32_t step = objects::LoadS8(actor + 1899);
    // There is another point: look at it
    if (step < objects::LoadS8(actor + 1898) - 1)
    {
        Store8(actor + 1899, uint32_t(step) + 1);
        Call(ctx, base, sub_825157B0, handle);
        return 1;
    }
    // That was the last one
    if (Load8(actor + 1837) != 0)
        Call(ctx, base, sub_825182D8, handle, 1u);
    else
        Store16(actor + 1828, 4);
    Store32(actor + 1720, Load32(actor + 1720) & ~1u);
    return 0;
})

// Makes a biped look, aim and face in the direction its body points to.
//   In:  r3 biped
//   Out: r3 = 1, or 0 when there is no such direction
// (name unconfirmed)
H3_REPLACE_INT(820E6800, biped_reset_aiming, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    if (!True(Call(ctx, base, sub_820E68E8, object, data + 424)))
        return 0;
    // All of its directions at once
    for (uint32_t to : {400u, 412u, 448u, 460u})
        Copy(data + to, data + 424, 12);
    // Tell the network that this part of the object has changed
    Call(ctx, base, sub_820A8988, object, 0x10000u);
    Store16(data + 1096, Load16(data + 1096) | 1);
    return 1;
})

// Lets the damage of vehicles go on for a tick: burning, parts falling off, flags that end.
//   In:  f1 seconds
//   Out: r3 = NONE
// (name unconfirmed: what the records in TLS 380 are is a guess)
H3_REPLACE_INT(82126DB8, vehicle_effects_update, {
    const double seconds = ctx.f1.f64, least = Real(0x8202490C), tick = Real(objects::TlsSlot(ctx, 188) + 8);  // 0.0001
    // At least one tick
    double time = seconds > least ? seconds : least;
    if (!(time < tick))
        time = tick;
    // Go through all records
    uint32_t handle = Call(ctx, base, sub_820D04C8, objects::TlsSlot(ctx, 380), kNone);
    while (handle != kNone)
    {
        // Three steps for each. The time has to be given again each time, because a call can change
        // that register
        ctx.f1.f64 = time;
        Call(ctx, base, sub_8236AC90, handle);
        ctx.f1.f64 = time;
        Call(ctx, base, sub_8236B208, handle);
        ctx.f1.f64 = time;
        Call(ctx, base, sub_8236B100, handle);
        handle = NextHandle(ctx, base, objects::TlsSlot(ctx, 380), handle);
    }
    return kNone;
})

// Throws out answers from Xbox Live that are older than ten seconds.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82090738, online_cache_expire_entries, {
    constexpr uint32_t kCache = 0x830BC338;  // what was fetched from the network
    uint32_t result = ctx.r3.u32;
    // It isn't in use
    if (Load8(kCache + 50872) == 0)
        return result;
    // Start the next question, unless one is on its way
    if ((Load8(kCache + 8) & 0x20) == 0)
        result = Call(ctx, base, sub_82445480, kCache + 8);
    for (int32_t i = 0; i < int32_t(Load32(kCache + 50876)); ++i)
    {
        uint32_t entry = Load32(kCache + 50880) + uint32_t(i) * 5120;
        if (Load8(entry) == 0)
            continue;
        uint32_t time = Load32(entry + 4);
        // The time now, in thousandths of a second (one fixed time can be set for a whole frame)
        result = Load8(0x828C447C) != 0 ? Load32(0x828C4480) : Call(ctx, base, sub_82080608);
        if (int32_t(result - time) > 10000)
        {
            result = Call(ctx, base, sub_8258E5C0, entry, 0u, 5120u);
            Store8(kCache + 50873, 1);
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
    uint32_t request = ctx.r3.u32, out = ctx.r4.u32, tables = Load32(0x827E3640), datum = Load32(request + 12);
    uint32_t a = uint32_t(int32_t(objects::LoadS8(request + 164))), b = uint32_t(int32_t(objects::LoadS8(request + 165)));
    uint32_t c = uint32_t(Short(request + 166)), first = Load32(tables + 64), second = Load32(tables + 76), third = Load32(tables + 152);
    uint32_t index = uint32_t(Short(objects::RawTagAddress(datum) + 6)) + a;
    // From table to table: definition -> pitch range (12 bytes) -> permutation (16 bytes) -> piece (20 bytes)
    index = uint32_t(int32_t(Load32(first + index * 12 + 8) << 12) >> 12) + b;
    index = Load32(second + index * 16 + 8) + c;
    uint32_t state = Call(ctx, base, sub_820FAA18, datum, third + index * 20, 1u);
    // It is there or coming: hold on to it
    if ((state & 3) != 0)
        Call(ctx, base, sub_820FAB50, request);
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
    uint32_t result = Call(ctx, base, sub_8219D018, out, node + 16, out + 16);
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
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32, kind = Load32(objects::TlsSlot(ctx, 128) + 16);
    // In multiplayer the kind of game decides (the function answers "enemy")
    if (kind == 2)
        return True(Call(ctx, base, sub_82278020, a, b)) ? 0u : 1u;
    if (a == kNone || b == kNone)
        return 0;
    // Outside the campaign only a team with itself
    if (kind != 1)
        return a == b ? 1u : 0u;
    if (a > 15 || b > 15)
        return 0;
    // In the campaign there is a table with one bit for each pair of 16 teams
    uint32_t bit = a * 16 + b;
    return (Load32(objects::TlsSlot(ctx, 276) + ((bit >> 5) + 81) * 4) & (1u << (bit & 31))) != 0 ? 1u : 0u;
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
    uint32_t center = frame.Address(0), result = Call(ctx, base, sub_8209FDE0, physics, index, center);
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
    uint32_t components = Load32(0x828C425C);  // the physics bodies, 144 bytes each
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
        if (!True(Call(ctx, base, sub_820F1820, object)))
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
    uint32_t update = ctx.r3.u32, metadata = ctx.r4.u32, global = 0x82808574;
    uint32_t world = Load32(global), kind = Load32(world + 8);
    // What the world does depends on its kind: some of them record or send the update...
    if (kind != 4 && kind != 6 && kind != 8)
    {
        uint32_t first = world;
        if (kind == 3 || kind == 5)
        {
            Call(ctx, base, sub_823BDA30, world, update, metadata);
            world = Load32(global);
        }
        kind = Load32(first + 8);
        // ... and others take it from a film
        if (kind == 7 || kind == 8)
        {
            Call(ctx, base, sub_823BDE18, first, Load32(update + 8), update + 16);
            Call(ctx, base, sub_823BDF98, first, Load32(update + 1872), update + 1940);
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
    uint32_t query = ctx.r3.u32, element = TlsElement(ctx, 136, ctx.r4.u32, 156), datum = Load32(query + 4);
    // Only the same effect counts
    if (datum != Load32(element + 8) || Load32(element + 48) != Load32(query + 8))
        return 0;
    uint32_t definition = objects::RawTagAddress(datum);
    GuestFrame frame(ctx, base, 80);
    // Where is the old one?
    uint32_t place = Call(ctx, base, sub_82235F80, element, frame.Address(0));
    if (place == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t point = Load32(query + 40);
    double near = Real(definition + 12), far = Real(definition + 8);
    double x = Single(Real(point) - Real(place + 40)), y = Single(Real(point + 4) - Real(place + 44)), z = Single(Real(point + 8) - Real(place + 48));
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
            cursor = Call(ctx, base, sub_82147618, device);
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
    Call(ctx, base, sub_8214C5C8, device, low(start), high(start), low(end), high(end));
    uint32_t result = Call(ctx, base, sub_82195710, device, (Load32(device + 10916) >> 12) & 3);
    // Turn all bits on: everything has to be sent to the GPU again
    for (uint32_t i = 0; i < 40; i += 4)
        Store32(device + i, kNone);
    return result;
})
