// Questions about how things belong together: what a unit holds, what is in a zone, who is in a vehicle, who can hear
// what. A few copy a small record.
//
// Structures used:
//   - object header (16 bytes, TLS 16): +12 address of the object's data
//   - object data: +16 parent, +32 middle point, +96 forward, +154 type, +316 where the matrices of its bones begin,
//     +358 where its own part begins, +602 which weapon is in the hand, +608 the four weapons
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209A2C8, object_find_seat_value);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820AC230, marker_volume_contains_point);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820E6660, object_turn_to_direction);
H3_GAME_FUNCTION(8228EFF0, object_has_animation);
H3_GAME_FUNCTION(82350F90, weapon_has_infinite_ammo);
H3_GAME_FUNCTION(823512D0, weapon_battery_is_empty);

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
    using h3::native::GuestFrame;

    // Object types 0, 1 and 12 are the units. One bit for each type: 1 + 2 + 4096
    constexpr uint32_t kUnitKinds = 4099;
}

// Turns off bits in three masks, each with one bit for every bone of a model.
//   In:  r3 the three masks (8 words of 32 bits each); r4 the mask with the bits that may stay
//   Out: r3 = the third mask
// (name unconfirmed)
H3_REPLACE_INT(82307AE8, node_masks_and, {
    const uint32_t masks = ctx.r3.u32, mayStay = ctx.r4.u32;
    constexpr uint32_t kMaskBytes = 32;
    for (uint32_t i = 0; i < 3 * kMaskBytes; i += 4)
        Store32(masks + i, Load32(masks + i) & Load32(mayStay + i % kMaskBytes));
    return masks + 2 * kMaskBytes;
})

// Whether an object is inside a zone.
//   In:  r3 zone; r4 object, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820E0E18, zone_contains_object, {
    const uint32_t zone = ctx.r3.u32, object = ctx.r4.u32;
    return object != kNone && (Call(ctx, base, marker_volume_contains_point, zone, Data(ctx, object) + 32) & 0xFF) != 0 ? 1u : 0u;
})

// A character on the ground has turned in place: from now on its body faces the way that its legs do.
//   In:  r3 biped {+358 where its state is {+28 its legs have turned}, +400 the direction}; r5 has to be 1
//   Out: r3 = 1 when that was done, else 0
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(82382128, motor_task_biped_ground_default_key, {
    const uint32_t biped = ctx.r3.u32, key = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, biped);
    if (key != 1 || Load8(data + SignedShort(data + 358) + 28) == 0)
        return 0;
    Call(ctx, base, object_turn_to_direction, biped, data + 400);
    return 1;
})

// Copies one entry of a list in a definition.
//   In:  r3 record {+268 the definition's tag}; r4 which entry; r5 where to put it (40 bytes)
//   Out: r3 = 1, or 0 when there is no such entry
// (name unconfirmed)
H3_REPLACE_INT(824A1420, definition_entry_copy, {
    const uint32_t record = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kEntryBytes = 40;
    const uint32_t tag = Load32(record + 268), definition = tag != kNone ? TagData(tag) : 0;
    if (definition == 0 || int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(definition + 16)))
        return 0;
    Copy(out, Load32(definition + 20) + index * kEntryBytes, kEntryBytes);
    return 1;
})

// Moves an effect along with the bone it is attached to.
//   In:  r3 effect {+2 kind, +12 its position, +24 object, +28 bone, +32 position relative to the bone}
//   Out: r3 = 1, or 0 when the object is gone
// (name unconfirmed)
H3_REPLACE_INT(8223D658, screen_effect_follow, {
    const uint32_t effect = ctx.r3.u32;
    constexpr uint32_t kIsAttached = 1, kBoneBytes = 52;
    GuestFrame frame(ctx, base, 16);
    const uint32_t object = Load32(effect + 24);
    if (Load8(effect + 2) != kIsAttached)
        return 1;
    if (Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) == 0)
        return 0;
    // The bone's matrix puts the point into the world {+316 where the bones are}
    const uint32_t data = Data(ctx, object), bone = data + SignedShort(data + 316) + SignedShort(effect + 28) * kBoneBytes;
    Call(ctx, base, matrix4x3_transform_point, bone, effect + 32, effect + 12);
    return 1;
})

