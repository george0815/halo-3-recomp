// Events of a match that are told to the other consoles about characters (getting into vehicles, throwing, picking up), and the state of
// a character that all consoles share.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82087AF0, tag_get);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820D8058, unit_set_aiming_and_looking);
H3_GAME_FUNCTION(820E3EC8, object_set_active);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(8220AF70, player_get_colors);
H3_GAME_FUNCTION(822153B8, player_control_begin);
H3_GAME_FUNCTION(82220D10, fractions_are_same_when_packed);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(822AFD40, vector3d_equal_when_packed);
H3_GAME_FUNCTION(82318760, object_deactivate);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231AC78, object_remove_bodies_from_world);
H3_GAME_FUNCTION(8231ACF8, object_wake_physics);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(82325260, unit_may_enter_seat);
H3_GAME_FUNCTION(82328108, unit_take_equipment);
H3_GAME_FUNCTION(823282F0, unit_cancel_weapon_pickup);
H3_GAME_FUNCTION(823287F0, unit_empty_hands);
H3_GAME_FUNCTION(8232D370, unit_apply_weapon_from_network);
H3_GAME_FUNCTION(8232D620, weapon_apply_ammunition_from_network);
H3_GAME_FUNCTION(8232D770, unit_check_seat_change);
H3_GAME_FUNCTION(8232D940, unit_update_controller);
H3_GAME_FUNCTION(8232DAE0, object_begin_disappearing);
H3_GAME_FUNCTION(8232DB50, unit_fade_restart);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82354DE0, player_model_apply_customization);
H3_GAME_FUNCTION(823AF138, simulation_entity_get_object);
H3_GAME_FUNCTION(823AF198, simulation_entity_get_object_of_kind);
H3_GAME_FUNCTION(823C9170, bitstream_write_player_look);
H3_GAME_FUNCTION(823D2398, shared_object_get_object);
H3_GAME_FUNCTION(8240AAC0, object_get_own_shared_thing);
H3_GAME_FUNCTION(8240B128, shared_object_begin_state);
H3_GAME_FUNCTION(8240B3A8, shared_object_begin_making);
H3_GAME_FUNCTION(8240B530, shared_object_make_from_state);
H3_GAME_FUNCTION(8240B6C0, shared_object_compare_state);
H3_GAME_FUNCTION(8240BFF0, shared_object_apply_state);
H3_GAME_FUNCTION(8240C818, shared_object_write_description);
H3_GAME_FUNCTION(8240C9D0, shared_object_get_fewest_bits);
H3_GAME_FUNCTION(8240D840, shared_object_compare_states);
H3_GAME_FUNCTION(8240E9A0, shared_object_send_event);
H3_GAME_FUNCTION(8240EB58, tag_write_to_message);
H3_GAME_FUNCTION(8240EBD8, tag_read_from_message);
H3_GAME_FUNCTION(8243A638, weapon_stop_for_event);
H3_GAME_FUNCTION(82446E00, console_knows_shared_thing);
H3_GAME_FUNCTION(824FDF70, actor_create_for_unit);
H3_GAME_FUNCTION(8254D098, scenario_lookup_nested_datum);
H3_GAME_FUNCTION(8254D148, actor_starting_location_set);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace actions = h3::native::actions;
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

    // Where the addresses of some of the game's tables are in the thread's list
    constexpr uint32_t kSlot216 = 216;

    // Places in the game's memory
    constexpr uint32_t kNearlyZero = 0x8202490C;  // 0.0001
    constexpr uint32_t kZeroVectorY = 0x8203AA94;  // the rest of the vector 0, 0, 0
    constexpr uint32_t kZeroVectorZ = 0x8203AA98;
    constexpr uint32_t kThrowDefinitionName = 0x820489C4;

    // What a character throws, as it stands in the events about throwing
    enum WhatIsThrown : int32_t { kGrenadeIsThrown = 0, kEquipmentIsThrown = 1 };

    // Which values of a character have changed: one bit for each. The lowest 14 bits belong to every kind of object.
    enum UnitChanges : uint32_t
    {
        kOfObject = 0x3FFF, kSteering = 1u << 14, kVehicleSeat = 1u << 15, kAim = 1u << 16, kWeaponSet = 1u << 17,
        kFirstWeapon = 18, kFirstAmmunition = 22,  // the numbers of the first of four bits each
        kGrenades = 1u << 26, kVisibility = 1u << 27, kEquipment = 1u << 28, kIsTargeted = 1u << 29, kIsHidden = 1u << 30,
        kSmallNumber = 1u << 31
    };
    constexpr uint32_t kWeapons = 4;
    // One of the four weapons in the state that all consoles share, 16 bytes from +196 on: {what kind of weapon, +4 and +6 how it looks (16
    // bits each), +8 shots in it, +10 shots in the pocket (16 bits each), +12 how much charge}
    uint32_t SharedWeapon(uint32_t state, uint32_t index) { return state + 196 + index * 16; }

    // The player's full number (the count of its use in the upper half), or kNone if there is no player with this number.
    uint32_t PlayerWithNumber(const PPCContext& ctx, const uint8_t* base, int32_t number)
    {
        const uint32_t players = TlsSlot(ctx, kPlayers);
        if (number < 0 || number >= int32_t(Load32(players + 56)))
            return kNone;
        const uint32_t use = Load16(Load32(players + 68) + Load32(players + 36) * uint32_t(number));
        return use != 0 ? use << 16 | uint32_t(number) : kNone;
    }
}

// Gives the number 21. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242E7E8, number_get_21, {
    return 21;
})

// Gives the name of this kind of event: a vehicle does a trick in the air.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E7F0, vehicle_trick_get_name, {
    constexpr uint32_t kTextVehicleTrick = 0x82048798;
    return kTextVehicleTrick;
})

// Tells how this kind of event is sent: a vehicle does a trick in the air. It has no bits of its own and has to do with 1 thing, which
// the other console must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(8242E800, vehicle_trick_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x2800000);
    return ctx.r3.u32;
})

// Gives the number 9. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242E810, number_get_9, {
    return 9;
})

// Gives the name of this kind of event: a character picks something up.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E818, unit_pickup_get_name, {
    constexpr uint32_t kTextUnitPickup = 0x820487A8;
    return kTextUnitPickup;
})

