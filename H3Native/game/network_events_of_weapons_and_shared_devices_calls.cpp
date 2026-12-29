// Events of a match that are told to the other consoles about weapons (firing, loading, dropping, clicking), and the state of devices
// such as doors that all consoles share.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "cseries/bit_streams.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82087AF0, tag_get);
H3_GAME_FUNCTION(820A05D8, weapon_any_trigger_is_held);
H3_GAME_FUNCTION(820A2C28, bitstream_write_aim_target);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820A3258, bitstream_read_aim_target);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(82220D10, fractions_are_same_when_packed);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(822AFB18, vector3d_pack_19_bits);
H3_GAME_FUNCTION(822AFC18, vector3d_unpack_19_bits);
H3_GAME_FUNCTION(82329008, unit_draw_weapon);
H3_GAME_FUNCTION(8234B050, weapon_stop_all);
H3_GAME_FUNCTION(8234E188, weapon_play_effect_or_sound);
H3_GAME_FUNCTION(8234EA98, weapon_reset);
H3_GAME_FUNCTION(823503E8, weapon_set_state);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(823ABE70, object_tell_consoles_two_bytes);
H3_GAME_FUNCTION(823ABF38, network_tell_reload);
H3_GAME_FUNCTION(823AC000, weapon_tell_empty_click);
H3_GAME_FUNCTION(823ADBD8, bitstream_write_point);
H3_GAME_FUNCTION(823ADF70, bitstream_write_point_in_fixed_box);
H3_GAME_FUNCTION(823ADFF0, bitstream_read_point_in_fixed_box);
H3_GAME_FUNCTION(823AF138, simulation_entity_get_object);
H3_GAME_FUNCTION(823D2398, shared_object_get_object);
H3_GAME_FUNCTION(823D45A0, target_unpack);
H3_GAME_FUNCTION(8240B128, shared_object_begin_state);
H3_GAME_FUNCTION(8240B3A8, shared_object_begin_making);
H3_GAME_FUNCTION(8240B530, shared_object_make_from_state);
H3_GAME_FUNCTION(8240B6C0, shared_object_compare_state);
H3_GAME_FUNCTION(8240BFF0, shared_object_apply_state);
H3_GAME_FUNCTION(8240C818, shared_object_write_description);
H3_GAME_FUNCTION(8240C8E0, shared_object_read_description);
H3_GAME_FUNCTION(8240C9D0, shared_object_get_fewest_bits);
H3_GAME_FUNCTION(8240D178, shared_object_read_state);
H3_GAME_FUNCTION(8240D840, shared_object_compare_states);
H3_GAME_FUNCTION(8240EB58, tag_write_to_message);
H3_GAME_FUNCTION(8240EBD8, tag_read_from_message);
H3_GAME_FUNCTION(8240F9A8, player_target_write);
H3_GAME_FUNCTION(8240FB00, player_target_read);
H3_GAME_FUNCTION(82434038, item_shared_get_fewest_bits);
H3_GAME_FUNCTION(824342C0, item_state_read);
H3_GAME_FUNCTION(8243AAE8, device_apply_positions);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    namespace actions = h3::native::actions;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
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

    // Places in the game's memory
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kTextWeaponDefinition = 0x820496A0;  // the name of the number in the packet: "weapon-definition"

    // Which unit of this console does an event about a weapon in its hand mean? Only one that lives and still has the same weapon there, else
    // kNone. The event: {which hand, +2 which of its four weapons, +4 the kind of weapon}
    uint32_t FindHolder(PPCContext& ctx, uint8_t* base, uint32_t thing, uint32_t event)
    {
        constexpr uint32_t kUnits = 0x1003, kIsDead = 1 << 2;  // characters, vehicles and giants
        const uint32_t unit = thing != kNone ? Call(ctx, base, simulation_entity_get_object, thing) : kNone;
        if (unit == kNone || (ShiftBit(uint32_t(Load8(ObjectEntry(ctx, unit) + 3))) & kUnits) == 0)
            return kNone;
        const uint32_t data = Data(ctx, unit), number = SignedShort(event + 2);
        // +602 says for each hand which of the four it holds
        if ((Load32(data + 276) & kIsDead) != 0 || Signed8(Load8(data + 602 + SignedShort(event))) != number)
            return kNone;
        const uint32_t weapon = Load32(data + 608 + number * 4);
        return weapon != kNone && Load32(Data(ctx, weapon)) == Load32(event + 4) ? unit : kNone;
    }
}

// Tells how many bits the smallest of the changed values about weapons takes in a packet.
//   In:  r3 kind: the functions of its kind; only handed on
//        r4 thing: the number of the shared thing that the values belong to
//        r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(824382F0, weapon_shared_get_fewest_bits, {
    const uint32_t kind = ctx.r3.u32, thing = ctx.r4.u32, changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt);
    const uint32_t itemBits = Call(ctx, base, item_shared_get_fewest_bits, kind, thing, changesAt);
    const uint32_t mostBits = itemBits + 3;
    // 21 bits say which of the 21 values are there; then come 4 bits (flags), 5 bits (the goal) or 26 bits (the ammunition)
    uint32_t answer = mostBits;
    // Each value has its own size
    if ((changes & 0x40000) != 0 && int32_t(mostBits) > 25)
        answer = 25;
    if ((changes & 0x80000) != 0 && int32_t(answer) > 26)
        answer = 26;
    if ((changes & 0x100000) == 0)
        return answer;
    if (int32_t(answer) <= 47)
        return answer;
    return 47;
})

