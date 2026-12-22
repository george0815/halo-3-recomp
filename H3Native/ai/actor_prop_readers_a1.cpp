// Questions about actors and what they know of others. Nothing in the game changes here.
//
// Structures used:
//   - actor (2700 bytes, TLS 92): +4 type, +20 unit, +24 swarm, +904 vehicle, +912 vehicle whose gun it uses
//   - prop (196 bytes, TLS 144): somebody the actors know of
//   - prop reference (60 bytes, TLS 104): what one actor knows of a prop; +12 the prop, +20 the tracking record
//     (256 bytes, TLS 360), which is only there while the actor knows where it is
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82528238);  // creature_second_list_iterator_next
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

    // Whether the outermost object (go up until there is none above) has one of two flags. No value when the way up
    // doesn't end
    std::optional<bool> RootIsExcluded(const PPCContext& ctx, uint32_t object)
    {
        uint32_t root = kNone;
        // Go up from parent to parent, to the object that isn't attached to anything
        for (uint32_t steps = 0; object != kNone; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            root = object;
            object = Load32(ObjectData(ctx, object) + 16);
        }
        return (Load32(ObjectData(ctx, root) + 4) & (1u << 18 | 1u << 7)) != 0;
    }

    // The weapon in a unit's hands, or NONE
    uint32_t CurrentWeapon(const PPCContext& ctx, uint32_t unit)
    {
        uint32_t data = ObjectData(ctx, unit);
        // Which of the four weapons is in its hand? (-1 for none)
        int32_t slot = LoadS8(data + 602);
        return slot == -1 ? kNone : Load32(data + objects::kUnitWeapons + uint32_t(slot) * 4);
    }

    // What an actor is doing, at one of eight levels (0 the general plan, higher ones the details); or NONE
    int32_t BehaviorAt(uint32_t actor, int32_t depth)
    {
        return depth < 0 || depth >= 8 ? -1 : LoadS16(actor + uint32_t(int32_t(LoadS16(actor + 628 + uint32_t(depth) * 2))) + 116);
    }
}

// Whether an actor has a body that is really in the world (its root object has neither flag 0x40000 nor 0x80).
//   In:  r3 actor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820ADB80, actor_has_free_unit, {
    uint32_t actor = Actor(ctx, ctx.r3.u32), unit = Load32(actor + kActorUnit), swarm = Load32(actor + 24);
    // One body: look at that
    if (unit != kNone)
    {
        std::optional<bool> excluded = RootIsExcluded(ctx, unit);
        if (!excluded)
            return std::nullopt;
        return *excluded ? 0u : 1u;
    }
    // No body at all
    if (swarm == kNone)
        return 0;
    h3::native::GuestFrame frame(ctx, base, 16);
    // A swarm has many: one is enough. Set up a cursor over its members on the stack
    uint32_t iterator = frame.Address(0);
    h3::GuestRef<uint32_t>(iterator) = Load32(objects::DataArrayElement(ctx, kTlsSwarmUnits, swarm, 52) + 24);
    h3::GuestRef<uint32_t>(iterator + 4) = kNone;
    for (uint32_t steps = 0; Call(ctx, base, sub_82528238, iterator) != 0; steps++)
    {
        // Is this member one of those that don't count?
        std::optional<bool> excluded = RootIsExcluded(ctx, Load32(iterator + 4));
        if (!excluded || steps > kMaxChain)
            return std::nullopt;
        if (!*excluded)
            return 1;
    }
    return 0;
})

// Whether an actor's body can turn now.
//   In:  r3 actor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820AE198, actor_unit_can_turn, {
    uint32_t actor = Actor(ctx, ctx.r3.u32), unit = Load32(actor + kActorUnit);
    // Without a body, in a vehicle or with the flag at +825 the answer is always yes
    if (Load8(actor + 825) != 0 || Load32(actor + 904) != kNone || unit == kNone)
        return 1;
    uint32_t header = objects::ObjectHeader(ctx, unit);
    // So it is for anything but a biped
    if (Load8(header + 3) != 0)
        return 1;
    uint32_t data = Load32(header + 12);
    // And unless it is in state 1 of the byte at +1218
    if (Load8(data + 1218) != 1)
        return 1;
    return Load8(data + 154) == 0 && (Load16(data + 1216) & 2) == 0 ? 1u : 0u;
})

// Gives the weapon an actor uses: its vehicle's gun, or the one in its hand.
//   In:  r3 actor {+901 whether it uses the vehicle's}
//   Out: r3 = the weapon, or NONE
// (name unconfirmed)
H3_REPLACE_INT(820AE510, actor_get_current_weapon, {
    uint32_t actor = Actor(ctx, ctx.r3.u32), vehicle = Load32(actor + 912), unit = Load32(actor + kActorUnit);
    uint32_t weapon = Load8(actor + 901) != 0 && vehicle != kNone ? CurrentWeapon(ctx, vehicle) : kNone;
    return weapon != kNone || unit == kNone ? weapon : CurrentWeapon(ctx, unit);
})

