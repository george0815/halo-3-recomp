// Objects: state, attachments, markers and flags (docs/ROADMAP.md 6.4).
//
// Updates to objects in the world: function values, damage state, orientation, attachments, markers
// (named points on a model), hidden flags over object lists, antennas and projectiles.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <climits>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209F748, object_get_node_counts);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADF48, object_get_aim_target_position);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820EBA28, object_get_timer_fraction_remaining);
H3_GAME_FUNCTION(820F3050, matrix3x3_transform_vector);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82104E40, havok_body_get_index);
H3_GAME_FUNCTION(82111810, multiplayer_object_iterator_next);
H3_GAME_FUNCTION(82120570, object_list_get_next);
H3_GAME_FUNCTION(821214B0, animation_search_modes);
H3_GAME_FUNCTION(82129C18, object_get_relative_velocities);
H3_GAME_FUNCTION(8215C0A8, unit_animation_test);
H3_GAME_FUNCTION(822197A0, argument_list_initialize);
H3_GAME_FUNCTION(82262F60, model_find_region);
H3_GAME_FUNCTION(8227DD60, multiplayer_globals_get_constants);
H3_GAME_FUNCTION(8228EFF0, object_has_animation);
H3_GAME_FUNCTION(8228FF10, animation_start_by_name);
H3_GAME_FUNCTION(822E0CA0, multiplayer_universal_get_weapon_set);
H3_GAME_FUNCTION(822E0DA0, multiplayer_universal_get_vehicle_set);
H3_GAME_FUNCTION(82322390, object_set_player_timers);
H3_GAME_FUNCTION(8234B8C0, weapon_definition_can_run_out);
H3_GAME_FUNCTION(82354B38, object_set_planar_forward);
H3_GAME_FUNCTION(82355460, object_animation_exists);
H3_GAME_FUNCTION(82362490, node_aim_at_point);
H3_GAME_FUNCTION(823AA930, unit_mark_parent_weapon_slot);
H3_GAME_FUNCTION(82514600, actor_consider_device_used);
H3_GAME_FUNCTION(82527060, creature_raise_body);
H3_GAME_FUNCTION(8255BAE8, flock_remove_object);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;

    // Clears the flag `clear` in the multiplayer block of every object that has one (the block is at the offset
    // stored in the object's +340; its first u16 holds the flags), except where `skipIf` is set.
    uint32_t ClearObjectFlag(PPCContext& ctx, uint8_t* base, uint32_t clear, uint32_t skipIf)
    {
        // Set up a cursor over objects on the stack. 0x86868686 is how the game marks memory it hasn't filled in;
        // the 2 at +4 is which types of object to give
        GuestFrame frame(ctx, base, 64);
        uint32_t walk = frame.Address(0);
        Store32(walk, 0);
        Store32(walk + 24, 0x86868686);
        Store32(walk + 8, 0);
        Store32(walk + 12, 0);
        Store32(walk + 16, 0);
        Store32(walk + 4, 2);
        Store32(walk + 20, kNone);
        uint32_t more = Call(ctx, base, multiplayer_object_iterator_next, walk);
        // Go through all of them
        while (True(more))
        {
            uint32_t handle = Load32(walk + 20), array = objects::TlsSlot(ctx, tls::kObjects);
            // Is the handle's place in use at all?
            if (handle != kNone && int32_t(handle & 0xFFFF) < int32_t(Load32(array + 56)))
            {
                uint32_t entry = Load32(array + 68) + Load32(array + 36) * (handle & 0xFFFF);
                // The upper half of the handle has to be the same as the object's salt, or it was deleted since
                int32_t salt = int16_t(Load16(entry));
                uint32_t object = Load32(entry + 12);
                if (salt != 0 && salt == (int32_t(handle) >> 16) && (Load8(entry + 3) & 63) < 32 && object != 0)
                {
                    // Does it have a multiplayer block? -1 means no
                    int32_t offset = int16_t(Load16(object + 340));
                    uint32_t flags = object + uint32_t(offset);
                    if (offset != -1 && flags != 0)
                    {
                        uint32_t value = uint32_t(int32_t(int16_t(Load16(flags))));
                        if ((value & skipIf) == 0)
                            Store16(flags, value & ~clear);
                    }
                }
            }
            more = Call(ctx, base, multiplayer_object_iterator_next, walk);
        }
        return more;
    }

    // Hides (show = 0) or shows an object: flag 0x100 at +276 means hidden.
    void SetHidden(uint32_t object, uint32_t show)
    {
        uint32_t flags = Load32(object + 276);
        Store32(object + 276, (show & 0xFF) == 0 ? (flags | 256) : (flags & ~256u));
    }

    // The object's data, or 0 when it no longer exists or isn't of one of these types. There is one bit for each
    // type: 4099 is the units (bipeds, vehicles and giants, the Scarabs)
    uint32_t LiveObject(const PPCContext& ctx, uint32_t handle, uint32_t kinds)
    {
        uint32_t array = objects::TlsSlot(ctx, tls::kObjects);
        // Not a handle, or past the last place ever used
        if (handle == kNone || int32_t(handle & 0xFFFF) >= int32_t(Load32(array + 56)))
            return 0;
        uint32_t entry = Load32(array + 68) + Load32(array + 36) * (handle & 0xFFFF);
        // The upper half of the handle has to be the same as the object's salt, or it was deleted since
        int32_t salt = int16_t(Load16(entry));
        if (salt == 0 || salt != (int32_t(handle) >> 16))
            return 0;
        // Is the object's type one that we want? & 63 is what the CPU does with a shift of 64 bits
        uint32_t shift = Load8(entry + 3) & 63;
        if (shift >= 32 || ((1u << shift) & kinds) == 0)
            return 0;
        return Load32(entry + 12);
    }

    // An object's entry in the object table (16 bytes): +0 its salt, +3 its type, +12 where its data is
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }

    // An object's data from its handle (the same as ObjectOf).
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    // The s16 at an address, sign-extended.
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
}

