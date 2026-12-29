// More small functions from many places: maps, sessions, seats, lights and how objects move.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

H3_GAME_FUNCTION(82081C70, map_copy_request);
H3_GAME_FUNCTION(82081E90, map_get_load_state);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820845A8, content_list_find_part);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82089828, ui_list_find_next);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(820B5A38, vehicle_seat_is_taken);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820D9308, seat_has_boarding_animation);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2C88, object_set_body_velocities);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E61D0, unit_state_ask_at_32);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(82103460, resources_make_room);
H3_GAME_FUNCTION(82108328, animation_get_origin);
H3_GAME_FUNCTION(82112470, object_is_affected_by_phantom_volumes);
H3_GAME_FUNCTION(821981E8, ustrnlen_256);
H3_GAME_FUNCTION(821B9F00, water_find_at);
H3_GAME_FUNCTION(821BBC08, object_delete_physics_bodies);
H3_GAME_FUNCTION(821BBE88, object_put_into_physics);
H3_GAME_FUNCTION(821E53F0, campaign_find_by_map_name);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821EFE08, map_choose_to_copy);
H3_GAME_FUNCTION(821F43D0, music_stop);
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82278020, game_engine_teams_are_enemies);
H3_GAME_FUNCTION(82318C60, object_set_velocities);
H3_GAME_FUNCTION(82334BE8, light_delete);
H3_GAME_FUNCTION(823556B0, unit_get_weapon_flags);
H3_GAME_FUNCTION(823557A8, unit_stimulus_is_active);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823FE230, system_session_get_description);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(82562410, actor_is_near_goal);
H3_GAME_FUNCTION(82562508, actor_take_firing_position);
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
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
    uint64_t Load64(uint32_t address) { return h3::GuestRef<uint64_t>(address); }
    void Store64(uint32_t address, uint64_t value) { h3::GuestRef<uint64_t>(address) = value; }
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

    // x * x + y * y + z * z as the original rounds it (y first).
    double LengthSquared(uint32_t vector)
    {
        double x = Real(vector), y = Real(vector + 4), z = Real(vector + 8);
        return Single(z * z + Single(x * x + Single(y * y)));
    }

    // The network session the manager (0x82F11308) has at `offset`, in a state but 0, or 0.
    uint32_t Session(uint32_t offset)
    {
        // The network code isn't up
        if (Load8(kLifeCycle) == 0)  // the network games: whether there are any, +88 the first
            return 0;
        uint32_t session = Load32(kLifeCycle + offset);
        return Load32(session + 0x679F8) != 0 ? session : 0;
    }
}

// Finds the next message that waits to be shown by the menus. There are only some while a game is running.
//   In:  r3 for whom (user), or kNone for all; r5 which kind, or 255 for any; r6 {the last one that was found, or 0 to begin}, gets the next one
//   Out: r3 = 1 when there is one, else 0
// (name unconfirmed)
H3_REPLACE_INT(82089778, menu_messages_find, {
    uint32_t a = ctx.r3.u32, b = ctx.r5.u32, out = ctx.r6.u32, game = objects::TlsSlot(ctx, tls::kGameGlobals);
    // No game is running
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return 0;
    Call(ctx, base, ui_list_find_next, kMenuMessages, a, 255u, b, out);  // the list of texts
    return Load32(out) != 0 ? 1u : 0u;
})

// Gives where a light is.
//   In:  r3 light {+8 object, +12 marker, +32 and +36 the markers}; r4 where to put the matrix
//   Out: r3 is what sub_82108328 left
// (name unconfirmed)
H3_REPLACE_INT(82108278, light_get_marker_matrix, {
    uint32_t location = ctx.r3.u32, out = ctx.r4.u32;
    int32_t marker = objects::LoadS8(location + 12);
    GuestFrame frame(ctx, base, 80);
    uint32_t matrix = frame.Address(0);
    // At one of the object's markers, or else where the object itself is
    if (marker >= 0 && marker < int32_t(Load32(location + 36)))
        Call(ctx, base, body_part_get_place, location, uint32_t(marker), matrix);
    else
        Call(ctx, base, object_get_world_matrix, Load32(location + 8), matrix);
    return Call(ctx, base, animation_get_origin, location, out, matrix);
})

