// Events of a match that are told to the other consoles about shots and weapons, and the state of weapons that all consoles share.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "cseries/bit_streams.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82087AF0, tag_get);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820F8248, node_rotation_from_direction);
H3_GAME_FUNCTION(820F83A8, sound_start_at_place);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82277930, game_mode_add_thing);
H3_GAME_FUNCTION(82277A28, engine_forget_goal_object);
H3_GAME_FUNCTION(822AFB18, vector3d_pack_19_bits);
H3_GAME_FUNCTION(822AFC18, vector3d_unpack_19_bits);
H3_GAME_FUNCTION(82343C08, projectile_begin_detonation_effect);
H3_GAME_FUNCTION(82343E00, projectile_show_impact);
H3_GAME_FUNCTION(82344048, projectile_make_impact_effects);
H3_GAME_FUNCTION(8234ACB0, weapon_has_ammo);
H3_GAME_FUNCTION(823ADBD8, bitstream_write_point);
H3_GAME_FUNCTION(823ADDB0, bitstream_read_point);
H3_GAME_FUNCTION(823ADF70, bitstream_write_point_in_fixed_box);
H3_GAME_FUNCTION(823ADFF0, bitstream_read_point_in_fixed_box);
H3_GAME_FUNCTION(823AF138, simulation_entity_get_object);
H3_GAME_FUNCTION(823D2398, shared_object_get_object);
H3_GAME_FUNCTION(8240C818, shared_object_write_description);
H3_GAME_FUNCTION(8240D178, shared_object_read_state);
H3_GAME_FUNCTION(8240D840, shared_object_compare_states);
H3_GAME_FUNCTION(8240EA10, position_get_worth_near_players);
H3_GAME_FUNCTION(8240EB58, tag_write_to_message);
H3_GAME_FUNCTION(8240EBD8, tag_read_from_message);
H3_GAME_FUNCTION(82433B38, item_shared_begin_state);
H3_GAME_FUNCTION(82433BA8, item_shared_collect_changes);
H3_GAME_FUNCTION(82433D68, item_shared_make_object);
H3_GAME_FUNCTION(82433DF8, item_shared_apply_state);
H3_GAME_FUNCTION(82438740, weapon_fire_get_most_bits);
H3_GAME_FUNCTION(8243AE28, item_shared_read_description);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    // Places in the game's memory
    constexpr uint32_t kZeroVectorY = 0x8203AA94;  // the rest of the vector 0, 0, 0
    constexpr uint32_t kZeroVectorZ = 0x8203AA98;
    constexpr uint32_t kUpVectorX = 0x8203AAE4;  // the direction 0, 0, 1
    constexpr uint32_t kUpVectorY = 0x8203AAE8;
    constexpr uint32_t kUpVectorZ = 0x8203AAEC;
    constexpr uint32_t kProjectileDefinitionName = 0x82049388;
}

// Reads the changed values about shots from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r4 thing: the number of the shared thing that the values belong to
//        r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//        r9 hasSharedNumbers: 1 if other things are named by their number in the network, 0 by their handle
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
// (name unconfirmed)
H3_REPLACE_INT(82436750, projectile_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32, hasSharedNumbers = ctx.r9.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isObjectGood = Call(ctx, base, shared_object_read_state, 0u, changesAt, state, stream, hasSharedNumbers);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t hasStill = Call(ctx, base, bitstream_read_bool, stream);
    // Whether it lies still
    if (True(hasStill))
    {
        const uint32_t isStill = Call(ctx, base, bitstream_read_bool, stream);
        Store8(state + 160, isStill);
        Store32(changesAt, Load32(changesAt) | 0x4000);
    }
    if (uint32_t(uint8_t(isObjectGood)) != 0)
    {
        if (!EndedTooEarly(stream))
            return 1;
    }
    return 0;
})

// Tells whether two states of an item or a shot are the same, as far as a packet can tell them apart.
//   In:  r4 one: the first state
//        r5 other: the second one
//   Out: r3 = 1 if they are
H3_REPLACE_INT(82436808, item_shared_compare_states, {
    const uint32_t one = ctx.r4.u32, other = ctx.r5.u32;
    return Call(ctx, base, shared_object_compare_states, one, other);
})

// Writes the bytes of this kind of event into a packet: a shot sticks to something.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
// (name unconfirmed)
H3_REPLACE_INT(82436878, projectile_attached_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(event)));
    // To an object: which part of it, and the place on it
    if (Load8(event) != 0)
    {
        Call(ctx, base, bitstream_write_bits, stream, Load32(event + 4), 8u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(event + 8), 1u);
        Call(ctx, base, bitstream_write_point_in_fixed_box, stream, event + 12, Load32(event + 8), 13u);
        Call(ctx, base, bitstream_write_memory, stream, event + 24, 32u);
        return stream;
    }
    Call(ctx, base, bitstream_write_point, stream, event + 12, 13u, 0u, 0u);
    Call(ctx, base, bitstream_write_memory, stream, event + 24, 32u);
    return stream;
})

