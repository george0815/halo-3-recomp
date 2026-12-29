// More small functions from many places: what actors do in vehicles and near them, pairs of bodies in the physics, colours of
// armour, ragdolls (dead bodies), the lobby, beams, saves on Xbox Live, groups of actors, connections, drawing.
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
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82087C20, record_flags_predicate);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(820C1638, animation_channel_is_first);
H3_GAME_FUNCTION(820D76B8, object_get_animation_channel);
H3_GAME_FUNCTION(8211C330, hash_table_add);
H3_GAME_FUNCTION(82131C80, game_globals_get_color);
H3_GAME_FUNCTION(82164458, object_get_node_mask_first);
H3_GAME_FUNCTION(82189498, text_drawer_prepare);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(82189A10, text_draw);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(821E1160, film_file_close);
H3_GAME_FUNCTION(8221F888, object_definition_visit_permutation);
H3_GAME_FUNCTION(8221F9C0, object_definition_visit_variant);
H3_GAME_FUNCTION(82244198, wide_string_copy_48);
H3_GAME_FUNCTION(8224A688, session_is_established);
H3_GAME_FUNCTION(82258890, body_chains_make);
H3_GAME_FUNCTION(82258DE0, body_joints_make);
H3_GAME_FUNCTION(8225A160, object_get_node_body_map);
H3_GAME_FUNCTION(822870A0, keyed_table_find);
H3_GAME_FUNCTION(82287140, hash_table_remove);
H3_GAME_FUNCTION(822AE1F8, resource_cache_end_use);
H3_GAME_FUNCTION(822AE338, resource_cache_unload);
H3_GAME_FUNCTION(822AE850, resource_half_release);
H3_GAME_FUNCTION(822B7730, beam_submit);
H3_GAME_FUNCTION(82300598, script_values_refresh);
H3_GAME_FUNCTION(82300688, hud_cached_values_set_source);
PPC_EXTERN_FUNC(sub_82318A80);  // object_move_and_tell
H3_GAME_FUNCTION(8231C9E8, object_set_208_and_tell);
H3_GAME_FUNCTION(82335A70, object_attachment_remove);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
PPC_EXTERN_FUNC(sub_8238B4E8);  // perched_unit_choose_animation
PPC_EXTERN_FUNC(sub_8238B5D8);  // biped_update_turn_side
H3_GAME_FUNCTION(8239D880, multiplayer_color_get);
H3_GAME_FUNCTION(8239F290, simulation_world_flag_get);
H3_GAME_FUNCTION(823A0350, network_session_begin_end);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823AA2C0, shared_objects_collect);
H3_GAME_FUNCTION(823AF0D0, table384_new);
H3_GAME_FUNCTION(823C6020, online_session_timeout_check);
H3_GAME_FUNCTION(823C6108, network_saves_retry);
H3_GAME_FUNCTION(823C6AA8, user_statistics_take_answer);
H3_GAME_FUNCTION(823C6FF8, record_block_clear_end);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823D16C8, party_status_get_text_index);
H3_GAME_FUNCTION(823D1EC8, shared_thing_make_for_entry);
H3_GAME_FUNCTION(823D9E28, connection_answer);
H3_GAME_FUNCTION(824084B8, user_statistics_query_get_state);
H3_GAME_FUNCTION(82409838, shared_object_set_up);
H3_GAME_FUNCTION(82455A58, text_letters_draw);
H3_GAME_FUNCTION(82464F60, beam_draw);
H3_GAME_FUNCTION(8246CB28, session_get_menu_state);
H3_GAME_FUNCTION(8246DDD8, session_get_active);
H3_GAME_FUNCTION(824932C8, text_replace_special_characters);
H3_GAME_FUNCTION(825545D8, clump_member_position_average);
H3_GAME_FUNCTION(825547E0, actors_choose_clumps);
H3_GAME_FUNCTION(82554A20, actor_groups_remove_left_over);
H3_GAME_FUNCTION(8255C048, creature_choose_whom_to_follow);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp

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

    void Copy12(uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(to + i, Load32(from + i));
    }

    // The system's clock, or the held one while its flag is on.
    uint32_t ClockNow(PPCContext& ctx, uint8_t* base, h3::native::GuestFunction clock)
    {
        // A fixed time can be set for a whole frame, so that everybody sees the same
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, clock);  // whether the time is stopped; +4 the time then
    }

    // The handle of the resource that a half belongs to. A resource has two halves, with the numbers 2 * n and 2 * n + 1; their handles
    // have the other salt number (all bits turned around)
    uint32_t ResourceOfHalf(uint32_t handle)
    {
        // A handle's upper half is a number that says how old it is, the lower half says which element
        return 0x80000000u | ((~(handle >> 16) & 0x7FFF) << 16) | ((handle >> 1) & 0x7FFF);
    }
}

