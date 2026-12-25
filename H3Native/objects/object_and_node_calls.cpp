// More small functions from many places: ways of actors, colours, bones, lists for drawing, constants for the GPU, contacts,
// the black bars of cutscenes, effects of particles, orders for actors.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_8209C9F8);  // teams_are_enemies
PPC_EXTERN_FUNC(sub_8209CE30);  // physics_body_part_get_velocity
PPC_EXTERN_FUNC(sub_8209F668);  // object_get_collision_model_info
PPC_EXTERN_FUNC(sub_8209F8F0);  // mapped_bytes_set
PPC_EXTERN_FUNC(sub_8209F9D0);  // model_section_iterator_next
PPC_EXTERN_FUNC(sub_8209FDE0);
PPC_EXTERN_FUNC(sub_820A0538);  // unit_state_animation_is
PPC_EXTERN_FUNC(sub_820A1CB8);  // vehicle_passenger_iterator_new
PPC_EXTERN_FUNC(sub_820A1D78);  // object_passenger_iterator_next
PPC_EXTERN_FUNC(sub_820ADB80);  // actor_has_free_unit
PPC_EXTERN_FUNC(sub_820B0178);  // objective_task_reference_valid
PPC_EXTERN_FUNC(sub_820B6668);  // actor_get_vehicle_properties
PPC_EXTERN_FUNC(sub_820C5078);  // firing_position_get
PPC_EXTERN_FUNC(sub_820C51D0);
PPC_EXTERN_FUNC(sub_820EB010);  // physics_body_part_get_angular_velocity
PPC_EXTERN_FUNC(sub_820F3050);  // matrix3x3_transform_vector
PPC_EXTERN_FUNC(sub_821099A8);  // bit_set_highest
PPC_EXTERN_FUNC(sub_82119EA0);  // player_get_representation
PPC_EXTERN_FUNC(sub_8211A000);
PPC_EXTERN_FUNC(sub_8211A5F8);
PPC_EXTERN_FUNC(sub_82122710);  // point_ground_height
PPC_EXTERN_FUNC(sub_8214D8E0);
PPC_EXTERN_FUNC(sub_82165998);
PPC_EXTERN_FUNC(sub_82170F30);  // device_set_viewport_planes
PPC_EXTERN_FUNC(sub_82171020);
PPC_EXTERN_FUNC(sub_821711D0);
PPC_EXTERN_FUNC(sub_82233C90);  // vector_pair_set_with_axes
PPC_EXTERN_FUNC(sub_82235728);
PPC_EXTERN_FUNC(sub_822401D8);  // cutscene_black_bars_get
PPC_EXTERN_FUNC(sub_8228E078);  // weapon_animation_state_initialize
PPC_EXTERN_FUNC(sub_8228E1A8);
PPC_EXTERN_FUNC(sub_8228E838);  // object_animation_find_entry
PPC_EXTERN_FUNC(sub_8228F050);  // animation_channel_update_with_overlay
PPC_EXTERN_FUNC(sub_82298540);  // rgb_to_hsv
PPC_EXTERN_FUNC(sub_82298678);
PPC_EXTERN_FUNC(sub_822B42B0);  // effect_inputs_refresh
PPC_EXTERN_FUNC(sub_822B4450);  // effect_inputs_source_set
PPC_EXTERN_FUNC(sub_822FBF28);  // animation_channel_blend_orientations
PPC_EXTERN_FUNC(sub_822FE450);  // animation_channel_mark_bones
PPC_EXTERN_FUNC(sub_8231E108);
PPC_EXTERN_FUNC(sub_8232FBB8);  // object_find_havok_component_region
PPC_EXTERN_FUNC(sub_82334D00);
PPC_EXTERN_FUNC(sub_823496A8);
PPC_EXTERN_FUNC(sub_823497F8);  // animation_state_pair_clear_stopped
PPC_EXTERN_FUNC(sub_823CAC90);  // bit_vector16_first_set_4524
PPC_EXTERN_FUNC(sub_823CACE0);  // bit_vector16_next_set_4524
PPC_EXTERN_FUNC(sub_824470D0);
PPC_EXTERN_FUNC(sub_8245D798);  // object_tree_get_extents
PPC_EXTERN_FUNC(sub_82460F78);  // render_geometry_set_stream
PPC_EXTERN_FUNC(sub_82461CA8);
PPC_EXTERN_FUNC(sub_825006F0);  // actor_set_active
PPC_EXTERN_FUNC(sub_825025C8);  // ai_erase_inactive
PPC_EXTERN_FUNC(sub_825109F8);
PPC_EXTERN_FUNC(sub_82559548);
PPC_EXTERN_FUNC(sub_82559620);  // ai_behavior_table_get_range
PPC_EXTERN_FUNC(sub_82561CD0);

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

    void Copy12(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The network session the manager (0x82F11308) has established, or 0.
    uint32_t EstablishedSession()
    {
        if (Load8(0x82F11308) == 0)  // the network games: whether there are any, +88 the first
            return 0;
        uint32_t session = Load32(0x82F11308 + 88), state = Load32(session + 0x679F8);
        return state >= 4 && state < 10 ? session : 0;
    }

    // A shader function's constant: the three words at +offset of the state's values with its register, to
    // sub_8214D8E0.
    uint32_t SendConstant(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction send, uint32_t buffer, uint32_t state, uint32_t offset, uint32_t entry)
    {
        // Copy the numbers into a record of the form the device wants, with the number of the register they go to
        uint32_t values = Load32(state + 4) + offset, index = Load32(entry), count = Load32(entry + 4);
        Store32(buffer + 4, Load32(values + 4));
        Store8(buffer + 6, index);
        Store32(buffer, Load32(values));
        Store32(buffer + 8, Load32(values + 8));
        return Call(ctx, base, send, state, buffer, count);
    }
}

