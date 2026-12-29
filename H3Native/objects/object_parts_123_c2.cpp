// More small functions from many places: players at this console, memory of objects, sounds of cutscenes, who is still in the
// game, groups of points, how fast things move, what players can see, looking around.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82089910, user_update);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(820905C8, game_state_is_4_or_5);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B3C10, actor_update_prop_importance);
H3_GAME_FUNCTION(820BAE18, actor_fly_turn_toward);
H3_GAME_FUNCTION(820D55C8, cluster_get_visible_through_doors);
H3_GAME_FUNCTION(820D5B10, bit_vector_4096_or);
H3_GAME_FUNCTION(820D5BC8, user_first_controller_get);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820F1820, object_involves_player);
H3_GAME_FUNCTION(8210FF20, object_get_attachment_marker);
H3_GAME_FUNCTION(821963B0, actor_get_direction_to_goal);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(822071F0, player_is_waiting);
H3_GAME_FUNCTION(8226D188, player_has_starting_character);
H3_GAME_FUNCTION(82276F88, game_engine_player_event_44);
H3_GAME_FUNCTION(82285E70, heap_reallocate);
H3_GAME_FUNCTION(823348F0, vector3d_orthonormalize_against);
H3_GAME_FUNCTION(823A0038, machine_is_known);
H3_GAME_FUNCTION(823AF800, network_send_player_request);
H3_GAME_FUNCTION(824735A0, first_person_find_place);
H3_GAME_FUNCTION(8247BB78, menus_take_player_messages);
H3_GAME_FUNCTION(824878C8, script_menu_end);
H3_GAME_FUNCTION(82527FE8, swarm_source_spawn);
H3_GAME_FUNCTION(825281E0, swarm_target_end);
H3_GAME_FUNCTION(82569990, circles_find_connected);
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
    uint32_t Actor(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kActors, handle, 2700); }

    void Copy(uint32_t to, uint32_t from, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The game's next random number, 0 to 65535
    uint32_t Random16(const PPCContext& ctx)
    {
        // The game's own way to make random numbers. They have to come in the same order on all consoles
        uint32_t seed = objects::TlsSlot(ctx, tls::kRandomState), next = Load32(seed) * 0x19660D + 0x3C6EF35F;
        Store32(seed, next);
        return next >> 16;
    }
}

// Goes on with the four players at this console, and numbers those who are signed in and play.
//   In:  r3 passed on
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82089640, users_update, {
    uint32_t value = ctx.r3.u32, game = objects::TlsSlot(ctx, tls::kGameGlobals), result = value;
    // Does a game run?
    bool runs = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    Call(ctx, base, menus_take_player_messages);
    for (uint32_t i = 0; i < 4; ++i)
    {
        result = Call(ctx, base, user_update, kConsoleUsers + i * 2512);
        // 4 is "none"
        Store32(kConsoleUsers + 10048 + i * 4, 4);
    }
    uint32_t count = 0;
    for (uint32_t i = 0; runs && i < 4; ++i)
    {
        uint32_t index = result = Call(ctx, base, signed_in_user_find, i);
        if (index == kNone)
            continue;
        uint32_t user = kConsoleUsers + index * 2512;
        result = Call(ctx, base, user_is_signed_in, user);
        // Online, or a guest: they get the next number
        Store32(kConsoleUsers + 10048 + index * 4, True(result) || (Load16(user) & 4) != 0 ? count++ : 4u);
    }
    Store8(kConsoleUsers + 10064, 0);
    return result;
})