// Tells how many bits an event about an effect of a shot takes in a packet.
//   In:  r4 the event, +24 its bytes: +28 flags, +48 whether the player is known
H3_REPLACE_INT(82436BD0, projectile_effect_get_fewest_bits, {
    const uint32_t event = ctx.r4.u32;
    const uint32_t bytes = Load32(event + 24);
    // Bit 4: it says what was hit. That needs 28 bits more, and 8 more if it was a player
    if ((Load32(bytes + 28) & 4) == 0)
        return 72;
    if (Load8(bytes + 48) == 0)
        return 100;
    return 108;
})

// Tells how much an effect of a shot matters to a player: the nearer the more.
//   In:  r4 the event, +24 its bytes: +4 the place
//        r5 player: for whom
// (name unconfirmed)
H3_REPLACE_DOUBLE(82436C00, projectile_effect_get_distance_worth, {
    const uint32_t event = ctx.r4.u32, player = ctx.r5.u32;
    Call(ctx, base, position_get_worth_near_players, Load32(event + 24) + 4, 0u, player);
    return ctx.f1.f64;
})

// Writes the bytes of this kind of event into a packet: a shot shows an effect.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
// (name unconfirmed)
H3_REPLACE_INT(82436C70, projectile_effect_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 28), 5u);
    Call(ctx, base, tag_write_to_message, kProjectileDefinitionName, stream, Load32(event));
    Call(ctx, base, bitstream_write_point, stream, event + 4, 12u, 1u, 0u);
    const uint32_t directionBits = Call(ctx, base, vector3d_pack_19_bits, event + 16);
    Call(ctx, base, bitstream_write_bits, stream, directionBits, 19u);
    // What it hit: the material, the direction and the player
    if ((Load32(event + 28) & 4) == 0)
        return stream;
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 44) + 1, 8u);
    const uint32_t surfaceBits = Call(ctx, base, vector3d_pack_19_bits, event + 32);
    Call(ctx, base, bitstream_write_bits, stream, surfaceBits, 19u);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(event + 48)));
    if (Load8(event + 48) == 0)
        return stream;
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 52), 8u);
    return stream;
})

// Reads the bytes of this kind of event from a packet: a shot shows an effect.
//   In:  r5 event: the bytes of the event, filled in here: which projectile, +4 the place, +16 the direction, +28 bits, +32 how the surface is
//        turned, +44 its material, +48 (byte) whether a player is known, +52 which one
//        r6 stream: the packet
// (name unconfirmed)
H3_REPLACE_INT(82436D50, projectile_effect_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t flags = Call(ctx, base, bitstream_read_bits, stream, 5u);
    Store32(event + 28, flags);
    const uint32_t tag = Call(ctx, base, tag_read_from_message, kProjectileDefinitionName, stream);
    Store32(event, tag);
    Call(ctx, base, bitstream_read_point, stream, event + 4, 12u, 0u);
    const uint32_t directionBits = Call(ctx, base, bitstream_read_bits, stream, 19u);
    Call(ctx, base, vector3d_unpack_19_bits, directionBits, event + 16);
    // What it hit: the material, the direction and the player
    if ((Load32(event + 28) & 4) != 0)
    {
        const uint32_t materialAndOne = Call(ctx, base, bitstream_read_bits, stream, 8u);
        Store32(event + 44, materialAndOne - 1);
        const uint32_t surfaceBits = Call(ctx, base, bitstream_read_bits, stream, 19u);
        Call(ctx, base, vector3d_unpack_19_bits, surfaceBits, event + 32);
        const uint32_t hasPlayer = Call(ctx, base, bitstream_read_bool, stream);
        Store8(event + 48, hasPlayer);
        if (!True(hasPlayer))
            return 1;
        const uint32_t player = Call(ctx, base, bitstream_read_bits, stream, 8u);
        Store32(event + 52, player);
        return 1;
    }
    // Nothing about what was hit: no material, no player, and a surface that lies flat
    Store32(event + 44, kNone);
    Store32(event + 32, Load32(kUpVectorX));
    Store32(event + 36, Load32(kUpVectorY));
    const uint32_t upZ = Load32(kUpVectorZ);
    Store32(event + 52, kNone);
    Store8(event + 48, 0);
    Store32(event + 40, upZ);
    return 1;
})

