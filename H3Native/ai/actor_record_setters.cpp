// Small steps of the AI that change an actor, a command script or what an actor knows of others.
//
// Structures used:
//   - actor (2700 bytes, TLS 92): the mind of a computer-controlled character
//   - prop (196 bytes, TLS 144): somebody the actors know of; a "prop reference" (60 bytes, TLS 104) is what one actor
//     knows of it
//   - command script (392 bytes, TLS 148): what the level's script has told an actor to do
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;
    using objects::LoadS8;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kMaximumSteps = 1u << 16;

    constexpr uint32_t kSkippedPosition = 0x8272D278;  // "right where I am", as a place to shoot from
    constexpr uint32_t kNoPosition = 0x8272D274;  // "none", as a place to shoot from
    constexpr uint32_t kNoLocation = 0x8272CFBC;  // "no place"

    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t Element(const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return Load32(objects::TlsSlot(ctx, slot) + kDataOffset) + (index & 0xFFFF) * bytes;
    }
    uint32_t Actor(const PPCContext& ctx, uint32_t actor) { return Element(ctx, tls::kActors, actor, 2700); }

    // Tells a script to do the next thing: what, and when
    void ScriptOrderSet(GuestStores& stores, uint32_t script, uint8_t order, uint32_t time)
    {
        // The first of two orders: when it is switched on it gets kind 2, a time, and three cleared flags
        stores.Store8(script + 302, order);
        if (order != 0)
        {
            stores.Store16(script + 304, 2);
            stores.Store32(script + 308, time);
            stores.Store8(script + 303, 0);
            stores.Store8(script + 300, 0);
            stores.Store8(script + 301, 0);
        }
        // The second one: the same without the flags
        stores.Store8(script + 288, order);
        if (order != 0)
        {
            stores.Store16(script + 292, 2);
            stores.Store32(script + 296, time);
        }
    }
}

// Switches two orders of a command script on or off. See ScriptOrderSet above.
//   In:  r4 script, or NONE; r5 1 or 0; r6 for how long
//   Out: r3 = 2, or as it came without a script
// (name unconfirmed)
H3_REPLACE_STORES(82512EE0, command_script_order_set, {
    if (ctx.r4.u32 == kNone)
        return ctx.r3.u32;
    ScriptOrderSet(stores, Element(ctx, tls::kCommandScripts, ctx.r4.u32, 392), uint8_t(ctx.r5.u32), ctx.r6.u32);
    return 2;
})

// The same, but the orders are done at once.
//   In:  r4 script, or NONE; r5 1 or 0; r6 for how long
//   Out: r3 = 2, or as it came without a script
// (name unconfirmed)
H3_REPLACE_STORES(82513080, command_script_order_start, {
    uint32_t sp = ctx.r1.u32;
    // The original leaves these on the stack: a register it needs, where it returns to, and where the stack was
    stores.Store64(sp - 16, ctx.r31.u64);
    stores.Store32(sp - 8, uint32_t(ctx.lr));
    stores.Store32(sp - 96, sp);
    if (ctx.r4.u32 == kNone)
        return ctx.r3.u32;
    uint32_t script = Element(ctx, tls::kCommandScripts, ctx.r4.u32, 392);
    uint8_t order = uint8_t(ctx.r5.u32);
    ScriptOrderSet(stores, script, order, ctx.r6.u32);
    // Mark them as done, and as no longer waiting
    if (order != 0)
    {
        stores.Store8(script + 300, 1);
        stores.Store8(script + 302, 0);
        stores.Store8(script + 288, 0);
        stores.Store8(script + 301, 1);
    }
    stores.Store8(script + 303, order != 0 ? 1 : 0);
    return 2;
})

// Takes something an actor has said or heard out of its list.
//   In:  r3 owner {+2000 the first entry, +2004 how many}; r4 the entry
//   Out: r3 = 1, or 0 when it isn't in the list
// (name unconfirmed)
H3_REPLACE_STORES(82523CE8, vocalization_unlink, {
    // `link` is the address of the handle that leads to the next entry: first in the owner, then in each entry
    uint32_t link = ctx.r3.u32 + 2000;
    for (uint32_t steps = 0; Load32(link) != kNone; steps++)
    {
        // Too long: the list must be going round in a circle. Let the original function handle it
        if (steps == kMaximumSteps)
            return std::nullopt;
        uint32_t element = Element(ctx, 252, Load32(link), 92);
        if (Load32(link) != ctx.r4.u32)
        {
            link = element + 88;
            continue;
        }
        StoreOverlay memory(stores);
        // Let the one before it lead to the one after it, and count one less
        memory.Store32(link, memory.Load32(element + 88));
        memory.Store16(ctx.r3.u32 + 2004, uint16_t(memory.Load16(ctx.r3.u32 + 2004) - 1));
        return 1;
    }
    return 0;
})

