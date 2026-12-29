// Events of a match that are told to the other consoles (damage, broken glass, and what characters do with vehicles, grenades and
// blows), and the shared values of glass and of the things that a map variant (made in the Forge) places.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82087AF0, tag_get);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820F5AF0, object_damage_aftermath);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(821D4A28, map_variant_collect_changes);
H3_GAME_FUNCTION(821D4ED0, map_variant_apply_changes);
H3_GAME_FUNCTION(82220C70, bits_read_axes);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(8222BAA0, breakable_surface_break_by_index);
H3_GAME_FUNCTION(822AFB18, vector3d_pack_19_bits);
H3_GAME_FUNCTION(822AFC18, vector3d_unpack_19_bits);
H3_GAME_FUNCTION(82336708, object_set_shield_broken);
H3_GAME_FUNCTION(8233A4E0, object_begin_effect);
H3_GAME_FUNCTION(8233A980, damage_part_answer);
H3_GAME_FUNCTION(82347080, biped_begin_limp_death);
H3_GAME_FUNCTION(823ADBD8, bitstream_write_point);
H3_GAME_FUNCTION(823ADDB0, bitstream_read_point);
H3_GAME_FUNCTION(823AF138, simulation_entity_get_object);
H3_GAME_FUNCTION(823D2398, shared_object_get_object);
H3_GAME_FUNCTION(823D2418, shared_thing_is_object);
H3_GAME_FUNCTION(8240EB58, tag_write_to_message);
H3_GAME_FUNCTION(8240EBD8, tag_read_from_message);
H3_GAME_FUNCTION(82446E88, change_writer_begin);
H3_GAME_FUNCTION(82446EF8, change_writer_begin_value);
H3_GAME_FUNCTION(82446F80, change_writer_end_value);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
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

    // Places in the game's memory
    constexpr uint32_t kUpX = 0x82029720;  // the direction that broken parts fly to, if none is known
    constexpr uint32_t kUpY = 0x82029724;
    constexpr uint32_t kUpZ = 0x82029728;
    constexpr uint32_t kZeroVectorY = 0x8203AA94;  // the rest of the vector 0, 0, 0
    constexpr uint32_t kZeroVectorZ = 0x8203AA98;
    constexpr uint32_t kObjectDefinitionName = 0x82044814;
    constexpr uint32_t kDamageDefinitionName = 0x8204835C;
    constexpr uint32_t kSurfaceGroupUpdateExistsName = 0x82048440;

    // How the values about one of the eight things of a group of the map variant lie in the memory. The next thing follows 88 bytes further
    enum ForgeThing : uint32_t
    {
        kModes = 0,           // 2 bytes: in which kinds of games it is there, one bit for each
        kFlags = 2,           // 2: not there at the beginning, 4 and 8: for maps that are the same on both sides, and for others
        kTeam = 3,            // 8: nobody's
        kSpare = 4,           // spare ammunition, or the channel of a teleporter, or the order of a starting place
        kRespawnTime = 5,     // seconds until it comes back
        kShape = 7,           // of its zone: 1 a ball, 2 a cylinder, 3 a box
        kRadius = 8,          // of the zone; for a box one side
        kLength = 12,         // the other side of a box
        kAbove = 16,          // how far the zone reaches up
        kBelow = 20,          // and down
        kDefinition = 24,     // the kind of object that the limits are for
        kFewest = 28,         // how few there must be
        kMost = 29,           // how many there may be
        kCost = 30,           // what each costs
        kPoint = 32,          // its place in the world
        kForward = 44,
        kUp = 56,
        kPlacementBits = 68,  // 2 bytes: the bits of its entry in the map variant (2 changed by a player, 8 from the level, 0x20 taken away ..)
        kSharedObject = 72,   // the object, by its number as a shared thing
        kObject = 76,         // the object in this console
        kSharedParent = 80,   // the same two for the object that it stands on
        kParent = 84,
        kForgeThingBytes = 88
    };
    constexpr uint32_t kThingsInGroup = 8;
    constexpr uint32_t kLongestSide = 0x82035AD0;  // 60: the longest side of a zone

    // The values about a thing come in four parts. Each has a bit in the 32 changes of a group: 4 * thing + part
    enum ForgePart : uint32_t { kPlacePart = 0, kObjectPart = 1, kSettingsPart = 2, kLimitsPart = 3, kPartsOfThing = 4 };

    // Reads the length of a side of a zone from a packet: 16 bits for 0 to 60
    double ReadSide(PPCContext& ctx, uint8_t* base, uint32_t stream)
    {
        const uint32_t packed = Call(ctx, base, bitstream_read_bits, stream, 16u);
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(kLongestSide);
        Call(ctx, base, real_dequantize, packed, 0u, 0u, 16u, 0u);
        return ctx.f1.f64;
    }

    // Reads the number of a shared object from a packet: 10 bits for its entry, 4 bits that tell old numbers from new ones. A bit in front says
    // whether there is one at all. False: the number is not one of an object
    bool ReadSharedNumber(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t out)
    {
        if (!True(Call(ctx, base, bitstream_read_bool, stream)))
        {
            Store32(out, kNone);
            return true;
        }
        const uint32_t entry = Call(ctx, base, bitstream_read_bits, stream, 10u);
        const uint32_t number = (Call(ctx, base, bitstream_read_bits, stream, 4u) << 28) | entry;
        Store32(out, number);
        return True(Call(ctx, base, shared_thing_is_object, number));
    }

    // Reads the handle of an object from a packet: 16 bits that tell old handles from new ones, 11 bits for its entry. A bit in front says
    // whether there is one at all
    void ReadObjectHandle(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t out)
    {
        uint32_t object = kNone;
        if (True(Call(ctx, base, bitstream_read_bool, stream)))
        {
            const uint32_t salt = Call(ctx, base, bitstream_read_bits, stream, 16u);
            object = Call(ctx, base, bitstream_read_bits, stream, 11u) | (salt << 16);
        }
        Store32(out, object);
    }

    // Writes down how an event is sent: the lowest 23 bits how many bits it takes; 0x2800000: it may be sent, and one thing belongs to it
    void StoreImportance(uint8_t* base, uint32_t answerAt, uint32_t bits)
    {
        Store32(answerAt, 0x2800000 | bits);
    }
}