// Another console says that a shot shows an effect: shows it here too.
//   In:  r7 event: +0 which shot, +4 the place, +16 the direction, +28 which effects, +32 the direction of what it hit, +44 its
//          material, +48 whether the player is known, +52 the player
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(82436E80, projectile_effect_apply, {
    const uint32_t event = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    enum : uint32_t { kExplodes = 1, kInTheAir = 2, kHits = 4, kIsHeard = 8, kOnTheGround = 16 };  // which effects, one bit each
    const uint32_t shot = Load32(event), effects = Load32(event + 28), place = event + 4, direction = event + 16;
    if (effects == 0 || shot == kNone || Call(ctx, base, tag_get, 0x70726F6Au, shot) == 0)  // "proj"
        return 1;
    // Who fired it, if that is known: {0 a player, +1 which one, +2 0}
    const uint32_t shooter = frame.Address(16);
    Store32(shooter, kNone);
    if ((effects & (kExplodes | kInTheAir | kHits)) != 0 && Load8(event + 48) != 0)
    {
        const uint32_t player = Load32(event + 52);
        Store16(shooter + 2, 0);
        Store8(shooter, 0);
        Store8(shooter + 1, player);
    }
    if ((effects & (kExplodes | kInTheAir)) != 0)
    {
        Store32(frame.Address(12), 0);
        Store32(frame.Address(4), shooter);
        const uint32_t isInTheAir = (effects & kInTheAir) != 0 ? 1 : 0, isOnTheGround = (effects & kOnTheGround) != 0 ? 1 : 0;
        Call(ctx, base, projectile_begin_detonation_effect, shot, place, direction, 0u, 0u, 0u, isInTheAir, isOnTheGround);
    }
    // The sound that it makes at this place, at its full loudness
    const uint32_t sound = (Load32(event + 28) & kIsHeard) != 0 ? Load32(TagData(Load32(event)) + 420) : kNone;
    if (sound != kNone)
    {
        // Where it comes from: {the place, +12 how it is turned, +28 no speed of its own, +40 the part of the level}
        const uint32_t room = frame.Address(20), source = frame.Address(32);
        Call(ctx, base, cluster_reference_from_point, room, place);
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(source + i, Load32(place + i));
        Call(ctx, base, node_rotation_from_direction, source, direction);
        Store32(source + 40, Load32(room));
        Store32(source + 28, Load32(kZeroVector));
        Store32(source + 32, Load32(kZeroVectorY));
        Store32(source + 36, Load32(kZeroVectorZ));
        ctx.f1.f64 = Real(kOne);
        Call(ctx, base, sound_start_at_place, sound, source);
    }
    // It hits something: which material, if there is one with this number
    if ((Load32(event + 28) & kHits) != 0)
    {
        const uint32_t material = Load32(event + 44);
        const int32_t number = int16_t(material);
        const bool isGood = number >= 0 && number < int32_t(Load32(Load32(kGameGlobalsTag) + 380));
        if (material == kNone || isGood)
            Call(ctx, base, projectile_show_impact, Load32(event), place, direction, 0u, isGood ? uint32_t(number) : kNone, event + 32, shooter);
    }
    return 1;
})

// Gives the number 85. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(824370B0, number_get_85, {
    return 85;
})

// Tells how much a hit of a shot matters to a player: the nearer the more.
//   In:  r4 the event, +24 its bytes: +24 the place
//        r5 player: for whom
// (name unconfirmed)
H3_REPLACE_DOUBLE(824370B8, projectile_impact_get_distance_worth, {
    const uint32_t event = ctx.r4.u32, player = ctx.r5.u32;
    Call(ctx, base, position_get_worth_near_players, Load32(event + 24) + 24, 0u, player);
    return ctx.f1.f64;
})

// Writes the bytes of this kind of event into a packet: a shot hits the map.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
// (name unconfirmed)
H3_REPLACE_INT(82437128, projectile_impact_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t tagResult = Call(ctx, base, tag_write_to_message, kProjectileDefinitionName, stream, Load32(event));
    const double wholeOne = Real(kOne);
    const double zero = Real(kZero);
    // Two fractions: how strong
    ctx.f1.f64 = Real(event + 4);
    ctx.f2.f64 = zero;
    ctx.f3.f64 = wholeOne;
    const uint32_t firstBits = Call(ctx, base, real_quantize, tagResult, 0u, 0u, 7u, 1u, 0u);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, firstBits, 7u);
    Store32(stream + 48, Load32(stream + 48) + 7);
    ctx.f1.f64 = Real(event + 8);
    ctx.f2.f64 = zero;
    ctx.f3.f64 = wholeOne;
    const uint32_t secondBits = Call(ctx, base, real_quantize, stream, 0u, 0u, 7u, 1u, 0u);
    Call(ctx, base, bitstream_write_bits, stream, secondBits, 7u);
    Store32(stream + 48, Load32(stream + 48) + 7);
    // The direction, the place, and what it hit
    const uint32_t directionBits = Call(ctx, base, vector3d_pack_19_bits, event + 12);
    Call(ctx, base, bitstream_write_bits, stream, directionBits, 19u);
    Call(ctx, base, bitstream_write_point, stream, event + 24, 12u, 1u, 0u);
    const uint32_t surfaceBits = Call(ctx, base, vector3d_pack_19_bits, event + 36);
    Call(ctx, base, bitstream_write_bits, stream, surfaceBits, 19u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 48) + 1, 8u);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(event + 52)));
    return stream;
})

