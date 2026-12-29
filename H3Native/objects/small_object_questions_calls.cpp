// Small functions about objects: their type's own functions, their children and markers, weapons in hands, vehicles, contacts, and lists of
// objects.
//
// They only read, or call other functions of the game in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cstdint>

H3_GAME_FUNCTION(820A58D0, message_list_empty);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820D61B0, data_iterator_next_with_flags);  // tls_datum_iterator_next
H3_GAME_FUNCTION(820D76B8, object_get_animation_channel);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(820FE390, animation_state_advance);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82104E40, havok_body_get_index);
H3_GAME_FUNCTION(82104E90, havok_body_get_property_2004);
H3_GAME_FUNCTION(82105F00, contacts_end_like);
H3_GAME_FUNCTION(82110A38, object_delete_at_once);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82149720, object_get_render_state);
H3_GAME_FUNCTION(821FC848, object_play_sound);
H3_GAME_FUNCTION(8231A698, object_find_in_tree);
H3_GAME_FUNCTION(8231A730, object_put_to_rest);
H3_GAME_FUNCTION(8231A7D0, object_delete_now);
H3_GAME_FUNCTION(8231D8D0, object_place_nodes);
H3_GAME_FUNCTION(8231E6B0, object_update_sphere_and_place);
H3_GAME_FUNCTION(82349888, weapon_fire_marked_barrels);
H3_GAME_FUNCTION(82354BE0, unit_weapon_event);
H3_GAME_FUNCTION(8263B5A0, havok_body_is_awake);
H3_GAME_FUNCTION(8264C0F8, havok_motion_get_mass);  // how heavy a body of the physics is

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kWeapon = 2, kBiped = 0;           // types of objects
    constexpr uint32_t kRenderStateSize = 1228;

    // Calls one of the functions in the description of what a unit does now (such as to walk, or to sit in a seat)
    uint32_t CallStateFunction(PPCContext& ctx, uint8_t* base, uint32_t which)
    {
        const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), kind = Load32(data + uint32_t(Short(data + 358)));
        const uint32_t function = Load32((kind != kNone ? Load32(kMotorStates + kind * 4) : 0) + which);
        return function != 0 ? CallIndirect(ctx, base, function, unit) : 0;
    }

    // Calls the same function of every part that an object's type consists of (a warthog is an object, a unit and a vehicle), if a part
    // has it
    template <typename... Args>
    uint32_t CallTypeParts(PPCContext& ctx, uint8_t* base, uint32_t which, uint32_t object, Args... args)
    {
        const uint32_t type = Load32(kObjectTypes + uint32_t(Byte(Data(ctx, object) + 154)) * 4);
        uint32_t result = object;
        for (uint32_t part = type + 172; Load32(part) != 0; part += 4)
            if (const uint32_t function = Load32(Load32(part) + which); function != 0)
                result = CallIndirect(ctx, base, function, object, args...);
        return result;
    }

    // Which weapon does a unit have in its first hand? -1: none
    uint32_t WeaponInHand(uint32_t unitData)
    {
        const int32_t slot = Byte(unitData + 602);
        return slot == -1 ? kNone : Load32(unitData + 608 + uint32_t(slot) * 4);
    }
}

// Is a certain bit set for a vehicle that can drive or fly by itself?
//   In:  r3 the vehicle
//   Out: r3 = the bit; always 0 for tanks, cars and one more kind
// (name unconfirmed)
H3_REPLACE_INT(820DC2A8, vehicle_get_flag_2, {
    const uint32_t vehicle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t kind = Call(ctx, base, vehicle_get_physics_type, vehicle);
    if (kind < 2 || kind >= 10 || kind == 8)
        return 0;
    return Load32(Data(ctx, vehicle) + 276) >> 2 & 1;
})

// Gives the place that an animation wants for its object, if it has one.
//   In:  r3 {.., +84 not 0: there is one, +88 its record}; r4 where to put it (six numbers)
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(820DC560, animation_get_wanted_place, {
    const uint32_t state = ctx.r3.u32, to = ctx.r4.u32;
    if (Load32(state + 84) == 0)
        return 0;
    const uint32_t record = Load32(state + 88);
    if ((Load32(record + 84) & 1) == 0)
        return 0;
    Copy(to, record + 88, 24);
    return 1;
})