// Asks a flood creature that can change its form to do so, unless something more important was asked before.
//   In:  r3 actor; r4 into which form: 0 (shoots), 1 (tank) or 2 (sneaks); r5 a detail that is passed on; r6 how important;
//        r7 1 = that is its usual form from now on
//   Out: r3 = 1 when it was taken, else 0
// (name unconfirmed)
H3_REPLACE_STORES(8250B430, actor_request_morph, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    // +1170 is how important the present wish is
    if (int32_t(LoadS16(actor + 1170)) > ctx.r6.s32)
        return 0;
    // It is more important, or the same: take the new one
    stores.Store16(actor + 1170, uint16_t(ctx.r6.u32));
    stores.Store8(actor + 1165, uint8_t(ctx.r7.u32));
    stores.Store8(actor + 1166, uint8_t(ctx.r5.u32));
    stores.Store16(actor + 1168, uint16_t(ctx.r4.u32));
    // The form that it goes back to when nothing else is wanted
    if ((ctx.r7.u32 & 0xFF) != 0)
        stores.Store16(actor + 1162, uint16_t(ctx.r4.u32));
    return 1;
})

// Where an actor looks that jumps onto an enemy's vehicle: at the point where it wants to go, if it has one.
//   In:  r3 actor; r4 the behavior's state {+59 whether it has a point, +60 the point}
//   Out: r3 as it came
// (name from the game's own list of behaviors: "vehicle_board")
H3_REPLACE_STORES(82544C30, behavior_vehicle_board_act, {
    StoreOverlay memory(stores);
    uint32_t actor = Actor(ctx, ctx.r3.u32), state = ctx.r4.u32;
    // No point
    if (memory.Load8(state + 59) == 0)
    {
        memory.Store16(actor + 1512, 2);
        memory.Store32(actor + 1516, 2);
        memory.Store8(actor + 1636, 1);
        return ctx.r3.u32;
    }
    // Kind 4 with 5: a point, which follows
    memory.Store16(actor + 1512, 4);
    memory.Store32(actor + 1516, 5);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(actor + 1520 + i, memory.Load32(state + 60 + i));
    return ctx.r3.u32;
})

// Where an actor looks that picks up others with its vehicle. Forgets how often it failed to get somewhere, too.
//   In:  r3 actor
//   Out: r3 as it came
// (name from the game's own list of behaviors: "vehicle_pickup")
H3_REPLACE_STORES(825403F0, behavior_vehicle_pickup_act, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    // How often it failed
    stores.Store16(actor + 2054, 0);
    // What the actor should do next has changed
    stores.Store8(actor + 1636, 1);
    stores.Store8(actor + 1631, 1);
    // Where to look: 4 = where it goes, as important as 2
    stores.Store16(actor + 1512, 4);
    stores.Store32(actor + 1516, 2);
    return ctx.r3.u32;
})

// Turns on an actor's flag at +1662. What it means isn't known.
//   In:  r3 actor
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8253BCC0, actor_byte_1662_set, {
    stores.Store8(Actor(ctx, ctx.r3.u32) + 1662, 1);
    return ctx.r3.u32;
})