// Prepares a record about a place an actor could go to: how good it is will be worked out later.
//   In:  r3 actor; r4 the place; r5 the record (104 bytes); r6 where it is now, or 0
//   Out: r3 = 1, or 0 when there is no such place
// (name unconfirmed)
H3_REPLACE_INT(825621A0, actor_path_place_initialize, {
    uint32_t actor = ctx.r3.u32, handle = ctx.r4.u32, out = ctx.r5.u32, from = ctx.r6.u32;
    uint32_t point = Call(ctx, base, sub_820C5078, handle);
    // There is no such place
    if (point == 0)
        return 0;
    constexpr uint32_t kOrigin = 0x8203AA90;  // (0, 0, 0)
    double furthest = Real(0x82021694), none = Real(0x8202251C);  // 0.0
    GuestFrame frame(ctx, base, 48);
    // Distances begin as very large, so that everything found is nearer; the rest is 0. What is asked: which object,
    // and which point
    Store32(out + 4, handle);
    Store32(out, point);
    Store16(out + 8, 0);
    // Nothing was found yet: the distances are as large as possible, and the places at 0
    StoreFloat(out + 24, furthest);
    Copy12(out + 28, kOrigin);
    StoreFloat(out + 40, furthest);
    StoreFloat(out + 44, furthest);
    Copy12(out + 64, kOrigin);
    StoreFloat(out + 48, none);
    Copy12(out + 52, kOrigin);
    // Nothing has been found yet: all these stay 0
    for (uint32_t i = 80; i < 96; i += 4)
        StoreFloat(out + i, none);
    Store8(out + 76, 1);
    for (uint32_t i : {77u, 78u, 79u, 96u, 97u, 98u, 99u, 100u, 101u})
        Store8(out + i, 0);
    Store16(out + 102, 0);
    // Where is it now? It can belong to something that moves
    Call(ctx, base, sub_820C51D0, point, out + 12);
    if (from != 0)
        Call(ctx, base, sub_82561CD0, actor, out, from);
    return 1;
})

// Mixes two colours.
//   In:  r3 where to put it; r4 flags: 1 go around the colour circle, 2 the long way round; r5 and r6 the two; f1 how
//        much of the second, 0 to 1
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82298858, color_interpolate, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t out = ctx.r3.u32, flags = ctx.r4.u32, from = ctx.r5.u32, to = ctx.r6.u32;
    double share = ctx.f1.f64, one = Real(0x820221FC), rest = Single(one - share);  // 1.0
    // Simply mix red, green and blue
    if ((flags & 1) == 0)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(out + i, Single(Real(from + i) * rest + Single(Real(to + i) * share)));
        return out;
    }
    GuestFrame frame(ctx, base, 64);
    // Otherwise work with hue, saturation and value: so red to blue goes through purple, not through grey
    uint32_t mixed = frame.Address(0), first = frame.Address(16), second = frame.Address(32);
    Call(ctx, base, sub_82298540, from, first);
    Call(ctx, base, sub_82298540, to, second);
    double a = Real(first), b = Real(second);
    // More than half of the circle apart?
    uint32_t far = std::fabs(Single(a - b)) > Real(0x82022DC0) ? 1 : 0;
    // Go the other way round: add a full circle to the smaller one
    if (far != ((flags >> 1) & 1))
    {
        if (a < b)
            a = Single(a + one);
        else
            b = Single(b + one);
    }
    double hue = Single(a * rest + Single(b * share));
    StoreFloat(mixed, hue);
    // Back to 0 to 1
    if (hue > one)
        StoreFloat(mixed, Single(hue - one));
    double y = Single(Real(second + 4) * share), z = Single(Real(second + 8) * share);
    StoreFloat(mixed + 4, Single(Real(first + 4) * rest + y));
    StoreFloat(mixed + 8, Single(Real(first + 8) * rest + z));
    Call(ctx, base, sub_82298678, mixed, out);
    return out;
})