// Reads the changed values about weapons from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r3 kind: the functions of its kind, not used
//        r4 thing: the number of the shared thing that the values belong to
//        r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here {.., +168 (byte) flags, .., +172 (2 bytes) goal, +174 (2 bytes) rounds in the weapon, +176 (2 bytes) all others,
// +180
//          energy}
//        r8 stream: the packet
//        r9 hasSharedNumbers: 1 if other things are named by their number in the network, 0 by their handle
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
// (name unconfirmed)
H3_REPLACE_INT(82438508, weapon_shared_read_state, {
    const uint32_t kind = ctx.r3.u32, changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32,
        hasSharedNumbers = ctx.r9.u32;
    constexpr uint32_t kFlagsChanged = 1 << 18, kGoalChanged = 1 << 19, kAmmunitionChanged = 1 << 20, kGoals = 9, kEnergyBits = 7;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    const auto IsThere = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    const auto Note = [&](uint32_t change) { Store32(changesAt, Load32(changesAt) | change); };
    // First what all things have that lie around
    bool isGood = True(Call(ctx, base, item_state_read, kind, 0u, changesAt, state, stream, hasSharedNumbers));
    // Four flags, for things such as a flag or a bomb
    if (IsThere())
    {
        Store8(state + 168, Read(4));
        Note(kFlagsChanged);
    }
    // The goal (0 to 8) to which it belongs, or NONE. In the packet it is one more
    if (IsThere())
    {
        Store16(state + 172, Read(5) - 1);
        Note(kGoalChanged);
        const uint32_t goal = SignedShort(state + 172);
        isGood = isGood && (goal == kNone || goal < kGoals);
    }
    // Its ammunition; the energy goes from 0 to 1
    if (IsThere())
    {
        Store16(state + 174, Read(8));
        Store16(state + 176, Read(11));
        const uint32_t energy = Read(kEnergyBits);
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(kOne);
        Call(ctx, base, real_dequantize, energy, 0u, 0u, uint32_t(kEnergyBits), 1u);
        StoreFloat(state + 180, ctx.f1.f64);
        Note(kAmmunitionChanged);
    }
    return isGood && !EndedTooEarly(stream) ? 1 : 0;
})

// Tells whether two states of a weapon are the same, as far as a packet can tell them apart. The energy is set to 0 afterwards.
//   In:  r4 one: the first state
//        r5 other: the second one
//   Out: r3 = 1 if they are
// (name unconfirmed)
H3_REPLACE_INT(824386A0, weapon_shared_compare_states, {
    const uint32_t one = ctx.r4.u32, other = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t isItemSame = Call(ctx, base, shared_object_compare_states, one, other);
    const double zero = Real(kZero);
    // The energy: the same if it gives the same 7 bits in a packet
    if (True(isItemSame))
    {
        ctx.f1.f64 = Real(one + 180);
        ctx.f2.f64 = Real(other + 180);
        ctx.f3.f64 = zero;
        ctx.f4.f64 = Real(kOne);
        const uint32_t isEnergySame = Call(ctx, base, fractions_are_same_when_packed, isItemSame, 0u, 0u, 0u, 7u, 1u, 0u);
        if (True(isEnergySame))
        {
            // It was compared, so take it away: what is left can be compared byte by byte
            StoreFloat(other + 180, zero);
            StoreFloat(one + 180, zero);
            return 1;
        }
    }
    StoreFloat(other + 180, zero);
    StoreFloat(one + 180, zero);
    return 0;
})

// Gives the number 828. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(82438738, number_get_828, {
    return 828;
})

// Tells how many bits an event about a firing weapon takes in a packet at most.
//   In:  r4 the event, +24 its bytes: +16 how many targets, +212 how many shots, +808 whether something is known about the one
//          who fired
// (name unconfirmed)
H3_REPLACE_INT(82438740, weapon_fire_get_most_bits, {
    const uint32_t event = ctx.r4.u32;
    constexpr uint32_t kShotBytes = 32;
    const uint32_t bytes = Load32(event + 24), targetCount = Load32(bytes + 16), shotCount = Load32(bytes + 212);
    // Each thing that was hit takes 10 bits more
    uint32_t bits = int32_t(targetCount) > 0 ? targetCount * 10 + 46 : 45;
    // With several shots each place is only told roughly
    const uint32_t pointBits = shotCount != 1 ? 4 : 12;
    for (uint32_t i = 0; int32_t(i) < int32_t(shotCount); ++i)
    {
        // Each shot: 6 bits, more if it has hit something, and 16 for an effect of its own
        const uint32_t shot = bytes + 220 + i * kShotBytes;
        bits += 6 + (Load8(shot) != 0 ? pointBits + 16 : 0) + (Load8(shot + 24) != 0 ? 16 : 0);
    }
    return Load8(bytes + 808) != 0 ? bits + 19 : bits;
})