// Does this kind of vehicle need the ground (or a fixed place) to move?
//   In:  r4 the vehicle
//   Out: r3 = 1 for the kinds 0, 1, 3, 5, 6 and 8
// (name unconfirmed)
H3_REPLACE_INT(820DC5B8, vehicle_kind_is_on_ground, {
    constexpr uint32_t kKinds = 1u << 0 | 1u << 1 | 1u << 3 | 1u << 5 | 1u << 6 | 1u << 8;
    GuestFrame frame(ctx, base, 16);
    const uint32_t kind = Call(ctx, base, vehicle_get_physics_type, ctx.r4.u32);
    return kind < 10 ? kKinds >> kind & 1 : 0;
})

// Does the physics move one of these bodies now?
//   In:  r3 {.., +32 the bodies (72 bytes each: .., +64 the body), +36 how many}
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(820DF668, physics_any_body_is_active, {
    const uint32_t bodies = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t cell = frame.Address(0);
    for (int32_t i = 0; i < int32_t(Load32(bodies + 36)); ++i)
        if (Load8(Call(ctx, base, havok_body_is_awake, cell, Load32(Load32(bodies + 32) + uint32_t(i) * 72 + 64))) != 0)
            return 1;
    return 0;
})

// Moves an animation on by one tick, if it plays and the character's animations aren't stopped.
//   In:  r3 the character's animations {.., +124 the tag with all of them, or -1, +128 (16 bits) bits: 1 stopped}; r4 the channel that goes
//        on {the tag of what it plays, .., +10 (16 bits) which animation, .., +17 (byte) 1}; r5 and r6 passed on
//   Out: r3 = what happened in it (see animation_state_advance), or 0
// (name unconfirmed)
H3_REPLACE_INT(820DF7D8, animation_channel_advance_if_playing, {
    const uint32_t object = ctx.r3.u32, other = ctx.r4.u32;
    if (Load32(object + 124) == kNone)
        return 0;
    if (Load8(other + 17) == 0 || Load32(other) == kNone || Load16(other + 10) >= 0x8000 || (Load16(object + 128) & 1) != 0)
        return 0;
    return Call(ctx, base, animation_state_advance, other, object);
})

// Works out again where an object is, and then the same for everything that is attached to it.
//   In:  r3 the object {.., +8 the next one of the same parent, +12 the first one that is attached to it}
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_INT(820E3258, object_place_with_children, {
    // Machines and creatures do this by themselves; so does everything with bit 4
    constexpr uint32_t kNotTypes = 1u << 7 | 1u << 12, kNotNow = 1u << 4;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, object_place_nodes, object);
    Call(ctx, base, object_update_sphere_and_place, object);
    for (uint32_t child = Load32(data + 12); child != kNone;)
    {
        const uint32_t childData = Data(ctx, child);
        if ((Load32(childData + 172) & kNotNow) == 0 && (ShiftBit(Load8(childData + 154)) & kNotTypes) == 0)
            Call(ctx, base, object_place_with_children, child);
        child = Load32(childData + 8);
    }
    return kNone;
})

// Notes five numbers for an object in a list for this moment, if that list is in use.
//   In:  r3 the object; r4 the numbers
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820E3C40, object_note_five_numbers, {
    constexpr uint32_t kIsUsed = 0x321CD, kNumbers = 0x140B4;  // the first is a slot
    const uint32_t object = ctx.r3.u32, lists = TlsSlot(ctx, tls::kObjectBroadphase);
    if (Load8(lists + kIsUsed) != 0)
        Copy(lists + kNumbers + (object & 0xFFFF) * 28, ctx.r4.u32, 20);
    return object;
})

// Asks one of the functions of what a unit does now. (See types/motor_names.h for the names of these states)
//   In:  r3 the unit
//   Out: r3 = what it says, or 0 when the state has no such function
// (name unconfirmed)
H3_REPLACE_INT(820E61D0, unit_state_ask_at_32, { return CallStateFunction(ctx, base, 32); })

// The same for the function before that one.
//   In:  r3 the unit
//   Out: r3 = what it says, or 0 when the state has no such function
// (name unconfirmed)
H3_REPLACE_INT(820E8F00, unit_state_ask_at_28, { return CallStateFunction(ctx, base, 28); })

// How heavy is one of an object's bodies, for calculations that can't use less than 1?
//   In:  r3 {.., +32 the bodies (72 bytes each: .., +64 the body)}; r4 which one
//   Out: f1 = its mass, 1 or more
// (name unconfirmed)
H3_REPLACE_FLOAT(820F1B10, physics_body_get_mass, {
    const uint32_t body = Load32(Load32(ctx.r3.u32 + 32) + ctx.r4.u32 * 72 + 64) + 160;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, havok_motion_get_mass, body);
    if (!(ctx.f1.f64 > Real(kOne)))
        return Real(kOne);
    Call(ctx, base, havok_motion_get_mass, body);
    return ctx.f1.f64;
})