// Gives the weapon a unit uses: the vehicle's gun if it is the gunner, or the one in its hand.
//   In:  r3 unit
//   Out: r3 = the weapon, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82347268, unit_get_weapon_in_use, {
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), vehicle = Load32(data + 16);
    if (vehicle != kNone)
    {
        const uint32_t other = Data(ctx, vehicle);
        // Is it in a vehicle, and is it that one's gunner (+668)? (4099 has the bits of all unit types)
        if ((ShiftBit(uint32_t(Byte(other + 154))) & kUnitKinds) != 0 && Load32(other + 668) == unit)
            if (uint32_t weapon = Call(ctx, base, object_find_seat_value, vehicle, 0u); weapon != kNone)
                return weapon;
    }
    // Which of the four weapons is in its hand? (-1 for none; they are at +608, which is 152 words)
    const int32_t slot = Byte(data + 602);
    return slot == -1 ? kNone : Load32(data + uint32_t(slot + 152) * 4);
})

// Whether a weapon has anything left to shoot with.
//   In:  r3 weapon {+570 and +574 how much is in its first magazine, and besides that}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8234ACB0, weapon_has_ammo, {
    const uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), definition = RawTagAddress(Load32(data));
    // Its battery is empty
    if ((Call(ctx, base, weapon_battery_is_empty, weapon) & 0xFF) != 0)
        return 0;
    // It has if it needs no magazine, or if there is something in it...
    if (int32_t(Load32(definition + 1092)) <= 0 || Short(Load32(definition + 1096) + 10) <= 0 || Load16(data + 574) != 0
        || Load16(data + 570) != 0)
        // (yes)
        return 1;
    // ... and with infinite ammunition always
    return (Call(ctx, base, weapon_has_infinite_ammo, weapon) & 0xFF) != 0 ? 1u : 0u;
})

// Whether an actor's body has an animation for a way of moving.
//   In:  r3 actor; r4 the way of moving (a string id)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82517238, actor_can_play_mode, {
    const uint32_t actor = ctx.r3.u32, mode = ctx.r4.u32;
    const uint32_t unit = Load32(Actor(ctx, actor) + 20);
    if (unit == kNone)
        return 0;
    const uint32_t data = Data(ctx, unit);
    // Ask its animations
    const uint32_t hasAnimation = Call(ctx, base, object_has_animation, data + uint32_t(Short(data + 336)), mode, names::kCurrent, names::kCurrent,
        names::kIdle);
    if ((hasAnimation & 0xFF) == 0 || mode != names::kBerserk)
        return hasAnimation;
    // To go berserk, flag 4 of the actor's settings can forbid it
    const uint32_t record = Call(ctx, base, actor_get_charge_properties, actor);
    return record != 0 && (Load32(record) & 4) != 0 ? 0u : hasAnimation;
})

// Finds the entry of a looping sound that comes from a certain source.
//   In:  r3 source, or NONE
//   Out: r3 = the entry's handle, or NONE
// (name unconfirmed)
H3_REPLACE_INT(821F7968, looping_sound_find, {
    uint32_t globals = Load32(kSoundSystem), array = Load32(kSoundImpulses), handle = kNone;
    // The sound is off
    if (Load8(globals + 152) == 0 || Load8(globals + 153) == 0 || Load8(globals + 154) == 0 || ctx.r3.u32 == kNone)
        return kNone;
    // Go through all entries (28 bytes each) until one has the source
    while ((handle = cseries::DataNextHandle(array, handle)) != kNone)
        if (Load32(Load32(array + 68) + (handle & 0xFFFF) * 28 + 4) == ctx.r3.u32)
            break;
    return handle;
})