// Works out an object's pose: where each bone is.
//   In:  r3 object; r5 the skeleton; r6 animation state; r7 which bones, one bit each, or 0; r8 how many; r9 where to
//        put the pose; r10 1 to mix with the last pose
//   Out: r3 is what the last function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(8231E398, object_animate_nodes, {
    uint32_t object = ctx.r3.u32, nodes = ctx.r5.u32, state = ctx.r6.u32, mask = ctx.r7.u32, count = ctx.r8.u32, out = ctx.r9.u32, blend = ctx.r10.u32;
    uint32_t result = object;
    GuestFrame frame(ctx, base, 64);
    // Behind the last wanted bone nothing has to be done
    if (mask != 0)
    {
        int32_t last = int32_t(result = Call(ctx, base, sub_821099A8, mask, count));
        if (last >= 0 && last + 1 < int32_t(count))
            count = uint32_t(last + 1);
    }
    if (count == 0)
        return result;
    // The animation itself, then what comes on top of it (aiming, ...)
    Call(ctx, base, sub_8228F050, state, nodes, state, mask, count, out, 0u, object);
    Call(ctx, base, sub_8231E108, object, nodes, state, mask, count, out);
    result = Call(ctx, base, sub_823496A8, object, mask, count, out);
    // Not mixed, or that is over
    if (!True(blend) || Real(state + 108) == Real(0x8202251C) || (Load16(state + 114) & 2) != 0)  // 0.0
        return result;
    uint32_t data = Data(ctx, object);
    return Call(ctx, base, sub_822FBF28, state + 104, uint32_t(int32_t(int16_t(count))), mask, data + uint32_t(Short(data + 308)), out);
})

// Moves the effects that are attached to an object to where it is now.
//   In:  r3 object
//   Out: r3 is what the last function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(8231FA68, object_move_attached_effects, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), definition = objects::RawTagAddress(Load32(data)), result = object;
    uint32_t attachments = data + uint32_t(Short(data + 324));
    GuestFrame frame(ctx, base, 144);
    uint32_t location = frame.Address(0), state = frame.Address(16);
    for (int32_t i = 0; i < int32_t(Load32(definition + 188)); ++i)
    {
        uint32_t attachment = attachments + uint32_t(i) * 8, handle = Load32(attachment + 4);
        // Kind 2 is an effect
        if (Load8(attachment) != 2 || handle == kNone)
            continue;
        // Does the effect still exist? The upper half of a handle has to be the element's number, or it is an old
        // handle
        uint32_t array = objects::TlsSlot(ctx, 136), index = handle & 0xFFFF;
        if (int32_t(index) >= int32_t(Load32(array + 56)))
            continue;
        uint32_t system = Load32(array + 68) + Load32(array + 36) * index;
        int32_t salt = Short(system);
        if (salt == 0 || salt != int32_t(handle) >> 16)
            continue;
        // Flag 0x100000: it has been moved
        Store32(system + 4, Load32(system + 4) | 0x100000);
        uint32_t owner = Load32(system + 48);
        Call(ctx, base, sub_8209A080, owner, location);
        Call(ctx, base, sub_82233C90, location, state);
        result = Call(ctx, base, sub_82235728, handle, owner, Load8(system + 66) != 0 ? 1u : 0u, state, 2u, kNone, 0u);
    }
    return result;
})

// Adds the objects and antennas to a view that have come into the frame's lists since the last time.
//   In:  r3 view
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8244D0B8, render_objects_add_new, {
    constexpr uint32_t kViews = 0x827E88B8, kView = 0x82745D38, kLists = 0x82761558;
    uint32_t state = Load32(ctx.r3.u32 + 10688), result = ctx.r3.u32;
    // How far was this view?
    int32_t index = int32_t(Load16(kViews + 2 + Load32(kView) * 18)) - 1;
    while (index < int32_t(Load16(kLists + 12294)) - 1)
    {
        ++index;
        result = Call(ctx, base, sub_82165998, state, Load32(kLists + 12296 + uint32_t(index) * 88 + 76));
    }
    // The same for the second list
    uint32_t total = Load16(kLists + 0x1F1D6), first = Load16(kViews + 10 + Load32(kView) * 18);
    for (uint32_t i = first; i < total; ++i)
    {
        uint32_t antenna = Load32(kLists + 0x20000 - 3624 + i * 4);
        if (antenna != kNone)
            result = Call(ctx, base, sub_82334D00, antenna, Load32(Load32(0x82A18D10) + 0x2FC44));
    }
    return result;
})

