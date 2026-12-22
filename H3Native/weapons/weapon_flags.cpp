// What a weapon's definition says about it, and whether its trigger is in use.
//
// These functions read the weapon's definition (a "tag" of the group 'weap') from the copy that this project has
// unpacked into C++ structures (host::weapon), so its fields have names. When there is no such copy (the object isn't
// a weapon), they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "objects/object_access.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    namespace objects = h3::native::objects;
    constexpr uint32_t kWeaponGroup = 0x77656170;  // 'weap'
    // Weapon Flags bits (Assembly's weap plugin names).
    constexpr uint32_t kMustBeReadied = 1u << 3;
    constexpr uint32_t kSupportWeapon = 1u << 13;
    constexpr uint32_t kMeleeOnly = 1u << 24;
    // Weapon object data: one 12-byte state per trigger, its first byte the trigger's state.
    constexpr uint32_t kWeaponTriggerStates = 540;
    constexpr uint32_t kWeaponTriggerStateBytes = 12;

    const host::weapon* ObjectWeapon(const PPCContext& ctx, uint32_t object)
    {
        // Every object knows its definition; the lower 16 bits are its place in the table
        uint32_t definition = objects::ObjectDefinition(ctx, object);
        return h3::native::tags::TagPartBySlot<host::weapon>(definition & 0xFFFF, kWeaponGroup);
    }
}

// Whether a weapon can only be used to hit with (like the gravity hammer).
//   In:  r3 weapon, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8209A030, weapon_is_melee_only, {
    if (ctx.r3.u32 == objects::kNone)
        return 0u;
    const host::weapon* weapon = ObjectWeapon(ctx, ctx.r3.u32);
    // Not a weapon: let the original function handle it
    if (!weapon)
        return std::nullopt;
    return (weapon->flags & kMeleeOnly) ? 1u : 0u;
})

// Whether a weapon is a heavy one, or one that has to be taken in the hand as soon as it is picked up.
//   In:  r3 weapon
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820EFCB8, weapon_is_support_or_must_be_readied, {
    const host::weapon* weapon = ObjectWeapon(ctx, ctx.r3.u32);
    // Not a weapon: let the original function handle it
    if (!weapon)
        return std::nullopt;
    return (weapon->flags & (kSupportWeapon | kMustBeReadied)) ? 1u : 0u;
})

// Finds the first of a unit's four weapons that has to be in its hand (such as a flag or a ball).
//   In:  r3 unit
//   Out: r3 = which one, 0 to 3, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820A02A0, unit_find_weapon_that_must_be_readied, {
    uint32_t unit = objects::ObjectData(ctx, ctx.r3.u32);
    for (uint32_t slot = 0; slot < objects::kUnitWeaponSlots; slot++)
    {
        uint32_t weaponObject = objects::Load32(unit + objects::kUnitWeapons + slot * 4);
        // Nothing in this place
        if (weaponObject == objects::kNone)
            continue;
        const host::weapon* weapon = ObjectWeapon(ctx, weaponObject);
        // Not a weapon: let the original function handle it
        if (!weapon)
            return std::nullopt;
        if (weapon->flags & kMustBeReadied)
            return slot;
    }
    return 0xFFFFFFFFu;
})

// Whether one of a weapon's triggers is in the middle of something, such as charging.
//   In:  r3 weapon
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8209A228, weapon_any_trigger_busy, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    const host::weapon* weapon = h3::native::tags::TagPartBySlot<host::weapon>(objects::Load32(data) & 0xFFFF, kWeaponGroup);
    // Not a weapon: let the original function handle it
    if (!weapon)
        return std::nullopt;
    int32_t triggers = weapon->new_triggers.storedCount;
    for (int32_t i = 0; i < triggers; i++)
    {
        int8_t state = int8_t(uint8_t(h3::GuestRef<uint8_t>(data + kWeaponTriggerStates + uint32_t(i) * kWeaponTriggerStateBytes)));
        // In these states it is busy
        if (state == 3 || state == 5 || state == 6 || state == 7)
            return 1u;
        // State 2 only counts for weapons that follow a target
        if (state == 2 && weapon->tracking_type != 0)
            return 1u;
    }
    return 0u;
})

#endif