// Whether an actor in a vehicle takes cover, because an enemy who is near sees the vehicle's weak rear.
//   In:  r3 actor {+940 where it looks, +1196 its target}; r4 the state of the cover behavior {+12 and +13 how, +16 which
//        impulse it comes from}
//   Out: r3 = 66 (self_preservation, which leads to cover), or NONE
// (name from the game's own list of behaviors: "exposed_rear_cover_impulse")
H3_REPLACE_INT(8253CA48, impulse_exposed_rear_cover, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t out = ctx.r4.u32, actor = Actor(ctx, ctx.r3.u32), target = Load32(actor + 1196);
    if (target == kNone || True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
        return kNone;
    uint32_t reference = TlsElement(ctx, tls::kPropReferences, target, 60), handle = Load32(reference + 20);
    if (handle == kNone)
        return kNone;
    // What is known about the target
    uint32_t state = TlsElement(ctx, tls::kTrackings, handle, 256), known = state + 116;
    if (state == 0 || known == 0)
        return kNone;
    // Too far away, or it hasn't been known for long enough
    if (!(Real(reference + 52) < Real(0x82032900)) || Short(known + 2) < 10)  // 20.0
        return kNone;
    // How much do the two directions agree?
    double dot = Single(Real(known + 44) * Real(actor + 944));
    dot = Single(Real(known + 48) * Real(actor + 948) + dot);
    dot = Single(Real(actor + 940) * Real(known + 40) + dot);
    if (!(dot < Real(0x8273A1C0)))
        return kNone;
    // Yes. Note why: because of this impulse, number 113
    Store8(out + 12, 4);
    Store8(out + 13, 8);
    Store16(out + 16, behaviors::kExposedRearCoverImpulse);
    return behaviors::kSelfPreservation;
})

// Lets go of one half of a resource (a picture, a sound ..) whose data goes out of the memory: nobody can use it any more.
//   In:  r3 the control of the cache for resources; r4 the handle of the half; r5 where the tables for the users are {.., +16, +20}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822AE850, resource_half_release, {
    uint32_t control = ctx.r3.u32, handle = ctx.r4.u32, tables = ctx.r5.u32, index = handle & 0xFFFF;
    GuestFrame frame(ctx, base, 64);
    // Fill in a record about the half and its resource on the stack
    uint32_t record = frame.Address(0), halves = Load32(Load32(control + 8) + 68);
    Store32(record + 12, control + 80);
    Store32(record, handle);
    Store8(record + 9, Load8(control + 93));
    Store32(record + 20, Load32(control + 76));
    Store32(record + 16, halves + index * 8);
    Store8(record + 8, handle >> 31);
    Store32(record + 4, ResourceOfHalf(handle));
    // >> 5 picks the word (32 bits in each), & 31 the bit
    uint32_t bit = 1u << (index & 31);
    if (True(Call(ctx, base, record_flags_predicate, record)))
    {
        // It isn't one of those that are waited for any more
        uint32_t word = Load32(control + 52) + (index >> 5) * 4;
        Store32(word, Load32(word) & ~bit);
    }
    // And it isn't in use any more
    uint32_t itsTables = Load32(tables), used = Load32(itsTables + 20) + (index >> 5) * 4;
    Store32(used, Load32(used) & ~bit);
    uint32_t entry = Load32(itsTables + 16) + index * 8;
    Store32(entry, kNone);
    Store32(entry + 4, kNone);
    // End its use, and undo what was done to its data when it was loaded
    Call(ctx, base, resource_cache_end_use, control, handle);
    return Call(ctx, base, resource_cache_unload, control, handle);
})

// Gives the four colours of a player's armour. When it belongs to a team, the first two are the team's.
//   In:  r3 object, or NONE; r5 the three colours that are chosen, a number each; r6 where to put all four
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(8239D920, object_get_change_colors, {
    uint32_t object = ctx.r3.u32, choices = ctx.r5.u32, out = ctx.r6.u32, color = 0;
    GuestFrame frame(ctx, base, 32);
    // The game's globals have a list of colours. Only the first three are chosen: the fourth is always the first colour
    // of that list, whatever number the player has for it
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t choice = i < 3 ? uint32_t(int32_t(int8_t(Load8(choices + i)))) : 0;
        color = Call(ctx, base, game_globals_get_color, frame.Address(0), choice);
        Copy12(out + i * 12, color);
    }
    for (uint32_t i = 0; i < 2 && object != kNone; ++i)
    {
        color = Call(ctx, base, multiplayer_color_get, frame.Address(0), object);
        Copy12(out + i * 12, color);
    }
    return color;
})

