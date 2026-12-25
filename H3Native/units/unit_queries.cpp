// Units (bipeds, vehicles and giants): how gravity pulls them, in which seat they sit, which weapon comes next, who controls
// them; and how the giants' knees give way (they "buckle").
//
// Some of these functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures.
// When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/string_names.h"

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace
{
    namespace host = h3::native::tags::host;
    namespace objects = h3::native::objects;
    constexpr uint32_t kUnitGroup = 0x756E6974;  // 'unit'
    constexpr uint32_t kNone = objects::kNone;

    constexpr uint32_t kObjectParent = 16;       // object datum
    constexpr uint32_t kObjectType = 154;        // s8
    constexpr uint32_t kUnitParentSeat = 582;    // s16
    constexpr uint32_t kUnitSeatBytes = 228;     // unit_seat_block
    constexpr uint32_t kSeatDriver = 1u << 2;    // unit seat Flags
    constexpr uint32_t kBipedGravityScaleOverride = 1704;  // real
    constexpr uint32_t kGiantBuckleSettingsIndex = 13808;  // s16
    constexpr uint32_t kGiantBuckleBytes = 0x5C;
    constexpr uint32_t kRealZero = 0x8202251C;   // read-only reals the originals load
    constexpr uint32_t kRealDefaultGravityScale = 0x820221FC;  // 0x8202251C - 800
    constexpr uint32_t kDefaultBuckleAnimation = names::kBuckle;
}

// Gives how strongly gravity pulls a biped.
//   In:  r3 biped {+1704 its own factor, or 0}
//   Out: f1 = 1 for normal
// (name unconfirmed)
H3_REPLACE_FLOAT(823463C0, biped_get_gravity_scale, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    const host::biped_tag* biped = h3::native::tags::TagBySlotOf<host::biped_tag>(objects::Load32(data) & 0xFFFF);
    if (!biped)
        return std::nullopt;
    float zero = objects::LoadFloat(kRealZero);
    float scale = objects::LoadFloat(kRealDefaultGravityScale);
    float definition = biped->biped.physics.ground_physics.gravity_scale;
    // The definition can say something else than 1
    if (definition > zero)
        scale = definition;
    float override = objects::LoadFloat(data + kBipedGravityScaleOverride);
    // And this biped can have a factor of its own
    if (override > zero)
        scale = override * scale;
    return scale;
})

// Gives the animation with which a giant's knees give way.
//   In:  r3 giant {+13808 which of several ways}
//   Out: r3 = its name (a string id); "buckle" is the usual one
// (name unconfirmed)
H3_REPLACE_INT(82360C08, giant_get_buckle_animation, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    const host::giant_tag* giant = h3::native::tags::TagBySlotOf<host::giant_tag>(objects::Load32(data) & 0xFFFF);
    if (!giant)
        return std::nullopt;
    int32_t index = objects::LoadS16(data + kGiantBuckleSettingsIndex);
    const auto& buckles = giant->giant.buckle_settings;
    // The original tests the element's address against 0, nothing else.
    // The original only checks that the address isn't 0
    if (buckles.address + uint32_t(index) * kGiantBuckleBytes == 0)
        return kDefaultBuckleAnimation;
    if (index < 0 || index >= buckles.count)
        return std::nullopt;
    uint32_t animation = buckles[index].buckle_animation;
    return animation == kNone ? kDefaultBuckleAnimation : animation;
})