// Gives an object more memory, for a list of its own (its bones, for example).
//   In:  r3 object; r4 where in the object to note the list {size, place}; r5 how many bytes; r6 how it has to be
//        aligned (2 means to 4 bytes)
//   Out: r3 = 1, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(820E3120, object_header_block_allocate, {
    uint32_t object = ctx.r3.u32, offset = uint32_t(int32_t(int16_t(ctx.r4.u16))), bytes = ctx.r5.u32, header = Header(ctx, object);
    // An empty list. 0xFFFF is "none"
    if (int16_t(bytes) == 0)
    {
        uint32_t block = Load32(header + 12) + offset;
        Store16(block + 2, 0xFFFF);
        Store16(block, 0);
        return 1;
    }
    // Some bytes more, in case the start has to be moved
    uint32_t mask = objects::ShiftBit(uint32_t(int32_t(int16_t(ctx.r6.u16)))) - 1, more = uint32_t(int32_t(int16_t(bytes))) + mask;
    // Make the object's piece of memory larger; it may have to move
    uint32_t place = Call(ctx, base, heap_reallocate, objects::TlsSlot(ctx, tls::kObjectPool), Load32(header + 8),
        uint32_t(Short(header + 6)) + more);
    Store32(header + 8, place);
    if (place == 0)
    {
        // No memory: an empty list
        uint32_t block = Data(ctx, object) + offset;
        Store16(block + 2, 0xFFFF);
        Store16(block, 0);
        return 0;
    }
    uint32_t before = uint32_t(Short(header + 6));
    // The object's data may be somewhere else now
    Store32(header + 12, place + objects::TlsSlot(ctx, tls::kObjectPool));
    Store16(header + 6, before + more);
    uint32_t block = Data(ctx, object) + offset;
    Store16(block, bytes);
    // The list begins where the data ended before, moved up to an address that can be divided by the alignment
    Store16(block + 2, (before + mask) & ~mask);
    // Fill the new part with 0. In film tests, H3Recomp/hooks/memset.cpp also clears the few unused bytes after it, and
    // it knows this call by its return address: so set the one that the original has here
    const uint64_t returnAddress = ctx.lr;
    ctx.lr = 0x820E321C;
    Call(ctx, base, memory_fill, Load32(header + 12) + before, 0u, more);
    ctx.lr = returnAddress;
    return 1;
})

// Plays the sounds of a cutscene when their moment has come.
//   In:  nothing (which cutscene, +4 when it began, +8 which picture it is at, +12 the last one)
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(820A6F80, cinematic_sounds_update, {
    uint32_t result = ctx.r3.u32, state = objects::TlsSlot(ctx, tls::kCortanaEffect);
    // No cutscene
    if (Load32(state) == kNone)
        return result;
    uint32_t definition = objects::RawTagAddress(Load32(state)), before = Load32(state + 8), time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    int32_t passed;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // Ticks times seconds per tick; times 30 pictures per second, plus a half to round to the nearest
        double seconds = Single(Single(double(int32_t(Load32(time + 12) - Load32(state + 4)))) * Real(time + 8));
        double frames = Single(seconds * Real(0x8202AF7C) + Real(0x82022DC0));  // 30.0; 0.5
        uint32_t now = uint32_t(objects::TruncateToInt32(frames));
        passed = int32_t(now - before);
        Store32(state + 8, now);
    }
    // Without a new picture nothing can be due
    int32_t count = passed > 0 ? int32_t(Load32(definition + 8)) : 0;
    for (int32_t i = 0; i < count; ++i)
    {
        uint32_t entry = Load32(definition + 12) + uint32_t(i) * 20, sound = Load32(entry + 16);
        if (sound == kNone)
            continue;
        int32_t frame = int32_t(Load32(entry)), now = int32_t(Load32(objects::TlsSlot(ctx, tls::kCortanaEffect) + 8));
        // Not yet, or it was due before
        if (frame > now || frame <= now - passed)
            continue;
        ctx.f1.f64 = Real(0x820221FC);  // 1.0
        result = Call(ctx, base, sound_play_without_place, sound);
    }
    state = objects::TlsSlot(ctx, tls::kCortanaEffect);
    // The cutscene is over
    if (int32_t(Load32(state + 8)) >= int32_t(Load32(state + 12)) && Load32(state) != kNone)
        return Call(ctx, base, script_menu_end);
    return result;
})

