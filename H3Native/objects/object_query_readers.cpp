// Small questions about objects, vehicles, weapons, sounds and animations. Nothing in the game changes here.
//
// Structures used:
//   - object header (16 bytes, TLS 16): +3 type, +12 address of the object's data
//   - object data: +4 flags, +16 parent, +154 type, +364 owner of a vehicle, +380 player, +602 which weapon is held
//     in each hand, +608 the four weapons
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82087C20, record_flags_predicate);
H3_GAME_FUNCTION(820E8850, animation_table_find);
H3_GAME_FUNCTION(820F4228, object_is_map_variant_placed);
H3_GAME_FUNCTION(82208008, player_has_infinite_ammo);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::LoadFloat;
    using h3::native::objects::RawTagAddress;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;

    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // Whether the player who holds this weapon has infinite ammunition
    bool OwnerHasInfiniteAmmo(PPCContext& ctx, uint8_t* base, uint32_t object)
    {
        // Only in multiplayer (game mode 2)
        if (Load32(TlsSlot(ctx, tls::kGameGlobals) + 16) != 2)
            return false;
        // Somebody has to hold it...
        uint32_t data = Data(ctx, object), owner = Load32(data + 364);
        if (Load8(data + 353) == 0 || owner == kNone)
            return false;
        // ... who is a player, and the rules say so
        uint32_t player = Load32(Data(ctx, owner) + 380);
        return player != kNone && (Call(ctx, base, player_has_infinite_ammo, player) & 0xFF) != 0;
    }
}

// Whether a block of the level's data (a page of the cache for resources) is needed just now.
//   In:  r3 {the block's handle, +4 its entry {.., +2 marks, .., +6 (2 bytes) how much it is needed}, ..}
//   Out: r3 = 1 when somebody needs it, or when nothing is decided but it was asked for (mark 8), else 0
// (name unconfirmed)
H3_REPLACE_INT(822AD068, cache_block_is_needed, {
    // How much it is needed: 0 nothing is decided, 1 useful, but it may go out, 2 its place must be kept, 3 and more it has to be there
    const uint32_t block = Load32(ctx.r3.u32 + 4);
    const int32_t need = Short(block + 6);
    return need >= 2 || (need == 0 && (Load8(block + 2) & 8) != 0) ? 1u : 0u;
})

// Gives the handle a resource has in memory, if it is loaded.
//   In:  r3 manager; r4 index of the entry (8 bytes each)
//   Out: r3 = the handle, or NONE when the entry isn't used or its resource isn't loaded yet
// (name unconfirmed)
H3_REPLACE_INT(822AEC30, resource_entry_get_handle, {
    // The entry. Flag 0x20 says that it is in use
    const uint32_t manager = ctx.r3.u32, entry = Load32(Load32(manager + 8) + 68) + ((ctx.r4.u32 << 3) & 0x0007FFF8);
    if ((Load8(entry + 2) & 0x20) == 0)
        return kNone;
    // Its resource (20 bytes each): state 3 and up is loaded
    const uint32_t index = Load32(entry + 4) & 0xFFFF, cache = Load32(Load32(manager + 68));
    if (Load8(Load32(Load32(cache) + 68) + index * 20 + 3) < 3)
        return kNone;
    // From there to the place (24 bytes each) that has the handle
    return Load32(Load32(Load32(Load32(cache + 12) + 112) + 68) + index * 24 + 8);
})

// Whether a sound that is read from the disc while it plays can start now.
//   In:  r3 stream {+8 held back, +16 source}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822AED90, sound_stream_may_start, {
    const uint32_t stream = ctx.r3.u32, flags = Load8(Load32(stream + 16) + 2);
    // Its source needs flag 2 or 4, and nothing may hold it back
    if ((flags & 6) == 0 || Load8(stream + 8) != 0 || (Call(ctx, base, record_flags_predicate, stream) & 0xFF) != 0)
        return 0;
    // With flag 2 it always can. With flag 4 only, flag 8 has to be off
    return (flags & 2) != 0 || (flags & 8) == 0 ? 1u : 0u;
})

