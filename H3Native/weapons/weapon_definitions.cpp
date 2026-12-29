// More of what a weapon's definition says about it: dual wielding, zoom, barrels.
//
// These functions read the weapon's definition (a "tag" of the group 'weap') from the copy that this project has
// unpacked into C++ structures (host::weapon), so its fields have names. When there is no such copy (the object isn't
// a weapon), they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_access.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"

#include <cstring>

// The time a projectile takes to cover a distance (r3 projectile definition datum, f1 distance): still recompiled (it
// scales by game state through sub_820C0AA8); reads only, so calling it from a reader is safe.
H3_GAME_FUNCTION(82340AB8, projectile_get_travel_time);

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kWeaponGroup = 0x77656170;  // 'weap'
    // Weapon Flags bits (Assembly's weap plugin names).
    constexpr uint32_t kCanBeDualWielded = 1u << 22;
    constexpr uint32_t kCanOnlyBeDualWielded = 1u << 23;
    constexpr uint32_t kDoesntCountTowardMaximum = 1u << 4;
    constexpr uint32_t kSupportWeapon = 1u << 13;
    constexpr int16_t kWeaponTypeEnergyBlade = 6;
    constexpr int16_t kTriggerBehaviorSwordCharge = 7;

    // The weapon part of a weapon object's definition, or nullptr.
    const host::weapon* WeaponOfObject(const PPCContext& ctx, uint32_t object)
    {
        // Every object knows its definition; the lower 16 bits are its place in the table
        uint32_t definition = h3::native::objects::ObjectDefinition(ctx, object);
        return h3::native::tags::TagPartBySlot<host::weapon>(definition & 0xFFFF, kWeaponGroup);
    }
}

// Whether a unit can hold one of these weapons in each hand.
//   In:  r3 weapon
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8234B158, weapon_can_be_dual_wielded, {
    uint32_t definition = h3::native::objects::ObjectDefinition(ctx, ctx.r3.u32);
    const host::weapon* weapon = h3::native::tags::TagPartBySlot<host::weapon>(definition & 0xFFFF, kWeaponGroup);
    // Not a weapon: let the original function handle it
    if (!weapon)
        return std::nullopt;
    return (weapon->flags & (kCanBeDualWielded | kCanOnlyBeDualWielded)) ? 1u : 0u;
})

// Whether a weapon can be used up for good, like one with a battery.
//   In:  r3 the weapon's definition
//   Out: r3 = 1 or 0
// (name unconfirmed: that a weapon without magazines counts too makes it doubtful)
H3_REPLACE_INT(8234B8C0, weapon_definition_can_run_out, {
    const host::weapon* weapon = h3::native::tags::TagPartBySlot<host::weapon>(ctx.r3.u32 & 0xFFFF, kWeaponGroup);
    // Not a weapon: let the original function handle it
    if (!weapon)
        return std::nullopt;
    // No magazines
    if (weapon->magazines.storedCount == 0)
        return 1u;
    const auto& barrels = weapon->barrels;
    if (barrels.storedCount <= 0)
        return 0u;
    // Our copy doesn't have them all
    if (barrels.storedCount > barrels.count)
        return std::nullopt;
    // Does any barrel use up the battery with each shot?
    for (int32_t i = 0; i < barrels.count; i++)
        if (barrels[i].age_generated_per_round > 0.0f || barrels[i].campaign_age_generated_per_round > 0.0f)
            return 1u;
    return 0u;
})

// Whether one can zoom with a weapon.
//   In:  r3 weapon
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8234AD70, weapon_has_magnification, {
    const host::weapon* weapon = WeaponOfObject(ctx, ctx.r3.u32);
    // Not a weapon: let the original function handle it
    if (!weapon)
        return std::nullopt;
    return weapon->magnification_levels > 0 ? 1u : 0u;
})

// Whether a weapon is an energy sword.
//   In:  r3 weapon, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82347F68, weapon_is_energy_blade, {
    if (ctx.r3.u32 == h3::native::objects::kNone)
        return 0u;
    const host::weapon* weapon = WeaponOfObject(ctx, ctx.r3.u32);
    // Not a weapon: let the original function handle it
    if (!weapon)
        return std::nullopt;
    return weapon->weapon_type == kWeaponTypeEnergyBlade ? 1u : 0u;
})

// Whether a weapon is one of the two a unit may carry. Heavy weapons and a few others come on top.
//   In:  r3 weapon
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8234ADC8, weapon_counts_toward_maximum, {
    const host::weapon* weapon = WeaponOfObject(ctx, ctx.r3.u32);
    // Not a weapon: let the original function handle it
    if (!weapon)
        return std::nullopt;
    return (weapon->flags & (kDoesntCountTowardMaximum | kSupportWeapon)) ? 0u : 1u;
})