// Tells how this kind of event is sent: a character picks something up. It takes 31 or 15 bits, depending on what it is.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
//        r5 the event, +24 its bytes
// (name unconfirmed)
H3_REPLACE_INT(8242E828, unit_pickup_get_importance, {
    const uint32_t answerAt = ctx.r3.u32, event = ctx.r5.u32;
    const uint32_t before = Load32(answerAt);
    const uint32_t bytes = Load32(event + 24);
    const uint32_t kindOfThing = Load16(bytes);
    Store32(answerAt, (before & 0x7FFFFF) | 0x2800000);
    // A weapon (1) has more to tell. The 2 things are the character and what it picks up; bit 23: it may be sent
    const uint32_t bits = kindOfThing == 1 ? 31 : 15;
    Store32(answerAt, (((before & 0x7FFFFF) | 0x2800000) & 0xFF800000) | (bits & 0x7FFFFF));
    return ctx.r3.u32;
})

// Gives the number 29. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242E860, number_get_29, {
    return 29;
})

// Gives the name of this kind of event: a character uses its equipment.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E868, unit_equipment_use_get_name, {
    constexpr uint32_t kTextUnitEquipmentUse = 0x820487B4;
    return kTextUnitEquipmentUse;
})

// Tells how this kind of event is sent: a character uses its equipment. It takes 32 bits and has to do with 1 thing, which the other
// console must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(8242E878, unit_equipment_use_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x2800020);
    return ctx.r3.u32;
})

// Gives the number 30. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242E888, number_get_30, {
    return 30;
})

// Gives the name of this kind of event: a character picks up equipment.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E890, unit_equipment_pickup_get_name, {
    constexpr uint32_t kTextUnitEquipmentPickup = 0x820487C8;
    return kTextUnitEquipmentPickup;
})

// Gives the number 14. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242E8A0, number_get_14, {
    return 14;
})

// Gives the name of the values that all consoles share about characters.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E8A8, unit_shared_get_name, {
    constexpr uint32_t kTextUnit = 0x8203EBBC;
    return kTextUnit;
})

// Gives the size of the values that all consoles share about characters, in bytes.
H3_REPLACE_INT(8242E8B8, unit_shared_get_size, {
    return 296;
})

// Gives the number 56. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242E8C0, number_get_56, {
    return 56;
})

// Gives a number with one bit for each of the values of a character that matter to the other consoles.
H3_REPLACE_INT(8242E8C8, unit_shared_get_usual_changes, {
    return 0xB7FFDB3F;
})

// Tells whether another console may become responsible for a character: only as long as it lives.
//   In:  r4 object: the character
//   Out: r3 = 1 if it may
// (name unconfirmed)
H3_REPLACE_INT(8242E8D8, unit_shared_may_change_owner, {
    const uint32_t object = ctx.r4.u32;
    return (~Load32(Data(ctx, object) + 276) >> 2) & 1;
})

// Fills in what another console must know to make the same character: which kind, where it comes from, its team, and how it looks.
//   In:  r4 object: the character
//        r6 description: filled in here, 56 bytes
// (name unconfirmed)
H3_REPLACE_INT(8242E908, unit_shared_describe, {
    const uint32_t object = ctx.r4.u32, description = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, object);
    // Begin with everything 0
    Call(ctx, base, memory_fill, description, 0u, 56u);
    const uint32_t data2 = Data(ctx, object);
    Store32(description + 8, Load32(data2));
    Store32(description, SignedShort(data2 + 22));
    Store16(description + 4, Load16(data2 + 24));
    Store8(description + 6, (uint32_t(Load8(data2 + 214)) >> 2) & 1);
    Store32(description + 12, Signed8(Load8(data2 + 215)));
    const uint32_t look = description + 16;
    // Begin with everything 0
    Call(ctx, base, memory_fill, look, 0u, 30u);
    const uint32_t player = Load32(data + 380);
    if (player != kNone)
    {
        const uint32_t result = Call(ctx, base, memory_copy, look, TlsElement(ctx, kPlayers, player, 880) + 112, 30u);
        Store32(description + 52, Load32(data + 376));
        return result;
    }
    const uint32_t variant = Load8(data + 186);
    // Otherwise the variant of the model
    if (Signed8(variant) != kNone)
    {
        const uint32_t modelTag = Load32(TagData(Load32(data)) + 64);
        if (modelTag != kNone)
        {
            Store32(description + 48, Load32(Load32(TagData(modelTag) + 104) + Signed8(variant) * 56));
            Store32(description + 52, Load32(data + 376));
            return look;
        }
    }
    Store32(description + 48, 0);
    Store32(description + 52, Load32(data + 376));
    return look;
})

// Fills in the state of a character as it is at the beginning, before anything has changed.
//   In:  r5 description: what kind of character it is
//        r7 the state, 296 bytes
//   Out: r3 = 1 if there is such a kind
// (name unconfirmed)
H3_REPLACE_INT(8242EA58, unit_shared_begin_state, {
    const uint32_t description = ctx.r5.u32, state = ctx.r7.u32;
    constexpr uint32_t kSize = 296, kForward = 12, kAim = 180, kWeapons = 196, kWeaponSize = 16, kWeaponCount = 4, kGrenades = 260, kGrenadeKinds = 4;
    constexpr uint32_t kKindOfGrenade = 644, kGrenadeCount = 646;  // in the definition of the character
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, memory_fill, state, 0u, kSize);
    if (!True(Call(ctx, base, shared_object_begin_state, description, state)))
        return 0;
    // Nobody steers it, it sits nowhere, and it looks in the direction in which it stands
    for (uint32_t at = 160; at <= 168; at += 2)
        Store16(state + at, kNone);
    Store32(state + 172, kNone);
    Store16(state + 176, kNone);
    Copy(state + kAim, state + kForward, 12);
    Store16(state + 192, kNone);
    Store8(state + 194, kNone);
    Store8(state + 195, kNone);
    // No weapons {which one, +4 its kind, +6 its shots}
    for (uint32_t i = 0; i < kWeaponCount; ++i)
    {
        const uint32_t weapon = state + kWeapons + i * kWeaponSize;
        Store32(weapon, kNone);
        Store16(weapon + 4, kNone);
        Store16(weapon + 6, 0);
    }
    // The grenades that this kind has from the beginning: one byte for each kind of grenade
    if (Load32(description + 8) != kNone)
    {
        const uint32_t definition = TagData(Load32(description + 8)), kind = SignedShort(definition + kKindOfGrenade);
        if (kind < kGrenadeKinds && Short(definition + kGrenadeCount) >= 0)
            Store8(state + kGrenades + kind, Load16(definition + kGrenadeCount));
    }
    Store32(state + 284, kNone);
    Store32(state + 288, kNone);
    StoreFloat(state + 268, Real(kOne));
    return 1;
})