// Notes for each player whether they are still in the game or have left it.
//   In:  nothing
//   Out: r3 = 0, or as it came
// (name unconfirmed)
H3_REPLACE_INT(821D9960, players_update_activity, {
    // Not on a client: the host tells it
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) == simulation::kClient)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // Set up a cursor over all players on the stack
    uint32_t iterator = frame.Address(20), event = frame.Address(0), player;
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, tls::kPlayers));
    while ((player = Call(ctx, base, data_iterator_next, iterator)) != 0)
    {
        uint32_t flags = Load32(player + 4), now = flags & 1;
        bool tell = false;
        // Has left for good
        if ((flags & 2) != 0)
            continue;
        // Without the network everybody is here
        if (True(Call(ctx, base, game_state_is_4_or_5)))
        {
            if (!True(Call(ctx, base, game_is_playback)))
            {
                // Ask the session
                now = Call(ctx, base, machine_is_known, player + 20) & 0xFF;
                tell = true;
            }
        }
        else
            now = 1;
        if ((flags & 1) == now)
            continue;
        // Tell the other consoles, too; they all change it in the same tick
        if (tell)
        {
            Store32(event + 4, 0);
            Store8(event, now);
            Call(ctx, base, network_send_player_request, 0u, Load32(iterator + 4), event);
            continue;
        }
        // Only here: write it into the player's own flags
        Store32(player + 4, now != 0 ? flags | 1 : flags & ~1u);
        if (now != 0)
            Call(ctx, base, game_engine_player_event_44, Load32(iterator + 4));
    }
    return 0;
})

// Gives which players are in the world on all consoles, so that something can be said about them.
//   In:  r3 world {+148 its players (160 bytes each)}
//   Out: r3 = one bit for each
// (name unconfirmed)
H3_REPLACE_INT(82097FA8, simulation_world_get_actor_bits, {
    uint32_t world = ctx.r3.u32, bits = 0;
    // Those that are here
    for (uint32_t i = 0; i < 16; ++i)
    {
        if (Load32(world + 148 + i * 160) != kNone)
            bits |= 1u << i;
    }
    GuestFrame frame(ctx, base, 48);
    uint32_t found = frame.Address(0), iterator = frame.Address(8);
    // Go through the connections of two kinds (20 is bits 2 and 4)
    Store32(iterator, 20);
    Store32(iterator + 4, 0);
    while (True(Call(ctx, base, masked_entry_next, world, iterator, found)))
    {
        uint32_t view = Load32(found);
        // Those that have come far enough: leave out who they don't have
        if (int32_t(Load32(view + 48)) >= (Load32(view + 4) == 2 ? 5 : 3))
            bits &= Load32(view + 128);
    }
    return bits;
})

// Puts points into groups: those that are near each other belong together.
//   In:  r3 points {+0 how many groups, +2 how many points, then 20 bytes for each, +14 its group}; f1 how near
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(820D0840, points_group_by_distance, {
    uint32_t points = ctx.r3.u32, result = points;
    const double distance = ctx.f1.f64;
    int32_t count = Short(points + 2);
    // The original only has room for 256 points. With more it overwrites its own part of the stack, and what comes
    // out depends on what was there: so let it do that itself
    if (count > 256)
        return std::nullopt;
    Store16(points, 0);
    // 0xFFFF is "in no group yet"
    for (int32_t i = 0; i < count; ++i)
        Store16(points + 14 + uint32_t(i) * 20, 0xFFFF);
    GuestFrame frame(ctx, base, 80);
    uint32_t bits = frame.Address(0);
    for (int32_t i = 0; i < Short(points + 2); ++i)
    {
        if (Load16(points + 14 + uint32_t(i) * 20) != 0xFFFF)
            continue;
        // The first point without a group begins a new one
        uint32_t group = Load16(points);
        Store16(points, group + 1);
        ctx.f1.f64 = distance;
        // r4: the entry one only the first time, then what the callee left (the original never sets it again)
        result = Call(ctx, base, circles_find_connected, points, ctx.r4.u32, uint32_t(i), bits);
        for (int32_t j = 0; j < Short(points + 2); ++j)
        {
            // And takes all with it that are near. >> 5 picks the word (32 bits in each), & 31 the bit
            if ((Load32(bits + uint32_t(j >> 5) * 4) & (1u << (j & 31))) != 0)
                Store16(points + 14 + uint32_t(j) * 20, group);
        }
    }
    return result;
})