// Tells which of two rooms behind doors comes later in the list, for sorting: by the part of the level, then by the room's number.
//   In:  r3 and r4 the two places in the list; r5 the list {.., +3378 the rooms, 26 bytes each: {(signed byte) the part, (byte) the room, ..}}
//   Out: r3 = 1 when the first one comes behind the second one, else 0
// (name unconfirmed)
H3_REPLACE_INT(822B1180, room_behind_door_comes_later, {
    // The part of the level first; when it is the same, the room decides
    const uint32_t a = ctx.r5.u32 + ctx.r3.u32 * 26 + 3378, b = ctx.r5.u32 + ctx.r4.u32 * 26 + 3378;
    return Byte(a) != Byte(b) ? (Byte(a) > Byte(b) ? 1u : 0u) : (Load8(a + 1) > Load8(b + 1) ? 1u : 0u);
})

// Gives the part of an effect's definition that holds its colors.
//   In:  r3 effect {+0 tag, +12 flags}
//   Out: r3 = the first part (+152, flag 0x800) or the second (+184, flag 0x400), or 0 without either
// (name unconfirmed)
H3_REPLACE_INT(822FBBA0, effect_color_block_get, {
    // 0xC00 is both flags together
    const uint32_t flags = Load16(ctx.r3.u32 + 12);
    if ((flags & 0xC00) == 0)
        return 0;
    return RawTagAddress(Load32(ctx.r3.u32)) + ((flags & 0x800) != 0 ? 152 : 184);
})

// Finds the animations for a way of moving (such as "crouch") with a class of weapon (such as "rifle").
//   In:  r3 animation graph; r4 mode; r5 weapon class
//   Out: r3 = the entry (28 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(822FC468, animation_graph_find_mode_class, {
    // First the mode in the graph's list (40 bytes each), then the class in the mode's own list
    const uint32_t name = ctx.r5.u32, mode = Call(ctx, base, animation_table_find, ctx.r3.u32 + 92, ctx.r4.u32, 40u);
    return mode != 0 ? Call(ctx, base, animation_table_find, mode + 4, name, 28u) : 0u;
})

// Finds one group of animations in the data that was loaded for a graph.
//   In:  r3 animation graph; r4 which of its resources (12 bytes each, +252); r5 which group in it
//   Out: r3 = the group's address (48 bytes each)
// (name unconfirmed)
H3_REPLACE_INT(822FCB30, animation_resource_group_get, {
    // The handle of the resource. (For no resource the original reads from address 0 on, and so do we)
    const uint32_t which = ctx.r4.u32, resource = which == kNone ? 0 : Load32(ctx.r3.u32 + 252) + which * 12;
    const uint32_t handle = Load32(resource + 4);
    // Every thread has its own table of what is loaded
    const uint32_t cache = Load32(kResourceStore + 8) + 0x2AD00;  // +8 leads to what is known about the loaded file
    const uint32_t tables = Load32((cache != 0 ? cache + 800 : 0) + 84);
    const uint32_t table = Load32(Load32(tables + TlsSlot(ctx, tls::kThreadIndex) * 4) + 12);
    // The table is indexed by the lower 16 bits of the handle, 4 bytes each
    return Load32(Load32(table + ((handle << 2) & 0x0003FFFC)) + 4) + ctx.r5.u32 * 48;
})

// Whether none of 256 bits is on. Each bit stands for one bone ("node") of a model.
//   In:  r3 mask (8 words of 32 bits)
//   Out: r3 = 1 when all are off, else 0
// (name unconfirmed)
H3_REPLACE_INT(82307A60, node_mask_is_empty, {
    // Put all words on top of each other: the result is only 0 if every one of them is
    uint32_t bits = 0;
    for (uint32_t i = 0; i < 32; i += 4)
        bits |= Load32(ctx.r3.u32 + i);
    return bits == 0 ? 1u : 0u;
})

// Whether flag 0x20000 of an object is on; never for objects that the map variant (Forge) has placed.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82318200, object_flag_20000_free, {
    const uint32_t object = ctx.r3.u32;
    // >> 17 moves the flag to the lowest bit, & 1 drops the others
    return (Call(ctx, base, object_is_map_variant_placed, object) & 0xFF) != 0 ? 0u : Load32(Data(ctx, object) + 4) >> 17 & 1u;
})