// Gives the name of this kind of event: what damage has done to an object.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242BF28, damage_aftermath_get_name, {
    constexpr uint32_t kTextDamageAftermath = 0x820482F0;
    return kTextDamageAftermath;
})

// Tells how this kind of event is sent: what damage has done to an object. It takes 78 bits and has to do with 2 things, which the other
// console must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(8242BF38, damage_aftermath_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x480004E);
    return ctx.r3.u32;
})

// Gives the name of this kind of event: a part of an object breaks.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242BF48, damage_section_get_name, {
    constexpr uint32_t kTextDamageSectionResponse = 0x82048304;
    return kTextDamageSectionResponse;
})

// Tells how this kind of event is sent: a part of an object breaks. It takes 9 bits and has to do with 1 thing, which may still be on
// the way.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(8242BF58, damage_section_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x3800009);
    return ctx.r3.u32;
})

// Gives the name of this kind of event: a piece of glass breaks.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242BF68, breakable_surface_get_name, {
    constexpr uint32_t kTextBreakableSurfaceDamage = 0x8204831C;
    return kTextBreakableSurfaceDamage;
})

// Tells how this kind of event is sent: a piece of glass breaks. It takes 142 bits.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(8242BF78, breakable_surface_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x80008E);
    return ctx.r3.u32;
})

// Gives the number 80. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242BF88, number_get_80, {
    return 80;
})

// Gives the number 78. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242BF90, number_get_78, {
    return 78;
})

// Writes the bytes of this kind of event into a packet: what damage has done to an object.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
// (name unconfirmed)
H3_REPLACE_INT(8242BFF8, damage_aftermath_write, {
    constexpr uint32_t k16 = 0x82022BA0, k3 = 0x820242D4, k2 = 0x820242D8, k25 = 0x82024448;
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, tag_write_to_message, kDamageDefinitionName, stream, Load32(event));
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(event + 8) + 1, 5u);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(event + 10)));
    // From where it came
    if (Load8(event + 10) != 0)
    {
        const uint32_t directionBits = Call(ctx, base, vector3d_pack_19_bits, event + 12);
        Call(ctx, base, bitstream_write_bits, stream, directionBits, 19u);
    }
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(event + 24)));
    const double zero = Real(kZero);
    // The place that was hit, seen from the middle of the object: which way, and how far
    if (Load8(event + 24) != 0)
    {
        const uint32_t placeDirectionBits = Call(ctx, base, vector3d_pack_19_bits, event + 28);
        Call(ctx, base, bitstream_write_bits, stream, placeDirectionBits, 19u);
        ctx.f1.f64 = Real(event + 40);
        ctx.f2.f64 = zero;
        ctx.f3.f64 = Real(k25);
        const uint32_t distanceBits = Call(ctx, base, real_quantize, stream, 0u, 0u, 12u, 0u, 0u);
        Call(ctx, base, bitstream_write_bits, stream, distanceBits, 12u);
        Store32(stream + 48, Load32(stream + 48) + 12);
    }
    // Two strengths, the first one for the push
    const double two = Real(k2);
    ctx.f1.f64 = Real(event + 44);
    ctx.f2.f64 = zero;
    ctx.f3.f64 = two;
    const uint32_t strengthBits = Call(ctx, base, real_quantize, stream, 0u, 0u, 5u, 0u, 0u);
    Call(ctx, base, bitstream_write_bits, stream, strengthBits, 5u);
    Store32(stream + 48, Load32(stream + 48) + 5);
    ctx.f1.f64 = Real(event + 48);
    ctx.f2.f64 = zero;
    ctx.f3.f64 = two;
    const uint32_t secondStrengthBits = Call(ctx, base, real_quantize, stream, 0u, 0u, 5u, 0u, 0u);
    Call(ctx, base, bitstream_write_bits, stream, secondStrengthBits, 5u);
    Store32(stream + 48, Load32(stream + 48) + 5);
    // Nine bits, such as "the shield breaks" (2), and how a character dies of it (0 = it doesn't)
    Call(ctx, base, bitstream_write_bool, stream, (Load32(event + 52) >> 1) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (Load32(event + 52) >> 2) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (Load32(event + 52) >> 3) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (Load32(event + 52) >> 4) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (Load32(event + 52) >> 5) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (Load32(event + 52) >> 6) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (Load32(event + 52) >> 8) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (Load32(event + 52) >> 7) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (Load32(event + 52) >> 10) & 1);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 72), 3u);
    // What the body has lost: between 0 and 16, in eight bits
    ctx.f1.f64 = Real(event + 60);
    ctx.f2.f64 = zero;
    ctx.f3.f64 = Real(k16);
    const uint32_t bodyBits = Call(ctx, base, real_quantize, stream, 0u, 0u, 8u, 0u, 1u);
    Call(ctx, base, bitstream_write_bits, stream, bodyBits, 8u);
    const double three = Real(k3);
    // What the shield has lost: between 0 and 3, in six bits
    Store32(stream + 48, Load32(stream + 48) + 8);
    ctx.f1.f64 = Real(event + 56);
    ctx.f2.f64 = zero;
    ctx.f3.f64 = three;
    const uint32_t shieldBits = Call(ctx, base, real_quantize, stream, 0u, 0u, 6u, 0u, 1u);
    Call(ctx, base, bitstream_write_bits, stream, shieldBits, 6u);
    Store32(stream + 48, Load32(stream + 48) + 6);
    // The region, the part, the kind, and one more byte. -1 stands for "none", so one is added
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(event + 64) + 1, 4u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(event + 66) + 1, 8u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 68), 3u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(event + 76)), 8u);
    return stream;
})