// Compares a character with the state that the other consoles know, writes the new values into it, and tells what has changed.
//   In:  r4 object: the character
//        r5 wanted: which values are to be compared, one bit for each
//        r7 state: the state that the others know, changed here
//   Out: r3 = the values that have changed, one bit for each
// (name unconfirmed)
H3_REPLACE_INT(8242EB88, unit_shared_collect_changes, {
    const uint32_t state = ctx.r7.u32, wanted = ctx.r5.u32, object = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t data = Data(ctx, object);
    uint32_t changes = Call(ctx, base, shared_object_compare_state, object, wanted & kOfObject, state);
    if ((wanted & kSteering) != 0)
    {
        // Who steers it: the player, or the figure; of that its squad, its group in there, and the place where it began
        const uint32_t player = Load32(data + 380), figureOfAll = Load32(data + 368), figure = Load32(data + 364);
        uint32_t squad = kNone, fireteam = kNone, startingPlace = kNone;
        if (figure != kNone)
        {
            const uint32_t actor = Actor(ctx, figure);
            squad = Load32(actor + 48);
            fireteam = Load16(actor + 56);
            startingPlace = Load16(actor + 58);
        }
        // Has any of them changed? (A change isn't told while there are a player and a figure)
        const bool isSame = Load16(state + 160) == uint16_t(player) && Load16(state + 162) == uint16_t(figureOfAll) &&
                            Load16(state + 164) == uint16_t(squad) && Load16(state + 168) == uint16_t(startingPlace);
        if (!isSame && (uint16_t(player) == 0xFFFF || uint16_t(figureOfAll) == 0xFFFF))
        {
            Store16(state + 160, player);
            Store16(state + 162, figureOfAll);
            Store16(state + 164, squad);
            Store16(state + 166, fireteam);
            Store16(state + 168, startingPlace);
            changes |= kSteering;
        }
    }
    if ((wanted & kVehicleSeat) != 0)
    {
        // In which vehicle it sits, and where. Only a vehicle that all consoles know counts
        const uint32_t vehicle = Load32(data + 16), seatNow = Load16(data + 582);
        const bool isSeated = vehicle != kNone && seatNow != 0xFFFF;
        const uint32_t vehicleThing = isSeated ? Call(ctx, base, object_get_own_shared_thing, vehicle, 0u) : kNone;
        const uint32_t seat = vehicleThing != kNone ? seatNow : kNone;
        if (Load32(state + 172) != vehicleThing || Load16(state + 176) != uint16_t(seat))
        {
            Store32(state + 172, vehicleThing);
            Store16(state + 176, seat);
            changes |= kVehicleSeat;
        }
    }
    if ((wanted & kAim) != 0)
    {
        // Where it looks: a tiny change in one of the three parts doesn't count
        const double nearlyZero = Real(kNearlyZero);
        const auto IsNearlySame = [&](uint32_t part) {
            return std::fabs(Single(Real(state + 180 + part) - Real(data + 412 + part))) < nearlyZero;
        };
        if (!IsNearlySame(0) || !IsNearlySame(4) || !IsNearlySame(8))
        {
            Copy(state + 180, data + 412, 12);
            changes |= kAim;
        }
    }
    // Which of its weapons it holds (four bytes)
    if ((wanted & kWeaponSet) != 0 && Load32(state + 192) != Load32(data + 604))
    {
        Store32(state + 192, Load32(data + 604));
        changes |= kWeaponSet;
    }
    const double zero = Real(kZero);
    for (uint32_t i = 0; i < kWeapons; ++i)
    {
        const uint32_t weaponBit = ShiftBit(kFirstWeapon + i), ammunitionBit = ShiftBit(kFirstAmmunition + i);
        if ((wanted & (weaponBit | ammunitionBit)) == 0)
            continue;
        uint32_t tag = kNone, look = kNone, lookToo = 0, shotsInIt = 0, shotsInPocket = 0;
        double charge = zero;
        if (const uint32_t weapon = Load32(Data(ctx, object) + 608 + i * 4); weapon != kNone)
        {
            const uint32_t weaponData = Data(ctx, weapon);
            tag = Load32(weaponData);
            // Only a weapon with a magazine has shots
            if (int32_t(Load32(TagData(tag) + 1092)) > 0)
            {
                shotsInIt = Load16(weaponData + 574);
                shotsInPocket = Load16(weaponData + 570);
            }
            look = Load16(weaponData + 390);
            lookToo = Load16(weaponData + 392);
            charge = Real(weaponData + 400);
        }
        const uint32_t shared = SharedWeapon(state, i);
        if ((wanted & weaponBit) != 0)
        {
            const bool isSame = Load32(shared) == tag && Load16(shared + 4) == uint16_t(look) && Load16(shared + 6) == uint16_t(lookToo);
            if (!isSame || Load32(state + 192) != Load32(data + 604))
            {
                Store32(shared, tag);
                Store16(shared + 4, look);
                Store16(shared + 6, lookToo);
                Store32(state + 192, Load32(data + 604));
                changes |= weaponBit;
            }
        }
        if ((wanted & ammunitionBit) != 0 &&
            (Load16(shared + 8) != shotsInIt || Load16(shared + 10) != shotsInPocket || Real(shared + 12) != charge))
        {
            StoreFloat(shared + 12, charge);
            Store16(shared + 8, shotsInIt);
            Store16(shared + 10, shotsInPocket);
            changes |= ammunitionBit;
        }
    }
    // How many grenades of each of the four kinds
    if ((wanted & kGrenades) != 0)
    {
        Store32(state + 260, Load32(data + 652));
        changes |= kGrenades;
    }
    if ((wanted & kVisibility) != 0)
    {
        // Whether it is camouflaged, and three fractions that go with that, each kept between 0 and 1
        const double one = Real(kOne);
        const uint32_t isCamouflaged = Load32(data + 372) >> 3 & 1;
        bool isSame = Load8(state + 264) == isCamouflaged;
        Store8(state + 264, isCamouflaged);
        const auto TakeFraction = [&](uint32_t to, uint32_t from) {
            const double value = Real(from), fraction = !(value > zero) ? zero : value < one ? value : one;
            if (Real(to) == fraction)
                return;
            StoreFloat(to, fraction);
            isSame = false;
        };
        TakeFraction(state + 268, data + 860);
        TakeFraction(state + 272, data + 856);
        TakeFraction(state + 276, data + 868);
        if (!isSame)
            changes |= kVisibility;
    }
    if ((wanted & kEquipment) != 0)
    {
        // What equipment it carries
        const uint32_t equipment = Load32(data + 640);
        const uint32_t tag = equipment != kNone ? Load32(Data(ctx, equipment)) : kNone, with = equipment != kNone ? Load32(data + 644) : kNone;
        if (Load32(state + 284) != tag || Load32(state + 288) != with)
        {
            Store32(state + 284, tag);
            Store32(state + 288, with);
            changes |= kEquipment;
        }
    }
    if ((wanted & kIsTargeted) != 0)
    {
        // Bits 14 and 15 of the player who steers it: a weapon follows them, or has locked on to them. The player hears a warning then
        const uint32_t player = Load32(data + 380), bits = player != kNone ? Load32(TlsElement(ctx, kPlayers, player, 880) + 4) : 0;
        const uint32_t isFollowed = bits >> 14 & 1, isLockedOn = bits >> 15 & 1;
        if (Load8(state + 293) != isFollowed || Load8(state + 294) != isLockedOn)
        {
            Store8(state + 293, isFollowed);
            Store8(state + 294, isLockedOn);
            changes |= kIsTargeted;
        }
    }
    if (const uint32_t hidden = Load8(data + 872); (wanted & kIsHidden) != 0 && Signed8(Load8(state + 292)) != hidden)
    {
        Store8(state + 292, hidden);
        changes |= kIsHidden;
    }
    if (const uint32_t number = Load8(data + 520); (wanted & kSmallNumber) != 0 && Load8(state + 295) != number)
    {
        Store8(state + 295, number);
        changes |= kSmallNumber;
    }
    return changes;
})

