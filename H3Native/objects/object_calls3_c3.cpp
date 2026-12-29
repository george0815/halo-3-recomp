// More small functions from many places: weapons, network play, menus' 3D models, the lobby's list of players, loading,
// animations, effects, particles, lights.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820A24C8, player_record_find_by_console);
H3_GAME_FUNCTION(820A25C0, player_state_write);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820D84B0, unit_drop_weapon);
H3_GAME_FUNCTION(820EFCB8, weapon_is_support_or_must_be_readied);
H3_GAME_FUNCTION(82101498, weapon_get_slot_of_owner);
H3_GAME_FUNCTION(8210FB00, eased_movement_get_part);
H3_GAME_FUNCTION(8210FC30, orientation_interpolate);
H3_GAME_FUNCTION(821105C0, light_get_shape);
H3_GAME_FUNCTION(821414E0, stream_store_begin_reading);
H3_GAME_FUNCTION(8215BEB0, object_note_colors);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8223AEB0, effect_location_next);
H3_GAME_FUNCTION(8223AFA0, effect_get_node_matrix);
H3_GAME_FUNCTION(8224DAC0, script_arguments_evaluate);
H3_GAME_FUNCTION(82286E08, cache_delete_entry);
H3_GAME_FUNCTION(822B0C68, view_list_add_chain);
H3_GAME_FUNCTION(822B4450, effect_inputs_source_set);
H3_GAME_FUNCTION(822B5090, particle_system_emitters_update);
H3_GAME_FUNCTION(82334ED0, light_box_get_corners);
H3_GAME_FUNCTION(823B3608, session_get_membership);
H3_GAME_FUNCTION(823D7E70, simulation_view_send_actions);
H3_GAME_FUNCTION(8246B330, squad_start_error_get);
H3_GAME_FUNCTION(8246D040, controller_can_join);
H3_GAME_FUNCTION(8246DC18, session_variant_is_type_1);
H3_GAME_FUNCTION(8246DD68, squad_session_is_ready);
H3_GAME_FUNCTION(8249BA60, display_get_anchor_matrix);
H3_GAME_FUNCTION(8249C6E8, chud_piece_animate);
H3_GAME_FUNCTION(8249CC80, chud_widget_prepare_render_data);
H3_GAME_FUNCTION(8249CEC8, visor_part_prepare);
H3_GAME_FUNCTION(8249E000, chud_text_get_rectangle);
H3_GAME_FUNCTION(8249ED78, visor_piece_draw);
H3_GAME_FUNCTION(82577AA8, corners_bounding_sphere);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::vars;
    namespace entry_points = h3::native::entry_points;  // ways of drawing
    namespace shaders = h3::native::shaders;  // the game's own shaders
    namespace vertex_types = h3::native::vertex_types;  // what is known about each corner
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
    // Reads an 8-bit number that can be below 0 (These write to the game's memory: 8, 16, 32 or 64 bits, or a float)
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void Store64(uint32_t address, uint64_t value) { h3::GuestRef<uint64_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }
    // Copies three numbers: x, y and z
    void CopyVector(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }
    // Copies as many words as you like (4 bytes each)
    void CopyWords(uint32_t to, uint32_t from, uint32_t count)
    {
        for (uint32_t i = 0; i < count * 4; i += 4)
            Store32(to + i, Load32(from + i));
    }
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
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
}

// In one kind of game, tells the other consoles that something about a vehicle's weapon has changed: the one that
// belongs to the seat this unit sits in.
//   In:  r3 unit
//   Out: r3 is what the last function left, or the unit
// (name unconfirmed)
H3_REPLACE_INT(823AA930, unit_mark_parent_weapon_slot, {
    uint32_t unit = ctx.r3.u32;
    // Only the host tells the others about it
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) != simulation::kHost)
        return unit;
    if (uint32_t playing = Call(ctx, base, game_is_playback); (playing & 0xFF) != 0)
        return playing;
    // The vehicle it drives or shoots from, if any
    uint32_t data = Data(ctx, unit), parent = Load8(data + 353) != 0 ? Load32(data + 364) : kNone;
    uint32_t slot = Call(ctx, base, weapon_get_slot_of_owner, unit);
    // Each weapon has a bit of its own, from bit 22 on
    return parent == kNone || slot > 3 ? slot : Call(ctx, base, object_changed, parent, 1u << (slot + 22));
})