// Reads the bytes of this kind of event from a packet: a shot hits the map.
//   In:  r5 event: the bytes of the event, filled in here
//        r6 stream: the packet
// (name unconfirmed)
H3_REPLACE_INT(82437240, projectile_impact_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t tag = Call(ctx, base, tag_read_from_message, kProjectileDefinitionName, stream);
    Store32(event, tag);
    // Two fractions: how strong
    const double zero = Real(kZero);
    const double wholeOne = Real(kOne);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t firstBits = Call(ctx, base, bitstream_read_bits, stream, 7u);
    ctx.f1.f64 = zero;
    ctx.f2.f64 = wholeOne;
    Call(ctx, base, real_dequantize, firstBits, 0u, 0u, 7u, 1u);
    const double first = ctx.f1.f64;
    StoreFloat(event + 4, first);
    const uint32_t secondBits = Call(ctx, base, bitstream_read_bits, stream, 7u);
    ctx.f1.f64 = zero;
    ctx.f2.f64 = wholeOne;
    Call(ctx, base, real_dequantize, secondBits, 0u, 0u, 7u, 1u);
    const double second = ctx.f1.f64;
    // The direction, the place, and what it hit
    StoreFloat(event + 8, second);
    const uint32_t directionBits = Call(ctx, base, bitstream_read_bits, stream, 19u);
    Call(ctx, base, vector3d_unpack_19_bits, directionBits, event + 12);
    Call(ctx, base, bitstream_read_point, stream, event + 24, 12u, 0u);
    const uint32_t surfaceBits = Call(ctx, base, bitstream_read_bits, stream, 19u);
    Call(ctx, base, vector3d_unpack_19_bits, surfaceBits, event + 36);
    const uint32_t materialAndOne = Call(ctx, base, bitstream_read_bits, stream, 8u);
    Store32(event + 48, materialAndOne - 1);
    const uint32_t flag = Call(ctx, base, bitstream_read_bool, stream);
    Store8(event + 52, flag);
    return 1;
})

// Another console says that a shot hits the map: shows it here too.
//   In:  r7 event: +0 which shot, +4 and +8 how strong, +12 the direction, +24 the place, +36 the direction of what it hit, +48 its
//          material, +52 a flag
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(82437340, projectile_impact_apply, {
    const uint32_t event = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kProjectile = 0x70726F6A;  // "proj"
    const uint32_t definition = Load32(event);
    if (definition == kNone || Call(ctx, base, tag_get, kProjectile, definition) == 0)
        return 1;
    // Do all values make sense? Two fractions between 0 and 1 say how strong the effect is, and the material must be one that the game knows,
    // or none
    const double first = Real(event + 4), second = Real(event + 8), zero = Real(kZero), one = Real(kOne);
    if (first < zero || first > one || second < zero || second > one)
        return 1;
    const uint32_t material = Load32(event + 48);
    const bool isKnown = int16_t(material) >= 0 && int16_t(material) < int32_t(Load32(Load32(kGameGlobalsTag) + 380));
    if (material != kNone && !isKnown)
        return 1;
    // It hit no object, only the map
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(4), kNone);
    Store8(frame.Address(23), 0);
    Store8(frame.Address(31), Load8(event + 52));
    ctx.f1.f64 = first;
    ctx.f2.f64 = second;
    Call(ctx, base, projectile_make_impact_effects, definition, 0u, 0u, event + 12, event + 24, event + 36, isKnown ? Signed16(material) : kNone, 0u);
    return 1;
})

// Gives the number 68. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(82437450, number_get_68, {
    return 68;
})

// Gives the number 94. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(82437458, number_get_94, {
    return 94;
})

// Writes the bytes of this kind of event into a packet: a shot hits an object.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
// (name unconfirmed)
H3_REPLACE_INT(824374C0, projectile_object_impact_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t tagResult = Call(ctx, base, tag_write_to_message, kProjectileDefinitionName, stream, Load32(event));
    const double wholeOne = Real(kOne);
    const double zero = Real(kZero);
    // Two fractions: how strong
    ctx.f1.f64 = Real(event + 4);
    ctx.f2.f64 = zero;
    ctx.f3.f64 = wholeOne;
    const uint32_t firstBits = Call(ctx, base, real_quantize, tagResult, 0u, 0u, 7u, 1u, 0u);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, firstBits, 7u);
    Store32(stream + 48, Load32(stream + 48) + 7);
    ctx.f1.f64 = Real(event + 8);
    ctx.f2.f64 = zero;
    ctx.f3.f64 = wholeOne;
    const uint32_t secondBits = Call(ctx, base, real_quantize, stream, 0u, 0u, 7u, 1u, 0u);
    Call(ctx, base, bitstream_write_bits, stream, secondBits, 7u);
    Store32(stream + 48, Load32(stream + 48) + 7);
    // The direction, the place on the object, and what it hit
    const uint32_t directionBits = Call(ctx, base, vector3d_pack_19_bits, event + 12);
    Call(ctx, base, bitstream_write_bits, stream, directionBits, 19u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 64), 1u);
    Call(ctx, base, bitstream_write_point_in_fixed_box, stream, event + 24, Load32(event + 64), 12u);
    const uint32_t surfaceBits = Call(ctx, base, vector3d_pack_19_bits, event + 36);
    Call(ctx, base, bitstream_write_bits, stream, surfaceBits, 19u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 48) + 1, 8u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 60), 8u);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(event + 56)));
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(event + 52)));
    return stream;
})