// Gives the definition of the seat somebody sits in.
//   In:  r3 object {+16 what it is attached to, +582 which seat}
//   Out: r3 = address of the seat's definition, or 0
// (name unconfirmed)
H3_REPLACE_INT(82324F70, unit_get_parent_seat_definition, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t parent = objects::Load32(data + kObjectParent);
    if (parent == kNone)
        return 0u;
    int32_t seat = objects::LoadS16(data + kUnitParentSeat);
    if (seat == -1)
        return 0u;
    uint32_t parentData = objects::ObjectData(ctx, parent);
    // Only bipeds, vehicles and giants have seats
    uint32_t typeBit = objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(parentData + kObjectType))));
    if ((typeBit & 0x1003) == 0)  // biped, vehicle, giant
        return 0u;
    const host::unit_struct_definition* unit =
        h3::native::tags::TagPartBySlot<host::unit_struct_definition>(objects::Load32(parentData) & 0xFFFF, kUnitGroup);
    if (!unit)
        return std::nullopt;
    // Like the original, this doesn't check that there is such a seat
    return unit->seats.address + uint32_t(seat) * kUnitSeatBytes;
})

// Whether a unit drives a vehicle of a certain kind, for the hints that teach a player how to drive it.
//   In:  r3 unit; r4 kind; r5 1 when any kind with hints will do
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82225EB8, unit_is_driving_player_training_vehicle, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    uint32_t parent = objects::Load32(data + kObjectParent);
    if (parent == kNone)
        return 0u;
    int32_t seat = objects::LoadS16(data + kUnitParentSeat);
    if (seat == -1)
        return 0u;
    uint32_t header = objects::ObjectHeader(ctx, parent);
    // Not a vehicle (type 1, so bit 1, which is 2)
    if ((objects::ShiftBit(objects::Load8(header + 3)) & 2) == 0)  // vehicle
        return 0u;
    uint32_t definition = objects::Load32(objects::Load32(header + objects::kObjectHeaderData));
    const host::vehicle_tag* vehicle = h3::native::tags::TagBySlotOf<host::vehicle_tag>(definition & 0xFFFF);
    if (!vehicle)
        return std::nullopt;
    const auto& seats = vehicle->unit.seats;
    if (seat < 0 || seat >= seats.count)
        return std::nullopt;  // the original reads outside the block
    // Not the driver
    if ((seats[seat].flags & kSeatDriver) == 0)
        return 0u;
    int32_t type = vehicle->vehicle.player_training_vehicle_type;
    if (type == int32_t(ctx.r4.u32))
        return 1u;
    if ((ctx.r5.u32 & 0xFF) == 0)
        return 0u;
    // 0 is "no hints"
    return type != 0 ? 1u : 0u;
})

// Functions of the original that are called here. They only read
PPC_EXTERN_FUNC(sub_820DC770);  // animation_state_keyframes_enabled: object animation state (r3 data + its s16 at +336) has a usable animation
PPC_EXTERN_FUNC(sub_820A02A0);  // unit_find_weapon_that_must_be_readied
PPC_EXTERN_FUNC(sub_82130598);  // unit_get_first_other_weapon (below)

// Tests something about a unit's animation.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed; we don't know yet what it is for)
H3_REPLACE_INT(8215C0A8, unit_animation_test, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    // The word after the definition's obje part: a unit's Flags. Other objects get here too (the original doesn't
    // check): for them, the word from guest memory, as the original reads it.
    uint32_t definition = objects::Load32(data);
    const host::unit_struct_definition* unit =
        h3::native::tags::TagPartBySlot<host::unit_struct_definition>(definition & 0xFFFF, kUnitGroup);
    uint32_t flags;
    // Our copy only knows units. For others read the same place from the game's memory, as the original does
    if (unit)
        flags = unit->flags;
    else
    {
        uint32_t tag = objects::RawTagAddress(definition);
        if (tag == 0)
            return std::nullopt;
        flags = objects::Load32(tag + 248);
    }
    // Its definition says no
    if (flags & (1u << 11))
        return 0u;
    uint32_t state = data + uint32_t(int32_t(objects::LoadS16(data + 336)));
    if ((h3::native::Call(ctx, base, sub_820DC770, state) & 0xFF) == 0)
        return 0u;
    // One of these two flags has to be set
    if (!(objects::Load32(data + 392) & 0x8000) && !(objects::Load32(data + 372) & (1u << 23)))
        return 0u;
    // And one of these two has to be something (0xFF is NONE)
    return (objects::Load8(data + 577) != 0xFF || objects::Load8(data + 578) != 0xFF) ? 1u : 0u;
})