// Gives how an object moves and turns, as seen from what carries it: somebody who stands on a moving ship doesn't
// move.
//   In:  r3 object; r4 and r5 where to put movement and turning, or 0; r6 and r7 where to put what the carrier
//        adds, or 0
//   Out: r3 = 1 when something carries it, else 0
// (name unconfirmed)
H3_REPLACE_INT(82129C18, object_get_relative_velocities, {
    uint32_t object = ctx.r3.u32, first = ctx.r6.u32, second = ctx.r7.u32;
    const uint32_t velocities[] = {ctx.r4.u32, ctx.r5.u32};
    GuestFrame frame(ctx, base, 96);
    // Begin with 0
    uint32_t b = frame.Address(0), a = frame.Address(16), center = frame.Address(32);
    Copy(a, 0x8203AA90, 12);  // (0, 0, 0)
    Copy(b, 0x8203AA90, 12);
    Call(ctx, base, object_get_velocities, object, velocities[0], velocities[1]);
    Call(ctx, base, object_get_center_of_mass, object, center);
    // How does the carrier move at the object's middle?
    uint32_t result = Call(ctx, base, object_early_mover_transform_point, object, center, a, b, 1u, 0u);
    if (True(result))
    {
        ppc::FlushModeOff flushModeOff(ctx);
        for (uint32_t velocity : velocities)
        {
            for (uint32_t i = 0; velocity != 0 && i < 12; i += 4)
                // Take that away
                StoreFloat(velocity + i, Single(Real(velocity + i) - Real(b + i)));
        }
    }
    if (first != 0)
        Copy(first, a, 12);
    if (second != 0)
        Copy(second, b, 12);
    return result;
})

// Whether an object has to do with a player: they are it, sit in it, or are what it is attached to.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820F1820, object_involves_player, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    // 4099 is the bits of all unit types; only those can be a player's body
    uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, object, 4099u);
    if (unit != 0 && Load32(unit + 380) != kNone)
        return 1;
    // Everything that is attached to it: the function calls itself for each
    for (uint32_t child = Load32(data + 12); child != kNone;)
    {
        uint32_t element = Data(ctx, child);
        if (True(Call(ctx, base, object_involves_player, child)))
            return 1;
        child = Load32(element + 8);
    }
    // Everything it is attached to
    for (uint32_t parent = Load32(data + 16); parent != kNone;)
    {
        uint32_t element = Data(ctx, parent);
        unit = Call(ctx, base, object_try_and_get_and_verify_type, parent, 4099u);
        if (unit != 0 && Load32(unit + 380) != kNone)
            return 1;
        parent = Load32(element + 16);
    }
    uint32_t type = objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(data + 154))));
    // A weapon or equipment that belonged to a player remembers that
    return (type & 12) != 0 && (Load8(data + 352) & 2) != 0 ? 1u : 0u;
})

// Whether a player is the monitor in Forge now, who edits the map. Also gives what they hold.
//   In:  r3 player, or NONE; r4 where to put the object they hold, or 0; r5 where to put one more number, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A08C0, player_is_forge_monitor, {
    uint32_t player = ctx.r3.u32, out = ctx.r4.u32, second = ctx.r5.u32;
    if (player == kNone)
        return 0;
    // Is one of the ten kinds of multiplayer games played?
    uint32_t engine = objects::TlsSlot(ctx, tls::kGameEngineGlobals), index = Load32(engine + 0x13D4C), options = objects::TlsSlot(ctx,
        tls::kGameGlobals) + 16;
    if (int32_t(index) < 1 || int32_t(index) > 10 || Load32(kGameEngines + index * 4) == 0)
        return 0;
    if (Load32(options) != 2 || True(Call(ctx, base, player_is_waiting, player)))
        return 0;
    // Kind 5 is Forge
    if (Load32(options) != 2 || int16_t(Load32(options + 552)) != 5)
        return 0;
    uint32_t hasStartingCharacter = Call(ctx, base, player_has_starting_character, player);
    if (True(hasStartingCharacter) && out != 0)
    {
        // Find the entry of what they hold (84 bytes each)
        uint32_t choice = Load32(engine + ((player & 0xFFFF) + 14438) * 4);
        Store32(out, choice != kNone ? Load32(engine + choice * 84 + 428) : kNone);
    }
    if (second != 0 && Load32(objects::TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((player & 0xFFFF) + 29) * 4) != kNone)
        Store32(second, Load32(engine + ((player & 0xFFFF) + 14614) * 4));
    return hasStartingCharacter;
})