// Whether a weapon's first trigger lets one lunge at somebody.
//   In:  r3 weapon, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8234AE28, weapon_has_sword_charge_trigger, {
    if (ctx.r3.u32 == h3::native::objects::kNone)
        return 0u;
    const host::weapon* weapon = WeaponOfObject(ctx, ctx.r3.u32);
    // Not a weapon: let the original function handle it
    if (!weapon)
        return std::nullopt;
    const auto& triggers = weapon->new_triggers;
    if (triggers.storedCount <= 0)
        return 0u;
    // Our copy doesn't have it
    if (triggers.count <= 0)
        return std::nullopt;
    return triggers[0].behavior == kTriggerBehaviorSwordCharge ? 1u : 0u;
})

// Gives the name of the place on a weapon's model where its shots come out.
//   In:  r3 weapon; r4 barrel, 0 or 1
//   Out: r3 = the name (a string id), or 0 for any other barrel
// (name unconfirmed)
H3_REPLACE_INT(8234B628, weapon_get_barrel_marker_name, {
    uint32_t barrel = ctx.r4.u32;
    if (barrel > 1)
        return 0u;
    // These are the names of the two standard markers
    uint32_t defaultMarker = 202 + barrel;
    const host::weapon* weapon = WeaponOfObject(ctx, ctx.r3.u32);
    // Not a weapon: let the original function handle it
    if (!weapon)
        return std::nullopt;
    const auto& barrels = weapon->barrels;
    if (int32_t(barrel) >= barrels.storedCount)
        return defaultMarker;
    if (int32_t(barrel) >= barrels.count)
        return std::nullopt;
    uint32_t marker = barrels[barrel].optional_barrel_marker_name;
    // The definition can name another one
    return (marker == 0 || marker == 0xFFFFFFFFu) ? defaultMarker : marker;
})

// Gives how long a shot from a weapon takes to get somewhere.
//   In:  r3 weapon; r4 barrel; f1 distance
//   Out: f1 = seconds; 0 when there is no such barrel or it doesn't shoot projectiles
// (name unconfirmed)
H3_REPLACE_FLOAT(820C88E0, weapon_barrel_get_projectile_travel_time, {
    constexpr uint32_t kDefaultTravelTime = 0x8202251C;  // 0.0
    // 0, from the game's data
    uint32_t bits = h3::native::objects::Load32(kDefaultTravelTime);
    float fallback;
    std::memcpy(&fallback, &bits, sizeof(fallback));
    const host::weapon* weapon = WeaponOfObject(ctx, ctx.r3.u32);
    if (!weapon)
        return std::nullopt;
    // A 16-bit number with a sign
    int32_t barrel = int16_t(uint16_t(ctx.r4.u32));
    const auto& barrels = weapon->barrels;
    if (barrel < 0 || barrel >= barrels.storedCount)
        return fallback;
    if (barrel >= barrels.count)
        return std::nullopt;
    uint32_t projectile = barrels[barrel].projectile.datum;
    if (projectile == h3::native::objects::kNone)
        return fallback;
    // f1 (the distance) is still the entry's.
    h3::native::Call(ctx, base, projectile_get_travel_time, projectile);
    return float(ctx.f1.f64);
})

H3_GAME_FUNCTION(82098C90, game_pow);  // pow (f1, f2)

// Gives how much a level of a weapon's zoom makes things larger.
//   In:  r3 weapon; r4 level, from 0
//   Out: f1 = how many times larger; 1 for a level it doesn't have
// (name unconfirmed)
H3_REPLACE_FLOAT(8209A130, weapon_get_magnification_zoom, {
    namespace objects = h3::native::objects;
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    uint32_t tag = objects::RawTagAddress(objects::Load32(objects::ObjectData(ctx, ctx.r3.u32)));
    int32_t level = int16_t(uint16_t(ctx.r4.u32));
    float one = objects::LoadFloat(kRealOne);
    if (level < 0)
        return one;
    // How many levels does it have?
    int32_t levels = objects::LoadS16(tag + 830);
    if (level >= levels)
        return one;
    double zero = real(kRealZero);
    // The first level has the smallest zoom, the last the largest. In between each step multiplies by the same
    // number, so the zoom is smallest * (largest / smallest) ^ (level / last level)
    double exponent = zero;
    if (levels > 1)
        exponent = objects::Single(double(float(double(int64_t(level)))) / double(float(double(int64_t(levels - 1)))));
    double minimum = real(tag + 832);
    // A zoom that isn't set counts as 1
    if (!(minimum > zero))
        minimum = one;
    double maximum = real(tag + 836);
    if (!(maximum > zero))
        maximum = one;
    // How much stronger is the most than the least? The step between comes from a power of that
    ctx.f1.f64 = objects::Single(maximum / minimum);
    ctx.f2.f64 = exponent;
    h3::native::Call(ctx, base, game_pow);
    return float(objects::Single(ctx.f1.f64) * minimum);
})

#endif
