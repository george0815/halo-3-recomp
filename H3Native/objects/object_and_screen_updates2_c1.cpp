// Small functions from many places: object matrices and clusters, prompts, file names, caches and the graphics device.
//
// They call other functions of the game or change its memory, in the same order as the original.
// A "cluster" is a small area of the level. Each has a list of the objects in it, so that the game can quickly find what
// is near.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <cstdint>
#include <optional>

H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(8208B370, controller_get_output_user);
H3_GAME_FUNCTION(820948E8, text_copy_bounded);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820E3730, object_get_render_description);
H3_GAME_FUNCTION(820E3C40, object_note_five_numbers);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(820FC8C8, object_add_to_clusters);
H3_GAME_FUNCTION(820FC958, object_cluster_payload_set);
H3_GAME_FUNCTION(8210AE98, vectors_from_direction_and_up);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(821929C8, device_begin_pieces);
H3_GAME_FUNCTION(82193660, device_write_depth_state);
H3_GAME_FUNCTION(821B9F00, water_find_at);
H3_GAME_FUNCTION(821BF918, text_list_find);
H3_GAME_FUNCTION(821D74D8, player_traits_get_shield_multiplier);
H3_GAME_FUNCTION(8225E100, global_material_get_underwater_proxy);
H3_GAME_FUNCTION(824932C8, text_replace_special_characters);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load8;
    using objects::Load16;
    using objects::Load32;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kZero = 0x8202251C;  // 0.0
    constexpr uint32_t kOne = 0x820221FC;  // 1.0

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
    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Load32(objects::TlsSlot(ctx, slot) + 68) + (handle & 0xFFFF) * size;
    }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void CopyVector(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }
    bool Truth(uint32_t result) { return (result & 0xFF) != 0; }  // a returned bool
}

// Copies a list of matrices, and fills it up with a default one when it is too short.
//   In:  r3 source {+48 how many, +452 the matrices, 32 bytes each}; r4 how many are wanted; r5 where to put them
//   Out: r3 is what the last copy left
// (name unconfirmed)
H3_REPLACE_INT(82107D58, palette_copy_padded, {
    uint32_t palette = ctx.r3.u32, out = ctx.r5.u32;
    int32_t wanted = ctx.r4.s32, count = int32_t(Load32(palette + 48));
    // Copy as many as there are, but not more than wanted
    uint32_t result = Call(ctx, base, memory_copy_fast, out, Load32(palette + 452), uint32_t(wanted > count ? count : wanted) * 32);
    // The rest gets the default
    for (int32_t i = int32_t(Load32(palette + 48)); i < wanted; i++)
        result = Call(ctx, base, memory_copy_fast, out + uint32_t(i) * 32, 0x8203AAA8u, 32u);
    return result;
})

// Tells whether a player has shields. (The settings of a match can take them away, for example from zombies.)
//   In:  r3 the player, or kNone
//   Out: r3 = 1 or 0; 1 outside of a match
H3_REPLACE_INT(8212F628, player_has_shields, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t player = ctx.r3.u32;
    if (!Truth(Call(ctx, base, game_engine_is_running)) || player == kNone)
        return 1;
    // +720 are the player's abilities ("traits", 28 bytes), +4 of them how much shield: 0 to 4 times the usual one
    Call(ctx, base, player_traits_get_shield_multiplier, TlsElement(ctx, tls::kPlayers, player, 880) + 720);
    return ctx.f1.f64 > Real(kZero) ? 1 : 0;
})

// Has the GPU write a value to memory when it comes to this place in its commands. The game can wait for that
// value.
//   In:  r3 device; r4 address; r5 value
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821935E0, device_write_fence, {
    uint32_t device = ctx.r3.u32, address = ctx.r4.u32, value = ctx.r5.u32;
    // The device is in a state where this is done another way
    if ((Load32(device + 22280) & 4) != 0)
        return Call(ctx, base, device_begin_pieces, device, address);
    uint32_t out = Load32(device + 48);
    // The buffer of commands is full: hand it to the GPU and start a new one
    if (out > Load32(device + 56))
        out = Call(ctx, base, device_begin_command_part, device);
    // The GPU needs a physical address: the upper three bits only say how the CPU sees the memory
    Store32(out + 4, 6212);
    Store32(out + 8, (((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF));
    Store32(device + 48, out + 8);
    return Call(ctx, base, device_write_depth_state, device, value);
})

// Finds the material of the ground at a point, for something that may be under water.
//   In:  r3 where to put it (16 bits); r4 the material when there is no ground; r5 point
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820F4290, point_get_ground_material, {
    uint32_t out = ctx.r3.u32, fallback = ctx.r4.u32, point = ctx.r5.u32;
    GuestFrame buffer(ctx, base, 112);
    ctx.f1.f64 = Real(kZero);
    // Start with the one we were given
    Store16(out, fallback);
    Store16(buffer.Address(76), 0xFFFF);
    // Look for the ground; what is found goes to the stack
    bool found = Truth(Call(ctx, base, water_find_at, 0u, point, point, buffer.Address(16)));
    if (found)
        Store16(out, Load16(Call(ctx, base, global_material_get_underwater_proxy, buffer.Address(0), fallback,
            Load16(buffer.Address(76)))));
    return out;
})