// Reads the bytes of this kind of event from a packet: a shot hits an object.
//   In:  r5 event: the bytes of the event, filled in here: which projectile, +4 and +8 how strong, +12 the direction, +24 the place on the object,
//        +36 how the surface is turned, +48 its material, +52 (byte) whether it was only slowed down, +56 (byte) whether it sticks there, +60 the
//        part of the object, +64 which box
//        r6 stream: the packet
// (name unconfirmed)
H3_REPLACE_INT(824375F0, projectile_object_impact_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t tag = Call(ctx, base, tag_read_from_message, kProjectileDefinitionName, stream);
    Store32(event, tag);
    // Two fractions: how strong
    const double zero = Real(kZero);
    const double wholeOne = Real(kOne);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t firstBits = Call(ctx, base, bitstream_read_bits, stream, 7u);
    ctx.f1.f64 = zero;
    ctx.f2.f64 = wholeOne;
    Call(ctx, base, real_dequantize, firstBits, 0u, 0u, 7u, 1u);
    const double strength = ctx.f1.f64;
    StoreFloat(event + 4, strength);
    const uint32_t secondBits = Call(ctx, base, bitstream_read_bits, stream, 7u);
    ctx.f1.f64 = zero;
    ctx.f2.f64 = wholeOne;
    Call(ctx, base, real_dequantize, secondBits, 0u, 0u, 7u, 1u);
    const double otherStrength = ctx.f1.f64;
    // The direction, the place on the object, and what it hit
    StoreFloat(event + 8, otherStrength);
    const uint32_t directionBits = Call(ctx, base, bitstream_read_bits, stream, 19u);
    Call(ctx, base, vector3d_unpack_19_bits, directionBits, event + 12);
    const uint32_t boxNumber = Call(ctx, base, bitstream_read_bits, stream, 1u);
    Store32(event + 64, boxNumber);
    Call(ctx, base, bitstream_read_point_in_fixed_box, stream, event + 24, boxNumber, 12u);
    const uint32_t surfaceBits = Call(ctx, base, bitstream_read_bits, stream, 19u);
    Call(ctx, base, vector3d_unpack_19_bits, surfaceBits, event + 36);
    const uint32_t materialAndOne = Call(ctx, base, bitstream_read_bits, stream, 8u);
    Store32(event + 48, materialAndOne - 1);
    const uint32_t node = Call(ctx, base, bitstream_read_bits, stream, 8u);
    Store32(event + 60, node);
    // Does it stick there, or was it only slowed down?
    const uint32_t isSticking = Call(ctx, base, bitstream_read_bool, stream);
    Store8(event + 56, isSticking);
    const uint32_t isSlowedDown = Call(ctx, base, bitstream_read_bool, stream);
    Store8(event + 52, isSlowedDown);
    return 1;
})

// Another console says that a shot hits an object: shows it here too, at the same place of the object.
//   In:  r5 things: +0 the object
//        r7 event: +0 which shot, +4 and +8 how strong, +12 the direction, +24 the place, +36 the direction of what it hit, +48 its
//          material, +60 the part of the object
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(82437720, projectile_object_impact_apply, {
    constexpr uint32_t kProjectileTag = 0x70726F6A, kPartBytes = 52;  // 'proj'; the matrix of each part of an object
    const uint32_t event = ctx.r7.u32, things = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Is the object here, too, and is this kind of projectile loaded on this map?
    const uint32_t thing = Load32(things);
    if (thing == kNone)
        return 1;
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, thing), definitionTag = Load32(event);
    if (object == kNone || definitionTag == kNone || Call(ctx, base, tag_get, kProjectileTag, definitionTag) == 0)
        return 1;
    // The two numbers for the strength go from 0 to 1
    const double strength = Real(event + 4), otherStrength = Real(event + 8), zero = Real(kZero), one = Real(kOne);
    if (strength < zero || strength > one || otherStrength < zero || otherStrength > one)
        return 1;
    // Does this map know the material? -1 (none) is allowed
    const uint32_t material = Load32(event + 48), materialCount = Load32(Load32(kGameGlobalsTag) + 380);
    const bool isKnown = int16_t(material) >= 0 && int16_t(material) < int32_t(materialCount);
    if (material != kNone && !isKnown)
        return 1;
    // Does the object have this part? The place is told from there, because the object may have moved: where is it now?
    const uint32_t part = Load32(event + 60), data = Data(ctx, object), place = frame.Address(32);
    if (int32_t(part) < 0 || int32_t(part) >= int32_t(SignedShort(data + 314) / kPartBytes))
        return 1;
    Call(ctx, base, matrix4x3_transform_point, SignedShort(data + 316) + part * kPartBytes + data, event + 24, place);
    // The last arguments are on the stack: the object, its part, whether the projectile sticks there, whether it is only slowed down
    const uint32_t isSlowedDown = Load8(event + 52), isSticking = Load8(event + 56);
    Store32(frame.Address(12), part);
    Store32(frame.Address(4), object);
    Store8(frame.Address(31), isSlowedDown);
    Store8(frame.Address(23), isSticking);
    ctx.f1.f64 = strength;
    ctx.f2.f64 = otherStrength;
    Call(ctx, base, projectile_make_impact_effects, definitionTag, 0u, 0u, event + 12, place, event + 36,
        isKnown ? Signed16(material) : kNone, 1u);
    return 1;
})

