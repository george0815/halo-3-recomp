// The triggers of weapons that charge up while they are held (the plasma pistol, the Spartan Laser).
//
// These functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures.
// When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    namespace objects = h3::native::objects;
    namespace game = h3::native::game;
    constexpr uint32_t kWeaponGroup = 0x77656170;  // 'weap'
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0: read-only reals the originals load
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr int16_t kBehaviorLatchAutofire = 2;
    constexpr int16_t kSecondaryActionCharge = 1;
    // Trigger states (weapon data +540, 12 bytes each): +0 s8 state, +4 s16 a tick counter.
    constexpr uint8_t kTriggerStateCharged = 2;
    constexpr int8_t kTriggerStateCharging = 1;

    // The weapon part of a weapon object's definition, or nullptr.
    const host::weapon* WeaponPart(uint32_t data)
    {
        return h3::native::tags::TagPartBySlot<host::weapon>(objects::Load32(data) & 0xFFFF, kWeaponGroup);
    }
}

// Whether a weapon shoots by itself while the trigger is held and charges with it, like the plasma pistol.
//   In:  r3 weapon; r4 1 when it doesn't matter whether it is charged now
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823511E8, weapon_has_autofire_charge_trigger, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    // Our own copy of the weapon's tag. Without it the original decides
    const host::weapon* weapon = WeaponPart(data);
    if (!weapon)
        return std::nullopt;
    const auto& triggers = weapon->new_triggers;
    // A weapon without triggers
    if (triggers.storedCount <= 0)
        return 0u;
    if (triggers.count <= 0)
        return std::nullopt;
    // It isn't charged
    if ((ctx.r4.u32 & 0xFF) == 0 && objects::Load8(data + game::weapon::kTriggerStates) != kTriggerStateCharged)
        return 0u;
    // Only the first trigger counts: it has to shoot by itself while it is held, and to charge as its second use
    const host::weapon_triggers& trigger = triggers[0];
    return (trigger.behavior == kBehaviorLatchAutofire && trigger.autofire.secondary_action == kSecondaryActionCharge) ? 1u
                                                                                                                       : 0u;
})

// Gives how far a trigger has charged.
//   In:  r3 weapon {+540 its triggers}; r4 which trigger
//   Out: f1 = 0 (not at all) to 1 (fully)
// (name unconfirmed)
H3_REPLACE_FLOAT(8234BC18, weapon_trigger_get_charge_fraction, {
    uint32_t data = objects::ObjectData(ctx, ctx.r3.u32);
    // Our own copy of the weapon's tag. Without it the original decides
    const host::weapon* weapon = WeaponPart(data);
    if (!weapon)
        return std::nullopt;
    float zero = objects::LoadFloat(kRealZero);
    float one = objects::LoadFloat(kRealOne);
    int32_t index = int16_t(uint16_t(ctx.r4.u32));
    const auto& triggers = weapon->new_triggers;
    // No such trigger
    if (triggers.storedCount <= index)
        return zero;
    // What does this trigger do now?
    uint32_t state = data + game::weapon::kTriggerStates + uint32_t(index) * game::weapon::kTriggerStateBytes;
    int8_t value = objects::LoadS8(state);
    if (value == kTriggerStateCharging)
    {
        if (index < 0 || index >= triggers.count)
            return std::nullopt;
        // The counter goes down. How much time is left, in seconds, and which part of the whole is that?
        float counter = float(double(int64_t(objects::LoadS16(state + 4))));
        uint32_t gameTime = objects::TlsSlot(ctx, game::tls::kGameTimeGlobals);
        float elapsed = objects::LoadFloat(gameTime + game::game_time::kSecondsPerTick) * counter;
        return one - elapsed / triggers[index].charging.charging_time;
    }
    if (value == int8_t(kTriggerStateCharged))
        return one;
    return zero;
})

#endif