// Whether a text begins with another one.
//   In:  r3 text; r4 the beginning (256 letters at most)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8208FCD0, string_begins_with, {
    uint32_t string = ctx.r3.u32, prefix = ctx.r4.u32, length = 0;
    // How long is the beginning? A text ends with a 0
    while (length < 256 && Load8(prefix + length) != 0)
        ++length;
    for (uint32_t i = 0; i < length; ++i)
    {
        if (Load8(string + i) != Load8(prefix + i))
            return 0;
    }
    return 1;
})

// Gives the id of the third session (the group's), as Xbox Live knows it.
//   In:  r4 where to put it (8 bytes)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82094768, network_session_get_id, {
    uint32_t out = ctx.r4.u32, session = Session(96);
    if (session == 0 || Load32(session + 24) == 0)
        return 0;
    GuestFrame frame(ctx, base, 80);
    // Ask for its whole description, on the stack; the id comes first
    uint32_t descriptionToo = Call(ctx, base, system_session_get_description, Load32(session + 0x682F0), 1u, frame.Address(0), 0u);
    if (True(descriptionToo))
        Store64(out, Load64(frame.Address(0)));
    return descriptionToo;
})

// Sets how fast an object moves and turns, and wakes it when it does.
//   In:  r3 object; r4 velocity, or 0; r5 how it turns, or 0
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(820E2B70, object_set_velocities_and_wake, {
    uint32_t object = ctx.r3.u32, linear = ctx.r4.u32, angular = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, object_set_velocities, object, linear, angular, 0u);
    uint32_t result = Call(ctx, base, object_set_body_velocities, object, linear, angular, 1u);
    ppc::FlushModeOff flushModeOff(ctx);
    // Is either of the two more than almost nothing? (Compare the squares: that saves a square root)
    const double least = Real(0x82000A6C);
    bool moves = linear != 0 && LengthSquared(linear) > least;
    if (!moves && !(angular != 0 && LengthSquared(angular) > least))
        return result;
    Call(ctx, base, object_set_fixed_in_physics, object, 0u);
    Call(ctx, base, object_wake, object);
    // Wake what is attached to it as well
    return Call(ctx, base, object_family_wake, object);
})

// Lifts a point that is under water up to the surface, so that sparks and dust of an impact are seen there.
//   In:  r3 the point, which is changed; r4 where to put the direction in which the water's surface looks; r5 which room it is in, or 0
//   Out: r3 = 1 when it was under water, else 0
// (name unconfirmed)
H3_REPLACE_INT(821153F8, point_lift_out_of_ground, {
    uint32_t point = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t found = frame.Address(0);
    const double none = Real(0x8202251C);  // 0.0
    // Set the register by hand; 65535 is "none"
    ctx.f1.f64 = none;
    Store16(frame.Address(60), 0xFFFF);
    uint32_t foundAt = Call(ctx, base, water_find_at, 1u, point, 0u, found);
    if (!True(foundAt))
        return foundAt;
    ppc::FlushModeOff flushModeOff(ctx);
    // Move the point straight up. (x and y are changed by 0, as the original does)
    double distance = Real(found), side = Single(distance * none), x = Real(point), y = Real(point + 4);
    StoreFloat(point + 8, Single(distance + Real(point + 8)));
    Copy(out, found + 4, 12);
    StoreFloat(point, Single(x + side));
    StoreFloat(point + 4, Single(y + side));
    return foundAt;
})

// Takes an object out of the physics simulation, and puts it back if it was in.
//   In:  r3 object
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821BBB58, object_rebuild_physics, {
    uint32_t object = ctx.r3.u32;
    // Flag 0x80 says that it takes part
    bool simulated = (Load32(Data(ctx, object) + 172) & 0x80) != 0;
    if (simulated)
        Call(ctx, base, resources_make_room);
    uint32_t result = Call(ctx, base, object_delete_physics_bodies, object);
    if (!simulated)
        return result;
    constexpr uint32_t kBusy = kPhysicsWorld + 83;
    // An update that waits can be dropped now
    if (Load8(kPhysicsMustWait) != 0 && Load8(kBusy) == 0)
    {
        Store8(kBusy, 0);
        Store8(kPhysicsMustWait, 0);
    }
    return Call(ctx, base, resources_make_room);
})