// Writes the bytes of this kind of event into a packet: enough needles stick in somebody that they explode together.
//   In:  r5 event: the bytes of the event
//        r6 stream: the packet
H3_REPLACE_INT(824378A0, supercombine_request_write, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    return Call(ctx, base, tag_write_to_message, kProjectileDefinitionName, stream, Load32(event));
})

// Reads the bytes of this kind of event from a packet: enough needles stick in somebody that they explode together.
//   In:  r5 event: the bytes of the event, filled in here
//        r6 stream: the packet
H3_REPLACE_INT(824378B8, supercombine_request_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t tag = Call(ctx, base, tag_read_from_message, kProjectileDefinitionName, stream);
    Store32(event, tag);
    return 1;
})

// Gives the name of this kind of event: a weapon fires.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82437A60, weapon_fire_get_name, {
    constexpr uint32_t kTextWeaponFire = 0x8203D910;
    return kTextWeaponFire;
})

// Tells how this kind of event is sent: a weapon fires. How many bits it takes depends on the shot.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
//        r4 kind: the functions of this kind of event
//        r5 the event
// (name unconfirmed)
H3_REPLACE_INT(82437A70, weapon_fire_get_importance, {
    const uint32_t answerAt = ctx.r3.u32, event = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t before = Load32(answerAt);
    Store32(answerAt, (before & 0x7FFFFF) | 0x2800000);
    const uint32_t bits = Call(ctx, base, weapon_fire_get_most_bits, 0u, event);
    // The number of bits takes the place of what stood in the lowest 23 bits
    Store32(answerAt, (((before & 0x7FFFFF) | 0x2800000) & 0xFF800000) | (bits & 0x7FFFFF));
    return answerAt;
})

// Gives the name of this kind of event: a weapon is loaded again.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82437AC8, weapon_reload_get_name, {
    constexpr uint32_t kTextWeaponReload = 0x8203D8F0;
    return kTextWeaponReload;
})

// Tells how this kind of event is sent: a weapon is loaded again. It takes 3 bits and has to do with 1 thing, which the other console
// must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(82437AD8, weapon_reload_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x2800003);
    return ctx.r3.u32;
})

// Gives the name of this kind of event: a character picks up a weapon.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82437AE8, weapon_pickup_get_name, {
    constexpr uint32_t kTextWeaponPickup = 0x820495B4;
    return kTextWeaponPickup;
})

// Tells how this kind of event is sent: a character picks up a weapon. It takes 14 bits and has to do with 2 things, which the other
// console must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(82437AF8, weapon_pickup_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x480000E);
    return ctx.r3.u32;
})

// Gives the name of this kind of event: a character puts a weapon away.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82437B08, weapon_put_away_get_name, {
    constexpr uint32_t kTextWeaponPutAway = 0x820495C4;
    return kTextWeaponPutAway;
})

// Gives the number 19. Several lists of functions use it, for sizes and the like.
H3_REPLACE_INT(82437B18, number_get_19, {
    return 19;
})

// Gives the name of this kind of event: a character drops a weapon.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82437B20, weapon_drop_get_name, {
    constexpr uint32_t kTextWeaponDrop = 0x820495D4;
    return kTextWeaponDrop;
})

// Tells how this kind of event is sent: a character drops a weapon. It takes 16 bits and has to do with 1 thing, which the other console
// must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(82437B30, weapon_drop_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x2800010);
    return ctx.r3.u32;
})

// Gives the name of this kind of event: a weapon shows an effect.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82437B40, weapon_effect_get_name, {
    constexpr uint32_t kTextWeaponEffect = 0x820495E0;
    return kTextWeaponEffect;
})

// Tells how this kind of event is sent: a weapon shows an effect. It takes 37 bits and has to do with 1 thing, which the other console
// must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(82437B50, weapon_effect_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x2800025);
    return ctx.r3.u32;
})

// Gives the name of this kind of event: an empty weapon clicks.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82437B60, weapon_empty_click_get_name, {
    constexpr uint32_t kTextWeaponEmptyClick = 0x820495F0;
    return kTextWeaponEmptyClick;
})

// Tells how this kind of event is sent: an empty weapon clicks. It takes 15 bits and has to do with 1 thing, which the other console
// must know.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent, from bit 25 on how
//          many things it has
H3_REPLACE_INT(82437B70, weapon_empty_click_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x280000F);
    return ctx.r3.u32;
})

// Gives the name of the values that all consoles share about weapons.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82437B80, weapon_shared_get_name, {
    constexpr uint32_t kTextWeapon = 0x8203EBAC;
    return kTextWeapon;
})

// Gives the size of the values that all consoles share about weapons, in bytes.
H3_REPLACE_INT(82437B90, weapon_shared_get_size, {
    return 184;
})