// Ends a charge with a vehicle: notes when that was (+1440).
//   In:  r3 actor
//   Out: r3 as it came
// (name from the game's own list of behaviors: "vehicle_charge")
H3_REPLACE_STORES(82530100, behavior_vehicle_charge_end, {
    stores.Store32(Actor(ctx, ctx.r3.u32) + 1440, Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    return ctx.r3.u32;
})

// Remembers the last place where an actor's target was. The last five are kept.
//   In:  r3 actor {+1196 target}
//   Out: r3 = 1, or 0 without a target
// (name from the game's own list of behaviors: "pursuit")
H3_REPLACE_STORES(8253BD58, behavior_pursuit_begin, {
    uint32_t reference = Load32(Actor(ctx, ctx.r3.u32) + 1196);
    if (reference == kNone)
        return 0;
    uint32_t prop = Element(ctx, tls::kProps, Load32(Element(ctx, tls::kPropReferences, reference, 60) + 12), 196);
    // There is no new place
    if (Load32(prop + 80) == Load32(kNoLocation))
        return 1;
    StoreOverlay memory(stores);
    // The five places are used in a circle: +78 is where the next one goes
    uint32_t slot = uint32_t(int32_t(LoadS8(prop + 78)) * 4) + prop + 58;
    memory.Store16(slot, memory.Load16(prop + 80));
    memory.Store16(slot + 2, memory.Load16(prop + 82));
    int32_t next = int8_t(memory.Load8(prop + 78)) + 1, count = int8_t(memory.Load8(prop + 79)) + 1;
    // It is in the list now
    memory.Store16(prop + 80, 0xFFFF);
    memory.Store16(prop + 82, 0xFFFF);
    // After the fifth comes the first again; more than five are never kept
    memory.Store8(prop + 78, uint8_t(next - next / 5 * 5));
    memory.Store8(prop + 79, uint8_t(count > 5 ? 5 : count));
    return 1;
})

// Has a scarab aim at one target and keep that, as soon as it sees it well enough.
//   In:  r3 actor {+1188 flags: 8 = locked on, +1196 target}
//   Out: r3 = -1: it goes on with what it does
// (name from the game's own list of behaviors: "scarab_target_lock")
H3_REPLACE_STORES(82574A00, impulse_scarab_target_lock, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    uint32_t reference = Element(ctx, tls::kPropReferences, Load32(actor + 1196), 60);
    uint32_t prop = Element(ctx, tls::kProps, Load32(reference + 12), 196);
    // The target can't be seen: turn it off
    if (Load8(prop + 45) == 0)
    {
        stores.Store16(actor + 1188, uint16_t(Load16(actor + 1188) & ~8));
        return kNone;
    }
    uint32_t entry = Load32(reference + 20);
    if (entry == kNone)
        return kNone;
    uint32_t element = Load32(objects::TlsSlot(ctx, 360) + kDataOffset) + ((entry << 8) & 0x00FFFF00);
    // It knows very well where the target is (9 or more): lock on. Otherwise leave it as it is
    if (element != 0 && element + 116 != 0 && LoadS16(element + 118) >= 9)
        stores.Store16(actor + 1188, uint16_t(Load16(actor + 1188) | 8));
    return kNone;
})

// Makes a behavior forget the place to shoot from that it had chosen.
//   In:  r4 the behavior's record {+44 the place}; r5 1 to keep some of them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82536B00, behavior_forget_firing_position, {
    uint32_t state = ctx.r4.u32;
    // Keep it when it has no 0x8000 flag, or is the special value for "skipped"
    if ((ctx.r5.u32 & 0xFF) != 0 && ((Load16(state + 46) & 0x8000) == 0 || Load32(state + 44) == Load32(kSkippedPosition)))
        return ctx.r3.u32;
    stores.Store32(state + 44, Load32(kNoPosition));
    return ctx.r3.u32;
})

// Makes a behavior forget somebody, also in the state it shares with others.
//   In:  r4 the behavior's record {+36 the shared state, +52 the target}; r5 whom to forget
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8253A378, state_target_release, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r4.u32, handle = ctx.r5.u32;
    if (memory.Load32(state + 52) == handle)
        memory.Store32(state + 52, kNone);
    // Several actors that do something together have one state for all of them
    uint32_t index = memory.Load32(state + 36);
    if (index == kNone)
        return ctx.r3.u32;
    // (+152 there is the target that they all have)
    uint32_t element = Element(ctx, 180, index, 204);
    if (memory.Load32(element + 152) == handle)
        memory.Store32(element + 152, kNone);
    return ctx.r3.u32;
})

// Tells the table of places to shoot from which two functions it has to use (to hash and to compare its keys).
//   In:  nothing
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(824F7BB8, firing_position_callbacks_set, {
    uint32_t owners = objects::TlsSlot(ctx, tls::kActorFiringPositions);
    stores.Store32(owners + 44, 0x8211C3C0);
    stores.Store32(owners + 48, 0x8211C3D0);
    return ctx.r3.u32;
})