// Reads the bytes of this kind of event from a packet: what damage has done to an object.
//   In:  r5 event: the bytes of the event, filled in here: +0 the tag of the damage, +8 the player who did it, +10 whether +12 the direction it
//          came from is there, +24 whether +28 the direction and +40 the length to the place that was hit are there, +44 and +48 two
//          strengths (the first one for the push), +52 bits, +56 what the shield has lost, +60 what the body has lost, +64 the region,
//          +66 the part, +68, +72 how a character dies of it (0 = it doesn't), +76 what kind of damage
//        r6 stream: the packet
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8242C268, damage_aftermath_read, {
    constexpr uint32_t k16 = 0x82022BA0, k3 = 0x820242D4, k2 = 0x820242D8, k25 = 0x82024448;
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const double zero = Real(kZero);
    const auto readBool = [&]() { return Call(ctx, base, bitstream_read_bool, stream); };
    const auto readBits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    // A number from 0 to the biggest one, packed into so many bits
    const auto readFraction = [&](uint32_t count, uint32_t biggestAt)
    {
        const uint32_t bits = readBits(count);
        ctx.f1.f64 = zero;
        ctx.f2.f64 = Real(biggestAt);
        Call(ctx, base, real_dequantize, bits, 0u, 0u, count, 0u);
        return ctx.f1.f64;
    };
    // A direction, packed into 19 bits
    const auto readDirection = [&](uint32_t direction) { Call(ctx, base, vector3d_unpack_19_bits, readBits(19), direction); };

    // Which damage, and which player did it. Numbers that can be -1 for "none" come as one more
    Store32(event, Call(ctx, base, tag_read_from_message, kDamageDefinitionName, stream));
    Store16(event + 8, readBits(5) - 1);
    Store32(event + 4, 0);
    // From where it came
    const uint32_t hasDirection = readBool();
    Store8(event + 10, hasDirection);
    if (True(hasDirection))
    {
        readDirection(event + 12);
    }
    else
    {
        Store32(event + 12, Load32(kZeroVector));
        Store32(event + 16, Load32(kZeroVectorY));
        Store32(event + 20, Load32(kZeroVectorZ));
    }
    // The place that was hit, seen from the middle of the object: which way, and how far (up to 25)
    const uint32_t hasPlace = readBool();
    Store8(event + 24, hasPlace);
    if (True(hasPlace))
    {
        readDirection(event + 28);
        StoreFloat(event + 40, readFraction(12, k25));
    }
    // The two strengths
    StoreFloat(event + 44, readFraction(5, k2));
    StoreFloat(event + 48, readFraction(5, k2));
    // Nine bits, such as "the shield breaks" (2). 256 and 128 come the other way round
    Store32(event + 52, 0);
    for (const uint32_t bit : {2u, 4u, 8u, 16u, 32u, 64u, 256u, 128u, 1024u})
    {
        const bool isSet = True(readBool());
        const uint32_t bits = Load32(event + 52);
        Store32(event + 52, isSet ? bits | bit : bits & ~bit);
    }
    // How a character dies of it: 0 to 4
    const uint32_t death = readBits(3);
    Store32(event + 72, int32_t(death) <= 0 ? 0 : int32_t(death) >= 4 ? 4 : death);
    // What the body has lost (up to 16), and what the shield has lost (up to 3)
    StoreFloat(event + 60, readFraction(8, k16));
    StoreFloat(event + 56, readFraction(6, k3));
    // Which region of the object, and which part of it
    Store16(event + 64, readBits(4) - 1);
    Store16(event + 66, readBits(8) - 1);
    Store32(event + 68, readBits(3));
    Store8(event + 76, readBits(8));
    return 1;
})

// Another console says what damage has done to an object: does the same here, without working out the damage again.
//   In:  r5 things: +0 the object that was hit, +4 the one that did it
//        r7 event: the bytes of the event
//   Out: r3 = 1 if the object is there
// (name unconfirmed)
H3_REPLACE_INT(8242C5F8, damage_aftermath_apply, {
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    constexpr uint32_t kDamageEffectTag = 0x6A707421;  // 'jpt!'
    constexpr uint32_t kDamageSize = 84, kShieldBreaks = 2, kDamaged = 0x1003, kBiped = 1;
    // Which object of this console is meant, and which one did it?
    const auto ObjectOf = [&](uint32_t thing) { return thing != kNone ? Call(ctx, base, simulation_entity_get_object, thing) : kNone; };
    const uint32_t hitObject = ObjectOf(Load32(things));
    const uint32_t byObject = ObjectOf(Load32(things + 4));
    // The hit object isn't there any more
    if (hitObject == kNone)
        return 0;
    // The player who did it, and their team
    uint32_t byPlayer = kNone;
    uint32_t byTeam = kNone;
    const uint32_t player = SignedShort(event + 8), players = TlsSlot(ctx, kPlayers);
    if (int32_t(player) >= 0 && int32_t(player) < int32_t(Load32(players + 56)))
    {
        const uint32_t entry = Load32(players + 68) + Load32(players + 36) * player, round = SignedShort(entry);
        if (round != 0)
        {
            byPlayer = (round << 16) | player;
            byTeam = Load32(entry + 312);
        }
    }
    const uint32_t damageTag = Load32(event);
    if (Call(ctx, base, tag_get, kDamageEffectTag, damageTag) == 0)
        return 1;
    // A description of the damage as the game makes it itself
    const uint32_t origin = frame.Address(0), damage = frame.Address(16);
    SetToZero(damage, kDamageSize);
    const uint32_t flags = Load32(event + 52);
    Store32(damage + 4, flags);
    Store32(damage + 8, damageTag);
    Store32(damage + 12, byPlayer);
    Store32(damage + 16, byObject);
    Store32(damage + 20, 0);
    Store8(damage + 20, byTeam);
    // From where it came
    if (Load8(event + 10) != 0)
        Copy(damage + 24, event + 12, 12);
    // How strong it was, and what it hit
    const double shieldLost = Real(event + 56), bodyLost = Real(event + 60), zero = Real(kZero);
    StoreFloat(damage + 48, Real(event + 44));
    StoreFloat(damage + 52, Real(event + 48));
    Store32(damage + 56, SignedShort(event + 64));  // the region of the body
    Store16(damage + 60, Load16(event + 66));  // the part of the skeleton
    StoreFloat(damage + 64, bodyLost);
    StoreFloat(damage + 68, shieldLost);
    StoreFloat(damage + 72, zero);
    Store32(damage + 76, Load32(event + 68));
    Store8(damage, Load8(event + 76));
    // The place that was hit: the event has it as seen from the middle of the object, as a direction and a distance
    Call(ctx, base, object_get_origin, hitObject, origin);
    if (Load8(event + 24) != 0)
    {
        const double distance = Real(event + 40);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(damage + 36 + i, Single(Real(origin + i) + Single(Real(event + 28 + i) * distance)));
    }
    else
    {
        Copy(damage + 36, origin, 12);
    }
    const auto IsOneOf = [&](uint32_t kinds) { return (ShiftBit(uint32_t(Load8(ObjectEntry(ctx, hitObject) + 3))) & kinds) != 0; };
    if ((flags & kShieldBreaks) != 0)
        Call(ctx, base, object_set_shield_broken, hitObject, 1u);
    // When it was hurt last
    if (IsOneOf(kDamaged) && (shieldLost > zero || bodyLost > zero))
        Store32(Data(ctx, hitObject) + 1004, Load32(TlsSlot(ctx, kGameTime) + 12));
    // What damage does otherwise
    Call(ctx, base, object_damage_aftermath, hitObject, damage);
    // A character dies of it
    const uint32_t deathKind = Load32(event + 72);
    if (IsOneOf(kBiped) && deathKind != 0)
    {
        Store8(Data(ctx, hitObject) + 522, deathKind);
        Call(ctx, base, biped_begin_limp_death, hitObject, SignedShort(event + 66), event + 12, 0u);
    }
    return 1;
})