// Gives each of a weapon's magazines a total number of rounds.
// What is loaded stays loaded as far as the total allows; the rest goes to the reserve, up to the most the
// magazine's definition allows (+12).
//   In:  r3 weapon handle; r4 the total for each magazine (s16 each)
//   Out: magazine state (+564, 24 bytes each): +10 loaded, +6 in reserve; the weapon woken up
// (name unconfirmed)
H3_REPLACE_INT(8234B318, weapon_set_rounds, {
    uint32_t handle = ctx.r3.u32, limits = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t object = ObjectOf(ctx, handle), tag = objects::RawTagAddress(Load32(object));
    // Go through the weapon's magazines (their definitions, 128 bytes each, are in the tag)
    for (int32_t i = 0; i < int32_t(Load32(tag + 1092)); i = int16_t(i + 1))
    {
        uint32_t function = uint32_t(i) * 128 + Load32(tag + 1096), value = object + uint32_t(i) * 24 + 564;
        uint32_t limitRaw = Load16(limits + uint32_t(i) * 2), currentRaw = Load16(value + 10);
        int32_t limit = int16_t(limitRaw);
        // What is loaded can't be more than the total
        uint32_t low = int16_t(currentRaw) > limit ? limitRaw : currentRaw;
        Store16(value + 10, low);
        // The rest goes to the reserve, as far as it fits
        int32_t rest = limit - int16_t(low), most = int16_t(Load16(function + 12));
        Store16(value + 6, uint32_t(rest > most ? most : rest));
    }
    // Tell the unit that carries it, and make sure the object is simulated
    Call(ctx, base, unit_mark_parent_weapon_slot, handle);
    return Call(ctx, base, object_wake, handle);
})

// A new piece of equipment: notes the time, and starts its first animation.
//   In:  r3 object handle
//   Out: +372 = now, +376 = NONE (or now, when the tag's +436 is 0), +384 and +396 reset; animation 12 ("idle") when its timer has
//        run out
//        (sub_820EBA28 gives 0), else 659, if the object has animations; r3 = 1
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(8235A1F8, equipment_new, {
    uint32_t handle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t now = Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12);
    uint32_t object = ObjectOf(ctx, handle), tag = objects::RawTagAddress(Load32(object));
    // Note the time
    Store32(object + 372, now);
    Store32(object + 376, Load16(tag + 436) != 0 ? kNone : now);
    // Reset a vector and a handle
    uint32_t a = Load32(0x82029720), b = Load32(0x82029724), c = Load32(0x82029728);  // 0x8202251C + 29188
    Store32(object + 384, a);
    Store32(object + 388, b);
    Store32(object + 396, kNone);
    Store32(object + 392, c);
    Call(ctx, base, object_get_timer_fraction_remaining, handle);
    // Which animation? The usual one if there is no time left, otherwise the one for giving something off
    uint32_t kind = ctx.f1.f64 == Real(kZero) ? names::kIdle : names::kEmitting;
    object = ObjectOf(ctx, handle);
    // Objects without animations are done here (65535 is the 16-bit "none")
    uint32_t offset = Load16(object + 336);
    if (offset == 65535)
        return 1;
    uint32_t shifted = uint32_t(int32_t(int16_t(offset)));
    // For how it stands and what it holds now
    Call(ctx, base, animation_start_by_name, shifted + object, names::kCurrent, names::kCurrent, names::kCurrent, kind, 130u, 31u);
    return 1;
})

// Turns an object toward a direction without changing which way is up. Physics kinds 7 and 8 (the number at +358's
// offset) get the direction made square with the object's up by two cross products. Others go through sub_82354B38.
//   In:  r3 object handle; r4 direction
//   Out: object forward (+96), unchanged when the direction is straight up or down
// (name unconfirmed)
H3_REPLACE_INT(82354A18, object_set_forward, {
    uint32_t handle = ctx.r3.u32, up = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t object = ObjectOf(ctx, handle);
    // +358 says where the object's physics record is, which starts with its kind
    int32_t kind = int32_t(Load32(object + uint32_t(int32_t(int16_t(Load16(object + 358))))));
    // The usual way
    if (kind != 7 && kind != 8)
        return Call(ctx, base, object_set_planar_forward, handle, up);
    uint32_t result = frame.Address(0);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // The cross product of two vectors stands at a right angle to both. Up x direction points sideways...
        double fx = Real(object + 108), fy = Real(object + 112), fz = Real(object + 116);
        double ux = Real(up), uy = Real(up + 4), uz = Real(up + 8);
        double a = Single(fx * uz), b = Single(ux * fy), c = Single(uy * fz);
        double sy = Single(ux * fz - a), sz = Single(fx * uy - b), sx = Single(uz * fy - c);
        // ... and sideways x up points forward again, but now at a right angle to up
        double d = Single(fx * sy), e = Single(fy * sz), f = Single(fz * sx);
        StoreFloat(result + 8, Single(fy * sx - d));
        StoreFloat(result, Single(fz * sy - e));
        StoreFloat(result + 4, Single(fx * sz - f));
    }
    // Make its length 1. Straight up or down there is nothing left of it: keep the old one
    uint32_t r3 = Call(ctx, base, vector3d_normalize, result);
    if (!(ctx.f1.f64 > Real(kZero)))
        return r3;
    Copy(object + 96, result, 12);
    return r3;
})

// Works out two marker positions and a small header for them, then throws them away.
// Probably what is left of a debug display: nothing outside its own stack is written.
//   In:  r3 object handle; r4 definition {+16 other object}
//   Out: r3 only (the header's address, or whatever the last check left)
// (name unconfirmed)
H3_REPLACE_INT(8232E608, object_describe_attachment, {
    uint32_t handle = ctx.r3.u32, definition = ctx.r4.u32;
    if (handle == kNone || definition == 0)
        return handle;
    GuestFrame frame(ctx, base, 112);
    // 4099 has the bits of all unit types: only a unit with an actor goes on
    uint32_t object = Call(ctx, base, object_try_and_get_and_verify_type, handle, 4099u);
    if (object == 0 || Load32(object + 364) == kNone)
        return object;
    // And it has to be about another unit
    uint32_t parent = Load32(definition + 16);
    if (parent == kNone)
        return object;
    uint32_t other = Call(ctx, base, object_try_and_get_and_verify_type, parent, 4099u);
    if (other == 0)
        return 0;
    // Two records on the stack, set to 0 and then filled with the positions of marker 177 (the head)
    uint32_t first = frame.Address(48), second = frame.Address(64);
    StoreFloat(first, Real(kZero));
    StoreFloat(second, Real(kZero));
    Store32(first + 4, 0);
    Store32(second + 4, 0);
    Store32(first + 8, 0);
    Store32(second + 8, 0);
    Call(ctx, base, object_get_aim_target_position, parent, first);
    uint32_t r3 = Call(ctx, base, object_get_aim_target_position, handle, second);
    // Three texts from the game's data go into the header; which one depends on who controls the other unit
    uint32_t format;
    if (Load32(other + 380) == kNone)
    {
        if (Load32(other + 364) == 0)
            return r3;
        format = 0x82042BA8;  // + 11176
    }
    else
        format = 0x82042B90;
    return Call(ctx, base, argument_list_initialize, second, 0u, format, 2u, 0x82042B78u, 0x8203D190u);  // + 11128, - 11888
})