// Finds whether a behavior is running. Behaviors contain other behaviors, so several run at once, one in the other.
//   In:  r3 actor {+644 how deep it goes now}; r4 the behavior
//   Out: r3 = how deep it is (0 is the outermost), or -1
// (name unconfirmed)
H3_REPLACE_INT(820AE5E0, actor_find_behavior_depth, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    int32_t last = LoadS16(actor + 644), behavior = int16_t(ctx.r4.u32);
    for (int32_t depth = 0; depth <= last; depth++)
        if (BehaviorAt(actor, depth) == behavior)
            return uint32_t(depth);
    return kNone;
})

// Whether an actor has to think about somebody it knows of.
//   In:  r3 prop reference {+2 state}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820AF7D0, prop_reference_is_relevant, {
    constexpr uint32_t kStates = 0x8272D2B8;  // how much each state matters, 16 bytes for each
    uint32_t prop = Prop(ctx, Load32(ctx.r3.u32 + 12));
    // A table (16 bytes for each state) says how much it matters
    uint32_t state = kStates + uint32_t(int32_t(LoadS8(ctx.r3.u32 + 2))) * 16;
    // Only kind 1 can be left out
    if (Load16(prop + 4) != 1)
        return 1;
    return Load16(state + 6) != 0 && (LoadS16(state + 8) >= 2 || Load8(prop + 45) != 0) ? 1u : 0u;
})

// Gives where an actor thinks that somebody is.
//   In:  r3 prop reference
//   Out: r3 = the position's address: in the tracking record, or without one the last known one in the prop
// (name unconfirmed)
H3_REPLACE_INT(820AF9F0, prop_reference_position, {
    uint32_t state = Load32(ctx.r3.u32 + 20);
    return state != kNone ? PropState(ctx, state) + 4 : Prop(ctx, Load32(ctx.r3.u32 + 12)) + 84;
})

// Whether an actor could aim at somebody it knows of.
//   In:  r3 prop reference
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820AFA48, prop_reference_is_visible_target, {
    uint32_t prop = Prop(ctx, Load32(ctx.r3.u32 + 12));
    // It doesn't know where they are: the prop's flags decide
    if (Load32(ctx.r3.u32 + 20) == kNone)
        return Load8(prop + 45) != 0 && Load8(prop + 43) == 0 ? 1u : 0u;
    // A player has no actor
    uint32_t handle = Load32(prop + 36);
    if (handle == kNone)
        return 1;
    uint32_t actor = Actor(ctx, handle);
    // Not those of type 15, nor those inside a vehicle, unless they use its gun
    return Load16(actor + 4) != 15 && (Load8(actor + 900) == 0 || Load8(actor + 901) != 0) ? 1u : 0u;
})

// Gives the part of the tracking record about how well somebody can be seen (from +116).
//   In:  r3 prop reference
//   Out: r3 = its address, or 0 without a tracking record
// (name unconfirmed)
H3_REPLACE_INT(820AFAF0, prop_reference_get_visibility_record, {
    uint32_t state = Load32(objects::DataArrayElement(ctx, tls::kPropReferences, ctx.r3.u32, 60) + 20);
    if (state == kNone)
        return 0;
    uint32_t address = PropState(ctx, state);
    return address != 0 ? address + 116 : 0u;
})

// Gives how an actor moves.
//   In:  r3 actor {+770 how much it is in combat}
//   Out: r3 = 1 in a vehicle; on foot 3 (calm), 0 (alert) or 2 (in combat)
// (name unconfirmed)
H3_REPLACE_INT(820AFED8, actor_movement_kind, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (Load32(actor + 904) != kNone)
        return 1;
    int32_t level = LoadS16(actor + 770);
    return level <= 1 ? 3u : level >= 4 ? 2u : 0u;
})

// Whether an actor hears an object moving.
//   In:  r3 actor; r4 object; r5 who listens; r6 where the sound is; r7 in which part of the level; r8 passed on
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B15B0, actor_can_hear_object, {
    uint32_t actor = ctx.r3.u32, object = ctx.r4.u32;
    uint32_t listener = ctx.r5.u32, position = ctx.r6.u32, cluster = ctx.r7.u32, last = ctx.r8.u32;
    // Only units make such sounds
    if ((objects::ShiftBit(Load8(objects::ObjectHeader(ctx, object) + 3)) & kUnitTypes) == 0)
        object = kNone;
    h3::native::GuestFrame frame(ctx, base, 64);
    if ((Call(ctx, base, sub_820B16F8, actor) & 0xFF) != 0 || object == kNone)
        return 0;
    uint32_t data = ObjectData(ctx, object), owner = Load32(data + 364), parent = Load32(data + 16);
    // Those of type 15 are never heard
    if (owner != kNone && Load16(Actor(ctx, owner) + 4) == 15)
        return 0;
    // In a vehicle one hears the vehicle (type 1)
    if (parent != kNone && Load8(ObjectData(ctx, parent) + 154) == 1)
        object = parent;
    // Its definition says how loud it is
    uint32_t volume = Load16(objects::RawTagAddress(objects::ObjectDefinition(ctx, object)) + 254);
    ctx.f1.f64 = 1.0;
    return Call(ctx, base, sub_820B17B8, actor, listener, position, cluster, volume, 1u, last);
})
