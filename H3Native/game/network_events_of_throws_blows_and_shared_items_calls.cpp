// Events of a match that are told to the other consoles about throws, blows, vehicles and equipment, and the state of items that all
// consoles share.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "cseries/bit_streams.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82087AF0, tag_get);
H3_GAME_FUNCTION(82099F30, object_get_marker_position);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820EBA28, object_get_timer_fraction_remaining);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(82220790, bitstream_write_vector);
H3_GAME_FUNCTION(82220B48, bits_read_speed);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82233D30, effect_start_at_hit);
H3_GAME_FUNCTION(822AFB18, vector3d_pack_19_bits);
H3_GAME_FUNCTION(822AFC18, vector3d_unpack_19_bits);
H3_GAME_FUNCTION(82328378, unit_can_take_equipment);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(8235A5E8, equipment_use);
H3_GAME_FUNCTION(82373DF0, object_set_team_for_all);
H3_GAME_FUNCTION(823ADBD8, bitstream_write_point);
H3_GAME_FUNCTION(823ADDB0, bitstream_read_point);
H3_GAME_FUNCTION(823AF138, simulation_entity_get_object);
H3_GAME_FUNCTION(823AF198, simulation_entity_get_object_of_kind);
H3_GAME_FUNCTION(823D2398, shared_object_get_object);
H3_GAME_FUNCTION(8240B128, shared_object_begin_state);
H3_GAME_FUNCTION(8240B3A8, shared_object_begin_making);
H3_GAME_FUNCTION(8240B530, shared_object_make_from_state);
H3_GAME_FUNCTION(8240B6C0, shared_object_compare_state);
H3_GAME_FUNCTION(8240C9D0, shared_object_get_fewest_bits);
H3_GAME_FUNCTION(8240D178, shared_object_read_state);
H3_GAME_FUNCTION(8240EA10, position_get_worth_near_players);
H3_GAME_FUNCTION(8240EB58, tag_write_to_message);
H3_GAME_FUNCTION(8240EBD8, tag_read_from_message);
H3_GAME_FUNCTION(824342C0, item_state_read);
H3_GAME_FUNCTION(82435008, device_get_loose_parts);
H3_GAME_FUNCTION(8243A638, weapon_stop_for_event);
H3_GAME_FUNCTION(82446E00, console_knows_shared_thing);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    namespace names = h3::native::names;
    namespace actions = h3::native::actions;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kUpVector = 0x8203AAE4;  // the direction 0, 0, 1
    constexpr uint32_t kDamageDefinitionName = 0x8204835C;
    constexpr uint32_t kEquipmentDefinitionName = 0x820488D4;
    constexpr uint32_t kThrowDefinitionName = 0x820489C4;
    constexpr uint32_t kClangDefinitionName = 0x82048A28;
    constexpr uint32_t kClangEffectName = 0x82048A94;
    constexpr uint32_t kPickupDefinitionName = 0x82048B08;
}

// Writes the bytes of this kind of event into a packet: a character lets go of the grenade that it throws.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
//        r7 isForOthers: 1 to name the target by its shared thing, 0 by the object itself
// (name unconfirmed)
H3_REPLACE_INT(82431CA8, unit_throw_release_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32, isForOthers = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t k15 = 0x82022BBC, k0_01 = 0x820334A8;
    constexpr uint32_t kGrenade = 0, kEquipment = 1;
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(event), 1u);
    const uint32_t kindOfThrow = SignedShort(event);
    if (kindOfThrow == kGrenade)
        Call(ctx, base, bitstream_write_bits, stream, Load32(event + 4), 2u);  // which of the four kinds
    else if (kindOfThrow == kEquipment)
        Call(ctx, base, tag_write_to_message, kThrowDefinitionName, stream, Load32(event + 4));
    // From where, and in which direction
    Call(ctx, base, bitstream_write_point, stream, event + 8, 16u, 0u, 0u);
    const uint32_t directionBits = Call(ctx, base, vector3d_pack_19_bits, event + 20);
    Call(ctx, base, bitstream_write_bits, stream, directionBits, 19u);
    // Is it thrown at somebody? This is known when a player aims well enough
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(event + 32)));
    if (Load8(event + 32) == 0)
        return stream;
    if (True(isForOthers))
    {
        // For other consoles the short number (10 and 4 bits), otherwise the full one
        const uint32_t thing = Load32(event + 40);
        Call(ctx, base, bitstream_write_bits, stream, thing & 0x3FF, 10u);
        Call(ctx, base, bitstream_write_bits, stream, thing >> 28, 4u);
    }
    else
    {
        Call(ctx, base, bitstream_write_bits, stream, Load32(event + 36), 32u);
    }
    // On which place of the object it is aimed, if it is known
    Call(ctx, base, bitstream_write_bool, stream, Load32(event + 44) != kNone ? 1u : 0u);
    const uint32_t marker = Load32(event + 44);
    if (marker != kNone)
        Call(ctx, base, bitstream_write_bits, stream, marker, 5u);
    // Where exactly, seen from there
    ctx.f1.f64 = Real(k0_01);
    ctx.f2.f64 = Real(k15);
    return Call(ctx, base, bitstream_write_vector, stream, 0u, event + 48, 0u, 0u, 8u);
})