// Turns the vector an object keeps at +360 from its parent's space into world space.
//   In:  r3 object handle; r4 out vector
//   Out: the vector, rotated by the parent's node (+20 says which; -1 for the parent itself), or copied as it is
//        without a parent; r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(82345060, object_get_stored_vector_in_world, {
    uint32_t handle = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t array = objects::TlsSlot(ctx, tls::kObjects), object = ObjectOf(ctx, handle);
    // Not attached: the vector is in world space already
    uint32_t parent = Load32(object + 16);
    if (parent == kNone)
    {
        Copy(out, object + 360, 12);
        return out;
    }
    GuestFrame frame(ctx, base, 80);
    // Which part of the parent is it attached to?
    int32_t node = int8_t(Load8(object + 20));
    // The parent as a whole, or one of its nodes (52 bytes each; +316 says where they are)
    uint32_t matrix;
    if (node == -1)
        matrix = Call(ctx, base, object_get_world_matrix, parent, frame.Address(0));
    else
    {
        uint32_t other = Load32(Load32(array + 68) + ((parent & 0xFFFF) << 4) + 12);
        matrix = uint32_t(int32_t(int16_t(Load16(other + 316))) + node * 52) + other;
    }
    // Rotate: x along the matrix's forward, y along its left, z along its up
    ppc::FlushModeOff flushModeOff(ctx);
    double x = Real(object + 360), y = Real(object + 364), z = Real(object + 368);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        double value = Single(Real(matrix + 16 + i) * y);
        value = Single(Real(matrix + 28 + i) * z + value);
        StoreFloat(out + i, Single(Real(matrix + 4 + i) * x + value));
    }
    return out;
})

// Limits how fast something may push an object in a direction.
// The object may reach a speed of 8 (bipeds, object type 0) or 20 (everything else) along that direction;
// what it already moves that way counts.
//   In:  r3 object handle; r4 the push, changed in place
//   Out: the same direction, no longer than the speed that is left, and never backwards
// (name unconfirmed)
H3_REPLACE_INT(8233D6B8, object_clamp_push_direction, {
    uint32_t handle = ctx.r3.u32, direction = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t unit = frame.Address(0), velocity = frame.Address(16);
    Copy(unit, direction, 12);
    // Split the push in a direction (length 1) and a length, which comes back in f1
    uint32_t r3 = Call(ctx, base, vector3d_normalize, unit);
    double length = ctx.f1.f64, zero = Real(kZero);
    // No push
    if (length == zero)
        return r3;
    uint32_t entry = Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((handle & 0xFFFF) << 4);
    // The speed limit depends on the object's type (& 63; type 0 is a biped)
    double reach = (Load8(entry + 3) & 63) == 0 ? Real(0x82026480) : Real(0x82032900);  // 8.0; 20.0
    // A push faster than the limit raises the limit to itself
    if (!(reach > length))
        reach = length;
    // How fast is it moving now?
    r3 = Call(ctx, base, object_get_relative_velocities, handle, velocity, 0u, 0u, 0u);
    ppc::FlushModeOff flushModeOff(ctx);
    double ux = Real(unit), uy = Real(unit + 4), uz = Real(unit + 8);
    // The part of that speed in the direction of the push (a dot product)
    double along = Single(Real(velocity) * ux);
    along = Single(uy * Real(velocity + 4) + along);
    along = Single(uz * Real(velocity + 8) + along);
    // What may still be added. Not less than 0: a push never slows it down
    double left = Single(reach - along);
    if (length > left)
        length = left;
    if (!(length > zero))
        length = zero;
    StoreFloat(direction, Single(ux * length));
    StoreFloat(direction + 4, Single(uy * length));
    StoreFloat(direction + 8, Single(uz * length));
    return r3;
})

// Shows or hides every object in a script's object list, and what is attached to them.
//   In:  r3 object list handle; r4 1 to show, 0 to hide
//   Out: flag 0x100 at +276 of each object (on = hidden); of the children, only those with flag bit 26
// (name unconfirmed)
H3_REPLACE_INT(82338D48, object_set_hidden_with_children, {
    uint32_t marker = ctx.r3.u32, show = ctx.r4.u32;
    if (marker == kNone)
        return kNone;
    GuestFrame frame(ctx, base, 16);
    // A script's object list is a chain of links. +8 of its header is the first one
    uint32_t next = frame.Address(0);
    Store32(next, Load32(Load32(objects::TlsSlot(ctx, tls::kObjectLists) + 68) + (marker & 0xFFFF) * 12 + 8));
    uint32_t handle = Call(ctx, base, object_list_get_next, marker, next);
    if (handle == kNone)
        return kNone;
    // Remember the link after it before anything changes
    uint32_t following = Load32(next);
    do
    {
        uint32_t object = ObjectOf(ctx, handle);
        // The object itself
        SetHidden(object, show);
        // Then what is attached to it: +12 is the first, and +8 of each the next
        for (uint32_t child = Load32(object + 12); child != kNone;)
        {
            uint32_t attached = ObjectOf(ctx, child);
            // Only those with flag bit 26
            if (((Load32(attached + 4) >> 26) & 1) != 0)
                SetHidden(attached, show);
            child = Load32(attached + 8);
        }
        // On to the next link of the script's list
        uint32_t list = objects::TlsSlot(ctx, tls::kObjectListEntries);
        if (following == kNone)
            handle = kNone;
        else
        {
            uint32_t entry = Load32(list + 68) + (following & 0xFFFF) * Load32(list + 36);
            handle = Load32(entry + 4);
            following = Load32(entry + 8);
        }
    } while (handle != kNone);
    return kNone;
})