// Gives the first weapon a unit carries but doesn't hold.
//   In:  r3 unit {+602 right hand, +603 left hand, +608 its four weapons}
//   Out: r3 = weapon, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82130598, unit_get_first_other_weapon, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    int32_t current = objects::LoadS8(data + 602);
    int32_t next = objects::LoadS8(data + 603);
    for (int32_t slot = 0; slot < 4; slot++)
    {
        // It is in one of the hands
        if (slot == current || slot == next)
            continue;
        uint32_t weapon = objects::Load32(data + objects::kUnitWeapons + uint32_t(slot) * 4);
        if (weapon != kNone)
            return weapon;
    }
    return kNone;
})

// Gives the weapon a unit changes to when the player presses the button: the one it had before.
//   In:  r3 unit {+602 right hand, +608 its four weapons, +624 when each was last used}
//   Out: r3 = weapon, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82130438, unit_get_weapon_to_switch_to, {
    constexpr uint32_t kWeaponGroup = 0x77656170;  // 'weap'
    constexpr uint32_t kSupportWeapon = 1u << 13;
    constexpr uint32_t kUnitWeaponPriority = 624;  // s32 per slot (name unconfirmed)
    uint32_t unit = ctx.r3.u32;
    uint32_t data = objects::ObjectData(ctx, unit);
    // A weapon that has to be in the hand (a flag, say) doesn't count, nor does a turret that was torn off
    int32_t skip = int16_t(uint16_t(h3::native::Call(ctx, base, sub_820A02A0, unit, data)));
    // If nothing is found below, this is the answer
    uint32_t fallback = h3::native::Call(ctx, base, sub_82130598, unit);
    // What does it have in the right hand now? A weapon with this flag is skipped
    int32_t current = objects::LoadS8(data + 602);
    if (current != -1)
    {
        uint32_t weapon = objects::Load32(data + objects::kUnitWeapons + uint32_t(current) * 4);
        if (weapon != kNone)
        {
            const host::weapon* part = h3::native::tags::TagPartBySlot<host::weapon>(
                objects::ObjectDefinition(ctx, weapon) & 0xFFFF, kWeaponGroup);
            if (!part)
                return std::nullopt;
            if (part->flags & kSupportWeapon)
                skip = current;
        }
    }
    // There is none: simply the other one
    if (skip == -1)
        return fallback;
    int32_t best = -1;
    uint32_t result = kNone;
    // Otherwise go through the other three: which one was used last?
    for (int32_t slot = 0; slot < 4; slot++)
    {
        if (slot == skip)
            continue;
        uint32_t weapon = objects::Load32(data + objects::kUnitWeapons + uint32_t(slot) * 4);
        if (weapon == kNone)
            continue;
        int32_t priority = int32_t(objects::Load32(data + kUnitWeaponPriority + uint32_t(slot) * 4));
        // Used later than all before
        if (priority > best)
        {
            best = priority;
            result = weapon;
        }
    }
    return result;
})

// Gives an object's address if it still exists and is of one of the types that are wanted.
//   In:  r3 object; r4 the types, one bit each
//   Out: r3 = address, or 0
// This is the original function: the ones below call it.
PPC_EXTERN_FUNC(sub_820AC748);  // object_try_and_get_and_verify_type

namespace
{
    constexpr uint32_t kUnitTypes = 0x1003;  // biped, vehicle, giant
    constexpr uint32_t kUnitControllingUnit = 668;  // object datum (name unconfirmed)

    // The unit part of the definition in this slot, or nullptr.
    const host::unit_struct_definition* UnitPart(uint32_t definition)
    {
        return h3::native::tags::TagPartBySlot<host::unit_struct_definition>(definition & 0xFFFF, kUnitGroup);
    }
}