// Writes the bytes of this kind of event into a packet: a weapon fires.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
//        r7 isForOthers: 1 to name things by their shared things, 0 by the objects themselves
// (name unconfirmed)
H3_REPLACE_INT(82438840, weapon_fire_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32, isForOthers = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kTargetBytes = 12, kShotBytes = 32;
    const auto Write = [&](uint32_t value, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, value, bits); };
    const auto WriteFlag = [&](uint32_t at) { Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(at))); };
    // A thing goes as the number of the shared thing (its place and its version), or as the object itself
    const auto WriteThing = [&](uint32_t thingAt, uint32_t objectAt)
    {
        if (!True(isForOthers))
            return Write(Load32(objectAt), 32);
        const uint32_t thing = Load32(thingAt);
        Write(thing & 0x3FF, 10);
        Write(thing >> 28, 4);
    };
    // In which of the four places of the character the weapon is (-1 stands for "none", so one is added), the kind of weapon, and which of
    // its two barrels
    Write(Load32(event) + 1, 3);
    Call(ctx, base, tag_write_to_message, kTextWeaponDefinition, stream, Load32(event + 4));
    Write(Load32(event + 8), 1);
    WriteFlag(event + 12);
    // The things that were hit: {the size of the box around it, +4 the shared thing, +8 the object}
    Write(Load32(event + 16), 4);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(event + 16)); ++i)
    {
        const uint32_t target = event + 20 + i * kTargetBytes;
        Write(Load32(target), 1);
        WriteThing(target + 4, target + 8);
    }
    // The shots: {what kind, +4 whether it hit something, +8 where, +20 which bone, +24 which of the things, +28 whether it has an effect, +30
    // which one}
    Write(Load32(event + 212), 4);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(event + 212)); ++i)
    {
        // With several shots each place is only told roughly
        const uint32_t shot = event + 216 + i * kShotBytes, pointBits = Load32(event + 212) != 1 ? 4 : 12;
        Write(Load32(shot), 4);
        WriteFlag(shot + 4);
        if (Load8(shot + 4) != 0)
        {
            Write(Load32(shot + 24), 4);
            Write(Load32(shot + 20), 8);
            const uint32_t target = event + 20 + Load32(shot + 24) * kTargetBytes;
            Call(ctx, base, bitstream_write_point_in_fixed_box, stream, shot + 8, Load32(target), pointBits);
        }
        WriteFlag(shot + 28);
        if (Load8(shot + 28) != 0)
            Write(Load16(shot + 30), 16);
    }
    // At what the weapon aims, and in which direction it points
    if (True(isForOthers))
        Call(ctx, base, player_target_write, stream, event + 740);
    else
        Call(ctx, base, bitstream_write_aim_target, stream, event + 772);
    Write(Call(ctx, base, vector3d_pack_19_bits, event + 728), 19);
    // The thing to which the shots fly
    WriteFlag(event + 808);
    if (Load8(event + 808) != 0)
    {
        Write(Load32(event + 820), 5);
        WriteThing(event + 812, event + 816);
    }
    WriteFlag(event + 824);
    return stream;
})

// Reads the bytes of this kind of event from a packet: a weapon fires.
//   In:  r5 event: the bytes of the event, filled in here
//        r6 stream: the packet
//        r7 isForOthers: 1 if things are named by their shared things, 0 by the objects themselves
//   Out: r3 = 1 if it makes sense
// (name unconfirmed)
H3_REPLACE_INT(82438A80, weapon_fire_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32, isForOthers = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kPlaces = 4, kBarrels = 2, kTargetBytes = 12, kShotBytes = 32;
    const auto Bits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    const auto Flag = [&] { return Call(ctx, base, bitstream_read_bool, stream); };
    // A thing comes as the number of the shared thing, or as the object itself
    const auto ReadThing = [&](uint32_t thingAt, uint32_t objectAt)
    {
        if (!True(isForOthers))
        {
            Store32(objectAt, Bits(32));
            return;
        }
        const uint32_t number = Bits(10);
        Store32(thingAt, Bits(4) << 28 | number);
    };
    // In which of the four places of the character the weapon is. -1 stands for "none", so one was added. Then the kind of weapon, and which
    // of its two barrels
    const uint32_t place = Bits(3) - 1;
    Store32(event, place);
    Store32(event + 4, Call(ctx, base, tag_read_from_message, kTextWeaponDefinition, stream));
    const uint32_t barrel = Bits(1);
    Store32(event + 8, barrel);
    bool isRight = (place == kNone || place < kPlaces) && barrel < kBarrels;
    Store8(event + 12, Flag());
    // The things that were hit: {the size of the box around it, +4 the shared thing, +8 the object}
    Store32(event + 16, Bits(4));
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(event + 16)); ++i)
    {
        const uint32_t target = event + 20 + i * kTargetBytes;
        Store32(target, Bits(1));
        ReadThing(target + 4, target + 8);
    }
    // The shots: {what kind, +4 whether it hit something, +8 where, +20 which bone, +24 which of the things, +28 whether it has an effect, +30
    // which one}
    Store32(event + 212, Bits(4));
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(event + 212)); ++i)
    {
        // With several shots each place is only told roughly
        const uint32_t shot = event + 216 + i * kShotBytes, pointBits = Load32(event + 212) != 1 ? 4 : 12;
        Store32(shot, Bits(4));
        const uint32_t hasHit = Flag();
        Store8(shot + 4, hasHit);
        if (True(hasHit))
        {
            Store32(shot + 24, Bits(4));
            Store32(shot + 20, Bits(8));
            const uint32_t target = event + 20 + Load32(shot + 24) * kTargetBytes;
            Call(ctx, base, bitstream_read_point_in_fixed_box, stream, shot + 8, Load32(target), pointBits);
        }
        const uint32_t hasEffect = Flag();
        Store8(shot + 28, hasEffect);
        if (True(hasEffect))
            Store16(shot + 30, Bits(16));
    }
    isRight = isRight && int32_t(Load32(event + 212)) >= 0;
    // At what the weapon aims
    const uint32_t isAimRight = True(isForOthers) ? Call(ctx, base, player_target_read, stream, event + 740) : Call(ctx, base,
        bitstream_read_aim_target, stream, event + 772);
    isRight = isRight && True(isAimRight);
    // In which direction the weapon points
    Call(ctx, base, vector3d_unpack_19_bits, Bits(19), event + 728);
    // The thing to which the shots fly
    const uint32_t hasThing = Flag();
    Store8(event + 808, hasThing);
    if (True(hasThing))
    {
        Store32(event + 820, Bits(5));
        ReadThing(event + 812, event + 816);
    }
    Store8(event + 824, Flag());
    return isRight ? 1 : 0;
})