// Finds the objects in this console for the things that a new state of a character names.
//   In:  r3 kind: the functions of its kind, only given back
//        r4 changes: which values are new
//        r6 the state
// (name unconfirmed)
H3_REPLACE_INT(8242F238, unit_shared_find_objects, {
    const uint32_t kind = ctx.r3.u32, changes = ctx.r4.u32, state = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t answer = kind;
    // What it is attached to
    if ((changes & 0x3FFF) != 0 && (changes & 0x800) != 0)
    {
        const uint32_t object = Call(ctx, base, shared_object_get_object, Load32(state + 104));
        Store32(state + 108, object);
        answer = object;
    }
    // The vehicle in which it sits
    if ((changes & 0x8000) != 0)
    {
        const uint32_t object2 = Call(ctx, base, shared_object_get_object, Load32(state + 172));
        Store32(state + 280, object2);
        return object2;
    }
    Store32(state + 280, kNone);
    return answer;
})

// Makes a character that another console has: with the colors and the armor of its player.
//   In:  r3 kind: the functions of its kind
//        r5 description: what kind of character it is
//        r6 changes: which values the state has
//        r8 state: its state
//   Out: r3 = the new object, or -1
// (name unconfirmed)
H3_REPLACE_INT(8242F2A8, unit_shared_make_object, {
    constexpr uint32_t kBiped = 0x62697064, kColorsBytes = 48;  // "bipd"
    const uint32_t state = ctx.r8.u32, changes = ctx.r6.u32, description = ctx.r5.u32, kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 512);
    const uint32_t making = frame.Address(64);  // the description from which an object is made {.., +12, .., +116 which colors, +120 colors}
    const uint32_t definition = Load32(description + 8);
    Store16(frame.Address(404), 0);
    Store8(frame.Address(411), 0);
    // This kind of character must be loaded here
    if (definition == kNone || Call(ctx, base, tag_get, kBiped, definition) == 0)
        return kNone;
    Call(ctx, base, object_description_begin, making, definition, kNone, 0u);
    Call(ctx, base, shared_object_begin_making, description, state, changes, making);

    // How the player to whom it belongs looks: colors and armor
    const uint32_t player = PlayerWithNumber(ctx, base, SignedShort(state + 160));
    const uint32_t look = description + 16, colors = frame.Address(16), hasColors = frame.Address(0);
    Call(ctx, base, player_get_colors, player, look, Load32(description + 52), colors, hasColors);
    if (Load8(hasColors) != 0)
    {
        Store32(making + 116, Load32(making + 116) | 15);
        Call(ctx, base, memory_copy, making + 120, colors, kColorsBytes);
    }
    Call(ctx, base, player_model_apply_customization, look, making);
    Store32(making + 12, Load32(description + 48));
    const uint32_t object = Call(ctx, base, shared_object_make_from_state, kind, description, state, 0u, making);
    if (object == kNone)
        return kNone;
    // Its weapons come later, as things of their own
    Call(ctx, base, unit_empty_hands, object);
    // Without a player it gets the team from the description
    if (const uint32_t data = Data(ctx, object); Load32(data + 380) == kNone)
        Store32(data + 376, Load32(description + 52));
    return object;
})