// Prepares the GPU for drawing a part of a mesh: which form its points have, and which shader to use.
//   In:  r3 what to draw {+4 mesh, +14 part, +16 which way of drawing}; r4 1 when this is set already unless it has
//        changed
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82469D60, mesh_part_set_shader, {
    uint32_t item = ctx.r3.u32, keep = ctx.r4.u32, mesh = Load32(item + 4);
    uint32_t definition = objects::RawTagAddress(Load32(mesh + 4)), part = Load32(definition + 108) + Load16(item + 14) * 76;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, sub_82170F30, Load32(definition + 120), keep);
    // Where is the list of its shaders?
    uint32_t offset = Load32(Load32(item + 4) + 8), data = 0, variant = 1, index = Load16(item + 16);
    if (offset != kNone && (offset & 0x80000000) == 0)
        data = 0x8283C2DC + (offset & 0x0FFFFFFF);
    int32_t entry;
    // Kind 2 has two numbers for each: shader and variant
    if (Load8(part + 46) == 2)
    {
        entry = Short(data + index * 4 + 4);
        variant = Load16(data + index * 4 + 6);
    }
    else
        entry = Short(data + (index + 1) * 4);
    uint32_t shader = data + uint32_t(entry * 48) + 68;
    // Changing the shader takes time: only do it when it is another one
    if (!True(keep) || Load32(0x8281DC00) != shader || Load32(0x8281DACC) != variant)
        Call(ctx, base, sub_82171020, shader, variant);
    uint32_t constants = Load32(Load32(item + 4) + 72), views = Load32(0x828A1ECC);  // which parts of the level are loaded: a bit for each
    // By the first BSP that is loaded (ctz counts the zeros below the first bit that is set)
    return Call(ctx, base, sub_821711D0, views != 0 ? uint32_t(__builtin_ctz(views)) : kNone, constants);
})

// Sends the numbers that draw a beam to the GPU.
//   In:  r3 {+4 beam}; r4 the shader's state
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82465B08, beam_set_constants, {
    uint32_t state = ctx.r4.u32, beam = TlsElement(ctx, 536, Load32(ctx.r3.u32 + 4), 52);
    // From the beam to its place, to its system, and there to the definition (520 bytes for each part)
    uint32_t system = TlsElement(ctx, 404, Load32(TlsElement(ctx, 504, Load32(beam + 16), 48) + 8), 44);
    uint32_t definition = Load32(objects::RawTagAddress(Load32(system + 16)) + 4) + Load32(beam + 12) * 520;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, sub_82460F78, state, 3u, Load32(definition + 496), Load32(definition + 500));
    SendConstant(ctx, base, sub_8214D8E0, frame.Address(0), state, 48, definition + 508);
    return SendConstant(ctx, base, sub_8214D8E0, frame.Address(0), state, 60, definition + 484);
})

// Sends the numbers that draw the particles of an emitter to the GPU.
//   In:  r3 {+4 emitter}; r4 the shader's state
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82462B20, particle_emitter_set_constants, {
    uint32_t state = ctx.r4.u32, emitter = TlsElement(ctx, 528, Load32(ctx.r3.u32 + 4), 76);
    // From the emitter to its place, to its system, and there to the definition (620 bytes for each part)
    uint32_t system = TlsElement(ctx, 392, Load32(TlsElement(ctx, 496, Load32(emitter + 20), 96) + 8), 48);
    uint32_t definition = Load32(objects::RawTagAddress(Load32(system + 16)) + 4) + Load32(emitter + 16) * 620;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, sub_82460F78, state, 2u, Load32(definition + 596), Load32(definition + 600));
    SendConstant(ctx, base, sub_8214D8E0, frame.Address(0), state, 36, definition + 608);
    return SendConstant(ctx, base, sub_8214D8E0, frame.Address(0), state, 48, definition + 584);
})

// Whether an actor takes cover with its vehicle, because that is badly damaged. Not with a player who isn't its friend in it.
//   In:  r3 actor {+904 vehicle}; r4 the state of the cover behavior {+12 and +13 how, +16 which impulse it comes from}
//   Out: r3 = 66 (self_preservation, which leads to cover), or NONE
// (name from the game's own list of behaviors: "damage_vehicle_cover")
H3_REPLACE_INT(8253C640, impulse_damage_vehicle_cover, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, out = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 80);
    uint32_t iterator = frame.Address(0);
    Call(ctx, base, sub_820A1CB8, iterator, Load32(actor + 904));
    // Everybody in it
    while (True(Call(ctx, base, sub_820A1D78, iterator)))
    {
        uint32_t rider = Data(ctx, Load32(iterator + 16));
        if (Load32(rider + 380) != kNone && !True(Call(ctx, base, sub_8209C9F8, uint32_t(Short(actor + 32)), Load32(rider + 376))))
            return kNone;
    }
    uint32_t vehicle = Data(ctx, Load32(actor + 904));
    // How this character uses such a vehicle
    uint32_t style = Call(ctx, base, sub_820B6668, handle, Load32(vehicle));
    if ((Load8(actor + 835) & 1) != 0 || style == 0)
        return kNone;
    // From how much damage on? 0 is never
    double least = Real(style + 172);
    if (!(least > Real(0x8202251C)) || !(Real(vehicle + 268) > least))  // 0.0
        return kNone;
    // Yes. Note why: because of this impulse, number 112
    Store8(out + 12, 4);
    Store8(out + 13, 8);
    Store16(out + 16, behaviors::kDamageVehicleCover);
    return behaviors::kSelfPreservation;
})