// Whether a movement that a unit does (reloading, throwing, ...) keeps it from doing something else.
//   In:  r3 unit; r4 the movement {+4 animation, +26 whether it counts}; r5 which hand; r6 1 with a weapon in each
//        hand; r7
//        1 when the weapon can decide
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823557A8, unit_stimulus_is_active, {
    uint32_t unit = ctx.r3.u32, stimulus = ctx.r4.u32, index = ctx.r5.u32;
    bool dual = True(ctx.r6.u32), weapon = True(ctx.r7.u32);
    // Nothing plays, or it has begun only now
    if (Load32(stimulus) == kNone || Load32(stimulus + 8) == kNone || Load8(stimulus + 26) == 0
        || True(Call(ctx, base, animation_channel_is_first, stimulus))) return 0;
    uint32_t kind = Load32(stimulus + 4);
    if (kind >= 84)
        return 1;
    // A table says for each kind whether it does
    uint32_t flags = Load16(0x8273CD88 + kind * 8 + 6);
    if ((flags & 8) == 0 || ((flags & 0x10) != 0 && dual))
        return 0;
    if (!weapon || !dual)
        return 1;
    // Some weapons allow it
    return (Load16(Call(ctx, base, object_get_animation_channel, unit, index) + 48) & 0x10) != 0 ? 0u : 1u;
})

// Ends the physics of a dead body when it lies still, or has been dead for 10 seconds.
//   In:  r3 ragdoll {+3 how many parts, +4 the parts (196 bytes each), +6280 the biped}
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8236C5E0, ragdoll_check_rest, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t handle = ctx.r3.u32, ragdoll = TlsElement(ctx, tls::kMuffins, handle, 6288), unit = Load32(ragdoll + 6280);
    bool rest = false;
    if (unit != kNone)
    {
        uint32_t header = Header(ctx, unit), data = Load32(header + 12), time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        if (Load8(header + 3) == 0 && (Load32(data + 276) & 4) != 0)
        {
            // How long has it been dead? Ticks times seconds per tick
            double ticks = Single(double(int32_t(Load32(time + 12) - Load32(data + 168))));
            rest = Single(ticks * Real(time + 8)) > Real(0x82022850);  // 10.0
        }
    }
    if (!rest)
    {
        rest = true;
        // Do all parts lie still?
        for (uint32_t i = 0; i < Load8(ragdoll + 3) && rest; ++i)
            rest = (Load8(ragdoll + 4 + i * 196) & 4) != 0;
    }
    return rest ? Call(ctx, base, object_attachment_remove, unit, handle, 1u) : handle;
})

// Tells whether the match or the mission that the lobby has chosen can begin, and why not.
//   In:  r3 where to put the problem, or 0; r4 where to put which players have it (one bit for each), or 0
//   Out: r3 = what the lobby does; see game/start_status.h for it and for the problems
// (name unconfirmed)
H3_REPLACE_INT(8246CBE0, lobby_get_start_status, {
    uint32_t first = ctx.r3.u32, second = ctx.r4.u32, state = 0, value = 0, kind = 0;
    GuestFrame frame(ctx, base, 32);
    uint32_t found = frame.Address(0);
    uint32_t mode = Call(ctx, base, session_get_menu_state);
    Store32(found, 0);
    if (mode != 0 && True(Call(ctx, base, session_get_active, found)))
    {
        uint32_t session = Load32(found), known = session + 20232 + 0x60838;
        // Not ready yet
        if (mode == 2)
        {
            if ((Load32(known + 40) & 1) != 0)
            {
                state = Load32(known + 44);
                value = Load32(known + 48);
                kind = Load16(known + 52);
                // Only the host can be in state 5; for the others it is 2
                if (state == 5 && (Load32(session + 40) == kNone || Load32(session + 44) != Load32(session + 19092)))
                    state = 2;
            }
        }
        else
            state = 1;
    }
    if (first != 0)
        Store32(first, value);
    if (second != 0)
        Store32(second, kind);
    return state;
})