// Sends what the players at this console do to the other consoles.
//   In:  r3 world {+8 kind}; r4 which players, one bit each; r5 what they do (116 bytes each); r6 time
//   Out: r3 is what the last function left, or the world
// (name unconfirmed)
H3_REPLACE_INT(823BCF48, simulation_send_player_actions, {
    uint32_t simulation = ctx.r3.u32, players = ctx.r4.u32, actions = ctx.r5.u32, time = ctx.r6.u32, result = simulation;
    uint32_t kind = Load32(simulation + 8);
    // Each player's on its own
    if (!h3::native::simulation_world::RepeatsSteps(kind))
    {
        for (uint32_t i = 0; i < 4; i++)
            if ((players >> i & 1) != 0 && (result = Call(ctx, base, player_record_find_by_console, simulation, simulation + 13, i)) != 0)
                result = Call(ctx, base, player_state_write, result, actions + i * 116, time);
        return result;
    }
    // In these kinds nobody else needs them
    if (kind != h3::native::simulation_world::kSynchronousClient)
        return simulation;
    GuestFrame buffer(ctx, base, 80);
    // Find the one connection that wants them (10 is bits 1 and 3: which kinds of connections), and send all at once
    uint32_t view = buffer.Address(0), iterator = buffer.Address(8);
    Store32(view, 0);
    Store32(iterator + 4, 0);
    Store32(iterator, 10);
    Call(ctx, base, masked_entry_next, simulation, iterator, view);
    return Call(ctx, base, simulation_view_send_actions, Load32(view), players, actions, time);
})

// Draws a text of the player's display (HUD), such as the number of bullets that are left.
//   In:  r3 which player on this console; r4 the widget {+4 whose, +16 its settings}
//   Out: r3 is what the last function left, or the player
// (name unconfirmed)
H3_REPLACE_INT(8249DD28, chud_text_widget_draw, {
    uint32_t owner = ctx.r3.u32, model = ctx.r4.u32, animation = Load32(model + 16), first = Load32(animation + 24);
    // There is nothing to draw, or it is hidden
    if (Load32(animation + 20) == 0 || first == 0 || (Load8(Load32(model + 4) + 5) & 1) != 0)
        return owner;
    GuestFrame buffer(ctx, base, 6576 - 80);
    // Make room on the stack for where it is, what it looks like, and how to draw it
    uint32_t matrix = buffer.Address(0), material = buffer.Address(64), spec = buffer.Address(224);
    Store32(spec + 44, kNone);
    // Each step can fail; then nothing is drawn. First the material...
    uint32_t result = Call(ctx, base, chud_widget_prepare_render_data, model, material);
    if ((result & 0xFF) == 0)
        return result;
    // ... then where it is...
    Call(ctx, base, display_get_anchor_matrix, owner, model, uint32_t(Load16(first)), matrix);
    result = Call(ctx, base, chud_text_get_rectangle, model, spec, material);
    if ((result & 0xFF) == 0)
        return result;
    // ... and its constants for the GPU; then draw
    Call(ctx, base, chud_piece_animate, model, matrix, spec, material);
    result = Call(ctx, base, visor_part_prepare, material, 0u);
    return (result & 0xFF) == 0 ? result : Call(ctx, base, visor_piece_draw, spec, matrix, 0u, 0u);
})

// Adds everybody who is signed in at this console, but not in the lobby yet, to the lobby's list of players.
//   In:  r3 list {+280 its lines (360 bytes each), +6040 how many; 16 at most}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(824EA2F0, roster_add_local_users, {
    uint32_t list = ctx.r3.u32, result = Call(ctx, base, session_variant_is_type_1);
    // Only in a lobby where nothing is wrong
    if ((result & 0xFF) == 0 || (result = Call(ctx, base, squad_start_error_get)) != 0)
        return result;
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t user = kConsoleUsers + i * 2512;  // the players at this console, 2512 bytes each
        // Nobody is signed in with this controller
        if ((Load16(user) & 1) == 0)
            continue;
        result = Call(ctx, base, controller_can_join, Short(user + 2));
        uint32_t count = Load32(list + 6040);
        // May they join, and is there room?
        if ((result & 0xFF) == 0 || int32_t(count) >= 16)
            continue;
        // A new line: empty, then kind 3 (somebody at this console), and which controller
        uint32_t entry = list + 280 + count * 360;
        result = Call(ctx, base, memory_fill, entry, 0u, 360u);
        Store32(entry, 3);
        Store32(entry + 4, kNone);
        // Nothing else is known about this player yet
        Store32(entry + 300, 0);
        Store32(entry + 304, 0);
        Store32(entry + 332, i);
        Store32(entry + 336, 0);
        Store32(entry + 340, 0);
        Store32(entry + 348, 0);
        // One more in the list
        Store32(list + 6040, Load32(list + 6040) + 1);
    }
    return result;
})