// Sets how full a weapon is, from 0 (empty) to 1 (full). Weapons that wear out instead of using magazines
// (sub_8234B8C0) get their used-up part (+400) set. For the others the first magazine is loaded to that part of its
// size (+10 of its definition), and the rounds this adds or removes come from or go to the reserve.
//   In:  r3 weapon handle; the fraction in f1, passed through sub_8234B8C0
//   Out: +400, or the magazine's +10 loaded and +6 reserve; the weapon woken up
// (name unconfirmed)
H3_REPLACE_INT(8234B4C8, weapon_set_ammo_fraction, {
    uint32_t handle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t object = ObjectOf(ctx, handle), datum = Load32(object), tag = objects::RawTagAddress(datum);
    // Does this kind of weapon wear out?
    uint32_t direct = Call(ctx, base, weapon_definition_can_run_out, datum);
    // Keep it between 0 and 1
    double value = ctx.f1.f64, zero = Real(kZero), one = Real(kOne);  // kHalf - 2212, - 3012
    if (value > zero && value >= one)
        value = one;
    else if (!(value > zero))
        value = zero;
    // Then store how much is used up: the opposite of how full it is
    if (True(direct))
    {
        ppc::FlushModeOff flushModeOff(ctx);
        StoreFloat(object + 400, Single(one - value));
    }
    else if (int32_t(Load32(tag + 1092)) > 0)
    {
        // Otherwise it is about the first magazine: what is loaded now, and what is in reserve
        uint32_t function = Load32(tag + 1096), state = object + 564;
        int32_t current = int16_t(Load16(state + 10));
        uint32_t extra = Load16(state + 6);
        int32_t ticks;
        {
            ppc::FlushModeOff flushModeOff(ctx);
            // How many rounds that part of a full magazine is, rounded to the nearest
            double count = Single(double(int16_t(Load16(function + 10))));
            ticks = ppc::Fctiwz(Single(count * value + Real(kHalf)));
        }
        Store32(frame.Address(0), uint32_t(ticks));
        int32_t target = int16_t(ticks);
        // What is taken out of the magazine goes to the reserve, and the other way round; not below 0, nor above the
        // most allowed
        int32_t rest = int16_t(uint32_t(current - target) + extra);
        int32_t positive = rest > 0 ? rest : 0, most = int16_t(Load16(function + 12));
        int32_t stored = positive >= most ? most : (rest > 0 ? rest : 0);
        Store16(state + 6, uint32_t(stored));
        Store16(state + 10, uint32_t(target));
    }
    Call(ctx, base, object_wake, handle);
    return Call(ctx, base, unit_mark_parent_weapon_slot, handle);
})

// Gives every multiplayer object a random starting time, so they don't all act at once.
//   In:  r3 unused
//   Out: +40 of each object's multiplayer block (+340) = random, up to the multiplayer globals' +312 (or 10)
// Every random number drawn here counts for film replays.
// (name unconfirmed)
H3_REPLACE_INT(8227BA08, multiplayer_objects_randomize_timer, {
    GuestFrame frame(ctx, base, 112);
    // The multiplayer globals of the game's data; may be missing
    uint32_t settings = Call(ctx, base, multiplayer_globals_get_constants);
    // Set up a cursor over objects on the stack (see ClearObjectFlag)
    uint32_t walk = frame.Address(16);
    Store32(walk, 0);
    Store32(walk + 24, 0x86868686);
    Store32(walk + 8, 0);
    Store32(walk + 12, 0);
    Store32(walk + 16, 0);
    Store32(walk + 4, 64);
    Store32(walk + 20, kNone);
    uint32_t more = Call(ctx, base, multiplayer_object_iterator_next, walk);
    while (True(more))
    {
        // Only objects that still exist; 0xFFFFFFFF stands for all types
        uint32_t object = LiveObject(ctx, Load32(walk + 20), 0xFFFFFFFFu);
        if (object != 0)
        {
            // And only those with a multiplayer block
            int32_t offset = int16_t(Load16(object + 340));
            uint32_t block = object + uint32_t(offset);
            if (offset != -1 && block != 0)
            {
                // A random time from 0 to that
                double most = settings != 0 ? Real(settings + 312) : Real(0x82022850);  // 10.0
                ppc::FlushModeOff flushModeOff(ctx);
                StoreFloat(block + 40, Single(NextRandom(ctx) * most));
            }
        }
        more = Call(ctx, base, multiplayer_object_iterator_next, walk);
    }
    return more;
})

// Tells the AI to leave the units of a script's object list alone (flag 0x80 at +372), or not to any more.
//   In:  r3 object list handle; r4 1 to set, 0 to clear
//   Out: the flag on each unit that still exists; r3 = 1, or NONE for an empty list
// (name from the script function ai_disregard, which calls it)
H3_REPLACE_INT(82509510, object_list_set_ai_disregard, {
    uint32_t marker = ctx.r3.u32, on = ctx.r4.u32;
    if (marker == kNone)
        return kNone;
    GuestFrame frame(ctx, base, 32);
    // A script's object list is a chain of links. +8 of its header is the first one
    uint32_t next = frame.Address(0);
    Store32(next, Load32(Load32(objects::TlsSlot(ctx, tls::kObjectLists) + 68) + (marker & 0xFFFF) * 12 + 8));
    uint32_t handle = Call(ctx, base, object_list_get_next, marker, next);
    if (handle == kNone)
        return kNone;
    // Remember the link after it before anything changes
    uint32_t following = Load32(next);
    do
    {
        // Only units (4099) that still exist
        uint32_t object = LiveObject(ctx, handle, 4099);
        if (object != 0)
        {
            uint32_t flags = Load32(object + 372);
            Store32(object + 372, (on & 0xFF) != 0 ? (flags | 128) : (flags & ~128u));
        }
        // On to the next link of the script's list
        uint32_t list = objects::TlsSlot(ctx, tls::kObjectListEntries);
        if (following == kNone)
            handle = kNone;
        else
        {
            uint32_t entry = Load32(list + 68) + (following & 0xFFFF) * Load32(list + 36);
            handle = Load32(entry + 4);
            following = Load32(entry + 8);
        }
    } while (handle != kNone);
    return 1;
})