// Finds the objects in this console for the things that an event about a firing weapon names.
//   In:  r5 event: the bytes of the event, filled in here
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82438DA8, weapon_fire_find_objects, {
    const uint32_t event = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kAimBytes = 36, kTargetBytes = 12;
    // First the thing to which the shots fly, if there is one
    const bool hasThing = Load8(event + 808) != 0;
    Store32(event + 816, kNone);
    if (hasThing)
        Store32(event + 816, Call(ctx, base, shared_object_get_object, Load32(event + 812)));
    // Then what the weapon aims at: nothing so far ..
    const uint32_t aim = event + 772;
    SetToZero(aim, kAimBytes);
    Store32(aim + 4, kNone);
    Store32(aim + 8, kNone);
    Store32(aim, kNone);
    // .. and then what the event tells about it at +740, with an object of this console
    uint32_t last = Call(ctx, base, target_unpack, event + 740, aim);
    // The things that were hit {the thing or -1, +4 its object in this console, ..}
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(event + 16)); ++i)
    {
        const uint32_t target = event + 24 + i * kTargetBytes;
        last = Load32(target);
        if (last == kNone)
            continue;
        last = Call(ctx, base, shared_object_get_object, last);
        Store32(target + 4, last);
    }
    return last;
})

// Writes the bytes of this kind of event into a packet: a weapon is loaded again.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
H3_REPLACE_INT(824393E8, weapon_reload_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(event)));
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(event + 1)));
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(event + 2)));
    return stream;
})

// Reads the bytes of this kind of event from a packet: a weapon is loaded again.
//   In:  r5 event: the bytes of the event, filled in here
//        r6 stream: the packet
H3_REPLACE_INT(82439430, weapon_reload_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Three switches, one after the other
    const uint32_t isOver = Call(ctx, base, bitstream_read_bool, stream);
    Store8(event, isOver);
    const uint32_t isFirst = Call(ctx, base, bitstream_read_bool, stream);
    Store8(event + 1, isFirst);
    const uint32_t isSecond = Call(ctx, base, bitstream_read_bool, stream);
    Store8(event + 2, isSecond);
    return 1;
})

// Another console says that a character loads its weapons, or stops with it: lets it do the same here, and tells the others.
//   In:  r5 things: +0 the character
//        r7 event: +0 1 if it stops, +1 whether the first weapon is meant, +2 whether the second one
//   Out: r3 = 1 if it does
// (name unconfirmed)
H3_REPLACE_INT(82439490, weapon_reload_apply, {
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kHoldsWeapons = 0x1003, kIsDead = 4;  // the kinds 0, 1 and 12: characters, vehicles and giants
    const uint32_t thing = Load32(things), object = thing != kNone ? Call(ctx, base, simulation_entity_get_object, thing) : kNone;
    if (object == kNone || (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kHoldsWeapons) == 0
        || (Load32(Data(ctx, object) + 276) & kIsDead) != 0)
        return 0;
    const bool stops = Load8(event) != 0;
    const auto Interrupt = [&](uint32_t action)
    {
        const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, object, action);
        if (slot != 0)
            Call(ctx, base, motor_slot_interrupt, object, slot, 1u);
    };
    // It begins: other movements of its arms stop
    if (!stops)
    {
        Interrupt(actions::kMeleePlayer);
        Interrupt(actions::kGrenade);
        Interrupt(actions::kEquipment);
    }
    // For the weapon in one of its hands
    const auto Reload = [&](uint32_t hand, uint32_t action)
    {
        const uint32_t data = Data(ctx, object), place = Signed8(Load8(data + 602 + hand));
        const uint32_t weapon = place != kNone ? Load32(data + 608 + place * 4) : kNone;
        if (stops)
        {
            // (The game asks for the actions of the first weapon also for the second one)
            Interrupt(actions::kPrimaryWeaponPrimaryReload);
            Interrupt(actions::kPrimaryWeaponSecondaryReload);
            if (weapon != kNone)
                Call(ctx, base, weapon_stop_all, weapon, 0u);
            return;
        }
        // The weapon must be free for it
        if (weapon != kNone && !True(Call(ctx, base, weapon_any_trigger_is_held, weapon, hand, 0u)))
        {
            Call(ctx, base, weapon_reset, weapon);
            Call(ctx, base, weapon_set_state, weapon, 0u, 1u);
        }
        Call(ctx, base, unit_begin_plain_task, object, action);
    };
    if (Load8(event + 1) != 0)
        Reload(0, actions::kPrimaryWeaponPrimaryReload);
    if (Load8(event + 2) != 0)
        Reload(1, actions::kSecondaryWeaponPrimaryReload);
    // The host tells the other consoles, each in its own kind of message
    const uint32_t isFirst = Load8(event + 1), isSecond = Load8(event + 2);
    if (stops)
        Call(ctx, base, network_tell_reload, object, isFirst, isSecond);
    else
        Call(ctx, base, object_tell_consoles_two_bytes, object, isFirst, isSecond);
    return 1;
})

// Reads the bytes of an event from a packet: a character puts a weapon away, or drops it.
//   In:  r5 event: filled in here: +0 which hand, +2 which of its weapons, +4 the kind of weapon
//        r6 stream: the packet
//   Out: r3 = 1 if it makes sense
// (name unconfirmed)
H3_REPLACE_INT(82439800, weapon_put_away_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    constexpr uint32_t kHands = 2, kWeapons = 4;
    GuestFrame frame(ctx, base, 32);
    Store16(event, Call(ctx, base, bitstream_read_bits, stream, 1u));
    Store16(event + 2, Call(ctx, base, bitstream_read_bits, stream, 3u));
    Store32(event + 4, Call(ctx, base, tag_read_from_message, kTextWeaponDefinition, stream));
    return Load16(event) < kHands && Load16(event + 2) < kWeapons ? 1 : 0;
})