// Gives the file name of a level that was downloaded.
//   In:  r3 where to put it (256 letters)
//   Out: r3 as it came; the text is empty when the level is on the disc
// (name unconfirmed)
H3_REPLACE_INT(821EFD58, game_get_content_name, {
    uint32_t out = ctx.r3.u32, options = objects::TlsSlot(ctx, tls::kGameGlobals) + 16;
    GuestFrame frame(ctx, base, 896);
    Store8(out, 0);
    // Only in the campaign (1)
    if (options == 0 || Load32(options) != 1)
        return out;
    uint32_t id = Load32(options + 28), part = Load32(options + 32);
    // The id isn't known yet: find it by the level's name
    if (id == kNone)
        id = Call(ctx, base, campaign_find_by_map_name, options + 36);
    if (id == kNone)
        return out;
    uint32_t item = Call(ctx, base, content_list_find_part, id, part);
    if (item == kNone)
        return out;
    // Get what is known of it; the name is in there
    if (!True(Call(ctx, base, level_table_find, Load32(kCampaignLevels), item, frame.Address(0))))
        return out;
    Call(ctx, base, csstrncpy, out, frame.Address(328), 256u);
    Store8(out + 255, 0);
    return out;
})

// Writes a list of events (what has happened in the game) into a stream of bits, to send or record it.
//   In:  r3 list {+0 whether there is any, +12 how many, +16 all their bytes, +20 the first}; r4 stream
//   Out: r3 = the stream
// (name unconfirmed)
H3_REPLACE_INT(820A5810, simulation_event_list_encode, {
    uint32_t list = ctx.r3.u32, stream = ctx.r4.u32, event = 0;
    // The last number is always how many bits are used: 12 bits can hold 0 to 4095
    stream = Call(ctx, base, bitstream_write_bits, stream, Load32(list + 12), 12u);
    stream = Call(ctx, base, bitstream_write_bits, stream, Load32(list + 16), 17u);
    if (Load8(list) != 0 && int32_t(Load32(list + 12)) > 0)
        event = Load32(list + 20);
    // Each event: its type, its size, and its data. (<< 3 turns bytes into bits)
    while (event != 0)
    {
        stream = Call(ctx, base, bitstream_write_bits, stream, Load32(event), 4u);
        stream = Call(ctx, base, bitstream_write_bits, stream, Load32(event + 8), 10u);
        stream = Call(ctx, base, bitstream_write_memory, stream, Load32(event + 12), Load32(event + 8) << 3);
        event = Load8(list) != 0 ? Load32(event + 4) : 0;
    }
    return stream;
})

// Is a part of a character's body busy? Looks at its four small tasks, such as reloading or throwing: does one of them keep that part from doing
// something else? For example, a hand that reloads its weapon can't fire it.
//   In:  r3 unit; r4 which part ("channel"): one of the bits in +24 of a task
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820D8188, unit_channel_is_blocked, {
    uint32_t object = ctx.r3.u32, bit = ctx.r4.u32, data = Data(ctx, object), slots = data + uint32_t(Short(data + 354));
    GuestFrame frame(ctx, base, 64);
    Store8(frame.Address(0), 0);
    Store8(frame.Address(1), 0);
    // What its weapon allows matters too
    Call(ctx, base, unit_get_weapon_flags, object, frame.Address(0), frame.Address(1));
    uint32_t first = Load8(frame.Address(0)), second = Load8(frame.Address(1)), result = 0;
    for (uint32_t i = 0; i < 4 && !True(result); ++i)
    {
        uint32_t slot = slots + i * 28;
        // Look at those that use this channel, until one of them is active
        if ((Load16(slot + 24) & objects::ShiftBit(bit)) != 0)
            result = Call(ctx, base, unit_stimulus_is_active, object, slot, i, first, second);
    }
    return result;
})

// Whether an actor can take a seat in a vehicle.
//   In:  r3 actor; r4 vehicle; r5 seat; r6 passed on
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B5978, actor_can_use_seat, {
    uint32_t actor = ctx.r3.u32, vehicle = ctx.r4.u32, seat = ctx.r5.u32;
    // Somebody else has it, or is on the way
    if (True(Call(ctx, base, vehicle_seat_is_taken, actor, vehicle, seat, ctx.r6.u32)))
        return 0;
    uint32_t unit = Load32(Actor(ctx, actor) + 20);
    if (unit == kNone)
        return 0;
    uint32_t data = Data(ctx, unit);
    // It sits there already
    if (int16_t(seat) == Short(data + 582) && vehicle == Load32(data + 16))
        return 1;
    // Or it has an animation to climb in
    return True(Call(ctx, base, seat_has_boarding_animation, unit, vehicle, seat)) ? 1u : 0u;
})