// Gives a number with one bit for each of the values of a weapon that matter to the other consoles.
H3_REPLACE_INT(82437B98, weapon_shared_get_usual_changes, {
    return 0x1FDB3F;
})

// Fills in what another console must know to make the same weapon: which kind, where it comes from, and which goal it belongs to.
//   In:  r4 object: the weapon
//        r6 description: filled in here, 20 bytes: +0 its number in the level, +4 its place there, +6 a flag, +8 its tag, +12 its
//        variant, +16 the goal
// (name unconfirmed)
H3_REPLACE_INT(82437BA8, weapon_shared_describe, {
    const uint32_t object = ctx.r4.u32, description = ctx.r6.u32;
    const uint32_t data = Data(ctx, object);
    // (The original empties it twice)
    Store32(description, 0);
    Store32(description + 4, 0);
    Store32(description + 8, 0);
    Store32(description + 12, 0);
    Store32(description + 16, 0);
    Store32(description, 0);
    Store32(description + 4, 0);
    Store32(description + 8, 0);
    Store32(description + 12, 0);
    const uint32_t data2 = Data(ctx, object);
    // Which kind, its number and place on the map, a flag and its variant
    Store32(description + 8, Load32(data2));
    Store32(description, SignedShort(data2 + 22));
    Store16(description + 4, Load16(data2 + 24));
    Store8(description + 6, (uint32_t(Load8(data2 + 214)) >> 2) & 1);
    Store32(description + 12, Signed8(Load8(data2 + 215)));
    Store16(description + 16, Load16(data + 392));
    return ctx.r3.u32;
})

// Fills in the state of a weapon as it is at the beginning, before anything has changed.
//   In:  r3 kind: the functions of its kind
//        r5 description: what kind of weapon it is
//        r7 the state, 184 bytes
//   Out: r3 = 1 if there is such a kind
H3_REPLACE_INT(82437C40, weapon_shared_begin_state, {
    const uint32_t kind = ctx.r3.u32, description = ctx.r5.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    // Begin with everything 0
    Call(ctx, base, memory_fill, state, 0u, 184u);
    const uint32_t isGood = Call(ctx, base, item_shared_begin_state, kind, 0u, description, 0u, state);
    if (True(isGood))
    {
        // What only weapons have
        Store8(state + 168, 0);
        Store16(state + 172, kNone);
        return 1;
    }
    return 0;
})

// Compares a weapon with the state that the other consoles know, writes the new values into it, and tells what has changed.
//   In:  r3 kind: the functions of its kind
//        r4 object: the weapon
//        r5 wanted: which values are to be compared, one bit for each
//        r7 state: the state that the others know, changed here
//   Out: r3 = the values that have changed, one bit for each
// (name unconfirmed)
H3_REPLACE_INT(82437CB8, weapon_shared_collect_changes, {
    const uint32_t kind = ctx.r3.u32, object = ctx.r4.u32, wanted = ctx.r5.u32, state = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kItemValues = 0x3FFFF, kFlags = 0x40000, kGoal = 0x80000, kAmmo = 0x100000;
    const uint32_t data = Data(ctx, object);
    uint32_t changes = Call(ctx, base, item_shared_collect_changes, kind, object, wanted & kItemValues, 0u, state);
    // Not a real weapon, but a flag, a ball or a bomb
    if (Load16(TagData(Load32(Data(ctx, object))) + 1028) != 0)
    {
        // The bits 9 to 12 of the weapon
        const uint32_t flags = Load16(data + 372) >> 9 & 0xF;
        if ((wanted & kFlags) != 0 && Load8(state + 168) != flags)
        {
            Store8(state + 168, flags);
            changes |= kFlags;
        }
        // The goal to which it belongs
        if ((wanted & kGoal) != 0 && Load16(state + 172) != Load16(data + 390))
        {
            Store16(state + 172, Load16(data + 390));
            changes |= kGoal;
        }
    }
    if ((wanted & kAmmo) == 0)
        return changes;
    // The energy; a weapon without ammunition always counts as new
    const uint32_t definition = TagData(Load32(data)), hasAmmo = Call(ctx, base, weapon_has_ammo, object);
    const bool isNew = Real(state + 180) != Real(data + 400) || !True(hasAmmo);
    if (isNew)
    {
        StoreFloat(state + 180, Real(data + 400));
        changes |= kAmmo;
    }
    // The rounds in it, and those in the pocket
    const bool hasRounds = int32_t(Load32(definition + 1092)) > 0;
    if (hasRounds && (isNew || Load16(state + 174) != Load16(data + 574) || Load16(state + 176) != Load16(data + 570)))
    {
        StoreFloat(state + 180, Real(data + 400));
        Store16(state + 174, Load16(data + 574));
        Store16(state + 176, Load16(data + 570));
        changes |= kAmmo;
    }
    return changes;
})