// Writes the bytes of this kind of event into a packet: a part of an object breaks.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
H3_REPLACE_INT(8242C968, damage_section_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, Load32(event), 4u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 4), 4u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 8), 1u);
    return stream;
})

// Reads the bytes of this kind of event from a packet: a part of an object breaks.
//   In:  r5 event: the bytes of the event, filled in here
//        r6 stream: the packet
H3_REPLACE_INT(8242C9B8, damage_section_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t section = Call(ctx, base, bitstream_read_bits, stream, 4u);
    Store32(event, section);
    // And two more numbers
    const uint32_t answerNumber = Call(ctx, base, bitstream_read_bits, stream, 4u);
    Store32(event + 4, answerNumber);
    const uint32_t kindRead = Call(ctx, base, bitstream_read_bits, stream, 1u);
    Store32(event + 8, kindRead);
    return 1;
})

// Another console says that a part of an object breaks: does the same here, if it isn't broken already.
//   In:  r5 things: +0 the object
//        r7 event: +0 the part, +4 which of its answers to damage, +8 1 if only the picture is meant
//   Out: r3 = 1 if it was done
// (name unconfirmed)
H3_REPLACE_INT(8242CA28, damage_section_apply, {
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    GuestFrame frame(ctx, base, 128);
    enum : uint32_t { kEverything = 0, kOnlyEffect = 1 };
    constexpr uint32_t kSectionBytes = 68, kAnswerBytes = 136;
    const uint32_t thing = Load32(things), object = thing != kNone ? Call(ctx, base, simulation_entity_get_object, thing) : kNone;
    if (object == kNone)
        return 0;
    const uint32_t data = Data(ctx, object), modelTag = Load32(TagData(Load32(data)) + 64);
    if (modelTag == kNone)
        return 0;
    // Is there such a part, with such an answer?
    const uint32_t section = Load32(event), answerNumber = Load32(event + 4), kind = Load32(event + 8), definition = TagData(modelTag);
    if (int32_t(section) < 0 || int32_t(section) >= int32_t(SignedShort(data + 326) >> 3) || int32_t(Load32(definition + 136)) <= 0)
        return 0;
    const uint32_t sectionInfo = Load32(Load32(definition + 140) + 200) + section * kSectionBytes;
    if (int32_t(answerNumber) < 0 || int32_t(answerNumber) >= int32_t(Load32(sectionInfo + 12)))
        return 0;
    // It may not have given that answer already. An effect alone also needs a tag that says how it looks
    if (kind > kOnlyEffect || (Load16(data + SignedShort(data + 328) + section * 8) & ShiftBit(answerNumber)) != 0)
        return 0;
    if (kind == kOnlyEffect && Load32(Load32(sectionInfo + 16) + answerNumber * kAnswerBytes + 112) == kNone)
        return 0;
    const uint32_t damageInfo = Call(ctx, base, object_get_damage_info, object);
    if (damageInfo == 0)
        return 1;
    // The direction of the effect: straight up
    const uint32_t direction = frame.Address(0), happened = frame.Address(16);
    Store32(direction, Load32(kUpX));
    Store32(direction + 4, Load32(kUpY));
    Store32(direction + 8, Load32(kUpZ));
    if (kind == kOnlyEffect)
    {
        const uint32_t answers = Load32(Load32(damageInfo + 200) + section * kSectionBytes + 16), answer = answers + answerNumber * kAnswerBytes;
        Call(ctx, base, object_begin_effect, Load32(answer + 112), object, direction, Load32(answer + 116), (Load32(answer + 8) >> 20) & 1, 0u);
        return 1;
    }
    // All that the answer says
    Store32(happened, 0);
    Call(ctx, base, memory_fill, happened + 4, 0u, 56u);
    Call(ctx, base, damage_part_answer, damageInfo, object, direction, 0u, section, answerNumber, happened);
    return 1;
})

// Gives the number 142. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242CC28, number_get_142, {
    return 142;
})