// Tells whether a unit can play an animation, itself or through a fallback.
// Asks sub_82355460 first, then the unit's own animations.
//   In:  r3 unit handle; r4 animation name; r5 which variant; r6 where to say a fallback is needed, or 0
//   Out: r3 = 1 when it can; *r6 = 1 when only the animation of the mode "combat" will do
// (name unconfirmed)
H3_REPLACE_INT(82355538, unit_animation_available, {
    uint32_t handle = ctx.r3.u32, marker = ctx.r4.u32, extra = ctx.r5.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 96);
    if (out != 0)
        Store8(out, 0);
    // The simple question first
    if (True(Call(ctx, base, object_animation_exists, handle, marker, names::kCurrent, names::kCurrent, extra)))
        return 1;
    // The unit's animation channel is somewhere in its data; +336 says where
    auto Block = [&]() {
        uint32_t object = ObjectOf(ctx, handle);
        return object + uint32_t(int32_t(int16_t(Load16(object + 336))));
    };
    // Does it have the animation itself?
    if (True(Call(ctx, base, object_has_animation, Block(), marker, names::kCurrent, names::kCurrent, extra)))
        return 1;
    // The caller doesn't want a fallback
    if (out == 0)
        return 0;
    // The animation of the mode "combat", with the weapon that it holds now?
    uint32_t block = Block(), found = frame.Address(16);
    Store32(frame.Address(4), 0);
    Call(ctx, base, animation_search_modes, found, objects::RawTagAddress(Load32(block + 124)), names::kCombat, Load32(block + 136),
        Load32(block + 140), extra);
    // A negative number means that it wasn't found
    if (int16_t(Load16(found + 2)) >= 0)
    {
        Store8(out, 1);
        return 1;
    }
    // Or that of "combat" with whatever it holds?
    if (!True(Call(ctx, base, object_has_animation, Block(), names::kCombat, names::kCurrent, names::kCurrent, extra)))
        return 0;
    Store8(out, 1);
    return 1;
})

// Gets the point of a target that fits the state of the model region it belongs to.
// A region is a part of a model that can be damaged; states 1, 2 and 3 each have their own point.
//   In:  r3 object handle; r4 marker {+4, +12, +16 fallback point, +20 how many, +24 entry {+0 region name,
//        +4 region index or -1 to look the name up on the parent, +8 / +20 / +32 a point per state}}; r5 out
//   Out: the point for the region's state, or the fallback point
// (name unconfirmed)
H3_REPLACE_INT(8233D538, object_region_get_point, {
    uint32_t handle = ctx.r3.u32, marker = ctx.r4.u32, out = ctx.r5.u32, r3 = handle;
    // Begin with the fallback point
    uint32_t first = Load32(marker + 4), third = Load32(marker + 16), second = Load32(marker + 12);
    Store32(out, first);
    Store32(out + 8, third);
    Store32(out + 4, second);
    if (int32_t(Load32(marker + 20)) <= 0)
        return r3;
    GuestFrame frame(ctx, base, 64);
    uint32_t a = frame.Address(0), b = frame.Address(4), c = frame.Address(8), d = frame.Address(12);
    // Ask where the object keeps the states of its regions, and how many it has
    uint32_t entry = Load32(marker + 24);
    r3 = Call(ctx, base, object_get_node_counts, handle, a, d, c, b);
    // The entry says which region it is
    int32_t index = int16_t(Load16(entry + 4));
    uint32_t nodes;
    if (index >= 0 && index < int32_t(Load32(a)))
        nodes = Load32(b);
    else
    {
        // -1 with a name: it is a region of the object that this one is attached to
        if (index != -1 || Load32(entry) == 0)
            return r3;
        uint32_t name = Load32(entry), parent = Load32(ObjectOf(ctx, handle) + 16);
        if (parent == kNone)
            return r3;
        // Find the region by its name in the parent's model
        uint32_t tag = objects::RawTagAddress(Load32(ObjectOf(ctx, parent)));
        uint32_t model = Load32(tag + 64);
        if (model == kNone)
            return kNone;
        index = int32_t(Call(ctx, base, model_find_region, model, name));
        r3 = Call(ctx, base, object_get_node_counts, parent, b, c, d, a);
        if (index < 0 || index >= int32_t(Load32(b)))
            return r3;
        nodes = Load32(a);
    }
    // The region's state (8 bytes each, the state at +1)
    int32_t kind = int8_t(Load8(nodes + uint32_t(index) * 8 + 1));
    // Each state has its own point
    uint32_t point;
    if (kind == 1)
        point = entry + 8;
    else if (kind == 2)
        point = entry + 20;
    else
    {
        if (kind != 3)
            return r3;
        point = entry + 32;
    }
    Copy(out, point, 12);
    return r3;
})

// Turns two angles into a direction in a node's space.
//   In:  r3 {yaw, pitch} in degrees; r4 node matrix (4x3); r5 forward out; r6 up out
//   Out: r5 = the direction, rotated by the matrix; r6 = the matrix's own up vector
// (name unconfirmed)
H3_REPLACE_INT(82300D90, matrix_get_aim_vectors, {
    uint32_t angles = ctx.r3.u32, object = ctx.r4.u32, other = ctx.r5.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t direction = frame.Address(0);
    double pitch, yaw, sinePitch;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // From degrees to radians
        double scale = Real(0x82024FD4);  // pi / 180: from degrees to radians
        pitch = Single(Real(angles + 4) * scale);
        yaw = Single(Real(angles) * scale);
    }
    // sub_82081358 is the sine and sub_82081428 the cosine; both take f1 and answer there. The game works out all
    // four in this order sin(pitch) is used two times below, so keep it
    ctx.f1.f64 = pitch;
    Call(ctx, base, math_sine);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        sinePitch = Single(ctx.f1.f64);
    }
    // z = -cos(yaw) * sin(pitch)
    ctx.f1.f64 = yaw;
    Call(ctx, base, math_cosine);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        StoreFloat(direction + 8, -Single(Single(ctx.f1.f64) * sinePitch));
    }
    // y = sin(yaw) * sin(pitch)
    ctx.f1.f64 = yaw;
    Call(ctx, base, math_sine);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        StoreFloat(direction + 4, Single(Single(ctx.f1.f64) * sinePitch));
    }
    // x = cos(pitch)
    ctx.f1.f64 = pitch;
    Call(ctx, base, math_cosine);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        StoreFloat(direction, Single(ctx.f1.f64));
    }
    // Rotate the direction by the matrix; its up vector is at +28
    uint32_t result = Call(ctx, base, matrix3x3_transform_vector, object + 4, direction, other);
    Copy(out, object + 28, 12);
    return result;
})