// Takes over a new state of a character from another console.
//   In:  r3 kind: the functions of its kind
//        r4 object: the character
//        r5 changes: which values are new
//        r7 state: the new state
// (name unconfirmed)
H3_REPLACE_INT(8242F440, unit_shared_apply_state, {
    constexpr uint32_t k4 = 0x8202A1A4, kWeaponTag = 0x77656170;                             // how many seconds, and "weap"
    constexpr uint32_t kCharactersAndVehicles = 1 << 0 | 1 << 1 | 1 << 12, kIsInWorld = 1 << 7;  // kinds of objects, a bit of an object
    const uint32_t state = ctx.r7.u32, changes = ctx.r5.u32, object = ctx.r4.u32, kind = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 496);
    const auto HasChanged = [&](uint32_t bits) { return (changes & bits) != 0; };
    // First what all objects have in common
    if (HasChanged(kOfObject))
        Call(ctx, base, shared_object_apply_state, kind, object, changes & kOfObject, state);
    if (HasChanged(kVehicleSeat))
    {
        // In which vehicle it is to sit, and where. Is the vehicle on this console already, and has it such a seat?
        const uint32_t seat = Load16(state + 176), vehicleThing = Load32(state + 280);
        uint32_t vehicle = vehicleThing != kNone ? Call(ctx, base, simulation_entity_get_object, vehicleThing) : kNone;
        if (vehicle != kNone)
        {
            const uint32_t vehicleData = Data(ctx, vehicle);
            const bool canCarry = (ShiftBit(Signed8(Load8(vehicleData + 154))) & kCharactersAndVehicles) != 0;
            if (!canCarry || int16_t(seat) < 0 || int16_t(seat) >= int32_t(Load32(TagData(Load32(vehicleData)) + 672)))
                vehicle = kNone;
        }
        const uint32_t data = Data(ctx, object);
        Store32(data + 800, vehicle);
        Store16(data + 796, vehicle != kNone ? seat : kNone);
        Call(ctx, base, unit_check_seat_change, object);
    }
    if (HasChanged(kAim))
        Call(ctx, base, unit_set_aiming_and_looking, object, state + 180, state + 180);
    // Which of its weapons it holds
    if (HasChanged(kWeaponSet))
    {
        const uint32_t held = Load16(state + 192), data = Data(ctx, object);
        Store16(data + 604, held);
        Store16(data + 600, held);
        Store16(data + 606, Load16(state + 194));
    }
    for (uint32_t i = 0; i < kWeapons; ++i)
    {
        const uint32_t shared = SharedWeapon(state, i);
        if (HasChanged(ShiftBit(kFirstWeapon + i)))
        {
            // No weapon in this place, or a kind of weapon that is loaded here
            const uint32_t tag = Load32(shared);
            if (tag == kNone || Call(ctx, base, tag_get, kWeaponTag, tag) != 0)
                Call(ctx, base, unit_apply_weapon_from_network, object, i, tag, uint32_t(Load16(shared + 4)), uint32_t(Load16(shared + 6)),
                    state + 192);
        }
        if (HasChanged(ShiftBit(kFirstAmmunition + i)) && object != kNone)
        {
            // How many shots it is to have: {in it, +2 in the pocket (16 bits each), +4 charge}
            const uint32_t wished = Data(ctx, object) + 824 + i * 8;
            StoreFloat(wished + 4, Real(shared + 12));
            Store16(wished + 2, Load16(shared + 10));
            Store16(wished, Load16(shared + 8));
            Call(ctx, base, weapon_apply_ammunition_from_network, object, i);
        }
    }
    if (HasChanged(kGrenades))
        Store32(Data(ctx, object) + 652, Load32(state + 260));
    if (HasChanged(kVisibility))
    {
        const uint32_t data = Data(ctx, object);
        StoreFloat(data + 860, Real(state + 268));
        StoreFloat(data + 856, Real(state + 272));
        // Its camouflage begins or ends within 4 seconds
        ctx.f1.f64 = Real(k4);
        if (Load8(state + 264) != 0)
            Call(ctx, base, object_begin_disappearing, object, 0u, 0u);
        else
            Call(ctx, base, unit_fade_restart, object);
        StoreFloat(data + 868, Real(state + 276));
    }
    if (HasChanged(kEquipment))
    {
        // It stops taking what it wanted to take, and gets the new equipment, which is made here
        if (Load32(Data(ctx, object) + 640) != kNone)
            Call(ctx, base, unit_cancel_weapon_pickup, object);
        if (const uint32_t tag = Load32(state + 284); tag != kNone)
        {
            const uint32_t making = frame.Address(16);
            Store16(frame.Address(356), 0);
            Store8(frame.Address(363), 0);
            Call(ctx, base, object_description_begin, making, tag, object, 0u);
            if (const uint32_t equipment = Call(ctx, base, object_new, making); equipment != kNone)
                Call(ctx, base, unit_take_equipment, object, equipment);
        }
    }
    if (HasChanged(kIsTargeted))
        if (const uint32_t handle = Load32(Data(ctx, object) + 380); handle != kNone)
        {
            // Bits 14 and 15 of the player who steers it: a weapon follows them, or has locked on to them
            const uint32_t bitsAt = TlsElement(ctx, kPlayers, handle, 880) + 4, bits = Load32(bitsAt) & ~(3u << 14);
            Store32(bitsAt, bits | (Load8(state + 293) != 0 ? 1u << 14 : 0) | (Load8(state + 294) != 0 ? 1u << 15 : 0));
        }
    if (const uint32_t hidden = Load8(state + 292); HasChanged(kIsHidden) && hidden <= 1)
    {
        const uint32_t data = Data(ctx, object);
        if ((Load8(data + 872) & 1) != hidden)
        {
            // It leaves whatever it sits or hangs in
            uint32_t top = object;
            for (uint32_t above = object; above != kNone; above = Load32(Data(ctx, above) + 16))
                top = above;
            if (top != object)
                Call(ctx, base, objects_detach, object);
            if (hidden == 0)
            {
                // It appears again: into the map and the physics
                Call(ctx, base, object_set_active, object);
                Call(ctx, base, object_set_hidden, object, 0u);
                if ((Load32(data + 172) & kIsInWorld) == 0)
                    Call(ctx, base, object_wake_physics, object);
            }
            else
            {
                // It disappears
                Call(ctx, base, object_deactivate, object, 0u);
                Call(ctx, base, object_set_hidden, object, 1u);
                if ((Load32(data + 172) & kIsInWorld) != 0)
                    Call(ctx, base, object_remove_bodies_from_world, object);
            }
        }
        Store8(data + 872, hidden);
    }
    if (HasChanged(kSmallNumber))
    {
        // A small number of the character. The user of this console who steers it begins to do so once more
        const uint32_t data = Data(ctx, object), player = Load32(data + 380);
        Store8(data + 520, Load8(state + 295));
        if (player != kNone)
        {
            const uint32_t user = Load32(TlsSlot(ctx, kSlot216) + ((player & 0xFFFF) + 29) * 4);
            Call(ctx, base, player_control_begin, user, kNone);
            Call(ctx, base, player_control_begin, user, object);
        }
    }
    if (HasChanged(kSteering))
    {
        // Who is to steer it: the player, or the figure of the squad, the group in it and the place where it began
        const uint32_t player = PlayerWithNumber(ctx, base, SignedShort(state + 160)), data = Data(ctx, object);
        Store32(data + 804, player);
        Store32(data + 808, SignedShort(state + 162));
        Store32(data + 812, SignedShort(state + 164));
        Store32(data + 816, SignedShort(state + 166));
        Store32(data + 820, SignedShort(state + 168));
        // The player may still steer another character: that one is let go first
        if (player != kNone)
            if (const uint32_t before = Load32(TlsElement(ctx, kPlayers, player, 880) + 40); before != kNone && before != object)
                Call(ctx, base, unit_update_controller, before);
        Call(ctx, base, unit_update_controller, object);
    }
    return kind;
})