// Whether somebody with another controller can join in at this console.
//   In:  r3 controller, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8246D040, controller_can_join, {
    uint32_t controller = ctx.r3.u32, joined = 0;
    GuestFrame frame(ctx, base, 16);
    uint32_t found = frame.Address(0);
    // The lobby is busy
    if (True(Call(ctx, base, session_get_active, found)) && Call(ctx, base, party_status_get_text_index, Load32(found)) != 0)
        return 0;
    int32_t most = int32_t(Load32(kMostPlayersOfConsole));
    // Is there room for one more, or is it here already?
    for (uint32_t i = 0; i < 4; ++i)
    {
        if (Load8(kInputIsThere + i) == 0)
            continue;  // nobody is there
        if (uint32_t(Short(kUserPlayer + i * 2512)) == controller)
            break;
        if (int32_t(++joined) > most)
            return 0;
    }
    if (controller == kNone)
        return 1;
    // Not while they are being signed in
    return Load32(kOwnUsers + controller * 392) != 1 ? 1u : 0u;
})

// Gives an actor a place to shoot from. Only one actor can have each place; who had it before loses it.
//   In:  r3 actor {+1488 its present place}; r4 the new place
//   Out: r3 is what the last function left, or the actor
// (name unconfirmed)
H3_REPLACE_INT(82562508, actor_take_firing_position, {
    uint32_t handle = ctx.r3.u32, style = ctx.r4.u32, actor = Actor(ctx, handle), result = handle;
    constexpr uint32_t kDefault = 0x8272D274;  // "none", as a place to shoot from
    GuestFrame frame(ctx, base, 80);
    uint32_t holder = frame.Address(0), own = frame.Address(16);
    Store32(own, handle);
    // Give back the one it had. The default means "none"
    if (Load32(actor + 1488) != Load32(kDefault))
        result = Call(ctx, base, hash_table_remove, objects::TlsSlot(ctx, tls::kActorFiringPositions), Load32(actor + 1488));
    if (style != Load32(kDefault))
    {
        uint32_t table = objects::TlsSlot(ctx, tls::kActorFiringPositions);
        Store32(holder, kNone);
        // Has somebody else got it?
        uint32_t entry = Call(ctx, base, keyed_table_find, table, style);
        if (entry != 0)
            Call(ctx, base, memory_copy, holder, entry + 12, Load32(table + 40));
        if (entry != 0 && Load32(holder) != kNone)
        {
            // Yes: now that one has none, and this one gets the entry
            Store32(Actor(ctx, Load32(holder)) + 1488, Load32(kDefault));
            table = objects::TlsSlot(ctx, tls::kActorFiringPositions);
            result = Call(ctx, base, keyed_table_find, table, style);
            if (result != 0)
                result = Call(ctx, base, memory_copy, result + 12, own, Load32(table + 40));
        }
        else
            // No: make a new entry
            result = Call(ctx, base, hash_table_add, objects::TlsSlot(ctx, tls::kActorFiringPositions), style, own);
    }
    Store32(actor + 1488, style);
    Store8(actor + 1508, 0);
    return result;
})

// Finds the main part of an object's physics body, and connects all parts with each other: first the chains, then the joints.
//   In:  r3 body {+8 object, +12 and +13 the result: part and bone, +32 its parts (72 bytes each), +36 how many}; r4
//        the physics model
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82257BD0, body_parts_connect, {
    uint32_t query = ctx.r3.u32, model = ctx.r4.u32;
    int32_t count = int32_t(Load32(query + 36)), lowest = INT32_MAX;
    Store8(query + 12, kNone);
    Store8(query + 13, kNone);
    for (int32_t i = 0; i < int32_t(Load32(query + 36)); ++i)
    {
        uint32_t part = Load32(query + 32) + uint32_t(i) * 72 + 12;
        // It has no shape
        if (int32_t(Load32(part + 4)) <= 0)
            continue;
        int32_t region = int8_t(Load8(Load32(part)));
        // Which bone does it belong to? The lowest number is nearest to the root; -1 is none at all
        int32_t node = Short(Load32(Load32(model + 72) + 92) + uint32_t(region * 176));
        if (node != -1 && node >= lowest)
            continue;
        Store8(query + 12, uint32_t(i));
        Store8(query + 13, uint32_t(node));
        if (node == -1)
            break;
        lowest = node;
    }
    // Flag 0x40: it is one piece that doesn't move with any bone
    uint32_t flags = Load32(query + 4);
    Store32(query + 4, count == 1 && Load8(query + 13) == 255 ? flags | 0x40 : flags & ~0x40u);
    GuestFrame frame(ctx, base, 288);
    // Gather which bone moves which part, on the stack
    uint32_t state = frame.Address(0);
    Call(ctx, base, object_get_node_body_map, state, Load32(query + 8));
    Call(ctx, base, body_chains_make, query, model, state);
    return Call(ctx, base, body_joints_make, query, model, state);
})