// Tells every part of an object's type that something has happened (function 136 of each part).
//   In:  r3 the object; r4 to r6 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820FC2E0, object_type_call_at_136, {
    const uint32_t object = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    return CallTypeParts(ctx, base, 136, object, a, b, c);
})

// The same for function 144 of each part.
//   In:  r3 the object; r4 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82108530, object_type_call_at_144, {
    const uint32_t object = ctx.r3.u32, a = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    return CallTypeParts(ctx, base, 144, object, a);
})

// Attaches something to an object at one of its markers.
//   In:  r3 what; r4 the object; r5 the marker's name
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(820FD3B0, object_attach_at_marker, {
    const uint32_t thing = ctx.r3.u32, object = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t marker = frame.Address(0);  // {(short) the bone, .., +8 what the bone is turned by, .., +44 the place}
    Call(ctx, base, object_markers_get, object, name, marker, 1u, 0u);
    return Call(ctx, base, object_play_sound, thing, object, uint32_t(Load16(marker)), marker + 44, marker + 8);
})

// Which of its owner's four weapons is this one?
//   In:  r3 the weapon {.., +353 (byte) 1: somebody carries it, .., +364 the owner}
//   Out: r3 = 0 to 3, or -1 when nobody carries it
// (name unconfirmed)
H3_REPLACE_INT(82101498, weapon_get_slot_of_owner, {
    const uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), owner = Load8(data + 353) != 0 ? Load32(data + 364) : kNone;
    if (owner == kNone)
        return kNone;
    // The four weapons are from +608 of the owner on
    const uint32_t weapons = Data(ctx, owner) + 608;
    for (uint32_t slot = 0; slot < 4; ++slot)
        if (Load32(weapons + slot * 4) == weapon)
            return slot;
    return kNone;
})

// Gives the definition that belongs to one of an object's four running animations or actions.
//   In:  r3 the object; r4 the address of its record; r5, r6 passed on
//   Out: r3 = what the called function finds, or 0 when the record isn't one of the four
// (name unconfirmed)
H3_REPLACE_INT(82102240, object_get_definition_of_record, {
    constexpr uint32_t kRecordSize = 28;
    const uint32_t data = Data(ctx, ctx.r3.u32), records = data + uint32_t(Short(data + 354));
    uint32_t which = 0;
    while (which < 4 && records + which * kRecordSize != ctx.r4.u32)
        ++which;
    // The record isn't one of this object's
    if (which == 4)
        return 0;
    return Call(ctx, base, object_get_animation_channel, ctx.r3.u32, which);
})

// Ends the contact between two bodies of the physics.
//   In:  r3 {.., +4 bit 0: it has contacts, .., +32 its bodies (72 bytes each)}; r4 the address of what kind (short); r5 its body;
//        r6 the other body
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82105E70, physics_contact_end, {
    const uint32_t object = ctx.r3.u32, kindAt = ctx.r4.u32, body = ctx.r5.u32, other = ctx.r6.u32;
    // It has no contacts
    if ((Load32(object + 4) & 1) == 0)
        return object;
    GuestFrame frame(ctx, base, 48);
    const uint32_t otherNumber = Call(ctx, base, havok_body_get_index, other), number = Call(ctx, base, havok_body_get_index, body);
    const uint32_t otherObject = Call(ctx, base, havok_body_get_object, other),
        otherPart = Call(ctx, base, havok_body_get_property_2004, other);
    // Look in the list of its own body for contacts of this kind with the same part of the same object
    const uint32_t kind = Load16(kindAt), entry = Load32(object + 32) + Call(ctx, base, havok_body_get_index, body) * 72;
    return Call(ctx, base, contacts_end_like, entry, kind, otherPart, otherObject, number, otherNumber);
})

// Lets all weapons fire that were told to since the last time. They only do it now, when everything has moved.
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82110800, weapons_fire_marked_barrels, {
    constexpr uint32_t kWeapons = 1 << 2, kOnlyMoving = 2, kHasMarkedBarrel = 1;
    GuestFrame frame(ctx, base, 48);
    const uint32_t walk = frame.Address(0);
    BeginObjectSearch(walk, kWeapons);
    Store32(walk + 8, kOnlyMoving);
    while (True(Call(ctx, base, object_iterator_next, walk)))
        if ((Load16(Load32(walk) + 372) & kHasMarkedBarrel) != 0)
            Call(ctx, base, weapon_fire_marked_barrels, Load32(walk + 20), 0u, 0u, 0u, kNone);
    return 0;
})