// Asks for a block of data to be loaded from the disc, unless too many are being loaded already.
//   In:  r3 cache {+0 all blocks, +24 the requests}; r4 block, or NONE; r5 passed on
//   Out: r3 is what the last function left, or the cache
// (name unconfirmed)
H3_REPLACE_INT(822AB988, cache_block_request, {
    uint32_t cache = ctx.r3.u32, block = ctx.r4.u32, room = ctx.r5.u32;
    if (block == kNone)
        return cache;
    uint32_t element = Element(Load32(cache), block, 20);
    // Is it one that needs loading?
    int32_t state = Short(element + 6);
    if (state < 0 || state > 3 || (state == 0 && (Load8(element + 2) & 8) == 0))
        return cache;
    uint32_t requests = Load32(cache + 24);
    // As many as can be handled at once
    if (int32_t(Load32(requests + 60)) >= int32_t(Load32(requests + 32)))
        return cache;
    GuestFrame buffer(ctx, base, 16);
    // A small C++ object on the stack, which will be told when it is done. 0x82000914 is its table of functions
    Store32(buffer.Address(4), cache);
    Store32(buffer.Address(0), 0x82000914);  // its functions
    return Call(ctx, base, stream_store_begin_reading, cache, block, buffer.Address(0), room);
})

// For scripts: gives the squad of the vehicle that a player sits in, or 0.
//   In:  r3 which function of the script language; r4 the script's thread; r5 whether it has just begun
//   Out: r3 is what sub_820AB8A0<hs_thread_return> left, or 0 while the arguments are not known yet
// (name from the game's own list of script functions)
H3_REPLACE_INT(822C7418, script_ai_player_get_vehicle_squad, {
    uint32_t player = ctx.r4.u32, isFirstTime = ctx.r5.u32;
    // The function's description says which arguments it has. Work them out
    uint32_t kind = Load32(0x8273E758 + uint32_t(int32_t(int16_t(uint16_t(ctx.r3.u32)))) * 4);
    uint32_t found = Call(ctx, base, script_arguments_evaluate, player, uint32_t(Load16(kind + 12)), kind + 14, isFirstTime);
    if (found == 0)
        return 0;
    uint32_t object = Load32(found), value = 0;
    // It has to sit in something
    if (object != kNone)
        if (uint32_t data = Data(ctx, object); Load16(data + 582) != 0xFFFF && Load32(data + 16) != kNone)
        {
            uint32_t holder = Data(ctx, Call(ctx, base, object_or_carrying_vehicle, Load32(data + 16)));
            // Type 1 is a vehicle. Turn the number into a handle for scripts
            if (Load8(holder + 154) % 64 == 1 && Load32(holder + 1280) != kNone)
                value = (Load32(holder + 1280) & 0xFFFF) | 0x20000000;
        }
    return Call(ctx, base, hs_thread_return, player, value);
})

