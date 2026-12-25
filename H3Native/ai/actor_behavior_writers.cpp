// Small steps of the actors' behaviors. They change an actor, or the record a running behavior keeps.
//
// An "actor" is the mind of a computer-controlled character (2700 bytes, TLS 92). A "behavior" is one thing it can be
// busy with; r4 is the behavior's record. Many functions here are asked every tick how it goes, and answer -2 (still
// running), -1 (finished) or the number of the behavior to go on with.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::kNone;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;

    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kPropReferenceBytes = 60;  // TLS 104 "prop_ref"
    constexpr uint32_t kTls180Bytes = 204;        // TLS 180 (array not named yet)

    constexpr uint32_t kBehaviorTable = 0x8272D358;  // the table of the AI's behaviors, 12 bytes for each: +0 where its description is
    constexpr uint32_t kFleeDescription = 0x8272D748;  // where the description of flee (behavior 84) is
    constexpr uint32_t kCowerDescription = 0x8272D754;  // where the description of cower (behavior 85) is
    constexpr uint32_t kSignalValue = 0x8272DFB4;  // "no behavior"
    constexpr uint32_t kRecordFill = 0x8272D274;  // "none", as a place to shoot from

    // A longer list can't be right (it may go round in a circle): then the original function handles it
    constexpr uint32_t kMaxChain = 4096;

    constexpr uint32_t kStatusDone = 0xFFFFFFFF;     // li r3,-1
    constexpr uint32_t kStatusRunning = 0xFFFFFFFE;  // li r3,-2

    uint32_t Actor(const PPCContext& ctx, uint32_t actor) { return objects::DataArrayElement(ctx, tls::kActors, actor, kActorBytes); }

    void Watch(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }

    // Puts a fixed value at +8 of a structure. "pointer" is where the game keeps that structure's address
    void Signal(GuestStores& stores, Run run, uint32_t pointer)
    {
        uint32_t target = Load32(pointer) + 8;
        uint32_t value = Load32(kSignalValue);
        Watch(stores, run, target, 4);
        stores.Store32(target, value);
    }
}

// Whether an actor goes on cowering in front of something frightening. When it has done that for long enough, it tries
// an ambush instead.
//   In:  r3 actor {+1204 what frightens it}; r4 the behavior's state {+38 ticks left}
//   Out: r3 = 96 (ambush), -2 (go on) or -1 (over)
// (name from the game's own list of behaviors: "cower")
H3_REPLACE_STORES(82532160, behavior_cower_check, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (Load32(actor + 1204) == kNone)
        return kStatusDone;
    if (LoadS16(ctx.r4.u32 + 38) > 0)
        return kStatusRunning;
    // Time is up: mark this behavior as one that isn't chosen again at once
    Signal(stores, run, kCowerDescription);
    return behaviors::kAmbush;
})

// Where an actor looks that waits to attack together with others: at its target, unless it is on its way.
//   In:  r3 actor {+1512, +1516 where to look, +1828 how it stands with its way, +1836 whether it has one}
//   Out: r3 as it came
// (name from the game's own list of behaviors: "engage_sync")
H3_REPLACE_STORES(82532EE0, behavior_engage_sync_act, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    // On its way: it looks where it goes
    if (Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1)
        return ctx.r3.u32;
    stores.Store16(actor + 1512, 4);
    stores.Store32(actor + 1516, 2);
    return ctx.r3.u32;
})

// Whether an actor goes on running away: until it has arrived, or can't go any further.
//   In:  r4 the behavior's state {+53, +54 it is over, for one reason or the other}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "flee")
H3_REPLACE_STORES(82534778, behavior_flee_check, {
    uint32_t state = ctx.r4.u32;
    if (Load8(state + 53) == 0 && Load8(state + 54) == 0)
        return kStatusRunning;
    // Mark this behavior as one that isn't chosen again at once
    Signal(stores, run, kFleeDescription);
    return kStatusDone;
})

// Whether an actor goes on with its retreat: as long as there is something to run away from.
//   In:  r3 actor {+1204 what frightens it}; r4 the behavior's state {+40 the same, from the beginning}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "retreat")
H3_REPLACE_STORES(8253A9E0, behavior_retreat_check, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    // It is still afraid of something
    if (Load32(actor + 1204) != kNone)
        return kStatusRunning;
    uint32_t value = Load32(ctx.r4.u32 + 40);
    if (value == kNone)
        return kStatusDone;
    stores.Store32(actor + 1204, value);
    return kStatusRunning;
})

// Where an actor looks that waits to search together with others: at its target, or where that was.
//   In:  r3 actor
//   Out: r3 as it came; +1512 = 4, +1516 = 2
// (name from the game's own list of behaviors: "search_sync")
H3_REPLACE_STORES(8253B1A0, behavior_search_sync_act, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    stores.Store16(actor + 1512, 4);
    stores.Store32(actor + 1516, 2);
    return ctx.r3.u32;
})