// Reads the bytes of this kind of event from a packet: a character lets go of the grenade that it throws.
//   In:  r5 event: the bytes of the event, filled in here
//        r6 stream: the packet
//        r7 isForOthers: 1 if the target is named by its shared thing, 0 by the object itself
//   Out: r3 = 1 if it makes sense
// (name unconfirmed)
H3_REPLACE_INT(82431DE8, unit_throw_release_read, {
    constexpr uint32_t k15 = 0x82022BBC, k0_01 = 0x820334A8;
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32, isForOthers = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t kindOfThrow = Call(ctx, base, bitstream_read_bits, stream, 1u);
    Store16(event, uint32_t(uint16_t(kindOfThrow)));
    if (int16_t(uint32_t(uint16_t(kindOfThrow))) < 0 || int16_t(uint32_t(uint16_t(kindOfThrow))) >= 2)
        return 1;
    if (int16_t(uint32_t(uint16_t(kindOfThrow))) < 1)
    {
        const uint32_t grenadeRead = Call(ctx, base, bitstream_read_bits, stream, 2u);
        Store32(event + 4, grenadeRead);
    }
    else if (int16_t(uint32_t(uint16_t(kindOfThrow))) == 1)
    {
        const uint32_t tag = Call(ctx, base, tag_read_from_message, kThrowDefinitionName, stream);
        Store32(event + 4, tag);
    }
    // From where, and where to
    Call(ctx, base, bitstream_read_point, stream, event + 8, 16u, 0u);
    const uint32_t directionBits = Call(ctx, base, bitstream_read_bits, stream, 19u);
    Call(ctx, base, vector3d_unpack_19_bits, directionBits, event + 20);
    const uint32_t hasTarget = Call(ctx, base, bitstream_read_bool, stream);
    Store8(event + 32, hasTarget);
    // At whom it is thrown: an object, and which of its places
    if (True(hasTarget))
    {
        if (True(isForOthers))
        {
            // The short number (10 and 4 bits), or the full one
            const uint32_t thingLow = Call(ctx, base, bitstream_read_bits, stream, 10u);
            const uint32_t thingHigh = Call(ctx, base, bitstream_read_bits, stream, 4u);
            Store32(event + 40, (thingHigh << 28) | thingLow);
        }
        else
        {
            const uint32_t target = Call(ctx, base, bitstream_read_bits, stream, 32u);
            Store32(event + 36, target);
        }
        // On which place of the object it is aimed, if it is known
        const uint32_t hasMarker = Call(ctx, base, bitstream_read_bool, stream);
        if (True(hasMarker))
        {
            const uint32_t marker = Call(ctx, base, bitstream_read_bits, stream, 5u);
            Store32(event + 44, marker);
        }
        else
        {
            Store32(event + 44, kNone);
        }
        // Where exactly, seen from there
        ctx.f1.f64 = Real(k0_01);
        ctx.f2.f64 = Real(k15);
        Call(ctx, base, bits_read_speed, stream, 0u, event + 48, 0u, 0u, 8u);
    }
    else
    {
        // At nobody
        Store32(event + 40, kNone);
        Store32(event + 36, kNone);
        Store32(event + 44, kNone);
    }
    // A grenade: one of the four kinds. A thing: there must be data about its kind
    if (Load16(event) == 0)
    {
        const uint32_t grenadeKind = Load32(event + 4);
        return int32_t(grenadeKind) < 0 || int32_t(grenadeKind) >= 4 ? 0 : 1;
    }
    const uint32_t isThere = Call(ctx, base, tag_get, 0x6974656Du, Load32(event + 4));
    return (isThere != 0 ? 1u : 0u);
})

// Finds the object in this console at which another console says that something is thrown.
//   In:  r5 event: the bytes of the event: +32 whether there is one, +40 what stands for it; +36 is filled in here
// (name unconfirmed)
H3_REPLACE_INT(82431FB0, unit_throw_release_find_target, {
    const uint32_t event = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t hasTarget = Load8(event + 32);
    Store32(event + 36, kNone);
    if (hasTarget == 0)
        return ctx.r3.u32;
    // The number of this console for the same thing
    const uint32_t object = Call(ctx, base, shared_object_get_object, Load32(event + 40));
    Store32(event + 36, object);
    return object;
})

// Another console says that a character lets go of what it throws: lets it do the same here, even if it has died in the meantime.
//   In:  r5 things: +0 the character
//        r7 event: what is thrown, from where, in which direction, and at whom
//   Out: r3 = 1 if it does
// (name unconfirmed)
H3_REPLACE_INT(82431FF0, unit_throw_release_apply, {
    enum : uint32_t { kThrowsGrenade = 0, kThrowsEquipment = 1, kActionBytes = 52 };
    const uint32_t event = ctx.r7.u32, things = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t unit = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), 1u);
    if (unit == kNone)
        return 0;
    // A dead one may do it once: bit 8 of the object notes that
    const uint32_t data = Data(ctx, unit), isDead = Load32(data + 276) >> 2 & 1;
    if (True(isDead))
    {
        if ((Load8(data + 214) & 8) != 0)
            return 0;
        Store8(data + 214, Load8(data + 214) | 8);
    }
    // The event: {what is thrown (16 bits), +4 which kind, +8 from where, +20 in which direction, +32 (byte) at an object, +36 which one,
    // +44 which marker of it, +48 how far from the marker}
    uint32_t direction = event + 20;
    if (Load8(event + 32) != 0 && Load32(event + 36) != kNone)
    {
        if (const uint32_t target = Call(ctx, base, simulation_entity_get_object, Load32(event + 36)); target != kNone)
        {
            // On this console the target may be somewhere else: throw to where it is here
            const uint32_t way = frame.Address(0);
            Call(ctx, base, object_get_marker_position, target, Load32(event + 44), way);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(way + i, Single(Single(Real(event + 48 + i) + Real(way + i)) - Real(event + 8 + i)));
            Call(ctx, base, vector3d_normalize, way);
            if (ctx.f1.f64 > Real(kZero))
                direction = way;
        }
    }

    // An action: {what, +4 what it needs, .., from where and in which direction}
    const uint32_t what = SignedShort(event);
    if (what == kThrowsGrenade)
    {
        const uint32_t action = frame.Address(80), grenadeKind = Signed8(Load32(event + 4));
        SetToZero(action, kActionBytes);
        Store8(Data(ctx, unit) + 651, grenadeKind);
        Store8(Data(ctx, unit) + 650, grenadeKind);
        Store8(action + 5, 1);
        Store8(action + 6, isDead);
        Store32(action, actions::kGrenade);
        Copy(action + 8, event + 8, 12);
        Copy(action + 20, direction, 12);
        Call(ctx, base, object_submit_action, unit, action);
        return 1;
    }
    if (what != kThrowsEquipment)
        return 0;
    const uint32_t action = frame.Address(16);
    SetToZero(action, kActionBytes);
    Store8(action + 9, 1);
    Store8(action + 10, isDead);
    Store32(action, actions::kEquipment);
    Store32(action + 4, Load32(event + 4));
    Copy(action + 12, event + 8, 12);
    Copy(action + 24, direction, 12);
    Call(ctx, base, object_submit_action, unit, action);
    return 1;
})