// Gives who controls the thing a unit sits in: its driver or gunner, or the thing itself.
//   In:  r3 unit
//   Out: r3 = that unit, or NONE when it sits in nothing
// (name unconfirmed)
H3_REPLACE_INT(8234BB00, unit_get_controlling_unit, {
    uint32_t parent = objects::Load32(objects::ObjectData(ctx, ctx.r3.u32) + kObjectParent);
    if (parent == kNone)
        return kNone;
    // Only a biped, vehicle or giant counts
    uint32_t data = h3::native::Call(ctx, base, sub_820AC748, parent, kUnitTypes);
    if (data == 0)
        return kNone;
    const host::unit_struct_definition* unit = UnitPart(objects::Load32(data));
    if (!unit)
        return std::nullopt;
    // A turret on a vehicle can belong to the vehicle: then ask that one
    if (unit->flags & (1u << 26))
    {
        uint32_t grandparent = objects::Load32(data + kObjectParent);
        if (grandparent != kNone &&
            (objects::ShiftBit(objects::Load8(objects::ObjectHeader(ctx, grandparent) + 3)) & kUnitTypes))
        {
            uint32_t controller = objects::Load32(objects::ObjectData(ctx, grandparent) + kUnitControllingUnit);
            return controller != kNone ? controller : grandparent;
        }
    }
    uint32_t controller = objects::Load32(data + kUnitControllingUnit);
    return controller != kNone ? controller : parent;
})

// Whether a giant's knees are giving way.
//   In:  r3 giant
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8235FB98, giant_is_buckling, {
    uint32_t object = ctx.r3.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t flag = objects::Load32(data + 13756) & 1;
    // Either the animation for it plays, or the flag for it is set
    uint32_t buckle = h3::native::Call(ctx, base, sub_82360C08, object);
    uint32_t current = objects::Load32(data + uint32_t(int32_t(objects::LoadS16(data + 336))) + 144);
    return current == buckle ? 1u : flag;
})

// Gives how far a giant's knees have given way.
//   In:  r3 giant
//   Out: f1 = 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(8235E4A8, giant_get_buckle_value, {
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kStateTables = 0x8279D458;  // the three mixing boards, 300 bytes each; see types/mixing_boards.h
    constexpr uint32_t kStateIndex = 0x8273DDF4;  // how big an entry of each kind on a mixing board is
    constexpr uint32_t kScaleGuard = 0x827C88A4;  // whether that factor is worked out
    constexpr uint32_t kScaleValue = 0x827C8888;        // 0x827D0000 - 30584
    constexpr uint32_t kScaleInitial = 0x82000A04;  // 0.000122 (1 / 8192)
    uint32_t object = ctx.r3.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    float zero = objects::LoadFloat(kRealZero);
    if ((h3::native::Call(ctx, base, sub_8235FB98, object) & 0xFF) == 0)
        return zero;
    // Flag 4: it doesn't count now
    if ((objects::Load32(data + 13756) >> 2) & 1)
        return zero;
    uint32_t state = data + uint32_t(int32_t(objects::LoadS16(data + 336)));
    uint32_t selector = objects::Load32(state + 116);
    // Can't be right: let the original function handle it
    if (selector > 2)
        return std::nullopt;  // the original reads through null
    // The weight "buckle" (6) of its mixing board. It is kept as a 16-bit number
    uint32_t offset = objects::Load32(kStateTables + selector * 300 + 20);
    int32_t value = objects::LoadS16(state + objects::Load32(kStateIndex) * 6 + offset + 176);
    // Dividing by 8192 gives 0 to 1. The original copies this constant to a variable the first time; read it from
    // where it is
    float scale = (objects::Load32(kScaleGuard) & 1) ? objects::LoadFloat(kScaleValue) : objects::LoadFloat(kScaleInitial);
    return float(double(float(double(int64_t(value)))) * double(scale));
})

#endif