// How an actor walks about while it fights: turns on three of its flags (+1625, +1626, +1631).
//   In:  r3 actor
//   Out: r3 as it came
// (name from the game's own list of behaviors: "wander behavior")
H3_REPLACE_STORES(82540C98, behavior_wander_act, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    stores.Store8(actor + 1625, 1);
    stores.Store8(actor + 1626, 1);
    stores.Store8(actor + 1631, 1);
    return ctx.r3.u32;
})

// Whether an actor goes on getting ready: counts down the ticks that this takes.
//   In:  r4 the behavior's state {+36 ticks left}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "ready")
H3_REPLACE_STORES(82541120, behavior_ready_check, {
    uint32_t state = ctx.r4.u32;
    int16_t value = int16_t(uint16_t(Load16(state + 36) - 1));
    stores.Store16(state + 36, uint16_t(value));
    return value > 0 ? kStatusRunning : kStatusDone;
})

// Begins to avoid an enemy or a danger.
//   In:  r3 actor; r4 the behavior's state {+36 a count, 0 now, +40 where the actor looks at the moment}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "avoid")
H3_REPLACE_STORES(8252B8A0, behavior_avoid_begin, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    uint32_t state = ctx.r4.u32;
    // The overlay lets us read back what we have just stored, as the original would
    StoreOverlay memory(stores);
    memory.Store16(state + 36, 0);
    // Three numbers: x, y and z
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(state + 40 + i, memory.Load32(actor + 940 + i));
    return 1;
})

// Has the creatures of a swarm scatter: action 6.
//   In:  r3 actor that leads the swarm {+1196 target}
//   Out: r3 as it came; +1664 the action, +1665 = 2, +1668 the target
// (name from the game's own list of behaviors: "scatter")
H3_REPLACE_STORES(82570930, behavior_scatter_act, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    // Whom it is about
    uint32_t value = Load32(actor + 1196);
    stores.Store8(actor + 1664, 6);
    stores.Store8(actor + 1665, 2);
    stores.Store32(actor + 1668, value);
    return ctx.r3.u32;
})

// Has the creatures of a swarm attack: action 1. The rest is like behavior_scatter_act.
// (name from the game's own list of behaviors: "swarm_attack")
H3_REPLACE_STORES(825709D8, behavior_swarm_attack_act, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    // Whom it is about
    uint32_t value = Load32(actor + 1196);
    stores.Store8(actor + 1664, 1);
    stores.Store8(actor + 1665, 2);
    stores.Store32(actor + 1668, value);
    return ctx.r3.u32;
})

// Has the creatures of a swarm help others to attack: action 3. The rest is like behavior_scatter_act.
// (name from the game's own list of behaviors: "support_attack")
H3_REPLACE_STORES(82570BA8, behavior_support_attack_act, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    // Whom it is about
    uint32_t value = Load32(actor + 1196);
    stores.Store8(actor + 1665, 2);
    stores.Store8(actor + 1664, 3);
    stores.Store32(actor + 1668, value);
    return ctx.r3.u32;
})

// Goes over all that an actor knows of others, and resets those records that are in state 3.
//   In:  r3 actor {+100 the first record}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(825637A0, actor_prop_refs_clear_state_3, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    // The overlay lets us read back what we have just stored: in a list that goes round in a circle, that matters
    StoreOverlay memory(stores);
    // The records are a linked list: each has the handle of the next one at +36
    uint32_t next = memory.Load32(actor + 100);
    for (uint32_t steps = 0; next != kNone; steps++)
    {
        // Too long: they must be going round in a circle. Let the original function handle it
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t reference = objects::DataArrayElement(ctx, tls::kPropReferences, next, kPropReferenceBytes);
        uint8_t state = memory.Load8(reference + 6);
        next = memory.Load32(reference + 36);
        // 0xFF means that it has no state
        if (state == 3)
        {
            memory.Store8(reference + 6, 0xFF);
            memory.Store8(reference + 7, 0);
        }
    }
    return ctx.r3.u32;
})

// Empties an actor's list of four small records (6 bytes each) and sets the number before it to 3.
//   In:  r3 actor
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(825622D8, actor_recent_values_reset, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    StoreOverlay memory(stores);
    memory.Store16(actor + 1462, 3);
    // What an empty one looks like is in the game's data
    for (uint32_t i = 0; i < 4; i++)
        memory.Store32(actor + 1466 + 6 * i, memory.Load32(kRecordFill));
    return ctx.r3.u32;
})