// Has an actor move, facing where it goes or where it is told to.
//   In:  r3 actor; r4 object; r5 and r7 passed on; r6 direction, or 0
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(820BACC8, actor_move_along_direction, {
    uint32_t handle = ctx.r3.u32, object = ctx.r4.u32, a = ctx.r5.u32, given = ctx.r6.u32, b = ctx.r7.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 80);
    uint32_t direction = frame.Address(0);
    // Which direction? The first of these that is there: its way, where it dodges to, what it wants to look at, the
    // one that is given, or straight ahead
    if ((Load16(actor + 1726) & 2) != 0)
        Copy(direction, actor + 1768, 12);
    else if ((Load32(actor + 1720) & 2) != 0)
        Copy(direction, actor + 2068, 12);
    else if (Short(actor + 1512) < 3
        || !True(Call(ctx, base, actor_get_direction_to_goal, actor + 1516, handle, 1u, 0u, direction, 0u, 0u))) Copy(direction,
        given != 0 ? given : actor + 940, 12);
    const double none = Real(0x8202251C);  // 0.0
    // Flat, and one long
    StoreFloat(direction + 8, none);
    Call(ctx, base, vector3d_normalize, direction);
    // It pointed straight up or down: then straight ahead
    if (ctx.f1.f64 == none)
        Copy(direction, actor + 940, 12);
    ctx.f1.f64 = Real(0x820221FC);
    return Call(ctx, base, actor_fly_turn_toward, handle, object, direction, 0u, a, b);
})

// Works out where a sound comes from now that belongs to an object, and in which direction it goes.
//   In:  r3 sound {+4 definition, +68 object, +76 marker, +124 the result: position, +136 a point in front, +164
//        forward,
//        +176 up}; r4 a place that is known {position, forward, up}
//   Out: r3 = 1, or 0 when it can't be heard there
// (name unconfirmed)
H3_REPLACE_INT(8210FDD0, sound_source_update_place, {
    uint32_t source = ctx.r3.u32, place = ctx.r4.u32, object = Load32(source + 68), result = 1;
    // It belongs to nothing
    if ((object == kNone ? Load32(source + 80) : object) == kNone)
        return 1;
    uint32_t flags = Load32(objects::RawTagAddress(Load32(source + 4)));
    // Its definition says that it doesn't have a direction
    if ((flags & 4) == 0)
        return 1;
    // It is always at the place that is known; otherwise at the object's marker
    if ((flags & 0x80) == 0)
    {
        if (object != kNone)
        {
            uint32_t marker = Call(ctx, base, object_get_attachment_marker, object, uint32_t(Load16(source + 76)));
            if (!True(Call(ctx, base, first_person_find_place, object, marker, source + 124, source + 164, source + 176)))
                result = 0;
        }
    }
    else
    {
        Copy(source + 124, place, 12);
        Copy(source + 164, place + 12, 12);
        Copy(source + 176, place + 24, 12);
    }
    // The second point is one step further, in the direction that the source looks
    ppc::FlushModeOff flushModeOff(ctx);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(source + 136 + i, Single(Real(source + 124 + i) + Real(source + 164 + i)));
    // "Up" has to stand straight on "forward"
    Call(ctx, base, vector3d_orthonormalize_against, source + 164, source + 176);
    return result;
})