// Another console says that a character drops a weapon: lets it do the same here, if it still has the same one.
//   In:  r5 things: +0 the character
//        r7 event: +0 which hand, +2 which of its weapons, +4 the kind of weapon
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(824398C8, weapon_drop_apply, {
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t unit = FindHolder(ctx, base, Load32(things), event);
    if (unit != kNone)
        Call(ctx, base, unit_begin_plain_task, unit, uint32_t(Load16(event) != 0 ? actions::kSecondaryWeaponDrop : actions::kPrimaryWeaponDrop));
    return 0;
})

// Writes the bytes of an event into a packet: a character puts a weapon away, or drops it.
//   In:  r5 event: +0 which hand, +2 which of its weapons, +4 the kind of weapon
//        r6 stream: the packet
H3_REPLACE_INT(82439A10, weapon_put_away_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(event), 1u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(event + 2), 3u);
    return Call(ctx, base, tag_write_to_message, kTextWeaponDefinition, stream, Load32(event + 4));
})

// Another console says that a character puts a weapon away: lets it do the same here, if it still has the same one.
//   In:  r5 things: +0 the character
//        r7 event: +0 which hand, +2 which of its weapons, +4 the kind of weapon
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(82439A78, weapon_put_away_apply, {
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t unit = FindHolder(ctx, base, Load32(things), event);
    if (unit != kNone)
        Call(ctx, base, unit_draw_weapon, unit, uint32_t(Load16(event)), 0u);
    return 0;
})

// Writes the bytes of this kind of event into a packet: a character picks up a weapon.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
H3_REPLACE_INT(82439BB8, weapon_pickup_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(event) + 1, 5u);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(event + 2)) + 1, 3u);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(event + 3)) + 1, 3u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 4), 3u);
    return stream;
})

// Reads the bytes of this kind of event from a packet: a character picks up a weapon.
//   In:  r5 event: filled in here {the number of the character's last change of weapons (it counts to 15), +2 and +3 which
//        weapon is in its first and second hand, -1 to 3, +4 in which way it takes the new one}
//        r6 stream: the packet
//   Out: r3 = 1 if it makes sense
// (name unconfirmed)
H3_REPLACE_INT(82439C30, weapon_pickup_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    // Numbers that can be -1 are sent with 1 added
    Store16(event, Read(5) - 1);
    Store8(event + 2, Read(3) - 1);
    Store8(event + 3, Read(3) - 1);
    const uint32_t way = Read(3);
    Store32(event + 4, way);
    // -1, or one of its four weapons. There are eight ways to take one
    const auto IsGood = [](uint32_t weaponAt) { return Byte(weaponAt) >= -1 && Byte(weaponAt) < 4; };
    return IsGood(event + 2) && IsGood(event + 3) && way < 8 ? 1 : 0;
})

// Gives the number 37. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8243A0B0, number_get_37, {
    return 37;
})

// Writes the bytes of this kind of event into a packet: a weapon shows an effect.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
H3_REPLACE_INT(8243A118, weapon_effect_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event), 1u);
    return Call(ctx, base, bitstream_write_point, stream, event + 4, 12u, 1u, 0u);
})

// Writes the bytes of this kind of event into a packet: an empty weapon clicks.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
H3_REPLACE_INT(8243A428, weapon_empty_click_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event) + 1, 3u);
    return Call(ctx, base, tag_write_to_message, kTextWeaponDefinition, stream, Load32(event + 4));
})

// Reads the bytes of this kind of event from a packet: an empty weapon clicks.
//   In:  r5 event: its bytes, filled in here {which of the four weapons of a character, or NONE, +4 the weapon's tag}
//        r6 stream: the packet
//   Out: r3 = 1 if it makes sense
H3_REPLACE_INT(8243A480, weapon_empty_click_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    constexpr uint32_t kWeapons = 4;
    GuestFrame frame(ctx, base, 32);
    // In the packet it is one more, so that NONE is 0
    const uint32_t slot = Call(ctx, base, bitstream_read_bits, stream, 3u) - 1;
    Store32(event, slot);
    Store32(event + 4, Call(ctx, base, tag_read_from_message, kTextWeaponDefinition, stream));
    return slot == kNone || slot < kWeapons ? 1 : 0;
})

// Another console says that an empty weapon of a player clicks: lets it click here too, and tells the others.
//   In:  r5 things: +0 the character
//        r7 event: +0 which of its weapons, +4 the kind of weapon
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(8243A4F8, weapon_empty_click_apply, {
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kHoldsWeapons = 0x1003, kIsDead = 4;  // the kinds 0, 1 and 12: characters, vehicles and giants
    const uint32_t thing = Load32(things), object = thing != kNone ? Call(ctx, base, simulation_entity_get_object, thing) : kNone;
    if (object == kNone || (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kHoldsWeapons) == 0)
        return 0;
    // Is it alive, and does somebody play it (+380)?
    const uint32_t place = Load32(event), data = Data(ctx, object);
    if (place >= 4 || (Load32(data + 276) & kIsDead) != 0 || Load32(data + 380) == kNone)
        return 0;
    // Is it of that kind?
    const uint32_t weapon = Load32(data + 608 + place * 4), weaponTag = weapon != kNone ? Load32(Data(ctx, weapon)) : kNone;
    if (weapon == kNone || Load32(event + 4) != weaponTag)
        return 0;
    // The first effect of the first barrel has the sound of a click at +48
    const uint32_t definition = TagData(weaponTag), barrel = Load32(definition + 1120);
    if (int32_t(Load32(definition + 1116)) > 0 && int32_t(Load32(barrel + 296)) > 0)
        if (const uint32_t sound = Load32(Load32(barrel + 300) + 48); sound != kNone)
        {
            ctx.f1.f64 = 1.0;
            ctx.f2.f64 = 0.0;
            Call(ctx, base, weapon_play_effect_or_sound, weapon, kNone, sound);
        }
    // The host tells all others
    Call(ctx, base, weapon_tell_empty_click, weapon);
    return 0;
})