// Mixes the poses of two animations, bone by bone.
//   In:  r3 channel {+4 how much}; r4 how many bones; r5 which bones, one bit each, or 0 for all; r6 the pose to mix
//        in; r7 the pose that is changed (32 bytes for each bone)
//   Out: r3 is what the last function left, or the channel
// (name unconfirmed)
H3_REPLACE_INT(822FBF28, animation_channel_blend_orientations, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t channel = ctx.r3.u32, bits = ctx.r5.u32, from = ctx.r6.u32, to = ctx.r7.u32;
    int32_t count = ctx.r4.s32;
    // Nothing to mix
    if (Real(channel + 4) == Real(kZero))
        return channel;
    uint32_t partToo = Call(ctx, base, eased_movement_get_part, channel);
    // How much of the new one? sub_8210FB00 leaves the answer in f1
    double weight = ctx.f1.f64;
    // All of it: the pose is right as it is
    if (std::fabs(Single(weight - Real(kOne))) < Real(kOne + 10000))
        return partToo;
    for (int32_t i = 0; i < count; i = int16_t(i + 1))
    {
        // Not a bone that takes part. >> 5 picks the word (32 bits in each), & 31 the bit
        if (bits != 0 && (Load32(bits + uint32_t(i >> 5) * 4) >> (i & 31) & 1) == 0)
            continue;
        uint32_t target = to + uint32_t(i) * 32;
        ctx.f1.f64 = weight;
        partToo = Call(ctx, base, orientation_interpolate, from + uint32_t(i) * 32, target, bits, target);
    }
    return partToo;
})

// Changes one of the colors of an object that can be chosen (the armor of a player, or the cloth of a flag).
//   In:  r3 the object
//        r4 index: which color
//        r5 color: the color {red, green, blue}
//   Out: r3 = 1, or 0 when there is no such color
// (name unconfirmed)
H3_REPLACE_INT(8231C6F8, object_set_change_color, {
    uint32_t object = ctx.r3.u32, color = ctx.r5.u32, data = Data(ctx, object);
    // 12 bytes for each color (+330 the size of the list, +332 where it is), and the list is there twice: now, and a tick ago
    int32_t index = ctx.r4.s32, count = int32_t(uint32_t(Short(data + 330)) / 12) / 2;
    if (index < 0 || index >= count)
        return 0;
    uint32_t colors = data + uint32_t(Short(data + 332));
    // Change both, so that it doesn't fade from the old color to the new one
    CopyVector(colors + uint32_t(index) * 12, color);
    CopyVector(colors + uint32_t(count + index) * 12, color);
    Call(ctx, base, object_note_colors, object, 1u);
    return 1;
})

// Gives where an effect is, by the first of its places that exists.
//   In:  r3 effect {+8 definition, +48 object, +92 its places}; r4 room for a matrix (52 bytes)
//   Out: r3 = address of the matrix, or 0 when it has no place
// (name unconfirmed)
H3_REPLACE_INT(82235F80, effect_get_location_matrix, {
    uint32_t effect = ctx.r3.u32, out = ctx.r4.u32, location = kNone;
    int32_t count = int32_t(Load32(objects::RawTagAddress(Load32(effect + 8)) + 32));
    // Look for the first one
    for (int32_t i = 0; i < count && location == kNone; i++)
        location = Load32(effect + 92 + uint32_t(i) * 4);
    if (location == kNone || (location = Call(ctx, base, effect_location_next, effect, location, 0u)) == kNone)
        return 0;
    uint32_t element = TlsElement(ctx, tls::kEffectLocations, location, 64);
    if (element == 0)
        return 0;
    uint32_t node = Load16(element + 2);
    // It isn't attached to a bone: its own matrix is right already
    if (node == 0xFFFF || Load32(effect + 48) == kNone)
        return element + 12;
    GuestFrame buffer(ctx, base, 96);
    // Otherwise it is seen from the bone: put the two together
    Call(ctx, base, effect_get_node_matrix, effect, node, buffer.Address(0));
    Call(ctx, base, matrix4x3_multiply, buffer.Address(0), element + 12, out);
    return out;
})

// Adds pieces of the level to a list, one for each area (cluster) that has any.
//   In:  r3 areas {one bit for each, from +512 the first piece in each}; r4 pieces {count, +8 the list (44 bytes
//        each)}; r5 to r8 passed on
//   Out: r3 is what the last function left, or the first argument
// (name unconfirmed)
H3_REPLACE_INT(822B0EB0, cluster_instances_add, {
    uint32_t clusters = ctx.r3.u32, instances = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, c = ctx.r7.u32, d = ctx.r8.u32;
    uint32_t result = clusters;
    int32_t count = int32_t(Load32(instances));
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t entry = instances + 8 + uint32_t(i) * 44, cluster = Load8(entry + 1);
        int32_t bsp = Byte(entry), first = -1;
        // Is this area wanted? 8 words of bits for each BSP. >> 5 picks the word, & 31 the bit
        if ((Load32(clusters + (uint32_t(bsp) * 8 + (cluster >> 5)) * 4) >> (cluster & 31) & 1) != 0)
            first = Short(clusters + (uint32_t(bsp + 1) * 256 + cluster) * 2);
        // Only the first of each area
        if (i != first)
            continue;
        result = Call(ctx, base, view_list_add_chain, clusters, instances, a, b, c, d, uint32_t(i), uint32_t(Load16(entry)));
        if ((result & 0xFF) == 0)
            break;
    }
    return result;
})