// Takes everything away that a changed map (Forge) has placed in the level.
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(821109A0, objects_remove_forge_parts, {
    constexpr uint32_t kPlacedByForge = 1 << 4;  // a bit of an object
    GuestFrame frame(ctx, base, 32);
    const uint32_t foundAt = frame.Address(0), bitsAt = frame.Address(8);
    const uint32_t walk = frame.Address(12);  // {the table, +4 the object's handle, +8 its number}
    Store32(walk, TlsSlot(ctx, tls::kObjects));
    // The original keeps these on its stack: which bits it looks at, and how they have to be
    Store32(frame.Address(4), 2);
    Store8(bitsAt, kPlacedByForge);
    Store8(bitsAt + 1, kPlacedByForge);
    Store32(walk + 8, kNone);
    Store32(walk + 4, kNone);
    while (true)
    {
        const uint32_t found = Call(ctx, base, data_iterator_next_with_flags, walk, 2u, kPlacedByForge, kPlacedByForge);
        Store32(foundAt, found);
        if (found == 0)
            return 0;
        Call(ctx, base, object_delete_at_once, Load32(walk + 4));
    }
})

// Deletes an object at once, with all that hangs on it. Things that a map variant has placed on it are taken off first and stay.
//   In:  r3 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82110A38, object_delete_at_once, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    for (uint32_t part; (part = Call(ctx, base, object_find_in_tree, object)) != kNone;)
        Call(ctx, base, objects_detach, part);
    Call(ctx, base, object_put_to_rest, object);
    return Call(ctx, base, object_delete_now, object, 1u);
})

// Ends both films or sounds that a record may have running.
//   In:  r3 the record {.., +5232 and +5260: the first byte says whether it runs}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8211AAC8, record_end_both, {
    const uint32_t record = ctx.r3.u32;
    uint32_t result = record;
    GuestFrame frame(ctx, base, 32);
    // Empty the list of what is still to come, and note that it doesn't run
    for (uint32_t at : { 5232, 5260 })
        if (Load8(record + at) != 0)
        {
            result = Call(ctx, base, message_list_empty, record + at);
            Store8(record + at, 0);
        }
    return result;
})

// Lets the owner of a weapon play an animation that belongs to it, such as to reload.
//   In:  r3 the weapon; r4 which animation
//   Out: r3 = what the called function says; the weapon itself when nobody carries it
// (name unconfirmed)
H3_REPLACE_INT(821302F0, weapon_owner_play_animation, {
    const uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), which = ctx.r4.u32;
    if (Load8(data + 353) == 0 || Load32(data + 364) == kNone)
        return weapon;
    const uint32_t owner = Load32(data + 364), inOtherHand = WeaponInHand(Data(ctx, owner)) != weapon ? 1 : 0;
    return Call(ctx, base, unit_weapon_event, owner, weapon, which, inOtherHand);
})

// Is an object the character whose eyes a view looks through, or a weapon in its hands?
//   In:  r3 which view; r4 the object
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8215A430, view_object_is_own, {
    const uint32_t view = ctx.r3.u32, object = ctx.r4.u32;
    if (object == kNone || view == kNone || Load32(TlsSlot(ctx, tls::kDirectors) + view * 12 + 1412) != 0)
        return 0;
    const uint32_t entry = ObjectEntry(ctx, object);  // {.., +3 (byte) its type, .., +12 its data}
    const uint32_t owner = Load8(entry + 3) == kWeapon ? Load32(Load32(entry + 12) + 16) : object;
    if (owner == kNone || Load8(ObjectEntry(ctx, owner) + 3) != kBiped)
        return 0;
    return owner == Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (view + 50) * 4) ? 1 : 0;
})

// Gives how detailed an object was drawn before, for each view.
//   In:  r3 the object; r4 to r6 passed on
//   Out: r3 = the address, or 0
// (name unconfirmed)
H3_REPLACE_INT(8215A898, object_get_drawn_details, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t state = Call(ctx, base, object_get_render_state, ctx.r3.u32);
    return state == kNone ? 0 : TlsElement(ctx, tls::kObjectRenderStates, state, kRenderStateSize) + 1160;
})

// Gives what is kept of an object from one picture to the next, so that it can be drawn faster.
//   In:  r3 the object
//   Out: r3 = the address, or 0
// (name unconfirmed)
H3_REPLACE_INT(8215ACE8, object_get_drawing_cache, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t state = Call(ctx, base, object_get_render_state, ctx.r3.u32);
    return state == kNone ? 0 : TlsElement(ctx, tls::kObjectRenderStates, state, kRenderStateSize) + 568;
})