// Works out how a beam looks now, point by point.
//   In:  r3 beam {+8 its points, +16 place}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822B7608, beam_update_profiles, {
    uint32_t beam = ctx.r3.u32, location = TlsElement(ctx, tls::kBeams, Load32(beam + 16), 48);
    GuestFrame frame(ctx, base, 96);
    // Its numbers can depend on others (age, distance...). A record on the stack keeps those that are known
    uint32_t state = frame.Address(0);
    StoreFloat(state + 56, Real(0x8202251C));  // 0.0
    Store32(state, 0);
    Store32(state + 4, 0);
    Store32(state + 8, 0);
    Store32(state + 60, 2048);
    Store32(state + 64, Load32(0x828C442C));
    Call(ctx, base, hud_cached_values_set_source, state, TlsElement(ctx, tls::kBeamSystems, Load32(location + 8), 44));
    // Work out only what has changed
    if (location != Load32(state + 4))
    {
        Store32(state + 4, location);
        Call(ctx, base, script_values_refresh, state, 0u);
    }
    if (beam != Load32(state + 8))
    {
        Store32(state + 8, beam);
        Store32(state + 60, Load32(state + 60) & ~0x60u);
        Call(ctx, base, script_values_refresh, state, 96u);
    }
    // << 4 multiplies by 16, the size of an entry
    uint32_t profile = Load32(objects::TlsSlot(ctx, tls::kBeamGpu) + 68) + ((Load32(beam + 8) << 4) & 0x000FFFF0);
    return Call(ctx, base, beam_draw, profile, state);
})

// Shows a new text in the menu, if there is one and it has changed.
//   In:  r3 the text's element {+4 flags, +92 the text it shows, +188 the new one}; r4 owner
//   Out: r3 is what the last function left, or the element
// (name unconfirmed)
H3_REPLACE_INT(8248DBF0, short_text_widget_update, {
    uint32_t widget = ctx.r3.u32, owner = ctx.r4.u32, next = widget + 188;
    // There is no new one
    if (Load16(next) == 0)
        return widget;
    GuestFrame frame(ctx, base, 400);
    uint32_t lock = frame.Address(0), text = frame.Address(16), parser = frame.Address(112);
    uint32_t result = Call(ctx, base, ustrncpy, text, next, 48u);
    // The text has places for names or numbers: fill them in
    if ((Load32(widget + 4) & 0x10) != 0)
    {
        result = Call(ctx, base, text_replace_special_characters, owner, text, 48u);
        if (!True(result))
            return result;
    }
    result = Call(ctx, base, game_wcsncmp, widget + 92, text, 48u);
    // The same as before
    if (result == 0)
        return 0;
    Call(ctx, base, text_drawer_prepare, parser);
    // A C++ object begins with the address of its table of functions
    Store32(parser, 0x8204AE58);
    Call(ctx, base, font_lock_holder_create, lock);
    // Can the text be understood? Then show it
    if (True(Call(ctx, base, text_draw, parser, lock, text, Load32(widget + 12))))
        Call(ctx, base, wide_string_copy_48, widget + 92, text);
    Store32(lock, 0x820010B0);
    return Call(ctx, base, font_lock_release, lock + 4);
})

// Puts all beams of an effect into the list of things to draw, if this player can see them.
//   In:  r3 effect {+20 its first place, +26 who can see it, +27 whose first-person view it is in, one bit each}; r4
//        player; r5 which step of drawing
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(822B6EC8, beam_effect_submit, {
    uint32_t effect = ctx.r3.u32, user = ctx.r4.u32, view = Load8(effect + 26), result = effect;
    uint32_t mask = (user & 0x20) != 0 ? 0u : 1u << (user & 31);
    // Is it in this player's own view (on their weapon)?
    bool own = (uint32_t(int32_t(int8_t(Load8(effect + 27)))) & mask) != 0;
    // 1: only for them; 2: only for all others
    if ((view == 1 && !own) || (view == 2 && own) || ctx.r5.u32 != 1)
        return result;
    uint32_t kind = own && view != 0 ? 1 : 0;
    // All places, and all beams at each
    for (uint32_t handle = Load32(effect + 20); handle != kNone;)
    {
        uint32_t location = TlsElement(ctx, tls::kBeams, handle, 48);
        // The lowest flag says which of the two kinds this place is
        if ((Load32(location + 16) & 1) == kind)
        {
            // The beams are a linked list: +4 is the next one
            for (uint32_t beam = Load32(location + 12); beam != kNone;)
            {
                uint32_t element = TlsElement(ctx, tls::kBeamsSecond, beam, 52);
                result = Call(ctx, base, beam_submit, element);
                beam = Load32(element + 4);
            }
        }
        handle = Load32(location + 4);
    }
    return result;
})