// Gives the number 99. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(824322D0, number_get_99, {
    return 99;
})

// Writes the bytes of this kind of event into a packet: a character's blow hits.
//   In:  r5 event: its bytes {where, +12 from which direction, +24 the damage's tag, +28 the tag of the damage when two blows meet, or NONE, +32 and
//          +34 (2 bytes each) which piece of the map was hit, or NONE, +36 and +40 more about that place, +44 and +48 two numbers, +52 how strong,
// +56
//          (byte) one more}
//        r6 stream: the packet
//   Out: r3 = the packet
// (name unconfirmed)
H3_REPLACE_INT(82432338, unit_melee_damage_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    constexpr uint32_t kStrengthBits = 8;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const auto Write = [&](uint32_t number, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, number, bits); };
    // For something that may be missing: one bit says whether it is there
    const auto WriteIsThere = [&](uint32_t number) { Call(ctx, base, bitstream_write_bool, stream, number != kNone ? 1u : 0u); };
    // Where, and from which direction
    Call(ctx, base, bitstream_write_point, stream, event, 12u, 0u, 0u);
    Write(Call(ctx, base, vector3d_pack_19_bits, event + 12), 19);
    Call(ctx, base, tag_write_to_message, kDamageDefinitionName, stream, Load32(event + 24));
    WriteIsThere(Load32(event + 28));
    if (Load32(event + 28) != kNone)
        Call(ctx, base, tag_write_to_message, kClangDefinitionName, stream, Load32(event + 28));
    // The place on the map that was hit
    WriteIsThere(SignedShort(event + 34));
    if (SignedShort(event + 34) != kNone)
    {
        Write(SignedShort(event + 34), 8);
        Write(SignedShort(event + 32), 11);
        WriteIsThere(Load32(event + 36));
        if (Load32(event + 36) != kNone)
            Write(Load32(event + 36), 12);
        Write(Load32(event + 40), 17);
    }
    Write(Load32(event + 44) + 1, 8);
    Write(Load32(event + 48) + 1, 6);
    // How strong, from 0 to 1
    ctx.f1.f64 = Real(event + 52);
    ctx.f2.f64 = Real(kZero);
    ctx.f3.f64 = Real(kOne);
    Write(Call(ctx, base, real_quantize, stream, 0u, 0u, uint32_t(kStrengthBits), 0u, 0u), kStrengthBits);
    Store32(stream + 48, Load32(stream + 48) + kStrengthBits);
    Write(Load8(event + 56), 8);
    return stream;
})

// Reads the bytes of this kind of event from a packet: a character's blow hits.
//   In:  r5 event: the bytes of the event, filled in here
//        r6 stream: the packet
// (name unconfirmed)
H3_REPLACE_INT(824324E0, unit_melee_damage_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Where, and from which direction
    Call(ctx, base, bitstream_read_point, stream, event, 12u, 0u);
    const uint32_t directionBits = Call(ctx, base, bitstream_read_bits, stream, 19u);
    Call(ctx, base, vector3d_unpack_19_bits, directionBits, event + 12);
    const uint32_t tag = Call(ctx, base, tag_read_from_message, kDamageDefinitionName, stream);
    Store32(event + 24, tag);
    const uint32_t hasClang = Call(ctx, base, bitstream_read_bool, stream);
    // The damage if two blows meet
    if (True(hasClang))
    {
        const uint32_t clangTag = Call(ctx, base, tag_read_from_message, kClangDefinitionName, stream);
        Store32(event + 28, clangTag);
    }
    else
    {
        Store32(event + 28, kNone);
    }
    const uint32_t hasPlace = Call(ctx, base, bitstream_read_bool, stream);
    // The place on the map that was hit
    if (True(hasPlace))
    {
        // The number of the surface, in four parts
        const uint32_t second = Call(ctx, base, bitstream_read_bits, stream, 8u);
        Store16(event + 34, second);
        const uint32_t first = Call(ctx, base, bitstream_read_bits, stream, 11u);
        Store16(event + 32, first);
        const uint32_t hasThird = Call(ctx, base, bitstream_read_bool, stream);
        if (True(hasThird))
        {
            const uint32_t third = Call(ctx, base, bitstream_read_bits, stream, 12u);
            Store32(event + 36, third);
            const uint32_t fourth = Call(ctx, base, bitstream_read_bits, stream, 17u);
            Store32(event + 40, fourth);
        }
        else
        {
            Store32(event + 36, kNone);
            const uint32_t fourth2 = Call(ctx, base, bitstream_read_bits, stream, 17u);
            Store32(event + 40, fourth2);
        }
    }
    else
    {
        // Nothing of the map
        Store16(event + 34, kNone);
        Store16(event + 32, kNone);
        Store32(event + 36, kNone);
        Store32(event + 40, kNone);
    }
    // The part of the body and its bone. -1 stands for "none", so one is added
    const uint32_t regionAndOne = Call(ctx, base, bitstream_read_bits, stream, 8u);
    Store32(event + 44, regionAndOne - 1);
    const uint32_t nodeAndOne = Call(ctx, base, bitstream_read_bits, stream, 6u);
    // How strong
    const double one = Real(kOne);
    const double zero = Real(kZero);
    Store32(event + 48, nodeAndOne - 1);
    const uint32_t strengthBits = Call(ctx, base, bitstream_read_bits, stream, 8u);
    ctx.f1.f64 = zero;
    ctx.f2.f64 = one;
    Call(ctx, base, real_dequantize, strengthBits, 0u, 0u, 8u, 0u);
    const double strength = ctx.f1.f64;
    StoreFloat(event + 52, strength);
    const uint32_t flags = Call(ctx, base, bitstream_read_bits, stream, 8u);
    Store8(event + 56, flags);
    return 1;
})