// This console becomes responsible for a character: gives it a figure that thinks here, and forgets what other consoles wished.
//   In:  r4 object: the character
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(8242FAD0, unit_shared_become_owner, {
    const uint32_t object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, object);
    // It was steered by a figure: makes one here. What kind it is comes from the squad, the group in it and the place where it began
    if (Load32(data + 368) != kNone)
    {
        const auto Wished = [&](uint32_t at) { return Signed16(Load32(data + at)); };
        const uint32_t kindAt = frame.Address(0);
        Store32(kindAt, kNone);
        Call(ctx, base, scenario_lookup_nested_datum, Wished(812), Wished(816), Wished(820), kindAt);
        const uint32_t kind = Load32(kindAt);
        const uint32_t actor = kind != kNone ? Call(ctx, base, actor_create_for_unit, object, kind, Load32(data + 812), 0u) : kNone;
        if (actor != kNone)
            Call(ctx, base, actor_starting_location_set, actor, Wished(812), Wished(816), Wished(820));
    }
    // In the middle of a blow {.., +60 which one, or NONE, +64 (byte) another console decides about it, ..}: this one does that from now on
    if (True(Call(ctx, base, unit_does_action, object, actions::kMeleePlayer)))
    {
        const uint32_t blow = data + SignedShort(data + 362);
        if (Load32(blow + 60) != kNone)
            Store8(blow + 64, 0);
    }
    // Forget what other consoles wished: seat, vehicle, player, and the figure with its squad
    const uint32_t wishes = Data(ctx, object);
    Store32(wishes + 800, kNone);
    Store16(wishes + 796, kNone);
    for (uint32_t at = 804; at <= 820; at += 4)
        Store32(wishes + at, kNone);
    return 1;
})

// Tells whether the other console already knows the things that the state of a character names: its vehicle, and what it is attached to.
//   In:  r4 entry: the entry of the shared thing, +36 its state
//        r5 consoleAt: the console
//   Out: r3 = 1 if the state can be sent
// (name unconfirmed)
H3_REPLACE_INT(8242FBE0, unit_shared_can_be_sent, {
    const uint32_t entry = ctx.r4.u32, consoleAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t state = Load32(entry + 36);
    const uint32_t vehicleThing = Load32(state + 172);
    // The vehicle in which it sits
    if (vehicleThing != kNone)
    {
        const uint32_t isKnown = Call(ctx, base, console_knows_shared_thing, Load32(consoleAt), vehicleThing);
        if (!True(isKnown))
            return 0;
    }
    const uint32_t parentThing = Load32(state + 104);
    uint32_t isParentKnown = 1;
    // What it is attached to
    if (parentThing != kNone)
        isParentKnown = Call(ctx, base, console_knows_shared_thing, Load32(consoleAt), parentThing);
    if (True(isParentKnown))
        return 1;
    return 0;
})

// Gives the number 210. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242FC68, number_get_210, {
    return 210;
})

// Writes into a packet what another console must know to make the same character.
//   In:  r5 description: what kind of character it is
//        r7 stream: the packet
// (name unconfirmed)
H3_REPLACE_INT(8242FCE0, unit_shared_write_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, shared_object_write_description, description, stream);
    Call(ctx, base, bitstream_write_player_look, stream, description + 16, 0u);
    Call(ctx, base, bitstream_write_memory, stream, description + 48, 32u);
    // The team, only if there is one
    Call(ctx, base, bitstream_write_bool, stream, (Load32(description + 52) != kNone ? 1u : 0u));
    const uint32_t team = Load32(description + 52);
    if (team == kNone)
        return stream;
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, team, 5u);
    return stream;
})

// Tells how many bits the smallest of the changed values about characters takes in a packet.
//   In:  r4 thing: the number of the shared thing that the values belong to
//        r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(8242FEE8, unit_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32, thing = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The writer must know how much room is needed at least before it begins
    const uint32_t changes = Load32(changesAt), objectBits = frame.Address(0);
    Call(ctx, base, shared_object_get_fewest_bits, thing, changesAt, objectBits);
    // How many bits each value of a character needs, together with the 18 bits that say what has changed
    struct Size { uint32_t changes; int32_t bits; };
    static constexpr Size kSizes[] = {{kSteering, 58}, {kVehicleSeat, 53}, {kAim, 51}, {kWeaponSet, 43}, {15u << kFirstWeapon, 62},
        {15u << kFirstAmmunition, 58}, {kGrenades, 64}, {kVisibility, 39}, {kEquipment, 47}, {kIsTargeted, 35}, {kIsHidden, 40},
        {kSmallNumber, 4}};
    int32_t fewest = int32_t(Load32(objectBits) + 18);
    for (const Size& size : kSizes)
        if ((changes & size.changes) != 0)
            fewest = std::min(fewest, size.bits);
    return uint32_t(fewest);
})

// Tells whether two states of a character are the same, as far as a packet can tell them apart. The values that were compared are set to
// the same afterwards.
//   In:  r4 one: the first state
//        r5 other: the second one
//   Out: r3 = 1 if they are
// (name unconfirmed)
H3_REPLACE_INT(82430FD0, unit_shared_compare_states, {
    const uint32_t other = ctx.r5.u32, one = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Where it looks. What was compared here is made equal, so that the caller can compare the rest byte by byte
    bool isSame = True(Call(ctx, base, shared_object_compare_states, one, other)) &&
                  True(Call(ctx, base, vector3d_equal_when_packed, one + 180, other + 180));
    for (const uint32_t state : {other, one})
    {
        Store32(state + 180, Load32(kZeroVector));
        Store32(state + 184, Load32(kZeroVectorY));
        Store32(state + 188, Load32(kZeroVectorZ));
    }
    // Fractions from 0 to 1 are the same if they give the same bits
    const double highest = Real(kOne), zero = Real(kZero);
    const auto CompareFraction = [&](uint32_t at, uint32_t bits) {
        if (isSame)
        {
            ctx.f1.f64 = Real(one + at);
            ctx.f2.f64 = Real(other + at);
            ctx.f3.f64 = zero;
            ctx.f4.f64 = highest;
            isSame = True(Call(ctx, base, fractions_are_same_when_packed, 0u, 0u, 0u, 0u, bits, 1u, 0u));
        }
        StoreFloat(other + at, zero);
        StoreFloat(one + at, zero);
    };
    // The charge of the four weapons, and three fractions of how well the character can be seen
    for (uint32_t i = 0; i < kWeapons; ++i)
        CompareFraction(SharedWeapon(0, i) + 12, 7);
    for (const uint32_t at : {268u, 272u, 276u})
        CompareFraction(at, 6);
    return isSame ? 1u : 0u;
})

// Tells all consoles about an event.
//   In:  r3 kind: the kind of event
//        r4 thingCount: how many shared things it has
//        r5 things: which ones
H3_REPLACE_INT(824311B8, event_send_to_all, {
    const uint32_t kind = ctx.r3.u32, thingCount = ctx.r4.u32, things = ctx.r5.u32;
    return Call(ctx, base, shared_object_send_event, kind, thingCount, 0u, things);
})