// Gives up to four objects a number in the simulation, so that the other consoles learn about them. Only in one
// mode.
//   In:  r3 passed on
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(823AA190, game_mode_objects_attach, {
    uint32_t source = ctx.r3.u32;
    // Not in this mode
    if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) != simulation::kHost)
        return source;
    GuestFrame frame(ctx, base, 128);
    uint32_t count = frame.Address(0), found = frame.Address(16), ids = frame.Address(32);
    Store32(count, 0);
    uint32_t result = Call(ctx, base, shared_objects_collect, source, kNone, 4u, count, ids, found);
    for (int32_t i = 0; i < int32_t(Load32(count)); ++i)
    {
        // Take a new entry, and connect it with the object
        uint32_t object = Load32(found + uint32_t(i) * 4), handle = Call(ctx, base, table384_new);
        Call(ctx, base, object_set_208_and_tell, object, handle);
        Store32(Load32(objects::TlsSlot(ctx, tls::kNetworkEntities) + 68) + ((handle << 4) & 0x000FFFF0) + 8, object);
        result = Call(ctx, base, game_is_playback);
        // Not while a saved film is played
        if (True(result))
            continue;
        result = Call(ctx, base, shared_thing_make_for_entry, Load32(ids + uint32_t(i) * 4), object, handle);
        if (result != kNone)
            result = Call(ctx, base, shared_object_set_up, Load32(Load32(kSimulationWorld) + 4) + 4248, result);
    }
    return result;
})

// Lets go of all resources that lie in one block of memory, because the block will be moved: all addresses in them change.
//   In:  r3 the cache for resources {+108 its control, +116 all halves of resources, +288 a list, +292 which part of it belongs to each block}
//        r4 which block
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8221D818, block_release_resources, {
    uint32_t cache = ctx.r3.u32, itsBlock = (ctx.r4.u32 & 0xFFFF) * 8, result = cache;
    uint32_t count = Load16(Load32(Load32(cache + 292) + 68) + itsBlock + 4);
    for (uint32_t i = 0; i < count; ++i)
    {
        uint32_t first = Load16(Load32(Load32(cache + 292) + 68) + itsBlock + 2);
        uint32_t handle = Load32(Load32(cache + 288) + (first + i) * 4);
        // Each resource has two halves; both have to go
        uint32_t resource = ResourceOfHalf(handle), firstHalf = 0x80000000u | ((~(resource >> 16) & 0x7FFF) << 16) | ((resource << 1) & 0x1FFFE);
        uint32_t halves = Load32(cache + 116), index = firstHalf & 0xFFFF;
        // Is this the second one, and the first one still there? Then let go of that one before it
        if ((handle & 0x80000000) == 0 && firstHalf != kNone && int32_t(index) < int32_t(Load32(halves + 56)))
        {
            int32_t salt = Short(Load32(halves + 68) + Load32(halves + 36) * index);
            if (salt != 0 && salt == int32_t(firstHalf) >> 16)
                Call(ctx, base, resource_half_release, cache + 108, firstHalf, cache + 208);
        }
        result = Call(ctx, base, resource_half_release, cache + 108, handle, cache + 208);
    }
    return result;
})

// Ends the game when the simulation or the session says so.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(823A0550, game_check_end, {
    uint32_t world = Load32(kSimulationWorld);
    uint32_t result = Call(ctx, base, simulation_world_flag_get, world);
    bool end = false;
    if (True(result))
    {
        // In these kinds of worlds somebody else decides
        uint32_t kind = Load32(world + 8);
        end = !h3::native::simulation_world::IsClient(kind);
    }
    uint32_t session = Load8(kLifeCycle) != 0 ? Load32(kLifeCycle + 88) : 0u;  // the network games: whether there are any, +88 the first
    if (session != 0 && Load32(session + 0x679F8) != 0)
    {
        // The session can say it, too
        uint32_t known = session + 20232 + 0x62890;
        if ((Load32(known + 40) & 1) != 0 && Load8(known + 44) != 0)
            end = true;
    }
    if (!end)
        return result;
    Call(ctx, base, film_file_close);
    // 7 is the reason
    return Call(ctx, base, network_session_begin_end, 7u);
})