// Writes the bytes of this kind of event into a packet: a character begins to strike.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
H3_REPLACE_INT(82432B88, unit_melee_initiate_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(event), 2u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(event + 2), 2u);
    return stream;
})

// Reads the bytes of this kind of event from a packet: a character begins to strike.
//   In:  r5 event: its bytes, filled in here {(2 bytes) which blow, 1 to 3, +2 (2 bytes) in which way, 0 to 2}
//        r6 stream: the packet
//   Out: r3 = 1 if it makes sense
H3_REPLACE_INT(82432BD8, unit_melee_initiate_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    Store16(event, Call(ctx, base, bitstream_read_bits, stream, 2u));
    Store16(event + 2, Call(ctx, base, bitstream_read_bits, stream, 2u));
    // Two bits can say more than there is
    const int32_t blow = Short(event), way = Short(event + 2);
    return blow >= 1 && blow <= 3 && way >= 0 && way <= 2 ? 1 : 0;
})

// Another console says that a character begins to strike: lets it do the same here, unless the news comes from a player with a bad
// connection.
//   In:  r5 things: +0 the character, +4 the one it strikes at, or -1
//        r7 event: +0 which blow, +2 how
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(82432C80, unit_melee_initiate_apply, {
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kIsDead = 4, kUnits = 0x1003;  // characters, vehicles and giants
    constexpr uint32_t kFifth = 0x8203385C;           // 0.2
    constexpr uint32_t kReloads[] = {actions::kPrimaryWeaponPrimaryReload, actions::kPrimaryWeaponSecondaryReload,
        actions::kSecondaryWeaponPrimaryReload, actions::kSecondaryWeaponSecondaryReload};
    const uint32_t unit = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), 1u);
    // At whom
    uint32_t target = Load32(things + 4);
    if (target != kNone)
        target = Call(ctx, base, simulation_entity_get_object_of_kind, target, kUnits);
    if (unit == kNone)
        return 0;
    const uint32_t data = Data(ctx, unit);
    if ((Load32(data + 276) & kIsDead) != 0 || Load16(event + 2) == 1)
        return 0;
    // How many ticks the news from the player is late; the host allows a fifth of a second
    const uint32_t player = Load32(data + 380);
    const int32_t delay = player != kNone ? int8_t(Load8(TlsElement(ctx, kPlayers, player, 880) + 61)) : 0;
    const int32_t mostDelay = int32_t(ToWhole(Single(ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4)) * Real(kFifth) + Real(kHalf))));
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient && delay >= mostDelay)
        return 0;
    const uint32_t action = frame.Address(16);
    SetToZero(action, 52);
    // Its weapons stop what they do
    const uint32_t now = Data(ctx, unit), firstPlace = Signed8(Load8(now + 602)), secondPlace = Signed8(Load8(now + 603));
    const uint32_t firstWeapon = firstPlace != kNone ? Load32(now + 608 + firstPlace * 4) : kNone;
    const uint32_t secondWeapon = secondPlace != kNone ? Load32(now + 608 + secondPlace * 4) : kNone;
    if (firstWeapon != kNone)
        Call(ctx, base, weapon_stop_for_event, firstWeapon, 0u, 0u);
    if (secondWeapon != kNone)
        Call(ctx, base, weapon_stop_for_event, secondWeapon, 0u, 0u);
    // And it stops reloading them
    for (const uint32_t reload : kReloads)
        if (const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, reload); slot != 0)
            Call(ctx, base, motor_slot_interrupt, unit, slot, 1u);
    // The action: a blow {which action, +4 which blow, +6 how, +8 and +9 1, +12 at whom, .., 52 bytes}
    SetToZero(action, 52);
    Store8(action + 8, 1);
    Store8(action + 9, 1);
    Store32(action + 12, target);
    Store32(action, actions::kMeleePlayer);
    Store16(action + 4, Load16(event));
    Store16(action + 6, Load16(event + 2));
    Call(ctx, base, object_submit_action, unit, action);
    return 0;
})

// Gives the number 67. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(82432F30, number_get_67, {
    return 67;
})