// Stops what a weapon is doing, because its owner begins to do something else. What has only just begun is told apart.
//   In:  r3 the weapon
//        r5 isWaitOver: 1 if its short pause ends too
// (name unconfirmed)
H3_REPLACE_INT(8243A638, weapon_stop_for_event, {
    const uint32_t weapon = ctx.r3.u32, isWaitOver = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    // "Just" means a tenth of a second or less, here in steps of the game (rounded)
    const double tenth = Real(kTenth);
    const uint32_t data = Data(ctx, weapon);
    Store64(frame.Address(8), uint64_t(int64_t(int32_t(ticksPerSecond))));
    Store32(frame.Address(8), ToWhole(Single(ToReal(ticksPerSecond) * tenth + Real(kHalf))));
    // Is one of its triggers doing something, and since when?
    const uint32_t activeSlot = Call(ctx, base, weapon_any_trigger_is_held, weapon, kNone, frame.Address(0));
    const uint32_t soon = Load32(frame.Address(8));
    uint32_t answer = activeSlot;
    if (True(activeSlot))
    {
        const uint32_t slotTime = SignedShort(frame.Address(0));
        const uint32_t hasJustBegun = int32_t(slotTime) >= 0 && int32_t(slotTime) <= int32_t(soon) ? 1u : 0u;
        answer = Call(ctx, base, weapon_stop_all, weapon, hasJustBegun);
    }
    // Its pause ends too, if it is only short
    if (!True(isWaitOver))
        return answer;
    const uint32_t pause = SignedShort(data + 388);
    if (int32_t(pause) <= 0)
        return answer;
    if (int32_t(pause) > int32_t(soon))
        return answer;
    Store16(data + 388, 0);
    return answer;
})

// Gives the number 22. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8243A720, number_get_22, {
    return 22;
})

// Gives the name of this kind of event: a character uses a switch or the like.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8243A728, device_touch_get_name, {
    constexpr uint32_t kTextDeviceTouch = 0x82049974;
    return kTextDeviceTouch;
})

// Gives the name of the values that all consoles share about devices such as doors and switches.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8243A738, device_shared_get_name, {
    constexpr uint32_t kTextDevice = 0x8203EBA4;
    return kTextDevice;
})

// Gives a number with one bit for each of the values of a device or an item that matter to the other consoles.
H3_REPLACE_INT(8243A748, device_shared_get_usual_changes, {
    return 0x3DB3F;
})

// Fills in what another console must know to make the same item or device: which kind, where it comes from, and its variant.
//   In:  r4 the object
//        r6 description: filled in here, 16 bytes
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8243A758, item_shared_describe, {
    const uint32_t object = ctx.r4.u32, description = ctx.r6.u32;
    // Begin with 16 empty bytes
    Store32(description, 0);
    Store32(description + 4, 0);
    Store32(description + 8, 0);
    Store32(description + 12, 0);
    const uint32_t data = Data(ctx, object);
    // +8 its kind (a tag), +0 and +4 where the level placed it, +6 a flag, and +12 its variant
    Store32(description + 8, Load32(data));
    Store32(description, SignedShort(data + 22));
    Store16(description + 4, Load16(data + 24));
    Store8(description + 6, (uint32_t(Load8(data + 214)) >> 2) & 1);
    Store32(description + 12, Signed8(Load8(data + 215)));
    return ctx.r3.u32;
})

// Fills in the state of a device as it is at the beginning, before anything has changed.
//   In:  r5 description: what kind of device it is
//        r7 the state, 176 bytes
//   Out: r3 = 1 if there is such a kind
H3_REPLACE_INT(8243A7C0, device_shared_begin_state, {
    const uint32_t description = ctx.r5.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, state, 0u, 176u);
    const uint32_t isGood = Call(ctx, base, shared_object_begin_state, description, state);
    if (True(isGood))
        return 1;
    return 0;
})

