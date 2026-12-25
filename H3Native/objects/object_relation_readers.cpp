// Questions about how things belong together: what a unit holds, what is in a zone, who is in a vehicle, who can hear
// what. A few copy a small record.
//
// Structures used:
//   - object header (16 bytes, TLS 16): +12 address of the object's data
//   - object data: +16 parent, +32 middle point, +96 forward, +154 type, +316 where the matrices of its bones begin,
//     +358 where its own part begins, +602 which weapon is in the hand, +608 the four weapons
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_8209A2C8);  // object_find_seat_value: a unit's weapon by hand
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_820A1CB8);  // vehicle_passenger_iterator_new: a unit's riders: the iterator
PPC_EXTERN_FUNC(sub_820A1D78);  // object_passenger_iterator_next: and its next
PPC_EXTERN_FUNC(sub_820AC230);  // marker_volume_contains_point: a zone's test of a point
PPC_EXTERN_FUNC(sub_820AC748);  // object_try_and_get_and_verify_type
PPC_EXTERN_FUNC(sub_820ADE58);  // matrix4x3_transform_point
PPC_EXTERN_FUNC(sub_820B4630);  // actor_get_charge_properties
PPC_EXTERN_FUNC(sub_820DE6A0);  // object_get_damage_info
PPC_EXTERN_FUNC(sub_820E66F8);  // object_rotate_nodes_between
PPC_EXTERN_FUNC(sub_8228EFF0);  // object_has_animation
PPC_EXTERN_FUNC(sub_82350F90);  // weapon_has_infinite_ammo
PPC_EXTERN_FUNC(sub_823512D0);  // weapon_battery_is_empty

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::cseries::PushFrame;
    using h3::native::cseries::StoreOverlay;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // Reads an 8-bit number that can be below 0
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    constexpr uint32_t kUnitKinds = 4099;
    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")

    double LoadDouble(uint32_t address)
    {
        uint64_t bits = uint64_t(Load32(address)) << 32 | Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
}

// Turns off bits in three masks, each with one bit for every bone of a model.
//   In:  r3 the three masks (8 words of 32 bits each); r4 the mask with the bits that may stay
//   Out: r3 = the third mask
// (name unconfirmed)
H3_REPLACE_STORES(82307AE8, node_masks_and, {
    StoreOverlay memory(stores);
    uint32_t masks = ctx.r3.u32, mask = ctx.r4.u32;
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 30, 112);
    // All 24 words; & 31 goes back to the start of the single mask after each 32 bytes
    for (uint32_t i = 0; i < 96; i += 4)
        memory.Store32(masks + i, memory.Load32(masks + i) & memory.Load32(mask + (i & 31)));
    return masks + 64;
})

// Whether an object is inside a zone.
//   In:  r3 zone; r4 object, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820E0E18, zone_contains_object, {
    uint32_t zone = ctx.r3.u32, object = ctx.r4.u32;
    return object != kNone && (Call(ctx, base, sub_820AC230, zone, Data(ctx, object) + 32) & 0xFF) != 0 ? 1u : 0u;
})

// A character on the ground has turned in place: from now on its body faces the way that its legs do.
//   In:  r3 biped {+96 forward, +400 the direction}; r5 has to be 1
//   Out: r3 = 1 when that was done, else 0
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_STORES(82382128, motor_task_biped_ground_default_key, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t biped = ctx.r3.u32, data = Data(ctx, biped);
    bool wanted = ctx.r5.u32 == 1;
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 32, 96);
    if (!wanted || Load8(data + uint32_t(Short(data + 358)) + 28) == 0)
        return 0;
    GuestFrame buffer(ctx, base, 32);
    uint32_t vector = buffer.Address(0);
    // Take a copy of the direction, and make it one long
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(vector + i) = Load32(data + 400 + i);
    Call(ctx, base, sub_8209B308, vector);
    // Turn the bones along, so that the body doesn't jump
    Call(ctx, base, sub_820E66F8, biped, data + 96, vector);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(data + 96 + i, Load32(vector + i));
    return 1;
})