// Another console wants a character to get into a vehicle: lets it do that, if it is near enough and the seat is free.
//   In:  r5 things: +0 the character, +4 the vehicle
//        r7 event: +0 the seat
//   Out: r3 = 1 if it does
// (name unconfirmed)
H3_REPLACE_INT(82431228, unit_enter_vehicle_apply, {
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kUnits = 0x1003, kIsDead = 4, kMostDistance2 = 0x82022BA0;  // characters, vehicles and giants; 16.0, the square of four units
    const uint32_t unit = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), kUnits);
    const uint32_t vehicle = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things + 4), kUnits);
    if (unit == kNone || vehicle == kNone)
        return 0;
    // Both must live, and it must not sit already
    const uint32_t data = Data(ctx, unit), vehicleData = Data(ctx, vehicle);
    if ((Load32(data + 276) & kIsDead) != 0 || Load32(data + 16) != kNone || (Load32(vehicleData + 276) & kIsDead) != 0)
        return 0;
    const uint32_t seat = Load32(event);
    if (int32_t(seat) < 0 || int32_t(seat) >= int32_t(Load32(TagData(Load32(vehicleData)) + 672)))
        return 0;
    // By the rules of the game: is the seat free, and is it one for this character?
    if (!True(Call(ctx, base, unit_may_enter_seat, unit, vehicle, Signed16(seat), frame.Address(4), frame.Address(0), 0u)))
        return 0;
    const auto Away = [&](uint32_t axis) { return Single(Real(vehicleData + 32 + axis) - Real(data + 32 + axis)); };
    const double x = Away(0), y = Away(4), z = Away(8);
    if (!(Single(y * y + Single(x * x + Single(z * z))) < Real(kMostDistance2)))
        return 0;
    // The action: {getting in, +4 the vehicle, +8 the seat, .., 52 bytes}
    const uint32_t action = frame.Address(16);
    SetToZero(action, 52);
    Store32(action, actions::kVehicleEnter);
    Store32(action + 4, vehicle);
    Store16(action + 8, Load32(event));
    return Call(ctx, base, object_submit_action, unit, action);
})

// Gives the number 7. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(824313C8, number_get_7, {
    return 7;
})

// Writes the bytes of this kind of event into a packet: a character gets out of a vehicle.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
H3_REPLACE_INT(82431430, unit_exit_vehicle_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event), 6u);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(event + 4)));
    return stream;
})

// Reads the bytes of this kind of event from a packet: a character gets out of a vehicle.
//   In:  r5 event: the bytes of the event, filled in here
//        r6 stream: the packet
H3_REPLACE_INT(82431470, unit_exit_vehicle_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t seat = Call(ctx, base, bitstream_read_bits, stream, 6u);
    Store32(event, seat);
    const uint32_t isFlung = Call(ctx, base, bitstream_read_bool, stream);
    Store8(event + 4, isFlung);
    return 1;
})

// Another console wants a character to get out of a vehicle: lets it do that, if it still sits there.
//   In:  r5 things: {the character, +4 the vehicle}, by their numbers in the network
//        r7 event: {the seat, +4 (byte) 1: it also falls off}
//   Out: r3 = 1 if it does
// (name unconfirmed)
H3_REPLACE_INT(824314D0, unit_exit_vehicle_apply, {
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    constexpr uint32_t kUnits = 4099;  // the kinds of objects that can act: characters, vehicles and giants
    GuestFrame frame(ctx, base, 32);
    const uint32_t unit = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), uint32_t(kUnits));
    const uint32_t vehicle = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things + 4), uint32_t(kUnits));
    if (unit == kNone || vehicle == kNone)
        return 0;
    // Is it still in this vehicle (+16), and in the same seat (+582)? That may have changed in the meantime
    const uint32_t data = Data(ctx, unit), seat = SignedShort(data + 582);
    if (Load32(data + 16) != vehicle || seat == kNone || seat != Load32(event))
        return 0;
    Call(ctx, base, unit_begin_plain_task, unit, uint32_t(Load8(event + 4) != 0 ? actions::kVehicleExitAndDetach : actions::kVehicleExit));
    return 1;
})

// Writes the seat that an event is about into a packet.
//   In:  r5 event: +0 the seat
//        r6 stream: the packet
H3_REPLACE_INT(824315F0, vehicle_seat_event_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    Call(ctx, base, bitstream_write_bits, stream, Load32(event), 6u);
    return stream;
})

// Reads the seat that an event is about from a packet.
//   In:  r5 event: +0 the seat goes here
//        r6 stream: the packet
//   Out: r3 = always 1
H3_REPLACE_INT(82431608, vehicle_seat_event_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t seat = Call(ctx, base, bitstream_read_bits, stream, 6u);
    Store32(event, seat);
    return 1;
})

// Another console wants a character to jump onto a vehicle of an enemy: throws out who sits in the way, and lets it do that.
//   In:  r5 things: +0 the character, +4 the vehicle
//        r7 event: +0 the seat
//   Out: r3 = 1 if it sits there at once
// (name unconfirmed)
H3_REPLACE_INT(82431648, unit_board_vehicle_apply, {
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kIsDead = 4, kCanBoard = 1 << 11, kSeatBytes = 228, kGetIn = 17;
    const uint32_t unit = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), 4099u);
    if (unit == kNone)
        return 0;
    const uint32_t data = Data(ctx, unit), vehicle = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things + 4), 2u),
        seat = Load32(event);
    if ((Load32(data + 276) & kIsDead) != 0 || vehicle == kNone || seat == kNone ||
        True(Call(ctx, base, unit_does_action, unit, actions::kVehicleBoard)))
        return 0;
    // Is this a seat from which one can board?
    const uint32_t vehicleData = Data(ctx, vehicle), definition = TagData(Load32(vehicleData));
    if (int32_t(seat) >= int32_t(Load32(definition + 672)))
        return 0;
    const uint32_t seatInfo = Load32(definition + 676) + seat * kSeatBytes;
    if ((Load32(seatInfo) & kCanBoard) == 0 || Load16(seatInfo + 66) == 0xFFFF)
        return 0;
    // It sits in something else: out of there first
    const auto SitsOnSeat = [&](uint32_t which) { return Load32(data + 16) == vehicle && SignedShort(data + 582) == which; };
    const bool isThere = SitsOnSeat(seat);
    if (Load32(data + 16) != kNone && !isThere)
        Call(ctx, base, unit_begin_plain_task, unit, actions::kVehicleExitImmediate);
    if (!isThere && (Load32(vehicleData + 276) & kIsDead) == 0)
    {
        // Whoever sits there must go
        const uint32_t rider = Call(ctx, base, unit_rider_in_seat, vehicle, Signed16(Load32(event)));
        if (rider != kNone && rider != unit)
            Call(ctx, base, unit_begin_plain_task, rider, actions::kVehicleExitImmediate);
        // The action: {its kind, +4 the vehicle, +8 the seat, .., 52 bytes}
        const uint32_t action = frame.Address(0);
        SetToZero(action, 52);
        Store32(action, kGetIn);
        Store32(action + 4, vehicle);
        Store16(action + 8, Load32(event));
        Call(ctx, base, object_submit_action, unit, action);
    }
    if (!SitsOnSeat(Load32(event)))
        return 0;
    Call(ctx, base, unit_begin_plain_task, unit, actions::kVehicleBoard);
    return 1;
})