// Updates all places from which a particle system sends out its particles.
//   In:  r3 system {+24 the first place, +28 flags}; r5 1 to begin anew; f1 seconds
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822B4B50, particle_system_update_emitters, {
    uint32_t system = ctx.r3.u32, steps = 0;
    bool anew = (ctx.r5.u32 & 0xFF) != 0;
    double seconds = ctx.f1.f64;
    GuestFrame buffer(ctx, base, 160);
    // Its numbers can depend on others (age, distance, ...). A record on the stack keeps those that are known
    uint32_t state = buffer.Address(0);
    StoreFloat(state + 76, Real(kZero));
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(state + i, 0);
    Store32(state + 80, 0x8000);
    Store32(state + 84, Load32(0x828C43B4));
    uint32_t result = Call(ctx, base, effect_inputs_source_set, state, system);
    // Go through the places; each knows the next one
    for (uint32_t handle = Load32(system + 24); handle != kNone && ++steps < 0x10000;)
    {
        uint32_t emitter = TlsElement(ctx, tls::kContrails, handle, 96);
        ctx.f1.f64 = seconds;
        // With flag 2, the newest point of a trail still moves along with its source. Without the flag, or when it begins
        // anew, that point is fixed where it is now, and the next tick adds another one
        const bool isFixed = anew || (Load16(system + 28) >> 1 & 1) == 0;
        result = Call(ctx, base, particle_system_emitters_update, emitter, system, isFixed ? 1u : 0u, state);
        handle = Load32(emitter + 4);
    }
    // Flag 4: it has been updated
    Store16(system + 28, Load16(system + 28) | 4u);
    return result;
})

// Prepares the GPU for drawing the leaves of a plant, with a color of their own if they have one.
//   In:  r3 which "leaf system" {+2364 whether it has a color, +2368 the color}
//   Out: r3 is what sub_8216D438 left
// (name after what it does)
H3_REPLACE_INT(8236BD10, leaf_system_prepare_drawing, {
    uint32_t handle = ctx.r3.u32;
    uint32_t result =
        Call(ctx, base, device_choose_own_shader, shaders::kAlphaTestExplicit, vertex_types::kWorld, 0u, entry_points::kDefault);
    Call(ctx, base, rasterizer_set_depth_mode, 0u);
    uint32_t element = TlsElement(ctx, tls::kLeafSystems, handle, 2380), device = Load32(kGraphicsDevice);  // the graphics chip's data
    // No colour of its own is black
    bool tinted = Load8(element + 2364) != 0;
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(device + 5584 + i, Real(tinted ? element + 2368 + i : kZero));
    // The fourth number: it isn't see-through
    StoreFloat(device + 5596, Real(kOne));
    // Tell the device that this constant has to be sent to the GPU
    Store64(device, ppc::Load64(device) | 64);
    return result;
})

// Finds a player at this console among all players of the session, by their controller.
//   In:  r3 controller, 0 to 3
//   Out: r3 = the player's index in the session, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8246BD20, session_find_local_player, {
    uint32_t controller = ctx.r3.u32;
    GuestFrame buffer(ctx, base, 96);
    // There may be no session
    uint32_t session = buffer.Address(32);
    Store32(session, 0);
    if ((Call(ctx, base, squad_session_is_ready, session) & 0xFF) == 0)
        return kNone;
    // The original leaves these on the stack too
    Store32(buffer.Address(12), buffer.Address(44));
    Store32(buffer.Address(4), buffer.Address(48));
    Store32(buffer.Address(20), buffer.Address(40));
    // Get the lists of consoles and of players
    if ((Call(ctx, base, session_get_membership, Load32(session), 0u, session, 0u, 0u, buffer.Address(56), buffer.Address(52),
        buffer.Address(36)) & 0xFF) == 0) return kNone;
    // This console's entry (280 bytes) names its players, four at most
    uint32_t machine = Load32(buffer.Address(36)) + Load32(session) * 280, players = Load32(buffer.Address(40));
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t player = Load32(machine + 260 + i * 4);
        if (player != kNone && Load32(players + player * 312 + 28) == controller)
            return player;
    }
    return kNone;
})