// Copies one entry of a list in a definition.
//   In:  r3 record {+268 the definition's tag}; r4 which entry; r5 where to put it (40 bytes)
//   Out: r3 = 1, or 0 when there is no such entry
// (name unconfirmed)
H3_REPLACE_STORES(824A1420, definition_entry_copy, {
    StoreOverlay memory(stores);
    uint32_t tag = Load32(ctx.r3.u32 + 268), out = ctx.r5.u32;
    int32_t index = ctx.r4.s32;
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 32, 96);
    uint32_t definition = tag != kNone ? objects::RawTagAddress(tag) : 0;
    // No definition, or not that many entries
    if (definition == 0 || index < 0 || index >= int32_t(Load32(definition + 16)))
        return 0;
    for (uint32_t i = 0; i < 40; i += 4)
        memory.Store32(out + i, Load32(Load32(definition + 20) + uint32_t(index) * 40 + i));
    return 1;
})

// Moves an effect along with the bone it is attached to.
//   In:  r3 effect {+2 kind, +12 its position, +24 object, +28 bone, +32 position relative to the bone}
//   Out: r3 = 1, or 0 when the object is gone
// (name unconfirmed)
H3_REPLACE_STORES(8223D658, screen_effect_follow, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t emitter = ctx.r3.u32, object = Load32(emitter + 24);
    // The original leaves its registers on the stack; so do we
    PushFrame(memory, ctx, 32, 96);
    // Only kind 1 is attached to something
    if (Load8(emitter + 2) != 1)
        return 1;
    if (Call(ctx, base, sub_820AC748, object, kNone) == 0)
        return 0;
    // The bone's matrix (52 bytes each) puts the point into the world
    uint32_t data = Data(ctx, object), node = data + uint32_t(Short(data + 316) + Short(emitter + 28) * 52);
    GuestFrame buffer(ctx, base, 16);
    Call(ctx, base, sub_820ADE58, node, emitter + 32, buffer.Address(0));
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(emitter + 12 + i, Load32(buffer.Address(i)));
    return 1;
})

// Gives the weapon a unit uses: the vehicle's gun if it is the gunner, or the one in its hand.
//   In:  r3 unit
//   Out: r3 = the weapon, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82347268, unit_get_weapon_in_use, {
    uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), vehicle = Load32(data + 16);
    if (vehicle != kNone)
    {
        uint32_t other = Data(ctx, vehicle);
        // Is it in a vehicle, and is it that one's gunner (+668)? (4099 has the bits of all unit types)
        if ((objects::ShiftBit(uint32_t(Byte(other + 154))) & kUnitKinds) != 0 && Load32(other + 668) == unit)
            if (uint32_t weapon = Call(ctx, base, sub_8209A2C8, vehicle, 0u); weapon != kNone)
                return weapon;
    }
    // Which of the four weapons is in its hand? (-1 for none; they are at +608, which is 152 words)
    int32_t slot = Byte(data + 602);
    return slot == -1 ? kNone : Load32(data + uint32_t(slot + 152) * 4);
})

// Whether a weapon has anything left to shoot with.
//   In:  r3 weapon {+570 and +574 how much is in its first magazine, and besides that}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8234ACB0, weapon_has_ammo, {
    uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), definition = objects::RawTagAddress(Load32(data));
    // Its battery is empty
    if ((Call(ctx, base, sub_823512D0, weapon) & 0xFF) != 0)
        return 0;
    // It has if it needs no magazine, or if there is something in it...
    if (int32_t(Load32(definition + 1092)) <= 0 || Short(Load32(definition + 1096) + 10) <= 0 || Load16(data + 574) != 0
        || Load16(data + 570) != 0)
        // (yes)
        return 1;
    // ... and with infinite ammunition always
    return (Call(ctx, base, sub_82350F90, weapon) & 0xFF) != 0 ? 1u : 0u;
})