// Repeats up to five things again and again, with a pause that is different each time (dust that falls from a
// cave's roof...).
//   In:  nothing (120 bytes for each, +4 ticks until it ends, +6 ticks to wait, +112 and +116 least and most
//        seconds)
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(820AD6A0, ambient_effects_update, {
    uint32_t result = ctx.r3.u32;
    for (uint32_t i = 0; i < 5; ++i)
    {
        uint32_t effect = objects::TlsSlot(ctx, tls::kSwarmSpawners) + i * 120;
        // Not in use, or done
        if ((Load16(effect + 8) & 1) == 0 || Short(effect + 4) <= 0)
            continue;
        // One tick less to wait
        Store16(effect + 6, Load16(effect + 6) - 1);
        // The pause is over: do it once more
        if (Short(effect + 6) <= 0)
        {
            result = Call(ctx, base, swarm_source_spawn, i);
            ppc::FlushModeOff flushModeOff(ctx);
            // Choose the next pause: a random number between the two, in ticks
            double least = Real(effect + 112), range = Single(Real(effect + 116) - least);
            double random = Single(double(Random16(ctx)) * Real(0x82000B34));  // 1 / 65535
            double seconds = Single(random * range + least), ticks = double(Short(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
            Store16(effect + 6, uint32_t(objects::TruncateToInt32(Single(seconds * ticks + Real(0x82022DC0)))));  // 0.5
        }
        // The time until it ends goes down every tick, also while it waits
        Store16(effect + 4, Load16(effect + 4) - 1);
        // The time is up: stop it
        if (Short(effect + 4) <= 0)
            result = Call(ctx, base, swarm_target_end, i);
    }
    return result;
})

// Gives which areas of the level the players can see, all together.
//   In:  r3 where to put the areas, one bit each (512 bytes); r4 1 to begin at the cameras, 0 at the players'
//        bodies
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(820D5478, players_get_visible_clusters, {
    uint32_t out = ctx.r3.u32, cameras = ctx.r4.u32, count = 0, player;
    GuestFrame frame(ctx, base, 608);
    // Set up a cursor over all players on the stack
    uint32_t iterator = frame.Address(4), list = frame.Address(16), bits = frame.Address(48);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, tls::kPlayers));
    while ((player = Call(ctx, base, data_iterator_next, iterator)) != 0)
    {
        if (!True(cameras))
        {
            // In which area is each?
            Store16(list + count++ * 2, Load16(player + 36));
            continue;
        }
        uint32_t handle = Load32(iterator + 4);
        // A player can have several cameras
        for (uint32_t i = Call(ctx, base, user_first_controller_get, handle); i != kNone; i = Call(ctx, base, player_next_user_get,
            handle, i)) Store16(list + count++ * 2, Load16(objects::TlsSlot(ctx, tls::kObservers) + i * 968 + 284));
    }
    uint32_t result = Call(ctx, base, memory_fill, out, 0u, 512u);
    for (uint32_t i = 0; i < count; ++i)
    {
        uint32_t cluster = list + i * 2;
        // Outside of the level
        if (Load8(cluster) == 255)
            continue;
        // The level knows what can be seen from each area: add it
        Call(ctx, base, cluster_get_visible_through_doors, uint32_t(Load16(cluster)), bits);
        result = Call(ctx, base, bit_vector_4096_or, out, bits, out);
    }
    return result;
})

// Notes when an actor should next look at something it knows, and maybe lets it do so now.
//   In:  r3 actor; r4 what it knows; r5 1 to wait a random time, 0 for no more waiting; r6 1 to go on with it at
//        once
//   Out: r3 is what the last function left, or the actor
// (name unconfirmed)
H3_REPLACE_INT(820C80F0, actor_prop_set_next_look, {
    uint32_t actor = ctx.r3.u32, prop = ctx.r4.u32, update = ctx.r6.u32, reference = TlsElement(ctx, tls::kPropReferences, prop, 60);
    uint32_t handle = Load32(reference + 20);
    if (handle == kNone)
        return actor;
    uint32_t tracking = TlsElement(ctx, tls::kTrackings, handle, 256);
    // Nothing is known about where it is
    if (tracking == 0 || tracking + 116 == 0)
        return actor;
    if (True(ctx.r5.u32))
    {
        if (objects::LoadS8(reference + 28) >= 1)
        {
            ppc::FlushModeOff flushModeOff(ctx);
            uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
            // Between two and four or so seconds, in ticks, from now on
            double random = Single(double(Random16(ctx)) * Real(0x82000B34));  // 1 / 65535
            double seconds = Single(random * Real(0x820242D8) + Real(0x82024264));  // 2.0; 5.0
            double ticks = Single(seconds * double(Short(time + 4)) + Real(0x82022DC0));
            Store32(tracking + 176, uint32_t(objects::TruncateToInt32(ticks)) + Load32(time + 12));
        }
    }
    else
        Store32(tracking + 176, kNone);
    return True(update) ? Call(ctx, base, actor_update_prop_importance, actor, prop) : actor;
})