// Gives the fraction 0. Several lists of functions use it.
H3_REPLACE_DOUBLE(8242CC30, number_get_zero_fraction, {
    ppc::FlushModeOff flushModeOff(ctx);
    return Real(kZero);
})

// Writes the name of this kind of event as a text.
//   In:  r7 size: how much room there is
//        r8 text: where it goes
H3_REPLACE_INT(8242CC40, damage_section_print, {
    constexpr uint32_t kTextDamageSectionResponse = 0x820483A0;
    const uint32_t size = ctx.r7.u32, text = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    return Call(ctx, base, text_print_limited, text, size, kTextDamageSectionResponse);
})

// Writes the bytes of this kind of event into a packet: a piece of glass breaks.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
H3_REPLACE_INT(8242CC70, breakable_surface_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, Load32(event) + 1, 12u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 4) + 1, 17u);
    Call(ctx, base, bitstream_write_memory, stream, event + 8, 32u);
    return Call(ctx, base, bitstream_write_point, stream, event + 12, 13u, 0u, 0u);
})

// Another console says that a piece of glass breaks: breaks it here too.
//   In:  r7 event: +0 the group, +4 the piece, +8 how strong, +12 where
H3_REPLACE_INT(8242CD70, breakable_surface_apply, {
    const uint32_t event = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t loadedParts = Load32(kActiveParts);
    Call(ctx, base, breakable_surface_break_by_index, 31 - uint32_t(std::countl_zero((0 - loadedParts) & loadedParts)), Load32(event),
        Load32(event + 4), event + 12, event + 8);
    return 0;
})

// Gives the name of the values that all consoles share about which pieces of glass are broken.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242CDC0, glass_shared_get_name, {
    constexpr uint32_t kTextBreakableSurfaceGroup = 0x820483B8;
    return kTextBreakableSurfaceGroup;
})

// Tells whether the object that a shared thing stands for is there.
//   In:  r4 part: what stands for the thing
//   Out: r3 = 1 if it is
H3_REPLACE_INT(8242CDD0, shared_object_is_there, {
    const uint32_t part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
    if (object != kNone)
        return 1;
    return 0;
})

// Writes into a packet which group of glass is meant.
//   In:  r5 description: 16 bytes
//        r7 stream: the packet
H3_REPLACE_INT(8242CEF8, glass_shared_write_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r7.u32;
    Call(ctx, base, bitstream_write_memory, stream, description, 16u);
    return stream;
})

// Writes the changed values about which pieces of glass are broken into a packet, each with a bit in front of it that says whether it is
// there.
//   In:  r5 changes: which values have changed, one bit for each
//        r6 writtenAt: the ones that were written are added here
//        r8 state: the values
//        r10 stream: the packet
//        r1 + 84 bitsToKeep: how many bits the rest of the packet needs
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(8242CF98, glass_shared_write_state, {
    const uint32_t bitsToKeep = Load32(ctx.r1.u32 + 84);
    const uint32_t changes = ctx.r5.u32, writtenAt = ctx.r6.u32, state = ctx.r8.u32, stream = ctx.r10.u32;
    GuestFrame frame(ctx, base, 96);
    Store32(frame.Address(0), 0);
    // 96 bytes for the writer: it notes which values it has written, and never fills the packet too far
    const uint32_t isBegun = Call(ctx, base, change_writer_begin, frame.Address(0), stream, bitsToKeep, 0u, 1u, changes);
    if (!True(isBegun))
        return 0;
    // The value "surface-group-update"
    const uint32_t hasSurfaceGroupUpdate = Call(ctx, base, change_writer_begin_value, frame.Address(0), 0u,
        kSurfaceGroupUpdateExistsName);
    // 32 bytes with one bit for each piece of glass
    if (True(hasSurfaceGroupUpdate))
        Call(ctx, base, bitstream_write_memory, stream, state, 32u);
    Call(ctx, base, change_writer_end_value, frame.Address(0));
    Store32(writtenAt, Load32(frame.Address(20)) | Load32(writtenAt));
    return 1;
})

// Fills in the description of the shared values about glass: what stands for the group.
//   In:  r4 part: what stands for it
//        r6 description: the number goes here
H3_REPLACE_INT(8242D0B8, glass_shared_describe, {
    const uint32_t part = ctx.r4.u32, description = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
    Store16(description, object);
    return object;
})

// Fills in the values that a shared thing has at the beginning: four bytes, all 0.
//   In:  r7 state: the values
//   Out: r3 = always 1
H3_REPLACE_INT(8242D0E0, state_clear_4_bytes, {
    const uint32_t state = ctx.r7.u32;
    Store8(state, 0);
    Store8(state + 1, 0);
    Store8(state + 2, 0);
    Store8(state + 3, 0);
    return 1;
})

// Checks whether something about the glass must be sent once more. Nothing does: what breaks is told by events. So the wish is only noted
// down again, and the value goes back to 0.
//   In:  r4 entry: the entry of the shared thing, +12 what stands for it
//        r5 changesAt: which values have changed
//        r7 state: the values
//   Out: r3 = 1 if nothing was asked for
// (name unconfirmed)
H3_REPLACE_INT(8242D100, glass_shared_collect_changes, {
    const uint32_t entry = ctx.r4.u32, changesAt = ctx.r5.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt);
    // Nobody asked
    if ((changes & 1) == 0)
        return 1;
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, Load32(entry + 12));
    if (object == kNone)
        return 0;
    // Nothing to say
    if (Load32(state) == 0)
        return 0;
    // From now on there is nothing new
    Store32(changesAt, changes | 1);
    Store32(state, 0);
    return 0;
})

// Another console has made the shared values about glass: joins them with the group in this console.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for them
//        r6 description: the number of the group
//        r7 changes: which values are there
//        r8 size: how many bytes the state has
//        r9 state: the values
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(8242D170, glass_shared_make, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32, description = ctx.r6.u32, changes = ctx.r7.u32, size = ctx.r8.u32, state = ctx.r9.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(TlsElement(ctx, tls::kNetworkEntities, part, 16) + 8, SignedShort(description));
    // Take over the first values
    if (changes != 0)
        CallMethod(ctx, base, kind, 104, part, changes, size, state);
    return 1;
})