// Clears flag 0x200 of the multiplayer block (+340) on every object that has one.
// (name unconfirmed)
H3_REPLACE_INT(8229C920, objects_clear_flag_200, { return ClearObjectFlag(ctx, base, 0x200, 0); })

// Clears flag 0x400 of the multiplayer block (+340) on every object that has one, except those with 0x200.
// (name unconfirmed)
H3_REPLACE_INT(8229CA28, objects_clear_flag_400, { return ClearObjectFlag(ctx, base, 0x400, 0x200); })

// Creates an antenna (the kind that bends on a Warthog) on an object, hanging straight.
//   In:  r3 antenna tag; r4 object handle
//   Out: r3 = its handle, or NONE; both ends start at rest, the tip the tag's length (+60) up
// (name unconfirmed)
H3_REPLACE_INT(82367558, antenna_new, {
    uint32_t datum = ctx.r3.u32, owner = ctx.r4.u32;
    if (datum == kNone || owner == kNone)
        return kNone;
    GuestFrame frame(ctx, base, 64);
    uint32_t tag = objects::RawTagAddress(datum);
    // Take a free place in the antennas' table
    uint32_t handle = Call(ctx, base, datum_new, objects::TlsSlot(ctx, tls::kAntennas));
    if (handle == kNone)
        return kNone;
    // Each is 100 bytes. Fill it in: which tag, which object, and everything at rest
    uint32_t entry = Load32(objects::TlsSlot(ctx, tls::kAntennas) + 68) + (handle & 0xFFFF) * 100;
    Store8(entry + 5, 1);
    Store8(entry + 4, int32_t(Load32(tag + 64)) < 2 ? 1u : 0u);
    Store32(entry + 8, datum);
    Store32(entry + 12, owner);
    // No speed, and no time gone by
    uint32_t zero = Load32(kZero);
    Store32(entry + 20, zero);
    Store32(entry + 16, zero);
    Store32(entry + 24, zero);
    // It isn't linked to another one yet
    Store32(entry + 84, kNone);
    Store16(entry + 52, 0);
    Store32(entry + 40, zero);
    Store32(entry + 44, zero);
    Store32(entry + 48, zero);
    Copy(entry + 28, entry + 16, 12);
    // The second end begins where the first one is, plus the length straight up. (0 times the length, added to x and
    // y, is what the original does)
    uint32_t scratch = frame.Address(0);
    Copy(scratch, entry + 16, 12);
    // Its counters begin at 0
    Store16(entry + 80, 0);
    Store32(entry + 68, zero);
    Store32(entry + 72, zero);
    Store32(entry + 76, zero);
    ppc::FlushModeOff flushModeOff(ctx);
    // The middle is a little above the place; how much is in the tag
    double offset = Real(tag + 60), side = Single(offset * Real(kZero));
    double up = Single(Real(scratch + 8) + offset);
    StoreFloat(entry + 56, Single(side + Real(scratch)));
    StoreFloat(entry + 60, Single(side + Real(scratch + 4)));
    StoreFloat(entry + 64, up);
    return handle;
})

// Takes an object out of its flock, and makes everyone in every flock who followed it stop doing so.
// The game calls this when a small Flood creature disappears.
//   In:  r3 object handle
//   Out: +32 (who it follows) = NONE for each flock member that pointed at the object
// (name unconfirmed)
H3_REPLACE_INT(8255DE38, flock_forget_object, {
    uint32_t handle = ctx.r3.u32, r3 = handle;
    GuestFrame frame(ctx, base, 80);
    uint32_t object = ObjectOf(ctx, handle);
    // Is it a member of a flock? Then its data (+374 says where) starts with the flock's handle
    if (Load32(object + 368) == 1)
    {
        uint32_t block = object + uint32_t(int32_t(int16_t(Load16(object + 374))));
        if (block != 0 && Load32(block) != kNone)
            r3 = Call(ctx, base, flock_remove_object, Load32(block), handle);
    }
    // The AI is switched off
    uint32_t state = objects::TlsSlot(ctx, tls::kAiGlobals);
    if (Load8(state + 1) == 0)
        return r3;
    // Set up a cursor over all flocks on the stack
    uint32_t current = frame.Address(0), iterator = frame.Address(4), copy = frame.Address(16);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, objects::TlsSlot(ctx, tls::kFlocks));
    while (Load8(state + 1) != 0)
    {
        r3 = Call(ctx, base, data_iterator_next, iterator);
        Store32(current, r3);
        uint32_t index = Load32(iterator + 4);
        Store32(copy, index);
        if (r3 == 0)
            return 0;
        // Go through the flock: +8 is its first member, and each member knows the next one (+4 of its data)
        uint32_t entry = Load32(objects::TlsSlot(ctx, tls::kFlocks) + 68) + (index & 0xFFFF) * 76;
        uint32_t member = Load32(entry + 8);
        while (member != kNone)
        {
            uint32_t other = ObjectOf(ctx, member);
            // Only a member of a flock (1) has this data; without it the chain ends here
            if (Load32(other + 368) != 1)
                break;
            uint32_t block = other + uint32_t(int32_t(int16_t(Load16(other + 374))));
            if (block == 0)
                break;
            // Does it follow our object? Then it has nobody to follow any more
            if (Load32(block + 32) == handle)
                Store32(block + 32, kNone);
            member = Load32(block + 4);
        }
    }
    return r3;
})

// Chooses which weapons a multiplayer map gets.
//   In:  r3 options; r4 the set; -1 and -2 are special and stored as they are
//   Out: options +32; in multiplayer an unknown set becomes the map's own
// (name unconfirmed)
H3_REPLACE_INT(82264C58, map_variant_set_weapon_set, {
    uint32_t object = ctx.r3.u32, value = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Two special values are always fine. Otherwise the set has to exist, but this is only checked in multiplayer
    // (2)
    int32_t index = int16_t(value);
    if (index != -1 && index != -2 && Load32(kLevelStage + 4) == 2)
    {
        uint32_t weaponSet = Call(ctx, base, multiplayer_universal_get_weapon_set, value);
        Store16(object + 32, weaponSet == 0 ? 0xFFFFu : value);
        return weaponSet;
    }
    Store16(object + 32, value);
    return object;
})