// Notes where a body of the physics is and which parts of the object's model belong to it, for an object that moves
// others (a lift, a ship).
//   In:  r3 object; r4 which entry (304 bytes each, in TLS 264)
//   Out: r3 is what the last function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(8232EE88, object_collect_contacts, {
    uint32_t object = ctx.r3.u32, state = objects::TlsSlot(ctx, 264) + ctx.r4.u32 * 304, handle = Load32(Data(ctx, object) + 160);
    Store32(state + 268, 0);
    // It has no body
    if (handle == kNone)
        return object;
    GuestFrame frame(ctx, base, 80);
    uint32_t body = frame.Address(0), shape = frame.Address(4), iterator = frame.Address(16);
    uint32_t physics = Load32(Load32(0x828C425C) + 68) + (handle & 0xFFFF) * 144;  // the physics bodies, 144 bytes each
    uint32_t result = Call(ctx, base, sub_8232FBB8, object, shape, body);
    if (!True(result))
        return result;
    uint32_t index = Load32(body);
    // Where it is, how it moves, and how it turns
    Call(ctx, base, sub_8209CE30, physics, index, state);
    Call(ctx, base, sub_820EB010, physics, index, state + 12);
    Call(ctx, base, sub_8209FDE0, physics, index, state + 24);
    Store8(state + 266, 1);
    result = Call(ctx, base, sub_8209F668, iterator, object);
    if (!True(result))
        return result;
    Call(ctx, base, sub_8209F8F0, iterator, Load32(iterator + 4), Load32(iterator + 8), Load32(iterator + 12));
    // Go through the parts of its model; those of this body count, 8 at most
    while (True(result = Call(ctx, base, sub_8209F9D0, iterator)))
    {
        uint32_t contact = Load32(iterator + 20);
        int32_t count = int32_t(Load32(state + 268));
        if ((contact & 0xFF) != Load32(shape) || count >= 8)
            continue;
        Store32(state + 268, uint32_t(count + 1));
        Store32(state + uint32_t(count + 68) * 4, contact);
    }
    return result;
})

// Works out how wide and how long a beam of light would have to be so that an object and all that belongs to it fit
// in: for shadows.
//   In:  r3 object, or NONE; r4 where the light is; r5 its direction; r6 and r7 how wide and how long, which are made
//        larger when needed; r8 1 with all that is attached to it; r9 1 with all beside it
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8245D798, object_tree_get_extents, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t object = ctx.r3.u32, point = ctx.r4.u32, direction = ctx.r5.u32, radius = ctx.r6.u32, length = ctx.r7.u32, below = ctx.r8.u32, beside = ctx.r9.u32;
    uint32_t result = object;
    GuestFrame frame(ctx, base, 80);
    while (object != kNone)
    {
        uint32_t data = Data(ctx, object);
        double dx = Real(direction), dy = Real(direction + 4), dz = Real(direction + 8), known = Real(radius), size = Real(data + 44);
        // From the light to the object's middle
        double z = Single(Real(data + 40) - Real(point + 8)), x = Single(Real(data + 32) - Real(point)), y = Single(Real(data + 36) - Real(point + 4));
        // How far is that in the light's direction, and how far to the side?
        double along = Single(dy * y + Single(dx * x + Single(dz * z)));
        double ax = Single(dx * along), az = Single(dz * along), ay = Single(dy * along);
        double ox = Single(x - ax), oz = Single(z - az), oy = Single(y - ay);
        // By Pythagoras
        double far = Single(std::sqrt(Single(ax * ax + Single(az * az + Single(ay * ay)))));
        double wide = Single(std::sqrt(Single(oy * oy + Single(oz * oz + Single(ox * ox)))));
        // Add the size of the ball around the object
        wide = Single(size + wide);
        if (wide > known)
            StoreFloat(radius, wide);
        far = Single(Real(data + 44) + far);
        if (far > Real(length))
            StoreFloat(length, far);
        result = object;
        // The function calls itself for the next one beside it, and goes on with those attached to it
        if (True(beside))
        {
            result = Load32(data + 8);
            if (result != kNone)
                result = Call(ctx, base, sub_8245D798, result, point, direction, radius, length, below, beside);
        }
        // Only this one was wanted, without what is attached to it
        if (!True(below))
            return result;
        result = object = Load32(data + 12);
        beside = 1;
    }
    return result;
})