// Builds a matrix from a position, forward and up.
//   In:  r3 where to put the matrix; r4 position; r5 forward; r6 up
//   Out: r3 is what the function for the axes left
// (name unconfirmed)
H3_REPLACE_INT(8210AE10, matrix_from_point_and_axes, {
    uint32_t matrix = ctx.r3.u32, point = ctx.r4.u32;
    // Scale 1 and position 0
    Store32(matrix, Load32(kOne));
    for (uint32_t i = 40; i < 52; i += 4)
        Store32(matrix + i, Load32(kZero));
    // The three axes: forward, left (worked out from the other two) and up
    uint32_t result = Call(ctx, base, vectors_from_direction_and_up, ctx.r5.u32, ctx.r6.u32, matrix + 4, matrix + 16, matrix + 28);
    CopyVector(matrix + 40, point);
    return result;
})

// For drawing: moves the matrix of a piece of scenery along with the first bone of the object that it is attached to (+364).
//   In:  r3 object; r4 the matrix, which is changed
//   Out: r3 is what the multiplication left, or as it came without such an object
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(8210ED60, scenery_move_matrices, {
    uint32_t matrix = ctx.r4.u32, parent = Load32(Data(ctx, ctx.r3.u32) + 364);
    if (parent == kNone)
        return ctx.r3.u32;
    // It has to exist (NONE has all bits set: any type is fine)
    if (Call(ctx, base, object_try_and_get_and_verify_type, parent, kNone) == 0)
        return 0;
    // An object says at +316 where the matrices of its bones begin
    uint32_t data = Data(ctx, parent);
    return Call(ctx, base, matrix4x3_multiply, data + uint32_t(Short(data + 316)), matrix, matrix);
})

// For drawing: moves the matrix of a unit that is attached to another object along with that (the one that its own part names at
// +44).
//   In:  r3 object; r4 the matrix, which is changed
//   Out: r3 is what the multiplication left, or as it came without such an object
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(82109A48, unit_move_matrices, {
    uint32_t matrix = ctx.r4.u32, data = Data(ctx, ctx.r3.u32), other = Load32(data + uint32_t(Short(data + 1018)) + 44);
    if (other == kNone)
        return ctx.r3.u32;
    // It has to exist (NONE has all bits set: any type is fine)
    if (Call(ctx, base, object_try_and_get_and_verify_type, other, kNone) == 0)
        return 0;
    // An object says at +316 where the matrices of its bones begin
    data = Data(ctx, other);
    return Call(ctx, base, matrix4x3_multiply, data + uint32_t(Short(data + 316)), matrix, matrix);
})

// Gives a text for a player's screen, such as "Hold X to pick up".
//   In:  r3 which player at this console; r4 which text; r5 where to put it (256 letters at most)
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82134408, output_user_get_prompt, {
    uint32_t user = ctx.r3.u32, which = ctx.r4.u32, out = ctx.r5.u32, globals = 0;
    // An empty text, in case we don't find any
    Store16(out, 0);
    if (user > 3 || (globals = Load32(kDisplaySettings)) == 0)
        return user;
    // The player's entry (520 bytes) has a list of texts
    uint32_t index = Call(ctx, base, output_user_find_state_entry, user);
    uint32_t entry = Load32(globals + 4) + index * 520;
    uint32_t strings = Load32(entry + 360);
    if (strings == kNone)
        return kNone;
    uint32_t result = Call(ctx, base, text_list_find, strings, which, out);
    // Fill in the places in it, such as the button's picture
    return Truth(result) ? Call(ctx, base, text_replace_special_characters, user, out, 256u) : result;
})

