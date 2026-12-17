// Actors (2700 bytes), their props (196), prop references (60) and the
// 256-byte prop states: conditions and part addresses (docs/ROADMAP.md 6.3 /
// 6.4). Nothing stored; H3_REPLACE_INT (replace.h). Names are guesses
// ("name unconfirmed").

#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82528238);  // object_child_list_next_368_0
PPC_EXTERN_FUNC(sub_820B16F8);  // actor_is_deaf
PPC_EXTERN_FUNC(sub_820B17B8);  // actor_can_hear_sound

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using objects::kNone;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;
    using objects::LoadS8;
    using objects::ObjectData;

    constexpr uint32_t kTlsPropStates = 360;  // 256-byte elements
    constexpr uint32_t kTlsSwarmUnits = 292;  // 52-byte elements (name unconfirmed)
    constexpr uint32_t kActorUnit = 20;
    constexpr uint32_t kUnitTypes = 0x1003;  // biped, vehicle, giant
    constexpr uint32_t kMaxChain = 4096;

    uint32_t Actor(const PPCContext& ctx, uint32_t actor) { return objects::DataArrayElement(ctx, tls::kActors, actor, 2700); }
    uint32_t Prop(const PPCContext& ctx, uint32_t prop) { return objects::DataArrayElement(ctx, tls::kProps, prop, 196); }
    uint32_t PropState(const PPCContext& ctx, uint32_t state) { return objects::DataArrayElement(ctx, kTlsPropStates, state, 256); }

    // Whether bit 18 or 7 of the root's flags (+4) is set; nullopt when the
    // walk up the parents runs away.
    std::optional<bool> RootIsExcluded(const PPCContext& ctx, uint32_t object)
    {
        uint32_t root = kNone;
        for (uint32_t steps = 0; object != kNone; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            root = object;
            object = Load32(ObjectData(ctx, object) + 16);
        }
        return (Load32(ObjectData(ctx, root) + 4) & (1u << 18 | 1u << 7)) != 0;
    }

    // The unit's weapon in its current slot (s8 +602), NONE without one.
    uint32_t CurrentWeapon(const PPCContext& ctx, uint32_t unit)
    {
        uint32_t data = ObjectData(ctx, unit);
        int32_t slot = LoadS8(data + 602);
        return slot == -1 ? kNone : Load32(data + objects::kUnitWeapons + uint32_t(slot) * 4);
    }

    // An actor's behavior at a depth (its s16 +628 a relative offset, the
    // behavior its s16 there + 116); NONE (-1) outside 0 to 7.
    int32_t BehaviorAt(uint32_t actor, int32_t depth)
    {
        return depth < 0 || depth >= 8 ? -1 : LoadS16(actor + uint32_t(int32_t(LoadS16(actor + 628 + uint32_t(depth) * 2))) + 116);
    }
}

// actor_has_free_unit(r3 actor) -> bool: the root of its unit, or of one
// of its swarm's units (+24), has neither flag 18 nor 7.
H3_REPLACE_INT(820ADB80, actor_has_free_unit, {
    uint32_t actor = Actor(ctx, ctx.r3.u32), unit = Load32(actor + kActorUnit), swarm = Load32(actor + 24);
    if (unit != kNone)
    {
        std::optional<bool> excluded = RootIsExcluded(ctx, unit);
        if (!excluded)
            return std::nullopt;
        return *excluded ? 0u : 1u;
    }
    if (swarm == kNone)
        return 0;
    h3::native::GuestFrame frame(ctx, base, 16);
    uint32_t iterator = frame.Address(0);
    h3::GuestRef<uint32_t>(iterator) = Load32(objects::DataArrayElement(ctx, kTlsSwarmUnits, swarm, 52) + 24);
    h3::GuestRef<uint32_t>(iterator + 4) = kNone;
    for (uint32_t steps = 0; Call(ctx, base, sub_82528238, iterator) != 0; steps++)
    {
        std::optional<bool> excluded = RootIsExcluded(ctx, Load32(iterator + 4));
        if (!excluded || steps > kMaxChain)
            return std::nullopt;
        if (!*excluded)
            return 1;
    }
    return 0;
})

// actor_unit_can_turn(r3 actor) -> bool: 0 only for a free biped (no
// +825, no vehicle +904) with +1218 = 1 that has +154 set or bit 1 of the
// u16 +1216.
H3_REPLACE_INT(820AE198, actor_unit_can_turn, {
    uint32_t actor = Actor(ctx, ctx.r3.u32), unit = Load32(actor + kActorUnit);
    if (Load8(actor + 825) != 0 || Load32(actor + 904) != kNone || unit == kNone)
        return 1;
    uint32_t header = objects::ObjectHeader(ctx, unit);
    if (Load8(header + 3) != 0)
        return 1;
    uint32_t data = Load32(header + 12);
    if (Load8(data + 1218) != 1)
        return 1;
    return Load8(data + 154) == 0 && (Load16(data + 1216) & 2) == 0 ? 1u : 0u;
})

// actor_get_current_weapon(r3 actor) -> the weapon of its vehicle (+912,
// when +901 is set), else of its unit, else NONE.
H3_REPLACE_INT(820AE510, actor_get_current_weapon, {
    uint32_t actor = Actor(ctx, ctx.r3.u32), vehicle = Load32(actor + 912), unit = Load32(actor + kActorUnit);
    uint32_t weapon = Load8(actor + 901) != 0 && vehicle != kNone ? CurrentWeapon(ctx, vehicle) : kNone;
    return weapon != kNone || unit == kNone ? weapon : CurrentWeapon(ctx, unit);
})