// Whether an actor's body has an animation for a way of moving.
//   In:  r3 actor; r4 the way of moving (a string id)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82517238, actor_can_play_mode, {
    uint32_t actor = ctx.r3.u32, mode = ctx.r4.u32;
    uint32_t unit = Load32(Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (actor & 0xFFFF) * 2700 + 20);
    if (unit == kNone)
        return 0;
    uint32_t data = Data(ctx, unit);
    // Ask its animations
    uint32_t result = Call(ctx, base, sub_8228EFF0, data + uint32_t(Short(data + 336)), mode, names::kCurrent, names::kCurrent, names::kIdle, 0u);
    if ((result & 0xFF) == 0 || mode != names::kBerserk)
        return result;
    // To go berserk, flag 4 of the actor's settings can forbid it
    uint32_t record = Call(ctx, base, sub_820B4630, actor);
    return record != 0 && (Load32(record) & 4) != 0 ? 0u : result;
})

// Finds the entry of a looping sound that comes from a certain source.
//   In:  r3 source, or NONE
//   Out: r3 = the entry's handle, or NONE
// (name unconfirmed)
H3_REPLACE_INT(821F7968, looping_sound_find, {
    uint32_t globals = Load32(0x827D1F10), array = Load32(0x827E364C), handle = kNone;
    // The sound is off
    if (Load8(globals + 152) == 0 || Load8(globals + 153) == 0 || Load8(globals + 154) == 0 || ctx.r3.u32 == kNone)
        return kNone;
    // Go through all entries (28 bytes each) until one has the source
    while ((handle = h3::native::cseries::DataNextHandle(array, handle)) != kNone)
        if (Load32(Load32(array + 68) + (handle & 0xFFFF) * 28 + 4) == ctx.r3.u32)
            break;
    return handle;
})

// Whether a part of an object has been shot off.
//   In:  r3 object; r4 which part; r5 which version of it
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8233C698, object_region_is_destroyed, {
    uint32_t object = ctx.r3.u32, region = ctx.r4.u32, permutation = ctx.r5.u32;
    // What can break is in the object's definition
    uint32_t damage = Call(ctx, base, sub_820DE6A0, object);
    for (int32_t i = 0; damage != 0 && i < int32_t(Load32(damage + 244)); i++)
    {
        uint32_t entry = Load32(damage + 248) + uint32_t(i) * 20 + 16;
        // Each thing that can break has one bit in the object
        if (uint32_t(Short(entry + 2)) == permutation && uint32_t(Short(entry)) == region)
            return (Load16(Data(ctx, object) + 238) & objects::ShiftBit(uint32_t(i))) != 0 ? 1u : 0u;
    }
    return 0;
})

// Whether an actor is in combat, or has a player in its vehicle.
//   In:  r3 actor {+770 how much it is in combat, +904 vehicle}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8253DC98, vehicle_is_manned, {
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700;
    if (Short(actor + 770) >= 3)
        return 1;
    GuestFrame buffer(ctx, base, 48);
    // Set up a cursor over everybody in the vehicle, on the stack
    uint32_t iterator = buffer.Address(0);
    Call(ctx, base, sub_820A1CB8, iterator, Load32(actor + 904));
    for (uint32_t steps = 0; (Call(ctx, base, sub_820A1D78, iterator) & 0xFF) != 0; steps++)
    {
        // Too many: let the original function handle it
        if (steps > 256)
            return std::nullopt;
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
    auto between = [](uint32_t mode) { return mode >= names::kMoveFront && mode <= names::kMoveRight; };
    uint32_t from = ctx.r5.u32, to = ctx.r6.u32, seconds = 0x8202AEE0;
    // A special time for three of them, unless one of the flags is on
    if ((to == 32 || to == 33 || to == 712) && (ctx.r4.u32 & 0xFF) == 0 && (ctx.r3.u32 & 0xFF) == 0)
        seconds = 0x82058684;
    // The normal time between those that belong together (12 and 21 to 24)
    if ((from == 12 && between(to)) || (between(from) && (between(to) || to == 12)))
        seconds = 0x8202AEE0;
    return Real(seconds) > ctx.f1.f64 ? objects::LoadFloat(seconds) : float(ctx.f1.f64);
})

