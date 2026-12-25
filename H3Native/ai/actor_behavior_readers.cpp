// Whether an actor's behaviors want to start, go on or end.
//
// An "actor" is the mind of a computer-controlled character; its body is a "unit". A "behavior" is one thing it can
// be busy with, such as following a leader or fleeing. The game asks two kinds of questions here:
//   - priority: does the actor want to do this now? The answer is 3 (yes) or 0 (no)
//   - result: is a running behavior finished? The answer is -2 (go on) or -1 (done), or the number
//     of the behavior that follows. The other way round than one would think: -1 is "none", so a new one is chosen
//
// Structures used:
//   - actor (2700 bytes, TLS 92): +20 its unit, +108 its clump (a group of actors near each other), +822 whether it
//     may act freely, +904 its vehicle, +1196 its target
//   - prop reference (60 bytes, TLS 104): what the actor knows of somebody; +20 leads to the tracking record
//     (256 bytes, TLS 360)
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820C82C0);  // actor_slot_iterator_next

namespace
{
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // Reads an 8-bit number that can be below 0
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t Element(const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return Load32(objects::TlsSlot(ctx, slot) + 68) + (index & 0xFFFF) * bytes;
    }
    // The data of the actor that r3 names (2700 bytes each)
    uint32_t Actor(const PPCContext& ctx) { return Element(ctx, tls::kActors, ctx.r3.u32, 2700); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
    // What is known about where the enemy went (256 bytes), for something that an actor knows about; or 0
    uint32_t Perception(const PPCContext& ctx, uint32_t reference)
    {
        // The lower 16 bits of a handle are the index; << 8 multiplies it by the size of a record, 256
        uint32_t known = Load32(reference + 20);
        return known == kNone ? 0 : Load32(objects::TlsSlot(ctx, 360) + 68) + ((known << 8) & 0x00FFFF00);
    }
    // The actor's target (+1196), as its prop reference, 0 without one.
    uint32_t Target(const PPCContext& ctx)
    {
        // NONE means that the actor has no target at the moment
        uint32_t target = Load32(Actor(ctx) + 1196);
        return target == kNone ? 0 : Element(ctx, tls::kPropReferences, target, 60);
    }
    // What a biped is doing (standing, walking...). The object says at +358 how far into its data this part
    // begins
    uint32_t BipedState(uint32_t data) { return Load32(data + uint32_t(Short(data + 358))); }

    constexpr uint32_t kDone = kNone, kGoOn = uint32_t(-2);
}

// Whether an actor wants to walk its patrol: that is activity 1, which it has from its place in the level or a script.
//   In:  r3 actor {+1352 activity}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "patrol")
H3_REPLACE_INT(82537E88, behavior_patrol_wants, { return Load16(Actor(ctx) + 1352) == 1 ? 3u : 0u; })

// Whether an actor wants to look around after a fight: only if it is the last one of its group.
//   In:  r3 actor {+108 clump, a group of actors near each other}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "postcombat")
H3_REPLACE_INT(82539630, behavior_postcombat_wants, {
    // It has a group, may act, and the group's count of members (+60) is 1
    uint32_t actor = Actor(ctx), group = Load32(actor + 108);
    return group != kNone && Load8(actor + 822) != 0 && Load16(Element(ctx, 160, group, 264) + 60) == 1 ? 3u : 0u;
})

// Whether an actor that is on its way into a vehicle goes on with that.
//   In:  r3 actor
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "enter_vehicle")
H3_REPLACE_INT(8253E790, behavior_enter_vehicle_check, {
    // All of these have to be true: it isn't in a vehicle yet (+904), it has chosen one and a seat (+1360 to +1376),
    // and flag 8 is off
    uint32_t actor = Actor(ctx);
    bool stillWants = Load32(actor + 904) == kNone && Load16(actor + 1374) != 0xFFFF && Load32(actor + 1360) != kNone
        && Load32(actor + 1364) != kNone && Load16(actor + 1376) == 3 && (Load32(actor + 1720) & 8) == 0;
    return stillWants ? kGoOn : kDone;
})

// Whether an actor in a vehicle wants to fight: its target has to be somebody it knows well and who isn't in a vehicle.
//   In:  r3 actor
//   Out: r3 = 3 when so, else 0
// (name from the game's own list of behaviors: "vehicle_fight")
H3_REPLACE_INT(82540450, behavior_vehicle_fight_wants, {
    // No target, or it knows too little about it (+29 is how much, 2 is enough)
    uint32_t target = Target(ctx);
    if (target == 0 || Byte(target + 29) < 2)
        return 0;
    // +176 of the record is the target's vehicle
    uint32_t record = Perception(ctx, target);
    return record != 0 && Load32(record + 176) != kNone ? 0u : 3u;
})

// Whether an actor goes on walking about: as long as it may act freely.
//   In:  r3 actor {+822 it may act freely}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "wander behavior")
H3_REPLACE_INT(82540CC8, behavior_wander_check, { return Load8(Actor(ctx) + 822) != 0 ? kGoOn : kDone; })