// Finds the object in this console for the thing to which a shared weapon is attached.
//   In:  r4 changes: which values are new
//        r6 the state: +104 what stands for the thing; +108 is filled in here
// (name unconfirmed)
H3_REPLACE_INT(82437EB8, weapon_shared_find_parent, {
    const uint32_t changes = ctx.r4.u32, state = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Is there anything new about it?
    // The lowest 18 bits belong to all items, 14 of them to all objects, and one of these is the thing to which it is attached
    if ((changes & 0x3FFFF) == 0 || (changes & 0x3FFF) == 0 || (changes & 0x800) == 0)
        return ctx.r3.u32;
    const uint32_t object = Call(ctx, base, shared_object_get_object, Load32(state + 104));
    Store32(state + 108, object);
    return object;
})

// Makes a weapon that another console has.
//   In:  r3 kind: the functions of its kind
//        r5 description: what kind of weapon it is
//        r6 changes: which values the state has
//        r8 state: its state
//   Out: r3 = the new object, or -1
H3_REPLACE_INT(82437F08, weapon_shared_make_object, {
    const uint32_t kind = ctx.r3.u32, description = ctx.r5.u32, changes = ctx.r6.u32, state = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t definitionTag = Load32(description + 8);
    if (definitionTag == kNone)
        return kNone;
    const uint32_t isThere = Call(ctx, base, tag_get, 0x77656170u, definitionTag);
    // Is this kind of weapon loaded on this map?
    if (isThere == 0)
        return kNone;
    // A weapon is made like any item. Then note the goal to which it belongs
    const uint32_t object = Call(ctx, base, item_shared_make_object, kind, 0u, description, changes, 0u, state);
    if (object == kNone)
        return object;
    Store16(Data(ctx, object) + 392, Load16(description + 16));
    return object;
})

// Takes over a new state of a weapon from another console.
//   In:  r3 kind: the functions of its kind
//        r4 object: the weapon
//        r5 changes: which values are new: the lowest 18 bits for all items, 0x40000 the flags of a flag or a ball, 0x80000 its goal, 0x100000
//        the ammunition
//        r7 state: the new state
// (name unconfirmed)
H3_REPLACE_INT(82437FA8, weapon_shared_apply_state, {
    const uint32_t kind = ctx.r3.u32, object = ctx.r4.u32, changes = ctx.r5.u32, state = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kItemValues = 0x3FFFF, kFlags = 0x40000, kGoal = 0x80000, kAmmo = 0x100000;
    const uint32_t data = Data(ctx, object);
    uint32_t last = kind;
    // What all items have
    if ((changes & kItemValues) != 0)
        last = Call(ctx, base, item_shared_apply_state, kind, object, changes & kItemValues, 0u, state);
    // Not a real weapon, but a flag, a ball or a bomb
    if ((changes & (kFlags | kGoal)) != 0 && Load16(TagData(Load32(Data(ctx, object))) + 1028) != 0)
    {
        // Four bits of the state become the bits 9 to 12 of the weapon
        if ((changes & kFlags) != 0)
            Store16(data + 372, (Load16(data + 372) & ~0x1E00u) | (Load8(state + 168) & 0xF) << 9);
        if ((changes & kGoal) != 0 && Load16(data + 390) != Load16(state + 172))
        {
            // It belonged to another goal: take it out of the list there
            if ((Load16(data + 372) & 0x40) != 0)
                last = Call(ctx, base, engine_forget_goal_object, object);
            if (const uint32_t goal = Load16(state + 172); goal != 0xFFFF)
                last = Call(ctx, base, game_mode_add_thing, object, goal);
        }
    }
    if ((changes & kAmmo) == 0)
        return last;
    // Its energy. Then the rounds in the magazine and in the pocket, but never more than this weapon can have
    const uint32_t definition = TagData(Load32(data));
    StoreFloat(data + 400, Real(state + 180));
    if (int32_t(Load32(definition + 1092)) <= 0)
        return last;
    const uint32_t magazine = Load32(definition + 1096);
    if (Short(state + 174) <= Short(magazine + 10) && Short(state + 176) <= Short(magazine + 12))
    {
        Store16(data + 574, Load16(state + 174));
        Store16(data + 570, Load16(state + 176));
    }
    return last;
})

// Writes into a packet what another console must know to make the same weapon.
//   In:  r5 description: what kind of weapon it is
//        r7 stream: the packet
H3_REPLACE_INT(82438220, weapon_shared_write_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, shared_object_write_description, description, stream);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(description + 16), 12u);
    return stream;
})

// Reads from a packet what kind of weapon another console has.
//   In:  r3 kind: the functions of its kind
//        r5 description: filled in here
//        r6 stream: the packet
//   Out: r3 = 1 if it makes sense
// (name unconfirmed)
H3_REPLACE_INT(82438278, weapon_shared_read_description, {
    const uint32_t kind = ctx.r3.u32, description = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isObjectGood = Call(ctx, base, item_shared_read_description, kind, 0u, description, stream);
    // And which goal of the map it belongs to
    const uint32_t goal = Call(ctx, base, bitstream_read_bits, stream, 12u);
    Store16(description + 16, goal);
    return EndedTooEarly(stream) || !True(isObjectGood) ? 0 : 1;
})