// Whether there is weather (rain, snow) in a cluster, a small area of the level.
//   In:  r3 address of the cluster: {BSP, cluster}, one byte each
//   Out: r3 = 1 or 0
// (name unconfirmed: weather is a guess)
H3_REPLACE_INT(820FBA48, cluster_has_weather, {
    int32_t bsp = Byte(ctx.r3.u32);
    // Is the BSP loaded? One bit for each
    if (bsp < 0 || bsp > 15 || (Load32(0x828A1ECC) >> bsp & 1) == 0)
        return 0;
    // The BSP's definition has 220 bytes for each cluster; +32 is the number of what is there
    uint32_t structure = objects::RawTagAddress(Load32(Load32(Load32(kScenario) + 24) + uint32_t(bsp) * 108 + 12));
    int32_t index = Short(Load32(structure + 184) + Load8(ctx.r3.u32 + 1) * 220 + 32);
    if (index == -1 || index >= int32_t(Load32(structure + 276)))
        return 0;
    uint32_t tag = Load32(Load32(structure + 280) + uint32_t(index * 116) + 44);
    return tag != kNone ? Load32(objects::RawTagAddress(tag)) & 1 : 0u;
})

// How loud a noise is at some distance.
//   In:  r4 point; r5 noise {+4 where, +16 how loud, +24 how far it can be heard, +37 whether it is quiet}
//   Out: f1 = 1 when close, 0 when too far away
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(82554710, noise_strength_at, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t point = ctx.r4.u32, noise = ctx.r5.u32;
    // Up to this distance it is as loud as it can be
    double near = Real(Load8(noise + 37) != 0 ? 0x82022BBC : 0x82024264);
    // How far is it? By Pythagoras
    double x = Single(Real(noise + 4) - Real(point)), y = Single(Real(noise + 8) - Real(point + 4));
    double z = Single(Real(noise + 12) - Real(point + 8));
    double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
    if (distance < near)
        return 1.0f;
    if (!(distance < Real(noise + 24)))
        return 0.0f;
    // In between it gets weaker with the distance, in whole steps
    double strength = double(Short(noise + 16)) * LoadDouble(0x82058738) / distance;  // 10.0
    int32_t steps = int16_t(uint16_t(objects::TruncateToInt32(strength)));
    // The original leaves this on the stack too
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(steps)));
    return float(steps > 1 ? 1.0 : double(steps));
})

// Finds the channel that plays a certain kind of sound among those of a sound's track.
//   In:  r3 sound; r4 kind; r5 a second condition (+164), or NONE; r6 track
//   Out: r3 = the channel, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(821F8620, sound_channel_find, {
    uint32_t sound = Load32(Load32(0x827E3650) + 68) + (ctx.r3.u32 & 0xFFFF) * 292;
    // The channels are a ring: each has the handle of the next one, and the last leads to the first
    uint32_t first = Load32(sound + uint32_t(int32_t(int16_t(uint16_t(ctx.r6.u32))) * 36) + 148), channel = first;
    // The original leaves this on the stack too
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    for (uint32_t steps = 0; channel != kNone; steps++)
    {
        uint32_t element = Load32(Load32(0x827D1F0C) + 68) + (channel & 0xFFFF) * 192;
        // Too long: let the original function handle it
        if (steps > 0x4000)
            return std::nullopt;
        if (Load32(element + 12) == ctx.r4.u32 && (ctx.r5.u32 == kNone || uint32_t(Byte(element + 164)) == ctx.r5.u32))
            return channel;
        channel = Load32(element + 116);
        // Once round
        if (channel == first)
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
    uint32_t point = ctx.r3.u32, users = objects::TlsSlot(ctx, 216), cameras = objects::TlsSlot(ctx, 716);
    // Compare the squares: that saves a square root for each
    double most = Single(ctx.f1.f64 * ctx.f1.f64);
    for (uint32_t i = 0; i < 4; i++)
    {
        // Nobody plays there
        if (Load32(users + 184 + i * 4) == kNone)
            continue;
        // Where their camera is counts
        uint32_t camera = cameras + i * 968 + 272;
        double x = Single(Real(camera) - Real(point)), y = Single(Real(camera + 4) - Real(point + 4));
        double z = Single(Real(camera + 8) - Real(point + 8));
        if (Single(y * y + Single(x * x + Single(z * z))) < most)
            return 1;
    }
    return 0;
})