// Marks a block of data as no longer in memory.
//   In:  r3 cache {+0 all blocks, +12 who holds the memory, +28 and +36 lists, one bit for each block}; r4 block
//   Out: r3 is what the last function left, or the cache
// (name unconfirmed)
H3_REPLACE_INT(822AC8E0, cache_block_release, {
    uint32_t cache = ctx.r3.u32, block = ctx.r4.u32, index = block & 0xFFFF, result = cache;
    uint32_t element = Element(Load32(cache), block, 20);
    // Flag 8 is for the request to load it: take it back
    if ((Load8(element + 2) & 8) != 0)
        Store8(element + 2, Load8(element + 2) & 247u);
    // Flag 1: it has memory. Give that back
    if ((Load8(element + 2) & 1) != 0)
    {
        result = Call(ctx, base, cache_delete_entry, Load32(cache + 12), block, 0u);
        Store8(element + 2, Load8(element + 2) & 254u);
    }
    // The list may have moved: get the block again
    element = Element(Load32(cache), block, 20);
    uint32_t state = Load8(element + 3);
    Store8(element + 3, 0);
    // Take it out of the two lists of blocks in use. >> 5 picks the word (32 bits in each), & 31 the bit
    for (uint32_t least : {4u, 3u})
        if (state >= least)
        {
            uint32_t word = Load32(cache + (least == 4 ? 36 : 28)) + (index >> 5) * 4;
            Store32(word, Load32(word) & ~(1u << (index & 31)));
        }
    return result;
})

// Has a unit drop the heavy weapons (a turret, a flag) that it doesn't hold any more: they can't go on the back.
//   In:  r3 unit
//   Out: r3 is what the last function left, or the unit
// (name unconfirmed)
H3_REPLACE_INT(8232E350, unit_drop_unheld_weapons, {
    uint32_t unit = ctx.r3.u32, result = unit;
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) == simulation::kClient)
        return unit;
    uint32_t data = Data(ctx, unit);
    for (int32_t slot = 0; slot < 4; slot++)
    {
        result = Load32(data + 608 + uint32_t(slot) * 4);
        // The place is empty, or the weapon is in the right or left hand, or about to be
        if (result == kNone || Byte(data + 602) == -1 || Byte(data + 602) == slot || Byte(data + 603) == slot
            || Byte(data + 606) == slot || Byte(data + 607) == slot)
            continue;
        // Is it such a weapon?
        result = Call(ctx, base, weapon_is_support_or_must_be_readied, result);
        if ((result & 0xFF) != 0)
            result = Call(ctx, base, unit_drop_weapon, unit, uint32_t(slot), 0u, 0u);
    }
    return result;
})

// Works out the ball around a light: everything it can shine on is inside.
//   In:  r3 light
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82334800, light_update_bounding_sphere, {
    uint32_t handle = ctx.r3.u32, element = TlsElement(ctx, tls::kLights, handle, 228);
    GuestFrame buffer(ctx, base, 160);
    uint32_t points = buffer.Address(0), result = Call(ctx, base, light_get_shape, handle, points);
    // Shape 0 shines in all directions: the ball is around the light itself
    if ((Load32(points) & 0xFFFF) == 0)
    {
        StoreFloat(element + 48, Real(element + 32));
        CopyWords(element + 36, element + 20, 3);
        return result;
    }
    // A spotlight: the ball around the 8 corners of what it shines on
    result = Call(ctx, base, light_box_get_corners, handle, points);
    if ((result & 0xFF) != 0)
        return Call(ctx, base, corners_bounding_sphere, points, 8u, element + 36, element + 48);
    // It has no corners: a ball without a size
    StoreFloat(element + 48, Real(kZero));
    CopyVector(element + 36, 0x8203AA90);  // (0, 0, 0)
    return result;
})