// Chooses which vehicles a multiplayer map gets.
//   In:  r3 options; r4 the set, or -1 for the map's own
//   Out: options +34. An unknown set resets +32, the weapons, instead: it looks like a mistake in the game
// (name unconfirmed)
H3_REPLACE_INT(82264CD0, map_variant_set_vehicle_set, {
    uint32_t object = ctx.r3.u32, variant = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Does the set exist? This is only checked in multiplayer (2)
    if (int16_t(variant) != -1 && Load32(kLevelStage + 4) == 2)
    {
        uint32_t vehicleSet = Call(ctx, base, multiplayer_universal_get_vehicle_set, variant);
        if (vehicleSet == 0)
        {
            Store16(object + 32, 0xFFFF);
            return vehicleSet;
        }
        // Not in multiplayer, or the map's own set: take it without a question
        Store16(object + 34, variant);
        return vehicleSet;
    }
    Store16(object + 34, variant);
    return object;
})

// Turns a character's eyes toward the camera, or toward the point it is told to look at (+484).
//   In:  r3 object handle; r5 how many nodes; r6 their matrices (52 bytes each)
//   Out: the matrices of the two eye nodes (+577 and +578)
// (name unconfirmed: "eyes" is a guess from the two nodes, marker 157 and the small limits)
H3_REPLACE_INT(823625F8, object_aim_eye_nodes, {
    uint32_t object = ctx.r3.u32, count = ctx.r5.u32, entries = ctx.r6.u32;
    GuestFrame frame(ctx, base, 160);
    // Only when its animation allows it
    uint32_t result = Call(ctx, base, unit_animation_test, object);
    if (!True(result))
        return result;
    // Where should it look? Either at the point it was told to...
    uint32_t data = Data(ctx, object), state = 0;
    if (Load32(data + 392) & 0x8000)
        state = data + 484;
    else
    {
        if (((Load32(data + 372) >> 23) & 1) == 0)
            return result;
        // ... or at the camera of the first player at this console (968 bytes each)
        uint32_t players = objects::TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184;
        int32_t index = -1;
        for (int32_t i = 0; i < 4; ++i)
        {
            if (Load32(players + uint32_t(i) * 4) != kNone)
            {
                index = i;
                break;
            }
        }
        if (index < 0)
            return result;
        state = objects::TlsSlot(ctx, tls::kObservers) + uint32_t(index) * 968 + 272;
    }
    if (state == 0)
        return result;
    // Marker 157 says which way its face points
    result = Call(ctx, base, object_markers_get, object, names::kHead, frame.Address(0), 1u, 0u);
    if (int16_t(result) <= 0)
        return result;
    // Turn both eyes. -1 means that the model doesn't have that node
    for (uint32_t offset : { 577u, 578u })
    {
        int32_t entry = int8_t(Load8(data + offset));
        if (entry >= 0 && entry < int32_t(count))
            result = Call(ctx, base, node_aim_at_point, state, entries + uint32_t(entry) * 52, frame.Address(56));
    }
    return result;
})

// Slows a Hornet (a vehicle of the kind "vtol") down over the ground, without changing how it falls or rises.
//   In:  r3 the vehicle; only while it isn't attached to another object
//   Out: its velocity; the part lost each tick is the tag's drag times the object's +684, at most all of it
// (name unconfirmed)
H3_REPLACE_INT(82376C58, vtol_apply_sideways_drag, {
    uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    uint32_t data = Data(ctx, object);
    // Where the tag keeps the drag
    uint32_t definition = Load32(objects::RawTagAddress(Load32(data)) + 872);
    if (Load32(data + 16) != kNone)
        return object;
    // Get its velocity (and three more vectors) onto the stack
    uint32_t center = frame.Address(0), point = frame.Address(16);
    Call(ctx, base, object_get_relative_velocities, object, frame.Address(32), center, frame.Address(48), point);
    // From here on only maths. The original works with a general direction for "up", (0, 0, 1), which is why there
    // is so much multiplying by 0
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kOne = 0x820221FC, kZero = 0x8202251C;  // 1.0; 0.0
    double x = Real(center), y = Real(center + 4), z = Real(center + 8);
    double scale = Real(data + 684), size = Real(definition + 64), global = Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
    double zero = Real(kZero), one = Real(kOne);
    double sum = Single(y + x);
    double middle = Single(sum * zero + z);
    double offset = Single(middle * zero);
    // How much is lost in this tick, from nothing (0) to everything (1)
    double p = Single(Single(size * scale) * global);
    double clamp;
    if (p > zero && !(Single(Single(global * scale) * size) < one))
        clamp = one;
    else
        clamp = p > zero ? p : zero;  // (0 also when p is no number at all)
    // And how much stays
    double factor = Single(one - clamp);
    // Split the velocity in a part along "up" and the rest. Only the rest is made smaller
    double dx = Single(x - offset), dy = Single(y - offset), dz = Single(z - middle);
    StoreFloat(center, Single(Real(point) + Single(Single(dx * factor) + offset)));
    StoreFloat(center + 4, Single(Real(point + 4) + Single(Single(dy * factor) + offset)));
    StoreFloat(center + 8, Single(Real(point + 8) + Single(Single(dz * factor) + middle)));
    // Give the object its new velocity
    return Call(ctx, base, object_set_velocities_and_wake, object, frame.Address(32), center);
})

// The usual animation of a creature (an infection form) is over. If it was waiting for that to do something, it does it now.
//   In:  r3 object handle; r4 the slot that reports it; ignored when it isn't the object's first (+354)
//   Out: r3 = 1 when a request (+364 bit 1) was waiting
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(823973C8, motor_task_creature_default_ended, {
    uint32_t object = ctx.r3.u32, attachment = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t data = Data(ctx, object);
    // Another slot: not for us
    if (data + uint32_t(Short(data + 354)) != attachment)
        return 0;
    // Is an animation playing at all? (+17 on, +0 a real graph, +10 a real animation)
    uint32_t part = data + uint32_t(Short(data + 336));
    if (Load8(part + 17) == 0 || Load32(part) == kNone || Load16(part + 10) >= 32768)
        return 0;
    // It was "landing_dead": note that it lies there
    if (Load32(part + 144) == 80)
    {
        Store16(data + 364, Load16(data + 364) | 8);
        Store16(part + 128, Load16(part + 128) | 1);
    }
    // Is a request waiting (bit 1), and nothing in its way (bit 2)?
    uint32_t flags = Load16(data + 364);
    if (((flags >> 1) & 1) == 0)
        return 0;
    if ((flags >> 2) & 1)
        return 0;
    // It isn't waiting any more: 0xFFFD is everything but bit 1
    Store16(data + 364, Load16(data + 364) & 0xFFFD);
    // Pass it on
    if (Load32(data + 368) != kNone && Load32(Data(ctx, object) + 368) == 0)
        Call(ctx, base, creature_raise_body, object);
    return 1;
})