// Tells how many bits an event about the beginning of a throw takes in a packet at least.
//   In:  r4 event {.., +24 where its bytes are {(2 bytes) what is thrown, ..}}
//   Out: r3 = the bits
H3_REPLACE_INT(82431838, unit_throw_initiate_get_fewest_bits, {
    const uint32_t event = ctx.r4.u32;
    // 1 bit says what is thrown. A grenade needs 2 more for which of the four it is, a piece of equipment 12 for its kind
    const int32_t whatIsThrown = Short(Load32(event + 24));
    if (whatIsThrown == kGrenadeIsThrown)
        return 3;
    return whatIsThrown == kEquipmentIsThrown ? 13 : 1;
})

// Writes the bytes of this kind of event into a packet: a character begins to throw a grenade or a piece of equipment, such as a bubble shield.
//   In:  r5 event {(2 bytes) what is thrown, +4 which grenade, or the tag of the equipment}; r6 stream: the packet
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824318C8, unit_throw_initiate_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(event), 1u);
    const int32_t whatIsThrown = Short(event);
    // One of the four grenades
    if (whatIsThrown == kGrenadeIsThrown)
        Call(ctx, base, bitstream_write_bits, stream, Load32(event + 4), 2u);
    // Equipment: which tag of the map
    else if (whatIsThrown == kEquipmentIsThrown)
        return Call(ctx, base, tag_write_to_message, kThrowDefinitionName, stream, Load32(event + 4));
    return stream;
})

// Reads the bytes of this kind of event from a packet: a character begins to throw a grenade or a piece of equipment.
//   In:  r5 event, filled in here {(2 bytes) what is thrown, +4 which grenade, or the tag of the equipment}; r6 stream: the packet
//   Out: r3 = 1 if it makes sense
// (name unconfirmed)
H3_REPLACE_INT(82431950, unit_throw_initiate_read, {
    constexpr uint32_t kItemTag = 0x6974656D;  // "item"
    constexpr int32_t kKindsOfGrenades = 4;
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const int32_t whatIsThrown = int16_t(Call(ctx, base, bitstream_read_bits, stream, 1u));
    Store16(event, uint32_t(whatIsThrown));
    if (whatIsThrown != kGrenadeIsThrown && whatIsThrown != kEquipmentIsThrown)
        return 0;
    // Which one: a number of two bits for a grenade, for equipment its tag in the map
    if (whatIsThrown == kEquipmentIsThrown)
        Store32(event + 4, Call(ctx, base, tag_read_from_message, kThrowDefinitionName, stream));
    else
        Store32(event + 4, Call(ctx, base, bitstream_read_bits, stream, 2u));
    // Is there such a grenade, or such a kind of equipment?
    const uint32_t which = Load32(event + 4);
    if (Load16(event) == kGrenadeIsThrown)
        return int32_t(which) >= 0 && int32_t(which) < kKindsOfGrenades ? 1 : 0;
    return Call(ctx, base, tag_get, kItemTag, which) != 0 ? 1 : 0;
})

// Another console says that a character begins to throw something: lets it do the same here.
//   In:  r5 things {the character}; r7 event {(2 bytes) what is thrown, +4 which grenade, or the tag of the equipment}
//   Out: r3 = 1 if it does, 0 if the character isn't there or is dead
// (name unconfirmed)
H3_REPLACE_INT(82431A30, unit_throw_initiate_apply, {
    namespace actions = h3::native::actions;
    constexpr uint32_t kActionSize = 52, kIsDead = 1u << 2;
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    GuestFrame frame(ctx, base, 192);
    // A character that is there and lives
    const uint32_t unit = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), 1u);
    if (unit == kNone)
        return 0;
    const uint32_t data = Data(ctx, unit);
    if ((Load32(data + 276) & kIsDead) != 0)
        return 0;

    // The weapons in both hands stop what they do
    const auto WeaponInHand = [&](uint32_t hand) {
        const int32_t slot = int8_t(Load8(data + 602 + hand));
        return slot != -1 ? Load32(data + 608 + uint32_t(slot) * 4) : kNone;
    };
    const uint32_t firstWeapon = WeaponInHand(0), secondWeapon = WeaponInHand(1);
    if (firstWeapon != kNone)
        Call(ctx, base, weapon_stop_for_event, firstWeapon, 0u, 0u);
    if (secondWeapon != kNone)
        Call(ctx, base, weapon_stop_for_event, secondWeapon, 0u, 0u);

    const int32_t whatIsThrown = Short(event);
    if (whatIsThrown == kEquipmentIsThrown)
    {
        // {the action, +4 which kind of equipment, +8 (byte) 1}
        const uint32_t action = frame.Address(0);
        SetToZero(action, kActionSize);
        Store32(action, actions::kEquipment);
        Store32(action + 4, Load32(event + 4));
        Store8(action + 8, 1);
        Call(ctx, base, object_submit_action, unit, action);
        return 1;
    }
    if (whatIsThrown != kGrenadeIsThrown)
        return 0;
    // A grenade: first the unit takes the right kind, as its present one and as the next one
    const uint32_t action = frame.Address(64);
    SetToZero(action, kActionSize);
    const uint32_t grenade = Load32(event + 4), unitData = Data(ctx, unit);
    Store8(unitData + 651, grenade);
    Store8(unitData + 650, grenade);
    SetToZero(action, kActionSize);
    Store32(action, actions::kGrenade);
    Store8(action + 4, 1);
    Call(ctx, base, object_submit_action, unit, action);
    return 1;
})

// Gives the number 60. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(82431C10, number_get_60, {
    return 60;
})

// Tells how many bits an event about the end of a throw takes in a packet at least.
//   In:  r4 event {.., +24 where its bytes are {(2 bytes) what is thrown, ..}}
//   Out: r3 = the bits
H3_REPLACE_INT(82431C18, unit_throw_release_get_fewest_bits, {
    const uint32_t event = ctx.r4.u32;
    // 68 bits for what both have. A grenade adds 2 bits for which one it is, a piece of equipment 12
    const int32_t whatIsThrown = Short(Load32(event + 24));
    if (whatIsThrown == kGrenadeIsThrown)
        return 70;
    return whatIsThrown == kEquipmentIsThrown ? 80 : 68;
})