// Finds an animation of the arms of whoever sits in a vehicle or at a turret.
//   In:  r3 vehicle; r4 the animation's name
//   Out: r3 = the animation, or 0
// (name unconfirmed)
H3_REPLACE_INT(82473780, unit_find_first_person_animation, {
    uint32_t unit = ctx.r3.u32, name = ctx.r4.u32;
    if (unit == kNone)
        return 0;
    uint32_t data = Data(ctx, unit), definition = objects::RawTagAddress(Load32(data)), rider = Load32(data + 364);
    if (rider == kNone)
        return 0;
    // Only a player has arms of their own to see
    uint32_t player = Load32(Data(ctx, rider) + 380);
    if (player == kNone)
        return 0;
    GuestFrame frame(ctx, base, 240);
    // The vehicle has a pair of arms for each kind of body
    uint32_t state = frame.Address(0), model = Call(ctx, base, sub_8211A000, definition, Call(ctx, base, sub_82119EA0, player)), found = 0;
    if (model == 0 || Load32(model + 28) == kNone)
        return 0;
    Call(ctx, base, sub_8228E078, state);
    if (True(Call(ctx, base, sub_8228E1A8, state, Load32(model + 28), kNone, 1u)))
    {
        // 226 is "any", 486 "a weapon in each hand" (255 is an empty hand)
        uint32_t mode = 226;
        // +364 is who rides in it
        rider = Load32(data + 364);
        if (rider != kNone)
        {
            uint32_t held = Data(ctx, rider);
            if (Load8(held + 602) != 255 && Load8(held + 603) != 255)
                mode = 486;
        }
        found = Call(ctx, base, sub_8228E838, state, mode, names::kCurrent, name);
    }
    Call(ctx, base, sub_823497F8, state);
    return found;
})

// Works out how a flat thing stands in the menu's room: its place, how it is turned, and how large it is.
//   In:  r3 {+12 width, +16 height, +20 position, +32 three angles}; r4 where to put the matrix
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8249EC38, chud_widget_get_matrix, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t widget = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t rotation = frame.Address(0);
    ctx.f3.f64 = Real(widget + 40);
    ctx.f2.f64 = Real(widget + 36);
    ctx.f1.f64 = Real(widget + 32);
    Call(ctx, base, sub_8211A5F8, rotation);
    ppc::FlushModeOff flushModeStaysOff(ctx);  // vector code turns it on
    constexpr uint32_t kIdentity = 0x8203AAC8;  // a matrix that changes nothing: size 1, not turned, not moved
    // Begin with a matrix that doesn't turn anything
    Copy12(out + 4, kIdentity + 4);
    Copy12(out + 16, kIdentity + 16);
    Copy12(out + 28, kIdentity + 28);
    StoreFloat(out, Real(0x820221FC));  // 1.0
    Copy12(out + 40, widget + 20);
    uint32_t result = 0;
    // Its first two axes get as long as the sides
    for (uint32_t side = 0; side < 2; ++side)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(out + 4 + side * 12 + i, Single(Real(out + 4 + side * 12 + i) * Real(widget + 12 + side * 4)));
    }
    // Then turn all three
    for (uint32_t axis = out + 4; axis != out + 40; axis += 12)
        result = Call(ctx, base, sub_820F3050, rotation, axis, axis);
    return result;
})

// Goes on with something that several actors do together (throwing grenades at the same time, say): has it begun, or
// failed?
//   In:  r3 which one {+0 ten places for actors, +126 how many take part, +128 state: 1 begun, 3 failed, +132 kind,
//        +140 ticks to wait}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82558338, ai_command_update_state, {
    uint32_t handle = ctx.r3.u32, command = TlsElement(ctx, 180, handle, 204);
    GuestFrame frame(ctx, base, 32);
    uint32_t least = frame.Address(0), most = frame.Address(2);
    // How many have to take part, at least and at most?
    uint32_t result = Call(ctx, base, sub_82559620, uint32_t(Load16(command + 124)), least, most);
    // It is decided already
    if (Load8(command + 128) != 0)
        return result;
    int32_t left = int16_t(Load16(command + 140) - 1), wanted = Short(least);
    Store16(command + 140, uint32_t(left));
    uint32_t kind = Load32(command + 132);
    if (left > 0)
    {
        // Kind 1: wait until all who were asked have answered
        if (kind == 1)
        {
            for (uint32_t i = 0; i < 10; ++i)
            {
                if (Load32(command + i * 12 + 4) != kNone && Load16(command + i * 12 + 8) == 0)
                    return result;
            }
        }
        // Kind 2: wait until there are enough
        else if (kind != 2 || Short(command + 126) < wanted)
            return result;
    }
    // Too few have come: it fails
    if (Short(command + 126) < wanted)
    {
        Store8(command + 128, 3);
        return result;
    }
    if (kind == 1 && Short(command + 126) >= Short(most))
        result = Call(ctx, base, sub_82559548, handle, uint32_t(Load16(least)), uint32_t(Load16(most)));
    Store8(command + 128, 1);
    return result;
})