// One of the rules by which an AI character rates the places where it could stand and shoot (firing positions): 2.5 points more
// for those with a certain mark.
//   In:  r4 the choice {+2269 whether this rule counts}; r5 how many places; r6 the places {136 bytes each: +88 points, +102 the
//        mark}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8255F160, firing_positions_marked_score, {
    using objects::Single;
    using objects::SingleBits;
    // This rule isn't on
    if (Load8(ctx.r4.u32 + 2269) == 0)
        return ctx.r3.u32;
    int32_t count = int16_t(uint16_t(ctx.r5.u32));
    if (count <= 0)
        return ctx.r3.u32;
    double points = double(objects::LoadFloat(0x82022C0C));
    uint32_t place = ctx.r6.u32 + 88;
    for (int32_t i = 0; i < count; i++, place += 136)
    {
        // Only those with the mark (+102 in the place, as this begins at +88)
        if (Load16(place + 14) == 0)
            continue;
        double value = Single(double(objects::LoadFloat(place)) + points);
        stores.Store32(place, SingleBits(value));
    }
    return ctx.r3.u32;
})

// Gives the smallest and the largest number that a behavior allows, if it has such a range.
//   In:  r3 behavior; r4 and r5 where to put them, or 0
//   Out: r3 = 1 when it has one, else 0
// (name unconfirmed)
H3_REPLACE_STORES(82559620, ai_behavior_table_get_range, {
    int32_t index = int16_t(uint16_t(ctx.r3.u32));
    // The table has 12 bytes for each behavior; the first word leads to its record
    uint32_t record = Load32(kBehaviorTable + uint32_t(index) * 12);
    int32_t kind = LoadS16(record + 2);
    // Only kinds 1 and 2 have a range
    if (kind != 2 && kind != 1)
        return 0;
    if (Load8(record + 64) == 0)
        return 0;
    // The overlay lets us read back what we have just stored: both addresses could be the same
    StoreOverlay memory(stores);
    if (ctx.r4.u32 != 0)
    {
        Watch(stores, run, ctx.r4.u32, 2);
        memory.Store16(ctx.r4.u32, memory.Load16(record + 104));
    }
    if (ctx.r5.u32 != 0)
    {
        Watch(stores, run, ctx.r5.u32, 2);
        memory.Store16(ctx.r5.u32, memory.Load16(record + 106));
    }
    return 1;
})

// Whether a joint behavior (several actors doing something together) can go on.
//   In:  r4 record {+42 which part this actor has}; r5 joint state (204 bytes)
//   Out: r3 = 0 when it can't, else 1; the record's +40 = the joint state's mode
// (name unconfirmed)
H3_REPLACE_STORES(82558478, actor_joint_behavior_can_continue, {
    uint32_t state = ctx.r4.u32;
    uint32_t element = objects::DataArrayElement(ctx, 180, ctx.r5.u32, kTls180Bytes);
    int32_t mode = objects::LoadS8(element + 128);
    uint32_t result = 1;
    // It is ending, or has ended
    if (mode == 3 || mode == 2)
        result = 0;
    // This actor's own part (12 bytes each) is over
    else if (Load32(element + 132) == 1)
    {
        int32_t slot = LoadS16(state + 42);
        if (Load16(element + uint32_t(slot) * 12 + 8) == 2)
            result = 0;
    }
    stores.Store16(state + 40, uint16_t(mode));
    return result;
})

// Whether an actor goes on obeying the level's script: as long as it has a command script.
//   In:  r3 actor {+2692 command script}; r4 the behavior's state {+41 it is over}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "obey")
H3_REPLACE_STORES(820B6BD0, behavior_obey_check, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    if (Load32(actor + 2692) != kNone)
        return kStatusRunning;
    stores.Store8(ctx.r4.u32 + 41, 1);
    return kStatusDone;
})

// Turns two of an actor's flags on or off together: 4 of +1720 and 1 of +2616.
//   In:  r3 actor; r4 1 or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820BBEE0, actor_set_flags_1720_2616, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    bool set = (ctx.r4.u32 & 0xFF) != 0;
    uint32_t flags = Load32(actor + 1720);
    // `|` turns a flag on, `& ~` turns it off; the others stay as they are
    stores.Store32(actor + 1720, set ? (flags | 4) : (flags & ~4u));
    flags = Load32(actor + 2616);
    stores.Store32(actor + 2616, set ? (flags | 1) : (flags & ~1u));
    return ctx.r3.u32;
})

// Begins to attack: the actor forgets the firing positions that it has had lately (see actor_recent_values_reset).
//   In:  r3 actor; r4 the behavior's state {+36 cleared}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "engage")
H3_REPLACE_STORES(820CA7B8, behavior_engage_begin, {
    uint32_t sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // The original leaves these on the stack: where it returns to, and where the stack was
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    memory.Store16(actor + 1462, 3);
    // What an empty one looks like is in the game's data
    for (uint32_t i = 0; i < 4; i++)
        memory.Store32(actor + 1466 + 6 * i, memory.Load32(kRecordFill));
    memory.Store8(ctx.r4.u32 + 36, 0);
    return 1u;
})