// Whether an actor wants to help turn over a vehicle: it does if it has joined others who do that.
//   In:  r3 actor
//   Out: r3 = 3 when it has, else 0
// (name from the game's own list of behaviors: "vehicle_flip")
H3_REPLACE_INT(82541688, behavior_vehicle_flip_wants, {
    GuestFrame buffer(ctx, base, 32);
    // Go through the orders that it shares with others: the actor, no order yet (0xFFFF), and the behavior
    h3::GuestRef<uint32_t>(buffer.Address(0)) = ctx.r3.u32;
    h3::GuestRef<uint16_t>(buffer.Address(4)) = 0xFFFF;
    h3::GuestRef<uint16_t>(buffer.Address(6)) = behaviors::kVehicleFlip;
    h3::GuestRef<uint8_t>(buffer.Address(8)) = 0;
    // One step is enough: we only want to know whether there is any
    return Call(ctx, base, sub_820C82C0, buffer.Address(0)) != 0 ? 3u : 0u;
})

// Whether an actor is stuck: it has failed to get somewhere more than five times.
//   In:  r3 actor {+2054 how often it failed}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "cure_isolation")
H3_REPLACE_INT(82547390, behavior_cure_isolation_wants, { return Short(Actor(ctx) + 2054) > 5 ? 3u : 0u; })

// Whether an actor goes on with a posture (a pose that it holds): as long as its body is in state 9.
//   In:  r3 actor
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "posture")
H3_REPLACE_INT(82547E50, behavior_posture_check, {
    uint32_t unit = Load32(Actor(ctx) + 20);
    // Can't be right: let the original function handle it
    if (unit == kNone)
        return std::nullopt;
    return BipedState(Data(ctx, unit)) == 9 ? kGoOn : kDone;
})

// Whether something is in the list of a squad. The list is linked: each entry has the handle of the next one.
//   In:  r3 squad (176 bytes; +112 the first entry); r4 the entry to look for
//   Out: r3 = 1 when it is there, else 0
// (name unconfirmed)
H3_REPLACE_INT(8254E998, record_has_prop, {
    // The first entry
    uint32_t entry = Load32(Element(ctx, 132, ctx.r3.u32, 176) + 112);
    for (uint32_t steps = 0; entry != kNone; steps++)
    {
        if (entry == ctx.r4.u32)
            return 1;
        // Too long: the list must be going round in a circle. Let the original function handle it
        if (steps > 0x1000)
            return std::nullopt;
        // On to the next. Each entry of the list has 36 bytes
        entry = Load32(Element(ctx, 324, entry, 36) + 16);
    }
    return 0;
})

// Which actor belongs to an object.
//   In:  r3 object
//   Out: r3 = the actor of a unit, or the one a certain free object (kind 11) belongs to, else NONE
// (name unconfirmed)
H3_REPLACE_INT(82553738, object_get_actor, {
    if (ctx.r3.u32 == kNone)
        return kNone;
    // What kind of object is it?
    uint32_t data = Data(ctx, ctx.r3.u32), kind = uint32_t(Byte(data + 154));
    // A unit (4099 has the bits of all unit types) knows its actor
    if ((objects::ShiftBit(kind) & 4099) != 0)
        return Load32(data + 364);
    // Kind 11 has a part (+374 says where) with its owner in it, if it isn't held by anything (+368)
    return kind == 11 && Load32(data + 368) == 0 ? Load32(data + uint32_t(Short(data + 374)) + 4) : kNone;
})

// Finds which of an actor's three slots holds a command.
//   In:  r3 actor; r4 command
//   Out: r3 = the slot's address (8 bytes each, from +1028), or 0
// (name unconfirmed)
H3_REPLACE_INT(82567EC8, actor_command_slot_find, {
    uint32_t slot = Actor(ctx) + 1028;
    for (uint32_t i = 0; i < 3; i++, slot += 8)
        // Flag 2 says that the slot is in use
        if ((Load16(slot + 6) & 2) != 0 && Load32(slot) == ctx.r4.u32)
            return slot;
    return 0;
})

// Whether an actor has to shake off a flood parasite that sits on it: both of the lowest flags of its body at +21 are on.
//   In:  r3 actor
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "eject parasite")
H3_REPLACE_INT(82569B40, behavior_eject_parasite_wants, {
    // It needs a body, and that has to be a biped (type 0)
    uint32_t unit = Load32(Actor(ctx) + 20);
    if (unit == kNone || Load8(Header(ctx, unit) + 3) != 0)
        return 0;
    return (Load8(Data(ctx, unit) + 21) & 3) == 3 ? 3u : 0u;
})

// Whether the actor knows where its target is (there is a tracking record).
//   In:  r3 actor
//   Out: r3 = 3 when so, else 0
// (name unconfirmed)
H3_REPLACE_INT(825722D0, actor_perceived_target_priority_get, {
    // A target alone isn't enough; there has to be a record of it as well
    uint32_t target = Target(ctx);
    return target != 0 && Perception(ctx, target) != 0 ? 3u : 0u;
})