// Another console becomes responsible for a shared thing: nothing special is to do.
//   In:  r3 kind: the functions of its kind
//   Out: r3 = always 1
H3_REPLACE_INT(8242D1E0, shared_take_owner_always, {
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    CallMethod(ctx, base, kind, 32);
    return 1;
})

// Asks the functions of a kind of shared thing whether a change of the responsible console is possible.
//   In:  r3 kind: the functions of its kind
//   Out: r3 = 1 if it is
H3_REPLACE_INT(8242D210, shared_ask_owner, {
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isPossible = CallMethod(ctx, base, kind, 32);
    if (True(isPossible))
        return 1;
    return 0;
})

// Gives the number 13. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242D260, number_get_13, {
    return 13;
})

// Gives the name of the values that all consoles share about the things that a map variant places.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242D268, forge_map_shared_get_name, {
    constexpr uint32_t kTextMapVariant = 0x82046028;
    return kTextMapVariant;
})

// Gives the size of the values that all consoles share about the things that a map variant places, in bytes.
H3_REPLACE_INT(8242D278, forge_map_shared_get_size, {
    return 704;
})

// Gives a number with one bit for each of the values that matter most for the things of a map variant: two of the four of each thing.
H3_REPLACE_INT(8242D288, forge_map_shared_get_usual_changes, {
    return 0xCCCCCCCC;
})

// Notes what stands for a group of things of the map variant.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for them
//   Out: r3 = 1 if there is such a group
H3_REPLACE_INT(8242D2A0, forge_map_shared_take_part, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t mayBeDone = CallMethod(ctx, base, kind, 32);
    if (True(mayBeDone))
    {
        // Which group it is
        const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
        if (object != kNone)
        {
            Store32(((object + 0x37F1) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), part);
            return 1;
        }
    }
    return 0;
})

// Tells whether a group of things of the map variant still belongs to its shared values.
//   In:  r4 part: what stands for them
//   Out: r3 = 1 if it does
H3_REPLACE_INT(8242D328, forge_map_shared_exists, {
    const uint32_t part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
    if (object != kNone && Load32(((object + 0x37F1) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals)) == part)
        return 1;
    return 0;
})

// Tells how many bits the smallest of the changed values about the things that a map variant places takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each of the four parts of eight things (see ForgePart)
//   Out: r3 = the number of bits; 0 if nothing has changed
H3_REPLACE_INT(8242D3F8, forge_map_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    const uint32_t changes = Load32(changesAt);
    // How many bits each of the four parts takes
    constexpr uint32_t kBitsOfPart[kPartsOfThing] = {108, 76, 168, 68};
    uint32_t fewest = 0x7FFFFFFF;
    for (uint32_t bit = 0; bit < kThingsInGroup * kPartsOfThing; bit++)
        if ((ShiftBit(bit) & changes) != 0)
            fewest = std::min(fewest, kBitsOfPart[bit % kPartsOfThing]);
    // Nothing has changed: 0
    return fewest != 0x7FFFFFFF ? fewest : 0;
})

// Fills in the description of the shared values about a group of things of the map variant: its number.
//   In:  r4 part: what stands for them
//        r6 description: the number goes here
H3_REPLACE_INT(8242D528, forge_map_shared_describe, {
    const uint32_t part = ctx.r4.u32, description = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
    Store32(description, object);
    return object;
})

// Writes into a packet which group of things of the map variant is meant.
//   In:  r5 description: the number of the group
//        r7 stream: the packet
H3_REPLACE_INT(8242D550, forge_map_shared_write_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r7.u32;
    Call(ctx, base, bitstream_write_bits, stream, Load32(description), 32u);
    return stream;
})

// Reads from a packet which group of things of the map variant is meant.
//   In:  r5 description: the number of the group goes here
//        r6 stream: the packet
//   Out: r3 = always 1
H3_REPLACE_INT(8242D568, forge_map_shared_read_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t group = Call(ctx, base, bitstream_read_bits, stream, 32u);
    Store32(description, group);
    return 1;
})

// Finds the objects in this console for the things that new values name: the number of a shared thing is the same in all consoles, but the
// handle of the object isn't.
//   In:  r3 kind: the functions of its kind, only given back
//        r4 changes: which values are new
//        r6 state: the values about eight things (see ForgeThing)
//   Out: r3 = the last object, or the kind if there was none (nobody needs it)
// (name unconfirmed)
H3_REPLACE_INT(8242D5A8, forge_map_shared_find_objects, {
    const uint32_t kind = ctx.r3.u32, changes = ctx.r4.u32, state = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t answer = kind;
    for (uint32_t i = 0; i < kThingsInGroup; i++)
    {
        // Only for things of which the object has changed: the object, and the one that it stands on
        const uint32_t thing = state + i * kForgeThingBytes;
        if ((ShiftBit(i * kPartsOfThing + kObjectPart) & changes) == 0)
            continue;
        const uint32_t parent = Call(ctx, base, shared_object_get_object, Load32(thing + kSharedParent));
        const uint32_t sharedObject = Load32(thing + kSharedObject);
        Store32(thing + kParent, parent);
        // The object itself. The original also looks for the parent first
        answer = Call(ctx, base, shared_object_get_object, sharedObject);
        Store32(thing + kObject, answer);
    }
    return answer;
})

// Another console has made the shared values about a group of things of the map variant: joins them with the group in this console.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for them
//        r6 description: the number of the group
//        r7 changes: which values are there
//        r8 size: how many bytes the state has
//        r9 state: the values
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(8242D610, forge_map_shared_make, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32, description = ctx.r6.u32, changes = ctx.r7.u32, size = ctx.r8.u32, state = ctx.r9.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t group = Load32(description);
    Store32(TlsElement(ctx, tls::kNetworkEntities, part, 16) + 8, group);
    // The rules remember for each group (57284 = 0x37F1 * 4) what stands for it on the network
    Store32(((group + 0x37F1) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), part);
    // Take over the first values
    if (changes != 0)
        CallMethod(ctx, base, kind, 104, part, changes, size, state);
    return 1;
})