// Deletes all lights on an object.
//   In:  r3 object
//   Out: r3 is what the last function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(82110F70, object_delete_attached, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), result = object;
    // Flag 0x40 says that it has any
    if ((Load32(data + 4) & 0x40) != 0)
    {
        GuestFrame frame(ctx, base, 48);
        // Set up a cursor over all lights on the stack
        uint32_t iterator = frame.Address(4);
        Store32(iterator + 8, kNone);
        Store32(iterator + 4, kNone);
        Store32(iterator, objects::TlsSlot(ctx, tls::kLights));
        while ((result = Call(ctx, base, data_iterator_next, iterator)) != 0)
        {
            // Does it belong to this object? Then remove it
            if (Load32(result + 80) == object)
                Call(ctx, base, light_delete, Load32(iterator + 4), 0u);
        }
    }
    // And the object has no light any more: turn off the bit for it
    Store32(data + 4, Load32(data + 4) & ~0x40u);
    return result;
})

// Whether an entry in the list of the messages for the players is the one we look for.
//   In:  r3 entry {+0 in use, +4 which message, +28 user, +544 name}; r4 user, or 255 for all; r5 which message; r6 name, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82095EA0, player_message_matches, {
    uint32_t item = ctx.r3.u32, user = ctx.r4.u32, kind = ctx.r5.u32, name = ctx.r6.u32;
    if (Load8(item) == 0 || Load32(item + 4) != kind || (user != 255 && Load32(item + 28) != user))
        return 0;
    // Both have no name: that is the same
    if (int32_t(Call(ctx, base, ustrnlen_256, item + 544)) <= 0 && (name == 0 || Call(ctx, base, ustrlen, name) == 0))
        return 1;
    // 0 means that the two are equal
    return name != 0 && Call(ctx, base, game_wcsncmp, item + 544, name, 256u) == 0 ? 1u : 0u;
})

// Gives how a team stands to the player's.
//   In:  r3 team; r4 record {+6 the answer if it is known already}
//   Out: r3 = 1 (friend) or 2 (enemy), or the answer that is known
// (name unconfirmed)
H3_REPLACE_INT(820A9D08, team_get_allegiance_kind, {
    int32_t known = Short(ctx.r4.u32 + 6), team = int16_t(ctx.r3.u16);
    if (known != 0)
        return uint32_t(known);
    uint32_t kind = Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 16), enemy = 1;
    // In multiplayer the kind of game decides
    if (kind == 2)
        enemy = Call(ctx, base, game_engine_teams_are_enemies, 1u, uint32_t(team));
    // Team 1 is the player's own
    else if (team == 1)
        enemy = 0;
    else if (kind == 1 && team >= 0 && team <= 15)
    {
        // In the campaign there is a table with one bit for each pair of 16 teams; ours is row 1
        uint32_t bit = uint32_t(team) + 16;
        enemy = (Load32(objects::TlsSlot(ctx, tls::kAllegiances) + ((bit >> 5) + 89) * 4) & (1u << (bit & 31))) == 0 ? 1 : 0;
    }
    return True(enemy) ? 2u : 1u;
})

// Goes on with loading the map that is wanted next.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82081DC8, map_cache_files_update, {
    GuestFrame frame(ctx, base, 800);
    uint32_t map = frame.Address(0);
    uint32_t result = Call(ctx, base, map_choose_to_copy, map);
    // Nothing is wanted
    if (!True(result))
        return result;
    // Load it, unless it is there already
    if (Load8(map + 261) == 0)
    {
        uint32_t kind = Load32(map + 256);
        if (Load8(map + 260) != 0)
        {
            result = Call(ctx, base, map_get_load_state, map);
            if (result != 0)
                return result;
        }
        return Call(ctx, base, map_copy_request, map, kind);
    }
    // Otherwise stop the loading of the two default maps
    uint32_t first = frame.Address(528), second = frame.Address(272);
    Store8(first, 0);
    Call(ctx, base, map_name_make_path, 0x82001304u, first);
    Call(ctx, base, music_stop, first);
    Store8(second, 0);
    Call(ctx, base, map_name_make_path, 0x8203AF28u, second);
    return Call(ctx, base, music_stop, second);
})