// Compares a device with the state that the other consoles know, writes the new values into it, and tells what has changed.
//   In:  r4 object: the device
//        r5 wanted: which values are to be compared, one bit for each
//        r7 state: the state that the others know, changed here
//   Out: r3 = the values that have changed, one bit for each
// (name unconfirmed)
H3_REPLACE_INT(8243A810, device_shared_collect_changes, {
    const uint32_t object = ctx.r4.u32, wanted = ctx.r5.u32, state = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, object);
    const uint32_t objectChanges = Call(ctx, base, shared_object_compare_state, object, wanted & 0x3FFF, state);
    uint32_t changes = objectChanges;
    // How far it has moved
    if ((wanted & 0x4000) != 0)
    {
        const double position = Real(data + 372);
        if (Real(state + 160) != position)
        {
            StoreFloat(state + 160, position);
            changes = objectChanges | 0x4000;
        }
    }
    uint32_t changes2 = changes;
    // How far the group of devices should be to which it belongs
    if ((wanted & 0x8000) != 0)
    {
        const uint32_t positionGroup = Load32(data + 368);
        if (positionGroup != kNone)
        {
            const double groupPosition = Real(TlsElement(ctx, tls::kDeviceGroups, positionGroup, 12) + 4);
            if (Real(state + 164) != groupPosition)
            {
                StoreFloat(state + 164, groupPosition);
                changes2 = changes | 0x8000;
            }
        }
    }
    uint32_t answer = changes2;
    // How much power it has
    if ((wanted & 0x10000) != 0)
    {
        const double power = Real(data + 360);
        if (Real(state + 168) != power)
        {
            StoreFloat(state + 168, power);
            answer = changes2 | 0x10000;
        }
    }
    // And its group for that
    if ((wanted & 0x20000) == 0)
        return answer;
    const uint32_t powerGroup = Load32(data + 356);
    if (powerGroup == kNone)
        return answer;
    const double groupPower = Real(TlsElement(ctx, tls::kDeviceGroups, powerGroup, 12) + 4);
    if (Real(state + 172) == groupPower)
        return answer;
    StoreFloat(state + 172, groupPower);
    return answer | 0x20000;
})

// Makes a device that another console has, and sets at once how far it has moved.
//   In:  r3 kind: the functions of its kind
//        r5 description: what kind of device it is
//        r6 changesAt: which values the state has; the ones that are done are taken away
//        r8 state: its state
//   Out: r3 = the new object, or -1
// (name unconfirmed)
H3_REPLACE_INT(8243A940, device_shared_make_object, {
    const uint32_t kind = ctx.r3.u32, description = ctx.r5.u32, changesAt = ctx.r6.u32, state = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448);
    constexpr uint32_t kDeviceTag = 0x64657669;  // "devi"
    constexpr uint32_t kPosition = 1 << 14, kGroupPosition = 1 << 15, kPower = 1 << 16, kGroupPower = 1 << 17;
    constexpr uint32_t kAllFour = kPosition | kGroupPosition | kPower | kGroupPower;
    const uint32_t definitionTag = Load32(description + 8), settings = frame.Address(16);
    // Two fields of the settings for the new object that this function clears itself
    Store16(settings + 340, 0);
    Store8(settings + 347, 0);
    // Has this level such a device?
    if (definitionTag == kNone || Call(ctx, base, tag_get, kDeviceTag, definitionTag) == 0)
        return kNone;
    Call(ctx, base, shared_object_begin_making, description, state, changesAt, settings);
    const uint32_t device = Call(ctx, base, shared_object_make_from_state, kind, description, state, 0u, settings);
    const uint32_t changes = Load32(changesAt);
    if (device == kNone || (changes & kAllFour) == 0)
        return device;
    // Its four fractions at once: its own position, that of its group, its power, and that of its group. Each has a flag that says whether it
    // is known
    Store8(frame.Address(7), (changes & kGroupPower) != 0);
    ctx.f1.f64 = Real(state + 160);
    ctx.f2.f64 = Real(state + 164);
    ctx.f3.f64 = Real(state + 168);
    ctx.f4.f64 = Real(state + 172);
    const auto IsKnown = [&](uint32_t part) { return (changes & part) != 0 ? 1u : 0u; };
    Call(ctx, base, device_apply_positions, device, 1u, IsKnown(kPosition), 0u, IsKnown(kGroupPosition), 0u, IsKnown(kPower));
    // These four are done
    Store32(changesAt, Load32(changesAt) & ~kAllFour);
    return device;
})

// Takes over a new state of a device from another console.
//   In:  r3 kind: the functions of its kind
//        r4 object: the device
//        r5 changes: which values are new
//        r7 state: the new state
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8243AA50, device_shared_apply_state, {
    const uint32_t kind = ctx.r3.u32, object = ctx.r4.u32, changes = ctx.r5.u32, state = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    uint32_t answer = kind;
    // First what all objects have
    if ((changes & 0x3FFF) != 0)
        answer = Call(ctx, base, shared_object_apply_state, kind, object, changes & 0x3FFF, state);
    if ((changes & 0x4000) == 0 && (changes & 0x8000) == 0 && (changes & 0x10000) == 0 && (changes & 0x20000) == 0)
        return answer;
    // Its four fractions at once: its own position, that of its group, its power, and that of its group. Each has a flag that
    // says whether it is new
    const double fourth = Real(state + 172);
    const double third = Real(state + 168);
    const double second = Real(state + 164);
    const double first = Real(state + 160);
    Store8(frame.Address(7), (changes >> 17) & 1);
    ctx.f1.f64 = first;
    ctx.f2.f64 = second;
    ctx.f3.f64 = third;
    ctx.f4.f64 = fourth;
    return Call(ctx, base, device_apply_positions, object, 0u, (changes >> 14) & 1, 0u, (changes >> 15) & 1, 0u, (changes >> 16) & 1);
})

// Tells how many bits the smallest of the changed values about devices such as doors and switches takes in a packet.
//   In:  r4 thing: the number of the shared thing that the values belong to
//        r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(8243AD40, device_shared_get_fewest_bits, {
    const uint32_t thing = ctx.r4.u32, changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt);
    Call(ctx, base, shared_object_get_fewest_bits, thing, changesAt, frame.Address(0));
    const uint32_t objectBits = Load32(frame.Address(0));
    const uint32_t mostBits = objectBits + 4;
    // 18 bits say which of the 18 values are there; then each of the four fractions takes 14 bits
    uint32_t answer = mostBits;
    if ((changes & 0x4000) != 0 && int32_t(mostBits) > 32)
        answer = 32;
    if ((changes & 0x8000) != 0 && int32_t(answer) > 32)
        answer = 32;
    if ((changes & 0x10000) != 0 && int32_t(answer) > 32)
        answer = 32;
    // (the last one: the power of its group)
    if ((changes & 0x20000) == 0)
        return answer;
    if (int32_t(answer) <= 32)
        return answer;
    return 32;
})