// The shared values about a group of things of the map variant are gone: nothing stands for the group any more.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for them
//   Out: r3 = 1 if there was such a group
// (name unconfirmed)
H3_REPLACE_INT(8242D6A0, forge_map_shared_delete, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t mayBeDone = CallMethod(ctx, base, kind, 32);
    if (True(mayBeDone))
    {
        // Which group it is
        const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
        Store32(((object + 0x37F1) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), kNone);
        Store32(TlsElement(ctx, tls::kNetworkEntities, part, 16) + 8, kNone);
        return 1;
    }
    return 0;
})

// Fills in the values about eight things of the map variant as they are at the beginning.
//   In:  r7 state: the values, 704 bytes
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(8242D900, forge_map_shared_begin_state, {
    const uint32_t state = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // Begin with everything 0
    Call(ctx, base, memory_fill, state, 0u, kThingsInGroup * kForgeThingBytes);
    for (uint32_t i = 0; i < kThingsInGroup; i++)
    {
        const uint32_t thing = state + i * kForgeThingBytes;
        // No object, and it stands on nothing
        Store32(thing + kSharedObject, kNone);
        Store32(thing + kSharedParent, kNone);
        // In no kind of game; 4 | 8: for maps that are the same on both sides, and for others
        Store16(thing + kModes, 0);
        Store8(thing + kFlags, 12);
        // 9: neither one of the teams (0 to 7) nor nobody's (8)
        Store8(thing + kTeam, 9);
        Store8(thing + kSpare, 0);
        Store8(thing + kRespawnTime, 0);
        Store8(thing + 6, 0);
        // It has no zone
        Store8(thing + kShape, 0);
        for (uint32_t side : {kRadius, kLength, kAbove, kBelow})
            StoreFloat(thing + side, 0.0);
        Store32(thing + kDefinition, kNone);
    }
    return 1;
})

// Writes down which of the things of the map variant have changed.
//   In:  r4 entry: the entry of the shared thing, +12 what stands for the group
//        r5 changesAt: which values have changed
//        r7 state: the values
H3_REPLACE_INT(8242D9B8, forge_map_shared_collect_changes, {
    const uint32_t entry = ctx.r4.u32, changesAt = ctx.r5.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, Load32(entry + 12));
    return Call(ctx, base, map_variant_collect_changes, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, object, changesAt, 0u, state);
})

// Takes over new values for things of the map variant from another console.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for the group
//        r5 changes: which values are new
//        r6 size: how many bytes the state has
//        r7 state: the values
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(8242DA08, forge_map_shared_take_changes, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32, changes = ctx.r5.u32, size = ctx.r6.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
    if (object != kNone)
    {
        // The kind has the last word
        const uint32_t mayBeDone = CallMethod(ctx, base, kind, 32, part, changes, size);
        if (True(mayBeDone))
            return Call(ctx, base, map_variant_apply_changes, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, object, changes, 0u, state);
    }
    return 0;
})

// Reads from a packet the changed values about eight things of the map variant. Each part of the values has a bit in front of it that says
// whether it is there.
//   In:  r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//        r9 hasSharedNumbers: objects are named by their number as shared things, not by their handle
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
// (name unconfirmed)
H3_REPLACE_INT(8242E180, forge_map_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32, hasSharedNumbers = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    bool isGood = true;
    uint32_t changes = 0;
    const auto Bits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    for (uint32_t i = 0; i < kThingsInGroup; i++)
    {
        const uint32_t thing = state + i * kForgeThingBytes;
        // Each of the four parts has a bit in front of it. Is it in the packet?
        const auto HasPart = [&](ForgePart part)
        {
            const bool has = True(Call(ctx, base, bitstream_read_bool, stream));
            if (has)
                changes |= ShiftBit(i * kPartsOfThing + part);
            return has;
        };
        if (HasPart(kPlacePart))
        {
            Call(ctx, base, bitstream_read_point, stream, thing + kPoint, 16u, 0u);
            // The directions only if it is turned
            if (True(Call(ctx, base, bitstream_read_bool, stream)))
                Call(ctx, base, bits_read_axes, stream, 0u, thing + kForward, thing + kUp);
        }
        if (HasPart(kSettingsPart))
        {
            Store16(thing + kModes, Bits(16));
            Store8(thing + kFlags, Bits(8));
            Store8(thing + kRespawnTime, Bits(8));
            Store8(thing + kSpare, Bits(8));
            Store8(thing + kShape, Bits(8));
            Store8(thing + kTeam, Bits(8));
            Store16(thing + kPlacementBits, Bits(16));
            // How large its zone is. A ball needs only one number
            const auto Side = [&](ForgeThing side) { StoreFloat(thing + side, ReadSide(ctx, base, stream)); };
            enum { kBall = 1, kCylinder = 2, kBox = 3 };
            const uint32_t shape = Load8(thing + kShape);
            if (shape == kBall || shape == kCylinder || shape == kBox)
                Side(kRadius);
            if (shape == kBox)
                Side(kLength);
            if (shape == kCylinder || shape == kBox)
            {
                Side(kAbove);
                Side(kBelow);
            }
        }
        if (HasPart(kObjectPart))
        {
            // The object and the one that it stands on. Numbers of shared things must be ones of objects
            if (True(hasSharedNumbers))
            {
                for (uint32_t place : {kSharedObject, kSharedParent})
                    if (!ReadSharedNumber(ctx, base, stream, thing + place))
                        isGood = false;
            }
            else
            {
                for (uint32_t place : {kObject, kParent})
                    ReadObjectHandle(ctx, base, stream, thing + place);
            }
            Store16(thing + kPlacementBits, Bits(16));
        }
        if (HasPart(kLimitsPart))
        {
            // How many objects of a kind the map may have
            Store32(thing + kDefinition, Call(ctx, base, tag_read_from_message, kObjectDefinitionName, stream));
            Store8(thing + kFewest, Bits(8));
            Store8(thing + kMost, Bits(8));
            Store8(thing + kCost, Bits(8));
        }
    }
    // Without a single part the message makes no sense
    Store32(changesAt, changes);
    return isGood && changes != 0 ? 1 : 0;
})