// Keeps the camera out of the water's surface: it is either clearly above it or clearly below.
//   In:  r3 what it looks at; r4 direction, or 0; r5 where it is; f1 how far away it is
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82204F30, camera_keep_out_of_water_surface, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t from = ctx.r3.u32, direction = ctx.r4.u32, point = ctx.r5.u32;
    double back = ppc::Neg(ctx.f1.f64);
    GuestFrame frame(ctx, base, 64);
    uint32_t position = frame.Address(0);
    // Go back from the point
    if (direction != 0)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(position + i, Single(Real(direction + i) * back + Real(from + i)));
    }
    else
        Copy12(position, point);
    // How far away from the water it has to stay
    double margin = Real(0x82042914), height = Single(Real(position + 8) - margin);  // 0.03
    StoreFloat(position + 8, height);
    uint32_t result = Call(ctx, base, sub_82122710, position);
    // There is no water
    if (ctx.f1.f64 == Real(0x82022024))
        return result;
    double surface = Single(ctx.f1.f64 + height), over = Single(surface + margin), under = Single(surface - margin), move = Real(0x8202251C);
    // Just above: up a little. Just below: down a little
    if (height > surface)
        move = Single(over - height);
    else if (height > under)
        move = Single(under - height);
    height = Single(move + height);
    StoreFloat(position + 8, height);
    if (direction == 0)
    {
        Copy12(point, position);
        return result;
    }
    // It still has to look at the same point: work out the direction anew
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(from + i) - Real(position + i)));
    return Call(ctx, base, sub_8209B308, direction);
})

// Gives the picture between the black bars of a cutscene, and the two bars.
//   In:  r3, r4 and r5 where to put the picture, the upper bar and the lower bar (top, left, bottom, right)
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822402A0, screen_get_letterbox, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t middle = ctx.r3.u32, top = ctx.r4.u32, bottom = ctx.r5.u32;
    // The usual size, or that of a wide screen
    int32_t width = 640, height = 480;
    GuestFrame frame(ctx, base, 64);
    if (Load32(Call(ctx, base, sub_824470D0) + 12) != 0)
    {
        width = int16_t(Load32(0x8273A248));  // 1152 and 640, to divide by
        height = int16_t(Load32(0x8273A24C));
    }
    uint32_t result = Call(ctx, base, sub_822401D8);
    // How high is a bar? f1 is which part of the height
    double half = Real(0x82022DC0), high = Single(double(height)), bar = Single(high * ctx.f1.f64);  // 0.5
    // Adding a half and cutting off rounds to the nearest
    auto round = [&](double value) { return uint32_t(ppc::Fctiwz(Single(value + half))); };
    uint32_t right = round(Single(double(width))), first = round(bar), second = round(Single(high - bar)), last = round(high);
    const uint32_t edges[][3] = {{middle, first, second}, {top, 0, first}, {bottom, second, last}};
    for (const auto& edge : edges)
    {
        // A rectangle: top, left, bottom, right
        Store16(edge[0], edge[1]);
        Store16(edge[0] + 2, 0);
        Store16(edge[0] + 4, edge[2]);
        Store16(edge[0] + 6, right);
    }
    return result;
})

// Works out how the particles of an emitter look now.
//   In:  r3 emitter {+8 its particles, +20 place}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822B5D08, particle_emitter_update_profiles, {
    uint32_t emitter = ctx.r3.u32, location = TlsElement(ctx, 496, Load32(emitter + 20), 96);
    GuestFrame frame(ctx, base, 112);
    // Their numbers can depend on others (age, distance...). A record on the stack keeps those that are known
    uint32_t state = frame.Address(0);
    StoreFloat(state + 76, Real(0x8202251C));  // 0.0
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(state + i, 0);
    Store32(state + 80, 0x8000);
    Store32(state + 84, Load32(0x828C43B4));
    Call(ctx, base, sub_822B4450, state, TlsElement(ctx, 392, Load32(location + 8), 48));
    // Work out only what has changed
    if (location != Load32(state + 4))
    {
        Store32(state + 4, location);
        Store32(state + 80, Load32(state + 80) & ~0x800u);
        Call(ctx, base, sub_822B42B0, state, 2048u);
    }
    if (emitter != Load32(state + 8))
    {
        Store32(state + 8, emitter);
        Store32(state + 80, Load32(state + 80) & ~0x600u);
        Call(ctx, base, sub_822B42B0, state, 1536u);
    }
    // << 4 multiplies by 16, the size of an entry
    uint32_t profile = Load32(objects::TlsSlot(ctx, 516) + 68) + ((Load32(emitter + 8) << 4) & 0x000FFFF0);
    return Call(ctx, base, sub_82461CA8, profile, state);
})

// Gives which player of the session leads it now (in matchmaking the party has a leader).
//   In:  nothing
//   Out: r3 = the player's index, or NONE
// (name unconfirmed)
H3_REPLACE_INT(823B2FC8, network_session_get_leader, {
    uint32_t session = EstablishedSession();
    if (session == 0)
        return kNone;
    uint32_t state = session + 0x65784, peers = session + 32;
    // Nobody has said who it is
    if ((Load32(state + 40) & 1) == 0 || Load8(state + 64) == 0 || Load32(state + 48) != 1)
        return kNone;
    uint32_t player = Call(ctx, base, sub_823CAC90, peers);
    while (player != kNone)
    {
        // Look for the player with this number (64 bits, in two halves)
        uint32_t id = peers + player * 312 + 4532;
        if (Load32(id) == Load32(state + 56) && Load32(id + 4) == Load32(state + 60))
            break;
        player = Call(ctx, base, sub_823CACE0, peers, player);
    }
    return player;
})