// Whether a part of an object has been shot off.
//   In:  r3 object; r4 which part; r5 which version of it
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8233C698, object_region_is_destroyed, {
    const uint32_t object = ctx.r3.u32, region = ctx.r4.u32, permutation = ctx.r5.u32;
    // What can break is in the object's definition
    const uint32_t damage = Call(ctx, base, object_get_damage_info, object);
    for (int32_t i = 0; damage != 0 && i < int32_t(Load32(damage + 244)); i++)
    {
        const uint32_t entry = Load32(damage + 248) + uint32_t(i) * 20 + 16;
        // Each thing that can break has one bit in the object
        if (uint32_t(Short(entry + 2)) == permutation && uint32_t(Short(entry)) == region)
            return (Load16(Data(ctx, object) + 238) & ShiftBit(uint32_t(i))) != 0 ? 1u : 0u;
    }
    return 0;
})

// Whether an actor is in combat, or has a player in its vehicle.
//   In:  r3 actor {+770 how much it is in combat, +904 vehicle}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8253DC98, vehicle_is_manned, {
    const uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (Short(actor + 770) >= 3)
        return 1;
    GuestFrame buffer(ctx, base, 48);
    // Set up a cursor over everybody in the vehicle, on the stack
    const uint32_t iterator = buffer.Address(0);
    Call(ctx, base, vehicle_passenger_iterator_new, iterator, Load32(actor + 904));
    while ((Call(ctx, base, object_passenger_iterator_next, iterator) & 0xFF) != 0)
    {
        // +380 is the player whose body it is
        if (Load32(Data(ctx, Load32(iterator + 16)) + 380) != kNone)
            return 1;
    }
    return 0;
})

// Gives how long the change from one way of moving to another takes.
//   In:  r3 and r4 two flags; r5 from which way; r6 to which way; f1 the least it may take
//   Out: f1 = seconds
// (name unconfirmed)
H3_REPLACE_FLOAT(82362740, animation_blend_seconds_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    auto between = [](uint32_t mode) { return mode >= names::kMoveFront && mode <= names::kMoveRight; };
    uint32_t from = ctx.r5.u32, to = ctx.r6.u32, seconds = 0x8202AEE0;
    // A special time for three of them, unless one of the flags is on
    if ((to == 32 || to == 33 || to == 712) && (ctx.r4.u32 & 0xFF) == 0 && (ctx.r3.u32 & 0xFF) == 0)
        seconds = 0x82058684;
    // The normal time between those that belong together (12 and 21 to 24)
    if ((from == 12 && between(to)) || (between(from) && (between(to) || to == 12)))
        seconds = 0x8202AEE0;
    return Real(seconds) > ctx.f1.f64 ? LoadFloat(seconds) : float(ctx.f1.f64);
})

// Whether there is weather (rain, snow) in a cluster, a small area of the level.
//   In:  r3 address of the cluster: {BSP, cluster}, one byte each
//   Out: r3 = 1 or 0
// (name unconfirmed: weather is a guess)
H3_REPLACE_INT(820FBA48, cluster_has_weather, {
    const int32_t bsp = Byte(ctx.r3.u32);
    // Is the BSP loaded? One bit for each
    if (bsp < 0 || bsp > 15 || (Load32(kActiveParts) >> bsp & 1) == 0)
        return 0;
    // The BSP's definition has 220 bytes for each cluster; +32 is the number of what is there
    const uint32_t structure = RawTagAddress(Load32(Load32(Load32(kScenario) + 24) + uint32_t(bsp) * 108 + 12));
    const int32_t index = Short(Load32(structure + 184) + Load8(ctx.r3.u32 + 1) * 220 + 32);
    if (index == -1 || index >= int32_t(Load32(structure + 276)))
        return 0;
    const uint32_t tag = Load32(Load32(structure + 280) + uint32_t(index * 116) + 44);
    return tag != kNone ? Load32(RawTagAddress(tag)) & 1 : 0u;
})