// Tells how much an event at a place matters to a player: the nearer the more.
//   In:  r4 the event, +4 the place
//        r5 player: for whom
// (name unconfirmed)
H3_REPLACE_DOUBLE(82432F38, unit_melee_clang_get_distance_worth, {
    const uint32_t event = ctx.r4.u32, player = ctx.r5.u32;
    Call(ctx, base, position_get_worth_near_players, event + 4, 0u, player);
    return ctx.f1.f64;
})

// Writes the bytes of this kind of event into a packet: two blows meet each other.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
H3_REPLACE_INT(82432FA0, unit_melee_clang_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, tag_write_to_message, kClangEffectName, stream, Load32(event));
    Call(ctx, base, bitstream_write_point, stream, event + 4, 12u, 0u, 0u);
    const uint32_t directionBits = Call(ctx, base, vector3d_pack_19_bits, event + 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, directionBits, 19u);
    return stream;
})

// Reads the bytes of this kind of event from a packet: two blows meet each other.
//   In:  r5 event: the bytes of the event, filled in here
//        r6 stream: the packet
H3_REPLACE_INT(82433018, unit_melee_clang_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t tag = Call(ctx, base, tag_read_from_message, kClangEffectName, stream);
    Store32(event, tag);
    Call(ctx, base, bitstream_read_point, stream, event + 4, 12u, 0u);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t directionBits = Call(ctx, base, bitstream_read_bits, stream, 19u);
    Call(ctx, base, vector3d_unpack_19_bits, directionBits, event + 16);
    return 1;
})

// Another console says that two blows meet each other: shows the effect.
//   In:  r7 event: +0 the effect, +4 where, +16 the direction
//   Out: r3 = 1 if the effect is there
H3_REPLACE_INT(82433090, unit_melee_clang_apply, {
    const uint32_t event = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t effect = Load32(event);
    const uint32_t isThere = Call(ctx, base, tag_get, 0x65666665u, effect);
    // Only if this console has the effect
    if (isThere != 0)
    {
        Call(ctx, base, effect_start_at_hit, effect, event + 4, event + 16, kUpVector, 1u, 1u, 0u, 0u);
        return 1;
    }
    return 0;
})

// Another console says that somebody turns a vehicle over: lets the vehicle do that, if they are near enough.
//   In:  r5 things: +0 the vehicle, +4 the character
//   Out: r3 = 1 if it does
// (name unconfirmed)
H3_REPLACE_INT(82433180, vehicle_flip_apply, {
    constexpr uint32_t k16 = 0x82022BA0;
    const uint32_t things = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t vehicle = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), 2u);
    const uint32_t unit = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things + 4), 4099u);
    // Both must be known on this console
    if (vehicle != kNone && unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        const uint32_t data2 = Data(ctx, vehicle);
        // Both must still be whole
        if (((Load32(data + 276) >> 2) & 1) == 0 && ((Load32(data2 + 276) >> 2) & 1) == 0)
        {
            // At most four units away
            const double unitX = Real(data + 32);
            const double vehicleX = Real(data2 + 32);
            const double vehicleZ = Real(data2 + 40);
            const double unitZ = Real(data + 40);
            const double unitY = Real(data + 36);
            const double vehicleY = Real(data2 + 36);
            const double awayY = Single(vehicleY - unitY);
            const double awayX = Single(vehicleX - unitX);
            const double awayZ = Single(vehicleZ - unitZ);
            if (!(Single(awayY * awayY + Single(awayX * awayX + Single(awayZ * awayZ))) > Real(k16)))
            {
                SetToZero(frame.Address(0), 52);
                Store32(frame.Address(4), unit);
                Store32(frame.Address(0), 21);
                return Call(ctx, base, object_submit_action, vehicle, frame.Address(0));
            }
        }
    }
    return 0;
})

// Writes the bytes of this kind of event into a packet: a vehicle does a trick in the air.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
H3_REPLACE_INT(82433308, vehicle_trick_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    Call(ctx, base, bitstream_write_bits, stream, Load32(event), 2u);
    return stream;
})

// Reads the bytes of this kind of event from a packet: a vehicle does a trick in the air.
//   In:  r5 event: the bytes of the event, filled in here
//        r6 stream: the packet
H3_REPLACE_INT(82433320, vehicle_trick_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t trick = Call(ctx, base, bitstream_read_bits, stream, 2u);
    Store32(event, trick);
    return 1;
})

// Another console says that a vehicle does a trick: lets it do the same here, if it is of the kind that can.
//   In:  r5 things: +0 the vehicle
//        r7 event: +0 which trick, 0 to 3
//   Out: r3 = 1 if it makes sense
// (name unconfirmed)
H3_REPLACE_INT(82433360, vehicle_trick_apply, {
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t vehicle = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), 2u);
    if (vehicle == kNone)
        return 0;
    const uint32_t trick = Load32(event);
    // One of the four tricks?
    if (int32_t(trick) < 0 || int32_t(trick) >= 4)
        return 0;
    const uint32_t physicsType = Call(ctx, base, vehicle_get_physics_type, vehicle);
    // Only this kind of vehicle
    if (physicsType == 4)
        Call(ctx, base, object_set_team_for_all, Data(ctx, vehicle) + 1112, vehicle, trick);
    return 1;
})

// Tells how many bits an event about picking something up takes in a packet.
//   In:  r4 the event, +24 its bytes: +0 what is picked up
H3_REPLACE_INT(82433400, unit_pickup_get_fewest_bits, {
    const uint32_t event = ctx.r4.u32;
    if (Load16(Load32(event + 24)) != 1)
        return 15;
    return 31;
})