// Gives an object's data, after checking everything. The original has this function twice: see object_try_and_get.
//   In:  r3 object; r4 which types are fine, one bit for each
//   Out: r3 = its data, or 0
// (name unconfirmed)
H3_REPLACE_INT(8231C7E0, object_try_and_get_2, {
    const uint32_t object = ctx.r3.u32, array = TlsSlot(ctx, tls::kObjects);
    // Is the index within the table?
    if (object == kNone || int32_t(object & 0xFFFF) >= int32_t(Load32(array + 56)))
        return 0;
    const uint32_t header = Load32(array + 68) + Load32(array + 36) * (object & 0xFFFF);
    // Is the place in use, and by the same object? (Both have the same "salt" in their upper 16 bits.) And is the
    // type fine?
    if (Load16(header) == 0 || Load16(header) != object >> 16 || (ShiftBit(Load8(header + 3)) & ctx.r4.u32) == 0)
        return 0;
    return Load32(header + 12);
})

// Whether two ids of objects mean the same one. The level editor gave each object of a level such an id.
//   In:  r3 and r4 ids {number, +4 (16 bits) which part of the level, +6 (byte) kind of object, +7 (byte) where it comes from}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82320120, object_ids_equal, {
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // The two bytes at +6 and +7 are compared as one number
    if (Load32(a) != Load32(b) || Load16(a + 6) != Load16(b + 6))
        return 0;
    // The part of the level only counts for objects that belong to the shape of the level itself (0)
    return Load8(a + 7) != 0 || Load16(a + 4) == Load16(b + 4) ? 1u : 0u;
})

// Whether a unit is a player, or is attached to one (as passenger or vehicle).
//   In:  r3 unit, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823273C0, unit_or_owner_is_player, {
    if (ctx.r3.u32 == kNone)
        return 0;
    // +664 is the unit it is with
    const uint32_t data = Data(ctx, ctx.r3.u32), other = Load32(data + 664);
    // It is a player's own body, and flag 2 is on
    if (Load32(data + 380) != kNone && (Load32(data + 372) & 2) != 0)
        return 1;
    return other != kNone && Load32(Data(ctx, other) + 380) != kNone ? 1u : 0u;
})

// Gives one element of one of the lists in an object's definition.
// A table of the game says for each of the 14 kinds of lists where it is in the definition and how long its
// elements are.
//   In:  r3 definition; r4 kind of list, 0 to 13; r5 index
//   Out: r3 = the element, or 0 when there is no such kind or element
// (name unconfirmed)
H3_REPLACE_INT(823322B0, definition_block_element_get, {
    if (ctx.r4.u32 > 13)
        return 0;
    // Look up where the list is
    const uint32_t kind = Load32(kObjectTypes + ctx.r4.u32 * 4), block = ctx.r3.u32 + uint32_t(Short(kind + 10));
    // No such element
    if (ctx.r5.s32 < 0 || ctx.r5.s32 >= int32_t(Load32(block)))
        return 0;
    return Load32(block + 4) + uint32_t(Short(kind + 14)) * ctx.r5.u32;
})

// Works out in which mode an emitter (it sends out particles) runs.
//   In:  r3 emitter {+62 kind, +63 a number, +64 mode}
//   Out: r3 = 0, 1 or 2, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82332408, emitter_mode_get, {
    const uint32_t emitter = ctx.r3.u32, mode = Load8(emitter + 64);
    // These two are fixed: mode 1 gives 0, mode 2 gives 2
    if (mode == 1 || mode == 2)
        return mode == 1 ? 0u : 2u;
    // Any other mode except 0 is none
    if (mode != 0 || Load8(emitter + 63) >= 2)
        return kNone;
    // 7183 has bits 0 to 3 and 10 to 12: these kinds give 0, and all others 1
    return (ShiftBit(uint32_t(Byte(emitter + 62))) & 7183) == 0 ? 1u : 0u;
})

// Whether a weapon never runs out, because the player who holds it has infinite ammunition. See OwnerHasInfiniteAmmo above.
//   In:  r3 weapon
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82350F90, weapon_has_infinite_ammo, { return OwnerHasInfiniteAmmo(ctx, base, ctx.r3.u32) ? 1u : 0u; })

// Gives how much of a weapon's battery is used up (the game calls that its "age"). With infinite ammunition it is always 0.
//   In:  r3 weapon {+400 the age}
//   Out: f1 = 0 (full) to 1 (empty)
// (name unconfirmed)
H3_REPLACE_FLOAT(82351268, weapon_get_age, {
    const uint32_t vehicle = ctx.r3.u32;
    return OwnerHasInfiniteAmmo(ctx, base, vehicle) ? 0.0f : LoadFloat(Data(ctx, vehicle) + 400);
})