// Says which file a request shall get, if that has changed. What the request did for the old one ends then.
//   In:  r3 request: the request {.., +4 what it gets now, .. (see wanted_file_step)}
//        r4 wanted: the new one {the path, 256 letters, +256 (not known), +260 not 0: it may be on this console, +264 how long to wait, +268}
//   Out: r3 = 0 when it is the same, otherwise nothing of use
// (name unconfirmed)
H3_REPLACE_INT(820933D8, wanted_file_set, {
    uint32_t request = ctx.r3.u32, wanted = ctx.r4.u32, present = request + 4;
    // Is it the same? All four numbers and the name have to be equal
    if (Load32(wanted + 256) == Load32(present + 256) && Load32(wanted + 260) == Load32(present + 260)
        && Load32(wanted + 264) == Load32(present + 264)
        && Call(ctx, base, game_strncmp, wanted, present, 256u) == 0 && Load32(wanted + 268) == Load32(present + 268))
        return 0;
    Store32(present + 260, Load32(wanted + 260));
    Call(ctx, base, csstrncpy, present, wanted, 256u);
    // The copy can be cut off, so put a 0 at its end
    Store8(present + 255, 0);
    Store32(present + 264, Load32(wanted + 264));
    Store32(present + 256, Load32(wanted + 256));
    Store32(present + 268, Load32(wanted + 268));
    // It is new: end what goes on for the old one
    return Call(ctx, base, wanted_file_end, request);
})

// Makes an actor give up the place to shoot from that it had chosen.
//   In:  r3 actor {+1488 the place}
//   Out: r3 is what the last function left, or the actor
// (name unconfirmed)
H3_REPLACE_INT(820B8238, actor_release_point, {
    constexpr uint32_t kNoPoint = 0x8272D274;  // "none", as a place to shoot from
    uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    // It has none
    if (Load32(actor + 1488) == Load32(kNoPoint))
        return handle;
    uint32_t isNearGoal = Call(ctx, base, actor_is_near_goal, handle);
    // Not when it is almost there...
    if (True(isNearGoal))
        return isNearGoal;
    // ... or on its way to it
    if (Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1 && Load16(actor + 1724) == 3
        && Load32(actor + 1728) == Load32(actor + 1488))
        return isNearGoal;
    // Remember that it was there not long ago, so that it doesn't choose it again at once
    Call(ctx, base, actor_recent_value_add, handle, Load32(actor + 1488), 0u);
    return Call(ctx, base, actor_take_firing_position, handle, Load32(kNoPoint));
})

// Makes an object active: it takes part in the game again. (Objects far from any player aren't.)
//   In:  r3 object
//   Out: r3 is what the last function left, or the object
// (name unconfirmed)
H3_REPLACE_INT(820E3EC8, object_set_active, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), flags = Load8(header + 2);
    // It is already, or it is being deleted
    if ((flags & 0x81) != 0)
        return object;
    uint32_t data = Load32(header + 12);
    Store8(header + 2, flags | 1);
    uint32_t isAffectedByPhantomVolumes = Call(ctx, base, object_is_affected_by_phantom_volumes, object, Load32(data));
    // Some areas act on whatever is in them
    if (True(isAffectedByPhantomVolumes))
        isAffectedByPhantomVolumes = Call(ctx, base, object_put_into_physics, object);
    // Count each object of this kind only once
    if ((Load8(data + 282) & 6) != 2)
        return isAffectedByPhantomVolumes;
    uint32_t counts = objects::TlsSlot(ctx, tls::kObjectGlobals);
    Store32(counts + 4, Load32(counts + 4) + 1);
    Store8(data + 282, Load8(data + 282) | 4);
    return isAffectedByPhantomVolumes;
})

// Whether a biped is moving, or can't stand still where it is.
//   In:  r3 biped
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820E6100, biped_is_in_motion, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    if (int16_t(Call(ctx, base, unit_state_ask_at_32, object)) != 0)
        return 0;
    uint32_t state = Load8(data + 1218);
    // In state 6 it always is, in state 3 never
    if (state == 6)
        return 1;
    if (state == 3)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    // Faster than almost nothing, or in state 4 or 5
    if (!(std::fabs(LengthSquared(data + 496)) < Real(0x8202490C)) || state == 4 || state == 5)  // 0.0001
        return 1;
    return True(Call(ctx, base, unit_state_ask_at_28, object)) ? 1u : 0u;
})