// Writes the bytes of this kind of event into a packet: a character picks something up.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
// (name unconfirmed)
H3_REPLACE_INT(82433480, unit_pickup_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(event), 3u);
    const uint32_t tagResult = Call(ctx, base, tag_write_to_message, kPickupDefinitionName, stream, Load32(event + 4));
    // Only some things have something more to say
    if (Load16(event) != 1)
        return tagResult;
    Call(ctx, base, bitstream_write_memory, stream, event + 8, 16u);
    return stream;
})

// Writes the bytes of this kind of event into a packet: a character uses its equipment.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
H3_REPLACE_INT(824338E0, unit_equipment_use_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    return Call(ctx, base, tag_write_to_message, kEquipmentDefinitionName, stream, Load32(event));
})

// Reads the bytes of this kind of event from a packet: a character uses its equipment.
//   In:  r5 event: the bytes of the event, filled in here
//        r6 stream: the packet
H3_REPLACE_INT(824338F8, unit_equipment_use_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t tag = Call(ctx, base, tag_read_from_message, kEquipmentDefinitionName, stream);
    Store32(event, tag);
    return 1;
})

// Another console says that a character uses its equipment: lets it do the same here, if it still has the same.
//   In:  r5 things: +0 the character
//        r7 event: +0 which kind of equipment
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(82433940, unit_equipment_use_apply, {
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kUnits = 0x1003, kEquipment = 640;  // characters, vehicles and giants
    const uint32_t unit = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), kUnits), kind = Load32(event);
    if (unit == kNone || kind == kNone)
        return 0;
    // Is it of that kind, and is that kind loaded here?
    const uint32_t data = Data(ctx, unit), equipment = Load32(data + kEquipment);
    if (equipment == kNone || Load32(Data(ctx, equipment)) != kind || Call(ctx, base, tag_get, 0x65716970u, kind) == 0)  // "eqip"
        return 0;
    if (const uint32_t equipmentNow = Load32(data + kEquipment); equipmentNow != kNone)
        Call(ctx, base, equipment_use, equipmentNow, unit);
    return 0;
})

// Another console wants a character to pick up equipment: lets it do that, if it can.
//   In:  r5 things: +0 the character, +4 the equipment
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(82433A68, unit_equipment_pickup_apply, {
    const uint32_t things = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t unit = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), 4099u);
    const uint32_t equipment = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things + 4), 8u);
    if (unit != kNone && equipment != kNone)
    {
        const uint32_t canTakeEquipment = Call(ctx, base, unit_can_take_equipment, unit, equipment);
        // The action: taking it
        if (True(canTakeEquipment))
        {
            SetToZero(frame.Address(0), 52);
            Store32(frame.Address(4), equipment);
            Store32(frame.Address(0), 58);
            Call(ctx, base, object_submit_action, unit, frame.Address(0));
        }
    }
    return 0;
})

// Gives the name of the values that all consoles share about items.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82433B18, item_shared_get_name, {
    constexpr uint32_t kTextItem = 0x82042DF8;
    return kTextItem;
})

// Gives the size of the values that all consoles share about items, in bytes.
H3_REPLACE_INT(82433B28, item_shared_get_size, {
    return 168;
})

// Gives the number 18. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(82433B30, number_get_18, {
    return 18;
})

// Fills in the state of an item as it is at the beginning, before anything has changed.
//   In:  r5 description: what kind of item it is
//        r7 the state, 168 bytes
//   Out: r3 = 1 if there is such a kind
H3_REPLACE_INT(82433B38, item_shared_begin_state, {
    const uint32_t description = ctx.r5.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, state, 0u, 168u);
    const uint32_t isGood = Call(ctx, base, shared_object_begin_state, description, state);
    if (True(isGood))
    {
        // What only items have
        Store8(state + 160, 0);
        Store8(state + 161, 0);
        Store8(state + 162, 0);
        Store16(state + 164, kNone);
        return 1;
    }
    return 0;
})

// Compares an item with the state that the other consoles know, writes the new values into it, and tells what has changed.
//   In:  r4 object: the item
//        r5 wanted: which values are to be compared, one bit for each
//        r7 state: the state that the others know, changed here
//   Out: r3 = the values that have changed, one bit for each
// (name unconfirmed)
H3_REPLACE_INT(82433BA8, item_shared_collect_changes, {
    const uint32_t object = ctx.r4.u32, wanted = ctx.r5.u32, state = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kOfAllObjects = 0x3FFF, kLiesStill = 1 << 14, kIsDeployed = 1 << 15, kIsWorking = 1 << 16, kOwner = 1 << 17,
        kEquipment = 1 << 3;
    const uint32_t data = Data(ctx, object);
    const auto IsEquipment = [&] { return (ShiftBit(Signed8(Load8(data + 154))) & kEquipment) != 0; };
    // First what all objects have
    uint32_t changes = Call(ctx, base, shared_object_compare_state, object, wanted & kOfAllObjects, state);
    // Then the values of items, one byte each: takes it over, if it is another one than before
    const auto Compare = [&](uint32_t at, uint32_t value, uint32_t change)
    {
        if (value == Load8(at))
            return;
        Store8(at, value);
        changes |= change;
    };
    if ((wanted & kLiesStill) != 0)
        Compare(state + 160, (Load32(data + 172) >> 9) & 1, kLiesStill);
    if ((wanted & kIsDeployed) != 0)
    {
        // Equipment has states with names: is it in the one that is called "deploy"?
        const bool isDeployed = IsEquipment() && Load16(data + 336) != 0xFFFF &&
            Load32(data + SignedShort(data + 336) + 144) == names::kDeploy;
        Compare(state + 161, isDeployed, kIsDeployed);
    }
    if ((wanted & kIsWorking) != 0)
    {
        // Equipment works as long as it has time left
        bool hasTime = false;
        if (IsEquipment())
        {
            Call(ctx, base, object_get_timer_fraction_remaining, object);
            hasTime = ctx.f1.f64 > Real(kZero);
        }
        Compare(state + 162, hasTime, kIsWorking);
    }
    if ((wanted & kOwner) != 0)
    {
        // The player whose equipment it is; the others only need the place in the list of players
        const uint32_t owner = IsEquipment() ? Load32(data + 384) : kNone;
        if (Signed16(owner) != SignedShort(state + 164))
        {
            Store16(state + 164, owner);
            changes |= kOwner;
        }
    }
    return changes;
})