// Finds the first window of the menus that belongs to a player.
//   In:  r3 windows (32 of them, 1060 bytes each); r4 the player, 4 for windows of all players
//   Out: r3 = the window, or 0
// (name unconfirmed)
H3_REPLACE_INT(8208D7F8, windows_find_by_user, {
    uint32_t windows = ctx.r3.u32, user = ctx.r4.u32;
    for (uint32_t i = 0; i < 32; i++)
    {
        uint32_t window = windows + i * 1060;
        // It isn't in use
        if (Load8(window) == 0)
            continue;
        // A window has a controller; 255 is for everybody
        uint32_t controller = Load32(window + 28);
        if ((controller == 255 ? 4u : Call(ctx, base, controller_get_output_user, controller)) == user)
            return window;
    }
    return 0;
})

// Writes the path where this console's files are kept. Its name comes from a key, as text.
//   In:  r3 where to put it
//   Out: r3 is what sub_82082308 (which puts the two parts together) left
// (name unconfirmed)
H3_REPLACE_INT(82094860, storage_format_path, {
    uint32_t out = ctx.r3.u32, key = 0x82001028, bytes = 16;
    // Use the first of two keys that is set (64 bytes), or the default (16 bytes)
    if (Load8(kSigningKeys) != 0 || Load8(kSigningKeys + 64) != 0)
    {
        key = Load8(kSigningKeys) != 0 ? kSigningKeys : kSigningKeys + 64;
        bytes = 64;
    }
    GuestFrame text(ctx, base, 272);
    Call(ctx, base, text_copy_bounded, text.Address(0), 256u, key, bytes);
    return Call(ctx, base, text_print_256, out, 0x82001014u, text.Address(0));
})

// Empties a thread's own cache of 256 numbers.
//   In:  nothing
//   Out: r3 is what sub_8258E5C0<memset> left
// (name unconfirmed)
H3_REPLACE_INT(8209E700, thread_cache_reset, {
    // Every thread has 50196 bytes of its own (the thread's number begins at 1)
    uint32_t cache = kSearchNotes + (objects::TlsSlot(ctx, tls::kThreadIndex) - 1) * 50196, entries = cache + 16400;
    Store8(cache + 16392, 1);
    // Count how often this was done, so that others can see that it is new
    Store32(cache + 16396, Load32(cache + 16396) + 1);
    // Every number is NONE
    uint32_t result = Call(ctx, base, memory_fill, entries, kNone, 1024u);
    Store16(entries + 33792, 0);
    return result;
})

// Puts an object into the lists of the clusters it is in, after it has moved.
//   In:  r3 object
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(820FC838, object_refresh_clusters, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), data = Load32(header + 12);
    // Only when it is in lists now, and things can collide with it (flag 0x200)
    if ((Load8(header + 2) & 0x40) != 0 && (Load32(data + 4) & 0x200) != 0)
    {
        GuestFrame bounds(ctx, base, 64);
        // How large is it, and where?
        Call(ctx, base, object_get_render_description, object, bounds.Address(0));
        Call(ctx, base, object_note_five_numbers, object, bounds.Address(0));
        Call(ctx, base, object_cluster_payload_set, Load32(ctx.r13.u32) + 12, object, Load32(data + 80), 20u, bounds.Address(0));
    }
    return Call(ctx, base, object_add_to_clusters, object);
})

// Puts an object into the lists of the clusters it is in. There are two sets of lists: one for objects that others
// can collide with, and one for the rest.
//   In:  r3 object
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(820FC8C8, object_add_to_clusters, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), data = Load32(header + 12), partition = 24;
    // It isn't connected to the level
    if ((Load8(header + 2) & 0x40) == 0)
        return object;
    // How large is it, and where?
    GuestFrame bounds(ctx, base, 64);
    Call(ctx, base, object_get_render_description, object, bounds.Address(0));
    if ((Load32(data + 4) & 0x200) != 0)
    {
        Call(ctx, base, object_note_five_numbers, object, bounds.Address(0));
        partition = 12;
    }
    // r13 is the start of the thread's own memory; the two sets are found from there
    return Call(ctx, base, object_cluster_payload_set, Load32(ctx.r13.u32) + partition, object, Load32(data + 80), 20u, bounds.Address(0));
})