// Goes on with reading and writing players' data on Xbox Live.
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(823C6208, network_saves_update, {
    Call(ctx, base, online_session_timeout_check);
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t save = kNetworkSavesUsers + i * 2336, state = Load32(save + 48);
        // 0: new; 6: it has failed before
        if (Load8(save) == 0 || (state != 0 && state != 6))
            continue;
        if (state == 6)
        {
            // After several failures wait longer
            int32_t limit = int32_t(int32_t(Load32(save + 60)) > int32_t(Load32(kNetworkSettings + 884)) ? Load32(kNetworkSettings + 892)
                : Load32(kNetworkSettings + 888));
            uint32_t since = Load32(save + 56);
            if (int32_t(ClockNow(ctx, base, system_milliseconds) - since) <= limit)
                continue;
        }
        Store32(save + 48, 1);
    }
    uint32_t result = Call(ctx, base, network_saves_retry);
    for (uint32_t i = 0; i < 4; ++i)
    {
        uint32_t save = kNetworkSavesUsers + i * 2336, state = Load32(save + 48);
        // 2 and 5: something was asked for. Has it come?
        if (Load8(save) == 0 || (state != 2 && state != 5))
            continue;
        result = Call(ctx, base, user_statistics_query_get_state, i);
        // Yes: read it. 1 is "not yet", all others are failures
        if (result == 2)
            result = Call(ctx, base, user_statistics_take_answer, i);
        else if (result != 1)
            result = Call(ctx, base, record_block_clear_end, i);
    }
    return result;
})

// Updates all clumps (groups of actors near each other): are they still in use, and where is their middle?
//   In:  nothing
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(825544A8, actor_clumps_update, {
    uint32_t globals = objects::TlsSlot(ctx, tls::kAiGlobals);
    GuestFrame frame(ctx, base, 64);
    uint32_t iterator = frame.Address(4);
    // The AI is on: set up a cursor over all clumps on the stack
    if (Load8(globals + 1) != 0)
    {
        Store32(iterator + 8, kNone);
        Store32(iterator + 4, kNone);
        Store32(iterator, objects::TlsSlot(ctx, tls::kClumps));
    }
    while (Load8(globals + 1) != 0)
    {
        uint32_t found = Call(ctx, base, data_iterator_next, iterator);
        if (found == 0)
            break;
        uint32_t handle = Load32(iterator + 4);
        // It isn't in use
        if (Load8(found + 36) == 0)
            continue;
        uint32_t clump = TlsElement(ctx, tls::kClumps, handle, 264);
        if (Load8(clump + 36) != 0)
        {
            bool active = false;
            // Is any of its actors awake?
            for (uint32_t actor = Load32(clump + 32); actor != kNone && !active;)
            {
                // One is enough; else go on to the next one in the clump
                uint32_t element = Actor(ctx, actor);
                active = Load8(element + 9) != 0;
                actor = Load32(element + 112);
            }
            // Note when the clump was awake the last time
            uint32_t now = Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12);
            if (!active)
                Store8(clump + 36, 0);
            Store32(clump + 40, active ? now : now - 1);
        }
        Call(ctx, base, clump_member_position_average, handle);
    }
    Call(ctx, base, actors_choose_clumps);
    return Call(ctx, base, actor_groups_remove_left_over);
})

// Lets one creature of a flock have its turn: the one that has waited longest. So each tick has only one to do.
//   In:  r3 flock
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8255C398, swarm_update_next, {
    uint32_t swarm = ctx.r3.u32, longest = kNone;
    int32_t most = 0;
    // Where a creature keeps its values for this
    auto part = [&](uint32_t object) -> uint32_t {
        uint32_t data = Data(ctx, object);
        return Load32(data + 368) == 1 ? data + uint32_t(Short(data + 374)) : 0u;
    };
    for (uint32_t object = Load32(TlsElement(ctx, tls::kFlocks, swarm, 76) + 8); object != kNone;)
    {
        uint32_t state = part(object), next = kNone;
        if (state != 0)
        {
            next = Load32(state + 4);
            // Each one has waited for one tick more
            int32_t waited = int16_t(Load16(state + 20) + 1);
            Store16(state + 20, uint32_t(waited));
            if (waited > most)
            {
                most = waited;
                longest = object;
            }
        }
        object = next;
    }
    if (longest == kNone)
        return swarm;
    // It begins again with 0
    Store16(part(longest) + 20, 0);
    return Call(ctx, base, creature_choose_whom_to_follow, swarm, longest);
})