// Makes an item that another console has.
//   In:  r3 kind: the functions of its kind
//        r5 description: what kind of item it is
//        r6 changes: which values the state has
//        r8 state: its state
//   Out: r3 = the new object, or -1
H3_REPLACE_INT(82433D68, item_shared_make_object, {
    const uint32_t kind = ctx.r3.u32, description = ctx.r5.u32, changes = ctx.r6.u32, state = ctx.r8.u32;
    GuestFrame frame(ctx, base, 432);
    const uint32_t definitionTag = Load32(description + 8);
    Store16(frame.Address(340), 0);
    Store8(frame.Address(347), 0);
    if (definitionTag != kNone)
    {
        // "item": weapons, equipment and the like
        const uint32_t isThere = Call(ctx, base, tag_get, 0x6974656Du, definitionTag);
        // Is this kind of item loaded on this map?
        if (isThere != 0)
        {
            Call(ctx, base, shared_object_begin_making, description, state, changes, frame.Address(0));
            return Call(ctx, base, shared_object_make_from_state, kind, description, state, 0u, frame.Address(0));
        }
    }
    return kNone;
})

// Tells whether the other console already knows the thing to which this one is attached.
//   In:  r4 entry: the entry of the shared thing, +36 its state
//        r5 consoleAt: the console
//   Out: r3 = 1 if the state can be sent
// (name unconfirmed)
H3_REPLACE_INT(82433FA0, shared_object_can_be_sent, {
    const uint32_t entry = ctx.r4.u32, consoleAt = ctx.r5.u32;
    const uint32_t parentThing = Load32(Load32(entry + 36) + 104);
    if (parentThing == kNone)
        return 1;
    return Call(ctx, base, console_knows_shared_thing, Load32(consoleAt), parentThing);
})

// Gives the number 110. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(82433FC0, number_get_110, {
    return 110;
})

// Tells how many bits the smallest of the changed values about items takes in a packet.
//   In:  r4 thing: the number of the shared thing, only handed on
//        r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(82434038, item_shared_get_fewest_bits, {
    const uint32_t thing = ctx.r4.u32, changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt), objectBits = frame.Address(0);
    Call(ctx, base, shared_object_get_fewest_bits, thing, changesAt, objectBits);
    // How many bits each value of an item needs, together with the 4 bits that say what has changed
    struct Size { uint32_t changes; int32_t bits; };
    static constexpr Size kSizes[] = {{1u << 14, 19}, {1u << 15, 19}, {1u << 16, 19}, {1u << 17, 23}};
    int32_t fewest = int32_t(Load32(objectBits) + 4);
    for (const Size& size : kSizes)
        if ((changes & size.changes) != 0)
            fewest = std::min(fewest, size.bits);
    return uint32_t(fewest);
})

// Reads the changed values about an item from a packet.
//   In:  r3 kind: the functions of its kind
//        r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//        r9 hasSharedNumbers: objects are named by their number as shared things, not by their handle
H3_REPLACE_INT(82434108, item_shared_read_state, {
    const uint32_t kind = ctx.r3.u32, changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    const uint32_t hasSharedNumbers = ctx.r9.u32;
    // The same function reads the items of all kinds
    return Call(ctx, base, item_state_read, kind, 0u, changesAt, state, stream, hasSharedNumbers);
})

// Reads the changed values about an item from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r5 changesAt: which values were in the packet goes here, one bit for each
//        r6 state: filled in here
//        r7 stream: the packet
//        r8 hasSharedNumbers: objects are named by their number as shared things, not by their handle
//   Out: r3 = 1 if everything in it makes sense
// (name unconfirmed)
H3_REPLACE_INT(824342C0, item_state_read, {
    constexpr int32_t kMostPlayers = 16;
    enum { kLiesStill = 1 << 14, kIsActive = 1 << 15, kIsWorking = 1 << 16, kOwner = 1 << 17 };
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r6.u32, stream = ctx.r7.u32, hasSharedNumbers = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    // First what every kind of object has
    const uint32_t isObjectGood = Call(ctx, base, shared_object_read_state, 0u, changesAt, state, stream, hasSharedNumbers);
    const auto ReadBool = [&] { return Call(ctx, base, bitstream_read_bool, stream); };
    const auto NoteChange = [&](uint32_t change) { Store32(changesAt, Load32(changesAt) | change); };
    const auto ReadSwitch = [&](uint32_t to, uint32_t change) {
        if (!True(ReadBool()))
            return;
        Store8(to, ReadBool());
        NoteChange(change);
    };
    // Does it lie still? Is it a piece of equipment that is in one of its states, or that works just now?
    ReadSwitch(state + 160, kLiesStill);
    ReadSwitch(state + 161, kIsActive);
    ReadSwitch(state + 162, kIsWorking);
    // The player whose equipment it is. The message has the number plus 1, so that 0 means nobody
    bool isGood = true;
    if (True(ReadBool()))
    {
        const uint32_t ownerAndOne = Call(ctx, base, bitstream_read_bits, stream, 5u);
        Store16(state + 164, ownerAndOne - 1);
        NoteChange(kOwner);
        const int32_t owner = Short(state + 164);
        isGood = owner == -1 || (owner >= 0 && owner < kMostPlayers);
    }
    // Nothing may have been read past the end: {.., +8 the bytes of the message, .., +24 the bits read so far}
    return isGood && True(isObjectGood) && !EndedTooEarly(stream) ? 1 : 0;
})