// How loud a noise is at some distance.
//   In:  r4 point; r5 noise {+4 where, +16 how loud, +24 how far it can be heard, +37 it is quiet or not (see below)}
//   Out: f1 = 1 where somebody hears it well, else 0
// (name unconfirmed)
H3_REPLACE_FLOAT(82554710, noise_strength_at, {
    const uint32_t point = ctx.r4.u32, noise = ctx.r5.u32;
    constexpr uint32_t kNear = 0x82024264, kNearWithFlag = 0x82022BBC;  // 5.0 and 15.0
    ppc::FlushModeOff flushModeOff(ctx);
    // How far is it? By Pythagoras
    const double x = Single(Real(noise + 4) - Real(point)), y = Single(Real(noise + 8) - Real(point + 4)),
                 z = Single(Real(noise + 12) - Real(point + 8));
    const double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
    // Up to this distance it is as loud as it can be; the flag makes that three times as far
    if (distance < Real(Load8(noise + 37) != 0 ? kNearWithFlag : kNear))
        return Real(kOne);
    if (!(distance < Real(noise + 24)))
        return Real(kZero);
    // In between it gets weaker with the distance. Only whole numbers count here, and 1 is the most: so it is 1 or 0. The original leaves the number
    // on the stack; so do we
    const int32_t strength = Signed16(ToWhole(double(Short(noise + 16)) * 10.0 / distance));
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(strength)));
    return Single(std::min(double(strength), 1.0));
})

// Finds the channel that plays a certain kind of sound among those of a sound's track.
//   In:  r3 sound; r4 kind; r5 a second condition (+164), or NONE; r6 track
//   Out: r3 = the channel, or NONE
// (name unconfirmed)
H3_REPLACE_INT(821F8620, sound_channel_find, {
    const uint32_t soundId = ctx.r3.u32, kind = ctx.r4.u32, second = ctx.r5.u32, track = ctx.r6.u32;
    constexpr uint32_t kSoundBytes = 292, kTrackBytes = 36, kChannelBytes = 192;
    const uint32_t sound = Element(Load32(kLoopingSoundTable), soundId, kSoundBytes), first = Load32(sound + 148 + Signed16(track) * kTrackBytes);
    // The channels are a ring: each has the handle of the next one {+116}, and the last leads to the first
    for (uint32_t channelId = first; channelId != kNone;)
    {
        const uint32_t channel = Element(Load32(kPlayedSounds), channelId, kChannelBytes);
        if (Load32(channel + 12) == kind && (second == kNone || Signed8(Load8(channel + 164)) == second))
            return channelId;
        // Once round, and nothing found?
        channelId = Load32(channel + 116);
        if (channelId == first)
            return kNone;
    }
    return kNone;
})

// Whether one of the players at this console is near a point.
//   In:  r3 point; f1 distance
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820F67E8, any_user_is_within, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t point = ctx.r3.u32, users = TlsSlot(ctx, tls::kPlayerMappingGlobals), cameras = TlsSlot(ctx, tls::kObservers);
    // Compare the squares: that saves a square root for each
    const double most = Single(ctx.f1.f64 * ctx.f1.f64);
    for (uint32_t i = 0; i < 4; i++)
    {
        // Nobody plays there
        if (Load32(users + 184 + i * 4) == kNone)
            continue;
        // Where their camera is counts
        const uint32_t camera = cameras + i * 968 + 272;
        const double x = Single(Real(camera) - Real(point)), y = Single(Real(camera + 4) - Real(point + 4));
        const double z = Single(Real(camera + 8) - Real(point + 8));
        if (Single(y * y + Single(x * x + Single(z * z))) < most)
            return 1;
    }
    return 0;
})