// Goes through all that a thing looks like now, part by part, so that its shaders can be loaded, say.
//   In:  r3 what to do for each; r4 object, or NONE
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8221FB88, object_visit_what_it_shows, {
    uint32_t visitor = ctx.r3.u32, object = ctx.r4.u32, result = visitor;
    if (object == kNone)
        return result;
    uint32_t data = Data(ctx, object), definition = Load32(data);
    if (definition == kNone)
        return result;
    // 10 bytes for each part of the model; 16 more when it has sets of bits for its bones
    int32_t size = Short(data + 318);
    uint32_t regions = data + uint32_t(Short(data + 320));
    if ((Load32(data + 4) & 0x800) != 0)
        size -= 16;
    int32_t count = size / 10;
    uint32_t chosen = regions + uint32_t(count) * 8;
    // Each part, with the version it shows
    for (int32_t i = 0; i < count; ++i)
        Call(ctx, base, object_definition_visit_permutation, visitor, definition, uint32_t(i),
            uint32_t(int32_t(int8_t(Load8(chosen + uint32_t(i))))));
    GuestFrame frame(ctx, base, 80);
    result = Call(ctx, base, object_get_node_mask_first, object, frame.Address(0));
    if (!True(result))
        return result;
    uint32_t colors = Load32(frame.Address(0));
    // No bones are left out
    if (Load32(colors) == 0 && Load32(colors + 4) == 0)
        return result;
    return Call(ctx, base, object_definition_visit_variant, visitor, definition, uint32_t(int32_t(int8_t(Load8(data + 186)))));
})

// Opens connections to all consoles of a session that it should talk to.
//   In:  r3 session
//   Out: r3 = NONE, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82425F90, network_session_open_channels, {
    uint32_t session = ctx.r3.u32, peers = session + 32;
    // State 0 is "no session"
    if (Load32(session + 0x679F8) == 0)
        return session;
    // Should this console talk to that one? With all while the game runs, otherwise only as a host or while joining
    auto talks = [&](uint32_t peer) {
        if (True(Call(ctx, base, session_is_host, session)))
            return true;
        if (True(Call(ctx, base, session_is_leaving, session)) || Load32(session + 40) == kNone)
            return false;
        if (!True(Call(ctx, base, session_is_established, session)) && Load32(session + 0x679F8) != 2)
            return true;
        return Load32(session + peer * 280 + 108) == 8;
    };
    // Go through all the other consoles
    uint32_t peer = Call(ctx, base, bit_vector16_first_set, peers);
    while (peer != kNone)
    {
        // The connection to that console (4328 bytes each). 1 is "closed for good"
        uint32_t channel = Load32(session + (peer + 1592) * 12);
        if (channel != kNone && talks(peer) && Load32(Load32(session + 8) + channel * 4328 + 2728) != 1)
            Call(ctx, base, connection_answer, Load32(session + 8), Load32(session + 16), channel);
        peer = Call(ctx, base, bit_vector16_next_set, peers, peer);
    }
    return peer;
})

// Draws all letters of a text that have been gathered, and first their shadow or border when they have one.
//   In:  r3 buffer {+24 kind of shadow, +284 and +288 colours, +2084 how many letters}; r4 passed on
//   Out: r3 = 1, or 0 when something failed
// (name unconfirmed)
H3_REPLACE_INT(82455920, rasterizer_buffer_flush, {
    uint32_t buffer = ctx.r3.u32, kind = ctx.r4.u32, result = 1;
    // There is something in it
    if (int32_t(Load32(buffer + 2084)) > 0)
    {
        double none = Real(0x8202251C), one = Real(0x820221FC), other = Real(0x82032938);  // 0.0; 1.0; -1.0
        uint32_t passes = Load32(buffer + 24);
        GuestFrame frame(ctx, base, 112);
        uint32_t scale = frame.Address(0), offsets = frame.Address(16);
        // A border: four times, moved by one to each side
        if (passes == 2)
        {
            const double values[] = {one, one, other, one, other, other, one, other};
            for (uint32_t i = 0; i < 8; ++i)
                StoreFloat(offsets + i * 4, values[i]);
            for (uint32_t i = 0; i < 4 && result != 0; ++i)
                result &= Call(ctx, base, text_letters_draw, buffer, kind, Load32(buffer + 288), offsets + i * 8) & 0xFF;
            result &= 1;
        }
        // A shadow: once, a little below and to the right
        else if (passes == 1)
        {
            StoreFloat(scale, one);
            StoreFloat(scale + 4, one);
            result = Call(ctx, base, text_letters_draw, buffer, kind, Load32(buffer + 288), scale) & 1;
        }
        // Then the letters themselves, not moved
        if (result != 0)
        {
            StoreFloat(scale, none);
            StoreFloat(scale + 4, none);
            result &= Call(ctx, base, text_letters_draw, buffer, kind, Load32(buffer + 284), scale) & 0xFF;
        }
    }
    // Now it is empty
    Store32(buffer + 284, 0);
    Store32(buffer + 288, 0);
    Store32(buffer + 2084, 0);
    Store32(buffer + 280, kNone);
    return result;
})