// actor_find_behavior_depth(r3 actor, r4 s16 behavior) -> its depth among
// the running ones (0 to the s16 +644), -1 for none.
H3_REPLACE_INT(820AE5E0, actor_find_behavior_depth, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    int32_t last = LoadS16(actor + 644), behavior = int16_t(ctx.r4.u32);
    for (int32_t depth = 0; depth <= last; depth++)
        if (BehaviorAt(actor, depth) == behavior)
            return uint32_t(depth);
    return kNone;
})

// prop_reference_is_relevant(r3 reference) -> bool: 1 unless its prop's
// kind (s16 +4) is 1 and the entry of the reference's state (s8 +2) in a
// table of 16 bytes forbids it (u16 +6 is 0, or s16 +8 below 2 while the
// prop's +45 is clear).
H3_REPLACE_INT(820AF7D0, prop_reference_is_relevant, {
    constexpr uint32_t kStates = 0x8272D2B8;  // lis -32141 - 11592
    uint32_t prop = Prop(ctx, Load32(ctx.r3.u32 + 12));
    uint32_t state = kStates + uint32_t(int32_t(LoadS8(ctx.r3.u32 + 2))) * 16;
    if (Load16(prop + 4) != 1)
        return 1;
    return Load16(state + 6) != 0 && (LoadS16(state + 8) >= 2 || Load8(prop + 45) != 0) ? 1u : 0u;
})

// prop_reference_position(r3 reference) -> the address in its state (+20,
// + 4), or in its prop (+12, + 84) without one.
H3_REPLACE_INT(820AF9F0, prop_reference_position, {
    uint32_t state = Load32(ctx.r3.u32 + 20);
    return state != kNone ? PropState(ctx, state) + 4 : Prop(ctx, Load32(ctx.r3.u32 + 12)) + 84;
})

// prop_reference_is_visible_target(r3 reference) -> bool: with a state
// (+20), whether the prop's actor (+36), if any, isn't type 15 nor in a
// vehicle (+900) without +901; without one, the prop's +45 and not +43.
H3_REPLACE_INT(820AFA48, prop_reference_is_visible_target, {
    uint32_t prop = Prop(ctx, Load32(ctx.r3.u32 + 12));
    if (Load32(ctx.r3.u32 + 20) == kNone)
        return Load8(prop + 45) != 0 && Load8(prop + 43) == 0 ? 1u : 0u;
    uint32_t handle = Load32(prop + 36);
    if (handle == kNone)
        return 1;
    uint32_t actor = Actor(ctx, handle);
    return Load16(actor + 4) != 15 && (Load8(actor + 900) == 0 || Load8(actor + 901) != 0) ? 1u : 0u;
})

// prop_reference_state_part_116(r3 reference handle) -> the address in its
// state (+20), 0 without one.
H3_REPLACE_INT(820AFAF0, prop_reference_state_part_116, {
    uint32_t state = Load32(objects::DataArrayElement(ctx, tls::kPropReferences, ctx.r3.u32, 60) + 20);
    if (state == kNone)
        return 0;
    uint32_t address = PropState(ctx, state);
    return address != 0 ? address + 116 : 0u;
})

// actor_movement_kind(r3 actor) -> 1 in a vehicle (+904), else by the s16
// +770: 3 up to 1, 0 for 2 and 3, 2 from 4.
H3_REPLACE_INT(820AFED8, actor_movement_kind, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (Load32(actor + 904) != kNone)
        return 1;
    int32_t level = LoadS16(actor + 770);
    return level <= 1 ? 3u : level >= 4 ? 2u : 0u;
})

// actor_can_hear_object(r3 actor, r4 object, r5 listener, r6 sound
// position, r7 cluster reference, r8 s16) -> actor_can_hear_sound with the
// volume of the unit's (or the vehicle's it is in) definition (u16 +254); 0
// for a deaf actor, no unit, or a unit whose actor (+364) is type 15.
H3_REPLACE_INT(820B15B0, actor_can_hear_object, {
    uint32_t actor = ctx.r3.u32, object = ctx.r4.u32;
    uint32_t listener = ctx.r5.u32, position = ctx.r6.u32, cluster = ctx.r7.u32, last = ctx.r8.u32;
    if ((objects::ShiftBit(Load8(objects::ObjectHeader(ctx, object) + 3)) & kUnitTypes) == 0)
        object = kNone;
    h3::native::GuestFrame frame(ctx, base, 64);
    if ((Call(ctx, base, sub_820B16F8, actor) & 0xFF) != 0 || object == kNone)
        return 0;
    uint32_t data = ObjectData(ctx, object), owner = Load32(data + 364), parent = Load32(data + 16);
    if (owner != kNone && Load16(Actor(ctx, owner) + 4) == 15)
        return 0;
    if (parent != kNone && Load8(ObjectData(ctx, parent) + 154) == 1)
        object = parent;
    uint32_t volume = Load16(objects::RawTagAddress(objects::ObjectDefinition(ctx, object)) + 254);
    ctx.f1.f64 = 1.0;
    return Call(ctx, base, sub_820B17B8, actor, listener, position, cluster, volume, 1u, last);
})