// Works out whether an actor goes on: one without a body, or whose body can't do anything, is switched off after a
// moment.
//   In:  r3 actor {+6 the result, +7 whether it is a sleeping one, +44 how long already, +104 a number that goes
//        down}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(825035B8, actor_update_activity, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), active = 1;
    GuestFrame frame(ctx, base, 64);
    // Asleep, and not a swarm
    if (Load8(actor + 7) != 0 && Load32(actor + 24) == kNone)
    {
        Call(ctx, base, sub_825025C8, handle, 0u);
        active = 0;
    }
    else
        Store8(actor + 1830, 0);
    // It gets smaller with each tick
    double alert = Real(actor + 104);
    if (alert > Real(0x8202251C))  // 0.0
        StoreFloat(actor + 104, Single(alert * Real(0x82028BEC)));
    if (!True(Call(ctx, base, sub_820ADB80, handle)))
    {
        double half = Real(0x82022DC0), rate = Single(double(Short(objects::TlsSlot(ctx, 188) + 4)));
        // Not for half a second yet: wait
        int32_t ticks = int16_t(Load16(actor + 44) + 1);
        Store16(actor + 44, uint32_t(ticks));
        if (ticks < ppc::Fctiwz(Single(rate * half + half)))
        {
            Store8(actor + 6, active);
            return active;
        }
        uint32_t unit = Load32(actor + 20);
        // Unless its body still does something important
        if (unit == kNone || !True(Call(ctx, base, sub_820A0538, unit, 5u)))
        {
            Call(ctx, base, sub_825006F0, handle, 0u);
            Store8(actor + 6, 0);
            return 0;
        }
    }
    Store16(actor + 44, 0);
    Store8(actor + 6, active);
    return active;
})

// Lets an actor stop waiting when its squad's task has begun, or when it is in a fight.
//   In:  r3 actor {+48 squad, +832 whether it waits, +1178 how busy it is}
//   Out: r3 is what the last function left, or the actor
// (name unconfirmed)
H3_REPLACE_INT(82503918, actor_check_wait, {
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), squad = Load32(actor + 48), result = handle;
    if (Load8(actor + 832) == 0)
        return result;
    if (squad != kNone)
    {
        uint32_t element = TlsElement(ctx, 132, squad, 176);
        GuestFrame frame(ctx, base, 16);
        result = Call(ctx, base, sub_820B0178, element);
        // Has the squad a task?
        if (True(result))
        {
            uint32_t list = Load16(element + 96), index = Load16(element + 98);
            // Find the task in the level's list: 20 bytes for each objective, 204 for each task
            uint32_t lists = Load32(Load32(0x827CFF08) + 1824);  // the level's definition (the "scenario")
            uint32_t path = Load32(lists + uint32_t(int16_t(list) * 20) + 12) + uint32_t(int16_t(index) * 204);
            // In a fight: the task begins now
            if (Short(actor + 1178) >= 11 && (Load16(path) & 0x10) == 0)
                result = Call(ctx, base, sub_825109F8, list, index, 1u);
            else
            {
                // Otherwise look whether it has begun
                int32_t point = int16_t(Load16(Load32(objects::TlsSlot(ctx, 368) + 68) + list * 10 + 2) + index);
                if ((Load16(objects::TlsSlot(ctx, 732) + uint32_t(point) * 56 + 10) & 0x800) == 0)
                    return result;
            }
        }
    }
    Store8(actor + 832, 0);
    return result;
})

// Marks which bones are moved by a face that speaks or blinks.
//   In:  r3 the animation state; r4 where to put them, one bit each
//   Out: r3 = 1 when there are any, else 0
// (name unconfirmed)
H3_REPLACE_INT(8228F938, mixing_board_mark_face_bones, {
    uint32_t state = ctx.r3.u32, time = ctx.r4.u32, kind = Load32(state + 116), any = 0;
    if (kind > 2)
        return 0;
    // The mixing board says how many faces there are, and where (92 bytes each)
    uint32_t layout = 0x8279D458 + kind * 300;  // the three mixing boards, 300 bytes each; see types/mixing_boards.h
    int32_t count = int32_t(Load32(layout + 56));
    uint32_t channels = Load32(layout + 52) + state + 176;
    GuestFrame frame(ctx, base, 64);
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t channel = channels + uint32_t(i) * 92;
        // It plays nothing
        if (Load8(channel + 17) == 0 || Load32(channel) == kNone || Load16(channel + 10) >= 0x8000)
            continue;
        // It neither speaks nor blinks now
        if ((Load8(channel + 91) & 3) == 0 && Short(channel + 88) <= 0 && Load32(channel + 64) == kNone)
            continue;
        any = 1;
        Call(ctx, base, sub_822FE450, channel, time);
    }
    return any;
})