// Gives the number 26. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242E600, number_get_26, {
    return 26;
})

// Gives the name of this kind of event: a character gets into a vehicle.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E608, unit_enter_vehicle_get_name, {
    constexpr uint32_t kTextUnitEnterVehicle = 0x820486F8;
    return kTextUnitEnterVehicle;
})

// Tells how this kind of event is sent: a character gets into a vehicle. It takes 6 bits and has to do with 2 things, which the other
// console must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(8242E618, unit_enter_vehicle_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x4800006);
    return ctx.r3.u32;
})

// Gives the name of this kind of event: a character gets out of a vehicle.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E630, unit_exit_vehicle_get_name, {
    constexpr uint32_t kTextUnitExitVehicle = 0x8204870C;
    return kTextUnitExitVehicle;
})

// Tells how this kind of event is sent: a character gets out of a vehicle. It takes 7 bits and has to do with 2 things, which the other
// console must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(8242E640, unit_exit_vehicle_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x4800007);
    return ctx.r3.u32;
})

// Gives the name of this kind of event: a character jumps onto a vehicle of an enemy.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E658, unit_board_vehicle_get_name, {
    constexpr uint32_t kTextUnitBoardVehicle = 0x82048720;
    return kTextUnitBoardVehicle;
})

// Tells how this kind of event is sent: a character jumps onto a vehicle of an enemy. It takes 32 bits and has to do with 2 things,
// which the other console must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(8242E668, unit_board_vehicle_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x4800020);
    return ctx.r3.u32;
})

// Gives the number 15. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242E678, number_get_15, {
    return 15;
})

// Gives the name of this kind of event: a character begins to throw a grenade.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E680, unit_throw_initiate_get_name, {
    constexpr uint32_t kTextUnitThrowInitiate = 0x82048734;
    return kTextUnitThrowInitiate;
})

// Tells how this kind of event is sent: a character begins to throw a grenade. It takes 1, 3 or 13 bits, depending on what is thrown.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
//        r5 the event, +24 its bytes
// (name unconfirmed)
H3_REPLACE_INT(8242E690, unit_throw_initiate_get_importance, {
    const uint32_t answerAt = ctx.r3.u32, event = ctx.r5.u32;
    // A grenade: 2 bits for its kind; a piece of equipment: 12 bits. One bit says which of the two it is
    enum { kGrenade = 0, kEquipment = 1 };
    const int32_t whatIsThrown = Short(Load32(event + 24));
    StoreImportance(base, answerAt, whatIsThrown == kGrenade ? 3 : whatIsThrown == kEquipment ? 13 : 1);
    return answerAt;
})

// Gives the number 23. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242E6E0, number_get_23, {
    return 23;
})

// Gives the name of this kind of event: a character lets go of the grenade that it throws.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E6E8, unit_throw_release_get_name, {
    constexpr uint32_t kTextUnitThrowRelease = 0x82048748;
    return kTextUnitThrowRelease;
})

// Tells how this kind of event is sent: a character lets go of the grenade that it throws. It takes 68, 70 or 80 bits, depending on what
// is thrown.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
//        r5 the event, +24 its bytes
// (name unconfirmed)
H3_REPLACE_INT(8242E6F8, unit_throw_release_get_importance, {
    const uint32_t answerAt = ctx.r3.u32, event = ctx.r5.u32;
    // As above, and 67 bits for the place where it is and how it flies
    enum { kGrenade = 0, kEquipment = 1 };
    const int32_t whatIsThrown = Short(Load32(event + 24));
    StoreImportance(base, answerAt, whatIsThrown == kGrenade ? 70 : whatIsThrown == kEquipment ? 80 : 68);
    return answerAt;
})

// Gives the name of this kind of event: a character begins to strike.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E750, unit_melee_initiate_get_name, {
    constexpr uint32_t kTextUnitMeleeInitiate = 0x8204875C;
    return kTextUnitMeleeInitiate;
})

// Tells how this kind of event is sent: a character begins to strike. It takes 4 bits and has to do with 2 things, which the other
// console must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(8242E760, unit_melee_initiate_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x4800004);
    return ctx.r3.u32;
})

// Gives the name of this kind of event: a character's blow hits.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E778, unit_melee_damage_get_name, {
    constexpr uint32_t kTextUnitMeleeDamage = 0x82048770;
    return kTextUnitMeleeDamage;
})

// Tells how this kind of event is sent: a character's blow hits. It takes 99 bits and has to do with 2 things, which the other console
// must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(8242E788, unit_melee_damage_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x4800063);
    return ctx.r3.u32;
})

// Gives the number 25. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242E798, number_get_25, {
    return 25;
})

// Gives the name of this kind of event: two blows meet each other.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E7A0, unit_melee_clang_get_name, {
    constexpr uint32_t kTextUnitMeleeClang = 0x82048784;
    return kTextUnitMeleeClang;
})

// Tells how this kind of event is sent: two blows meet each other. It takes 67 bits.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(8242E7B0, unit_melee_clang_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x800043);
    return ctx.r3.u32;
})

// Gives the number 20. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(8242E7C0, number_get_20, {
    return 20;
})

// Gives the name of this kind of event: somebody turns a vehicle over.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242E7C8, vehicle_flip_get_name, {
    constexpr uint32_t kTextVehicleFlip = 0x82043B48;
    return kTextVehicleFlip;
})

// Tells how this kind of event is sent: somebody turns a vehicle over. It has no bits of its own and has to do with 2 things, which the
// other console must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(8242E7D8, vehicle_flip_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x4800000);
    return ctx.r3.u32;
})