// Finds the outermost vehicle that an object is part of, for example the ship that carries a tank.
//   In:  r3 object
//   Out: r3 = the last vehicle (type 1) on the way up, or NONE when the object itself isn't one
// (name unconfirmed)
H3_REPLACE_INT(82354898, object_get_outermost_vehicle, {
    uint32_t object = ctx.r3.u32, found = kNone;
    // Go up from parent to parent as long as they are vehicles
    while (object != kNone && Load8(Data(ctx, object) + 154) == 1)
    {
        found = object;
        object = Load32(Data(ctx, object) + 16);
    }
    return found;
})

// Finds which of a unit's four slots is busy with a certain action.
//   In:  r3 unit; r4 the action's number (actions:: in types/motor_names.h)
//   Out: r3 = the slot (28 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(82355EC8, motor_find_slot_of_action, {
    // The unit says at +354 where its slots begin
    uint32_t data = Data(ctx, ctx.r3.u32), channel = data + uint32_t(Short(data + 354));
    for (uint32_t i = 0; i < 4; i++, channel += 28)
        // It has a task and a state, is in use (+26), and it is that action
        if (Load32(channel) != kNone && Load32(channel + 8) != kNone && Load8(channel + 26) != 0
            && Load32(channel + 4) == ctx.r4.u32)
            return channel;
    return 0;
})

// Compares two entries for sorting, the larger number first.
//   In:  r3 and r4 addresses of the entries (their first word counts)
//   Out: r3 = -1 when the first comes first, 1 when the second does, 0 when they are the same
// (name unconfirmed)
H3_REPLACE_INT(82363638, entry_words_compare_descending, {
    // Both numbers have a sign
    const int32_t a = int32_t(Load32(ctx.r3.u32)), b = int32_t(Load32(ctx.r4.u32));
    return a == b ? 0u : a > b ? kNone : 1u;
})

// Gives how fast a vehicle should go for how far its stick is pushed.
//   In:  r3 vehicle {+496 throttle ahead, +500 to the side, +684 top speed}
//   Out: f1 = the speed; negative when going backwards
// (name unconfirmed)
H3_REPLACE_FLOAT(82366800, vehicle_throttle_speed_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, ctx.r3.u32);
    // The length of (ahead, aside), by Pythagoras, but never more than 1
    const double ahead = Real(data + 496), aside = Real(data + 500);
    double pushed = Single(std::sqrt(Single(aside * aside + Single(ahead * ahead))));
    pushed = pushed < 1.0 ? pushed : 1.0;
    // Backwards when the throttle ahead is negative; not at all when it is 0
    const int32_t sign = ahead == 0.0 ? 0 : ahead < 0.0 ? -1 : 1;
    // The original leaves this on the stack too
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(sign)));
    return float(Single(Single(double(sign) * pushed) * Real(data + 684)));
})

// Whether a vehicle's boost continues.
//   In:  r3 address of how many ticks it has been on (one byte); r4 vehicle
//   Out: r3 = 1 during the first half second, or while flag 2 at +392 is on; else 0
// (name unconfirmed)
H3_REPLACE_INT(82366BE8, vehicle_boost_goes_on, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t ticks = Load8(ctx.r3.u32);
    // It hasn't started
    if (ticks == 0)
        return 0;
    // The original leaves this on the stack too
    Store64(ctx.r1.u32 - 16, ticks);
    // Ticks times the length of a tick is the time in seconds
    if (Single(Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * double(ticks)) < 0.5)
        return 1;
    // >> 1 moves flag 2 to the lowest bit, & 1 drops the others
    return Load32(Data(ctx, ctx.r4.u32) + 392) >> 1 & 1u;
})

// Whether the weapon in one of a unit's hands is too hot to shoot.
//   In:  r3 unit; r4 hand
//   Out: r3 = 1 when there is one with flag 2 (it is overheated) on and flag 4 off, else 0
// (name unconfirmed)
H3_REPLACE_INT(8237E5B0, unit_weapon_in_hand_is_overheated, {
    const uint32_t data = Data(ctx, ctx.r3.u32);
    // Which of the four weapons is in that hand? (-1 for none; they are at +608, which is 152 words)
    const int32_t slot = Byte(data + ctx.r4.u32 + 602);
    const uint32_t weapon = slot == -1 ? kNone : Load32(data + uint32_t(slot + 152) * 4);
    // 6 is both flags together: only the first may be on
    return weapon != kNone && (Load16(Data(ctx, weapon) + 372) & 6) == 2 ? 1u : 0u;
})