// Writes into a packet what another console must know to make the same item or device.
//   In:  r5 description: what kind it is
//        r7 stream: the packet
H3_REPLACE_INT(8243AE18, item_shared_write_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r7.u32;
    return Call(ctx, base, shared_object_write_description, description, stream);
})

// Reads from a packet what kind of item or device another console has.
//   In:  r5 description: filled in here
//        r6 stream: the packet
//   Out: r3 = 1 if it makes sense
H3_REPLACE_INT(8243AE28, item_shared_read_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isGood = Call(ctx, base, shared_object_read_description, description, stream);
    return EndedTooEarly(stream) || !True(isGood) ? 0 : 1;
})

// Reads the changed values about devices such as doors and switches from a packet. Each has a bit in front of it that says whether it is
// there.
//   In:  r4 thing: the number of the shared thing that the values belong to
//        r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//        r9 hasSharedNumbers: 1 if other things are named by their number in the network, 0 by their handle
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
// (name unconfirmed)
H3_REPLACE_INT(8243B0F0, device_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32, hasSharedNumbers = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t isObjectGood = Call(ctx, base, shared_object_read_state, 0u, changesAt, state, stream, hasSharedNumbers);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t hasPosition = Call(ctx, base, bitstream_read_bool, stream);
    const double wholeOne = Real(kOne);
    const double zero = Real(kZero);
    // How far it has moved
    if (True(hasPosition))
    {
        const uint32_t positionBits = Call(ctx, base, bitstream_read_bits, stream, 14u);
        ctx.f1.f64 = zero;
        ctx.f2.f64 = wholeOne;
        Call(ctx, base, real_dequantize, positionBits, 0u, 0u, 14u, 0u);
        const double position = ctx.f1.f64;
        StoreFloat(state + 160, position);
        Store32(changesAt, Load32(changesAt) | 0x4000);
    }
    const uint32_t hasGroupPosition = Call(ctx, base, bitstream_read_bool, stream);
    // How far its group of devices should be
    if (True(hasGroupPosition))
    {
        const uint32_t groupPositionBits = Call(ctx, base, bitstream_read_bits, stream, 14u);
        ctx.f1.f64 = zero;
        ctx.f2.f64 = wholeOne;
        Call(ctx, base, real_dequantize, groupPositionBits, 0u, 0u, 14u, 0u);
        const double groupPosition = ctx.f1.f64;
        StoreFloat(state + 164, groupPosition);
        Store32(changesAt, Load32(changesAt) | 0x8000);
    }
    const uint32_t hasPower = Call(ctx, base, bitstream_read_bool, stream);
    // How much power it has
    if (True(hasPower))
    {
        const uint32_t powerBits = Call(ctx, base, bitstream_read_bits, stream, 14u);
        ctx.f1.f64 = zero;
        ctx.f2.f64 = wholeOne;
        Call(ctx, base, real_dequantize, powerBits, 0u, 0u, 14u, 0u);
        const double power = ctx.f1.f64;
        StoreFloat(state + 168, power);
        Store32(changesAt, Load32(changesAt) | 0x10000);
    }
    const uint32_t hasGroupPower = Call(ctx, base, bitstream_read_bool, stream);
    // And its group for that
    if (True(hasGroupPower))
    {
        const uint32_t groupPowerBits = Call(ctx, base, bitstream_read_bits, stream, 14u);
        ctx.f1.f64 = zero;
        ctx.f2.f64 = wholeOne;
        Call(ctx, base, real_dequantize, groupPowerBits, 0u, 0u, 14u, 0u);
        const double groupPower = ctx.f1.f64;
        StoreFloat(state + 172, groupPower);
        Store32(changesAt, Load32(changesAt) | 0x20000);
    }
    if (uint32_t(uint8_t(isObjectGood)) != 0)
    {
        if (!EndedTooEarly(stream))
            return 1;
    }
    return 0;
})

// Tells whether two states of a device are the same, as far as a packet can tell them apart. The fractions that were compared are set to
// 0 afterwards.
//   In:  r4 one: the first state
//        r5 other: the second one
//   Out: r3 = 1 if they are
// (name unconfirmed)
H3_REPLACE_INT(8243B290, device_shared_compare_states, {
    const uint32_t one = ctx.r4.u32, other = ctx.r5.u32;
    constexpr uint32_t kFirst = 160, kLast = 172, kBits = 14;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const double wholeOne = Real(kOne), zero = Real(kZero);
    bool isSame = True(Call(ctx, base, shared_object_compare_states, one, other));
    // Four fractions from 0 to 1: how far it has moved, how far its group should be, its power, and the power of its group. Two of them are the same
    // if
    // they give the same 14 bits in a packet. Then set both to 0, so that what is left can be compared byte by byte
    for (uint32_t at = kFirst; at <= kLast; at += 4)
    {
        if (isSame)
        {
            ctx.f1.f64 = Real(one + at);
            ctx.f2.f64 = Real(other + at);
            ctx.f3.f64 = zero;
            ctx.f4.f64 = wholeOne;
            isSame = True(Call(ctx, base, fractions_are_same_when_packed, 0u, 0u, 0u, 0u, kBits, 0u, 0u));
        }
        StoreFloat(other + at, zero);
        StoreFloat(one + at, zero);
    }
    return isSame ? 1 : 0;
})