// Gives the name of the values that all consoles share about things of all other kinds.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82434440, generic_shared_get_name, {
    constexpr uint32_t kTextGeneric = 0x82048FFC;
    return kTextGeneric;
})

// Gives the size of the values that all consoles share about things of all other kinds, in bytes.
H3_REPLACE_INT(82434450, generic_shared_get_size, {
    return 580;
})

// Gives a number with one bit for each of the values of a thing that matter to the other consoles.
H3_REPLACE_INT(82434458, generic_shared_get_usual_changes, {
    return 0x5B3F;
})

// Tells whether another console may become responsible for a thing: not for one that belongs to the map and has no number of its own.
//   In:  r4 the object
//   Out: r3 = 1 if it may
// (name unconfirmed)
H3_REPLACE_INT(82434460, generic_shared_may_change_owner, {
    const uint32_t object = ctx.r4.u32;
    uint32_t top = object;
    if (object != kNone)
    {
        // The thing to which it is attached
        do
        {
            const uint32_t data = Data(ctx, top);
            if (((Load32(data + 4) >> 26) & 1) == 0)
                break;
            top = Load32(data + 16);
        } while (top != kNone);
    }
    const uint32_t data2 = Data(ctx, top);
    // +155: where it comes from. 2: it was made while the game ran; +24: the place of the map where it appears again and again
    if (Load8(data2 + 155) == 2 && Load16(data2 + 24) == 0xFFFF)
        return 0;
    return 1;
})

// Fills in what another console must know to make the same thing: which kind, where it comes from, and its variant.
//   In:  r4 the object
//        r6 description: filled in here, 20 bytes
// (name unconfirmed)
H3_REPLACE_INT(824344E0, generic_shared_describe, {
    constexpr uint32_t kVariantBytes = 56;
    const uint32_t description = ctx.r6.u32, object = ctx.r4.u32, data = Data(ctx, object);
    // Which kind of object, where it comes from, and by which rules it is made anew
    Store32(description, SignedShort(data + 22));
    Store32(description + 4, 0);
    Store16(description + 4, Load16(data + 24));
    Store8(description + 6, Load8(data + 214) >> 2 & 1);
    Store32(description + 8, Load32(data));
    Store32(description + 12, Signed8(Load8(data + 215)));
    // The variant of its model has a name (+0 of its 56 bytes in the model's tag), which is the same on all consoles
    const uint32_t variant = Signed8(Load8(data + 186));
    const uint32_t model = variant != kNone ? Load32(TagData(Load32(data)) + 64) : kNone;
    Store32(description + 16, model != kNone ? Load32(Load32(TagData(model) + 104) + variant * kVariantBytes) : 0);
    return ctx.r3.u32;
})

// Fills in the state of a thing as it is at the beginning, before anything has changed.
//   In:  r5 description: what kind of thing it is
//        r7 the state, 580 bytes
//   Out: r3 = 1 if there is such a kind
H3_REPLACE_INT(824345B8, generic_shared_begin_state, {
    const uint32_t description = ctx.r5.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, state, 0u, 580u);
    const uint32_t isGood = Call(ctx, base, shared_object_begin_state, description, state);
    if (True(isGood))
        return 1;
    return 0;
})

// Compares a thing with the state that the other consoles know, writes the new values into it, and tells what has changed.
//   In:  r4 the object
//        r5 wanted: which values are to be compared, one bit for each
//        r7 state: the state that the others know, changed here
//   Out: r3 = the values that have changed, one bit for each
// (name unconfirmed)
H3_REPLACE_INT(82434608, generic_shared_collect_changes, {
    const uint32_t object = ctx.r4.u32, wanted = ctx.r5.u32, state = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 480);
    constexpr uint32_t kPartsMoved = 0x4000, kParts = 8, kPlaceBytes = 52, kAllPlaces = kParts * kPlaceBytes;
    constexpr uint32_t kPartsBefore = 160, kPlacesBefore = 164;  // in the state
    uint32_t changes = 0;
    if ((wanted & kPartsMoved) != 0)
    {
        const uint32_t parts = Call(ctx, base, device_get_loose_parts, object), places = frame.Address(0);
        StoreFloat(places, Real(kZero));
        Call(ctx, base, memory_fill, places + 4, 0u, kAllPlaces - 4);
        // The places of the parts that move on their own. Without such parts nothing can have changed
        if (parts != 0)
        {
            const uint32_t body = Load32(Load32(kPhysicsBodies) + 68) + (Load32(Data(ctx, object) + 160) & 0xFFFF) * 144;
            for (uint32_t i = 0; i < kParts; ++i)
                if ((ShiftBit(i) & parts) != 0)
                    Call(ctx, base, body_part_get_place, body, i, places + i * kPlaceBytes);
            // Other parts than before, or have they moved?
            if (parts != Load32(state + kPartsBefore) || CompareBytes(places, state + kPlacesBefore, kAllPlaces) != 0)
            {
                Store32(state + kPartsBefore, parts);
                Call(ctx, base, memory_copy, state + kPlacesBefore, places, kAllPlaces);
                changes = kPartsMoved;
            }
        }
    }
    return Call(ctx, base, shared_object_compare_state, object, wanted & 0x3FFF, state) | changes;
})