// Marks one of an object's physics bodies (flag 8), found from the Havok body it belongs to.
// Havok, the physics library, lets the game attach numbered properties to its bodies: 0x2001 is the object's
// physics record, 0x2002 which of its bodies this is.
//   In:  r3 passed back when there is no body; r4 Havok body, or 0
//   Out: flag 8 at +68, except for motion types 6 and 7 (which don't move by physics)
// (name unconfirmed)
H3_REPLACE_INT(822607B0, havok_body_mark, {
    uint32_t definition = ctx.r4.u32;
    if (definition == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Which object's physics record does the body belong to?
    uint32_t block = Call(ctx, base, havok_body_get_object, definition);
    // The original keeps the answer in r6, and the next function may see it there
    ctx.r6.u64 = ctx.r3.u64;
    // And which of that object's bodies is it?
    uint32_t part = Call(ctx, base, havok_body_get_index, definition);
    if (block == 0xFFFFFFFF)
        return part;
    // Physics records are 144 bytes, with a list of bodies (72 bytes each) at +32
    uint32_t element = Load32(Load32(kPhysicsBodies) + 68) + (block & 0xFFFF) * 144;  // the physics bodies, 144 bytes each
    uint32_t entry = Load32(element + 32) + part * 72;
    // Bodies that don't move by physics are left alone
    uint32_t shape = Load8(Load32(entry + 64) + 168);
    if (shape != 7 && shape != 6)
        Store8(entry + 68, Load8(entry + 68) | 8);
    return part;
})

// Notes that a player, or the AI, just did something, on the unit and everything it carries.
//   In:  r3 object handle; r5 flags: 1 skip players, 2 and 4 which of the player's two timers to start
//   Out: the player's +678 or +679 = the timer in ticks; r3 = NONE. Calls itself for attached units
// (name unconfirmed)
H3_REPLACE_INT(82322390, object_set_player_timers, {
    uint32_t object = ctx.r3.u32, r4 = ctx.r4.u32, flags = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // +380 is the player who controls it
    uint32_t data = Data(ctx, object), player = Load32(data + 380);
    if (player == kNone)
    {
        // No player: it may be controlled by the AI
        uint32_t actor = Load32(data + 364);
        if (actor != kNone)
            Call(ctx, base, actor_consider_device_used, actor, r4, flags);
    }
    else
    {
        int32_t which = int16_t(flags);
        // Not in one kind of map (4), and not if players are to be skipped
        if (Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) != simulation::kClient && (which & 1) == 0)
        {
            uint32_t unit = Load32(objects::TlsSlot(ctx, tls::kPlayers) + 68) + (player & 0xFFFF) * 880;
            // The time in ticks, rounded to the nearest. The original works this out on the stack
            int32_t time = int16_t(Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
            uint32_t slot = frame.Address(0);
            Store64(slot, uint64_t(int64_t(time)));
            int32_t ticks;
            {
                ppc::FlushModeOff flushModeOff(ctx);
                ticks = ppc::Fctiwz(Single(Single(double(time)) * Real(0x8203CD2C) + Real(0x82022DC0)));  // 0.666; 0.5
            }
            Store32(slot, uint32_t(ticks));
            // Start the timer that was asked for
            if (which & 4)
                Store8(unit + 679, uint32_t(ticks));
            else if (which & 2)
                Store8(unit + 678, uint32_t(ticks));
        }
    }
    // Do the same for every unit that is attached to it (4099 has the bits of all unit types)
    for (uint32_t child = Load32(data + 12); child != kNone;)
    {
        uint32_t childData = Data(ctx, child);
        if (objects::ShiftBit(uint32_t(int32_t(int8_t(Load8(childData + 154))))) & 4099)
            Call(ctx, base, object_set_player_timers, child, r4, flags);
        child = Load32(childData + 8);
    }
    return kNone;
})

// Tells which physics body moves each of a model's nodes (its bones).
//   In:  r4 object handle
//   Out: r3 {+0 how many nodes, +4 the body for each entry (255 for none), +260 the body without a entry}
// (name unconfirmed)
H3_REPLACE_INT(8225A160, object_get_node_body_map, {
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t data = Data(ctx, object);
    // From the object to its tag, its model, and the model's physics tag. Any of these may be missing
    uint32_t model = Load32(objects::RawTagAddress(Load32(data)) + 64);
    Store32(out, 0);
    Store8(out + 260, 0xFF);
    if (model == kNone)
        return out;
    uint32_t physics = Load32(objects::RawTagAddress(model) + 60);
    if (physics == kNone)
        return out;
    uint32_t definition = objects::RawTagAddress(physics);
    uint32_t record = Load32(Load32(kPhysicsBodies) + 68) + (Load32(data + 160) & 0xFFFF) * 144;  // the object's physics record, 144 bytes each
    Store32(out, Load32(definition + 312));
    // Start with 255, "none", for every entry
    Call(ctx, base, memory_fill, out + 4, kNone, 256u);
    // Go through all bodies (72 bytes each), and through all shapes of each
    for (int32_t i = 0; i < int32_t(Load32(record + 36)); ++i)
    {
        for (int32_t j = 0; j < int32_t(Load32(Load32(record + 32) + uint32_t(i) * 72 + 16)); ++j)
        {
            uint32_t body = Load32(record + 32) + uint32_t(i) * 72;
            // Which entry in the physics tag is this shape's?
            int32_t entry = int8_t(Load8(Load32(body + 12) + uint32_t(j)));
            if (entry == -1)
                continue;
            // And which entry of the model does that belong to?
            int32_t node = Short(Load32(definition + 92) + uint32_t(entry * 176));
            if (node == -1)
                Store8(out + 260, uint32_t(i));
            else
                Store8(out + 4 + uint32_t(node), uint32_t(i));
        }
    }
    return out;
})
