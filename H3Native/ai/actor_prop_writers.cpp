// Actors and what they know about others. A "prop" is somebody as a whole group (a clump) knows them; a "prop reference"
// is what a single actor knows about them.
//
// Actors have 2700 bytes each, prop references 60, props 196.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kDataOffset = 68;     // data array: the elements
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kPropReferenceBytes = 60;
    constexpr uint32_t kPropBytes = 196;
    constexpr uint32_t kTlsPropTargets = 360; // data array, 256-byte elements (+116 the record 82552D78 clears)

    constexpr uint32_t kRealTwenty = 0x82032900;  // 20.0
    constexpr uint32_t kRealTen = 0x82022850;  // 10.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealSevenAndHalf = 0x8202A320;  // 7.5
    constexpr uint32_t kActorWord1488Reset = 0x8272D274;  // "none", as a place to shoot from

    uint32_t Element(const StoreOverlay& memory, const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return memory.Load32(memory.Load32(memory.Load32(ctx.r13.u32) + slot) + kDataOffset) + (index & 0xFFFF) * bytes;
    }
    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t Element(const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return objects::Load32(objects::TlsSlot(ctx, slot) + kDataOffset) + (index & 0xFFFF) * bytes;
    }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
}

// Lets an actor aim at its target and shoot as it likes.
//   In:  r3 actor
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8252CDD8, actor_reset_firing_state_full, {
    StoreOverlay memory(stores);
    uint32_t actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    memory.Store16(actor + 1512, 4);
    memory.Store32(actor + 1516, 2);
    actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    // While it walks along a way it can also look elsewhere
    if (memory.Load8(actor + 1836) != 0 && memory.Load16(actor + 1828) == 1)
        memory.Store8(actor + 1567, 1);
    memory.Store8(actor + 1627, 1);
    memory.Store8(actor + 1636, 1);
    memory.Store8(actor + 1630, 1);
    memory.Store16(actor + 1406, 0);
    return ctx.r3.u32;
})

namespace
{
    // Takes an entry out of its list. The code is that of prop_link_unlink
    void PropLinkUnlink(StoreOverlay& memory, const PPCContext& ctx, uint32_t link)
    {
        // Who points to it from in front? The prop itself when it is the first, else the one before
        uint32_t next = memory.Load32(link + 48);
        if (next == objects::kNone)
        {
            uint32_t prop = Element(memory, ctx, tls::kProps, memory.Load32(link + 12), kPropBytes);
            memory.Store32(prop + 32, memory.Load32(link + 44));
        }
        else
        {
            uint32_t reference = Element(memory, ctx, tls::kPropReferences, next, kPropReferenceBytes);
            memory.Store32(reference + 44, memory.Load32(link + 44));
        }
        // And the one behind
        uint32_t previous = memory.Load32(link + 44);
        if (previous != objects::kNone)
        {
            uint32_t reference = Element(memory, ctx, tls::kPropReferences, previous, kPropReferenceBytes);
            memory.Store32(reference + 48, memory.Load32(link + 48));
        }
        // It is in no list any more
        memory.Store32(link + 12, objects::kNone);
        memory.Store32(link + 48, objects::kNone);
        memory.Store32(link + 44, objects::kNone);
    }
}

// Takes a prop reference (what an actor knows about somebody) out of the list of all that know the same one.
//   In:  r3 prop reference {+12 prop, +44 next, +48 previous}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(825575D8, prop_link_unlink, {
    StoreOverlay memory(stores);
    PropLinkUnlink(memory, ctx, ctx.r3.u32);
    return ctx.r3.u32;
})

// Takes an actor out of its clump. What it knows about others isn't shared with that clump any more.
//   In:  r3 clump; r4 actor
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82555490, actor_remove_from_group, {
    constexpr uint32_t kTlsGroups = 160;
    constexpr uint32_t kMaxChain = 4096;
    uint32_t actorHandle = ctx.r4.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    h3::native::cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 96, sp);
    uint32_t group = Element(memory, ctx, kTlsGroups, ctx.r3.u32, 264);
    uint32_t link = group + 32;
    if (memory.Load32(link) == objects::kNone)
        return ctx.r3.u32;
    uint32_t actor = 0;
    // The actors of a clump form a list. Find who points to this one
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t handle = memory.Load32(link);
        actor = Element(memory, ctx, tls::kActors, handle, kActorBytes);
        if (handle == actorHandle)
            break;
        link = actor + 112;
        if (memory.Load32(link) == objects::kNone)
            return ctx.r3.u32;
    }
    // Let that one point to the next
    memory.Store32(link, memory.Load32(actor + 112));
    memory.Store32(actor + 108, objects::kNone);
    uint32_t result = ctx.r3.u32;
    // Then go through all it knows
    uint32_t reference = memory.Load32(Element(memory, ctx, tls::kActors, actorHandle, kActorBytes) + 100);
    for (uint32_t steps = 0; reference != objects::kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t element = Element(memory, ctx, tls::kPropReferences, reference, kPropReferenceBytes);
        // Note the next one first: taking this one out of the list clears its link
        reference = memory.Load32(element + 36);
        PropLinkUnlink(memory, ctx, element);
        result = element;
    }
    // One less in the group
    memory.Store16(group + 16, uint16_t(memory.Load16(group + 16) - 1));
    return result;
})

// Whether an actor has to do something first that it was told to (to answer an order with a gesture, for example).
//   In:  r3 actor {+1168 state, +1170 how long still}
//   Out: r3 = 3 when it does, else 0
// (name unconfirmed)
H3_REPLACE_STORES(82571B68, actor_pending_action_update, {
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    // -1: nothing is waiting
    int32_t state = objects::LoadS16(actor + 1168);
    if (state == -1)
        return 0;
    if (objects::Load8(actor + 60) == 0)
        return 0;
    if (uint32_t(state) < 2)
        return 3;
    if (uint32_t(state) != 2)
        return 0;
    // Still some time left
    if (objects::LoadS16(actor + 1170) >= 1)
        return 3;
    StoreOverlay memory(stores);
    if (memory.Load8(actor + 1165) != 0)
        memory.Store8(actor + 1164, 1);
    actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    // It is over: forget it
    memory.Store16(actor + 1168, 0xFFFF);
    memory.Store16(actor + 1170, 0xFFFF);
    memory.Store8(actor + 1165, 0);
    memory.Store8(actor + 1166, 0);
    return 0;
})

// Lets an actor remember whom it has had as a target, and when. Four at most; the oldest is forgotten.
//   In:  r3 actor; r4 target
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(825689B8, actor_recent_target_remember, {
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t target = ctx.r4.u32;
    int32_t best = 0x7FFFFFFF;
    int32_t slot = -1;
    for (int32_t i = 0; i < 4; i++)
    {
        // It knows them already
        if (objects::Load32(actor + 1076 + 8 * uint32_t(i)) == target)
        {
            slot = i;
            break;
        }
        // Else remember the one that was noted the longest time ago: it has to make room
        int32_t tick = int32_t(objects::Load32(actor + 1080 + 8 * uint32_t(i)));
        if (tick < best)
        {
            best = tick;
            slot = i;
        }
    }
    // Write down whom it knows, and since which tick
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    StoreOverlay memory(stores);
    uint32_t at = actor + uint32_t(slot) * 8;
    memory.Store32(at + 1076, target);
    memory.Store32(at + 1080, memory.Load32(time + 12));
    return ctx.r3.u32;
})

// Lets an actor go on searching for its target for a while longer, when it has found nothing at one place.
//   In:  r4 actor's state; r5 the search, or 0
//   Out: r3 = 1 when it may go on, else 0
// (name unconfirmed)
H3_REPLACE_STORES(82561490, actor_search_timer_advance, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t actor = ctx.r4.u32, search = ctx.r5.u32;
    StoreOverlay memory(stores);
    if (memory.Load8(actor + 1816) != 0)
    {
        // Without a common search: only for itself
        if (search == 0)
        {
            memory.Store32(actor + 1920, SingleBits(Single(Real(memory, actor + 1920) + Real(memory, kRealTwenty))));
            return 1;
        }
        // How many places has it looked at? Each gives it less time
        uint32_t kind = uint32_t(int32_t(int16_t(memory.Load16(search + 8))));
        double step = Real(memory, kRealZero);
        if (kind < 1)
            step = Real(memory, kRealTwenty);
        else if (kind == 1)
            step = Real(memory, kRealTen);
        else
        {
            // More than that: if it is too far from where it began, the search is over. Compare the squares: that saves
            // a square root
            double f0 = Single(Real(memory, actor + 1820) - Real(memory, kRealSevenAndHalf));
            bool mark = true;
            if (!(f0 < step))
            {
                f0 = Single(f0 * f0);
                if (!(Real(memory, search + 48) > f0))
                    mark = false;
            }
            if (mark)
            {
                // Note that in the search
                memory.Store8(search + 77, 1);
                if (memory.Load8(actor + 20) == 0)
                    memory.Store8(search + 76, 0);
            }
        }
        // Add this step to the way it has gone so far
        memory.Store32(search + 88, SingleBits(Single(Real(memory, search + 88) + step)));
    }
    if (search == 0)
        return 1;
    return memory.Load8(search + 76);
})

// Whether an actor's behavior should begin, by how well it sees its target.
//   In:  r3 actor; r4 behavior's settings; r5 behavior's state
//   Out: r3 = 5 begin, -1 no, -2 not now
// (name unconfirmed)
H3_REPLACE_STORES(82533408, actor_behavior_check_prop_reference, {
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t reference = objects::Load32(actor + 1196);
    if (reference == objects::kNone)
        return objects::kNone;
    uint32_t state = ctx.r5.u32;
    uint32_t prop = Element(ctx, tls::kPropReferences, reference, kPropReferenceBytes);
    // A script has ordered it
    if (objects::Load8(ctx.r4.u32 + 40) != 0)
    {
        stores.Store8(state + 37, 1);
        stores.Store16(state + 40, 2);
        stores.Store8(state + 38, 1);
        stores.Store8(state + 36, 1);
        return 5;
    }
    // The upper four bits say how well it sees the target
    int32_t nibble = int32_t((uint32_t(objects::Load8(prop + 30)) << 24) & 0xF0000000u);
    if (nibble >= 0x20000000)
        return uint32_t(-2);
    if (objects::Load32(actor + 1488) == objects::Load32(kActorWord1488Reset))
        return objects::kNone;
    if (objects::Load8(actor + 1836) != 0 && objects::Load16(actor + 1828) == 1)
        return uint32_t(-2);
    return objects::kNone;
})

// Lets an actor forget some of what it had noted about somebody whom it follows closely.
//   In:  r3 prop reference; r4 1 also clear some flags
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82552D78, prop_reference_clear_target, {
    StoreOverlay memory(stores);
    uint32_t reference = Element(memory, ctx, tls::kPropReferences, ctx.r3.u32, kPropReferenceBytes);
    uint32_t target = memory.Load32(reference + 20);
    if (target != objects::kNone)
    {
        uint32_t record = Element(memory, ctx, kTlsPropTargets, target, 256);
        // The original asks this, too, although it is always so
        if (record != 0 && record + 116 != 0)
        {
            // Empty this part of the record, and keep only the flags that say what kind it is
            record += 116;
            uint32_t flags = uint32_t(int32_t(int16_t(memory.Load16(record + 0))));
            memory.Store16(record + 76, 0);
            memory.Store16(record + 106, 0);
            memory.Store16(record + 100, 0);
            flags = (flags & ~0x7Fu) | 6;
            memory.Store16(record + 0, uint16_t(flags));
        }
    }
    // The caller can ask to forget some flags of what the actor knows, too
    if ((ctx.r4.u32 & 0xFF) != 0)
    {
        uint32_t prop = Element(memory, ctx, tls::kProps, memory.Load32(reference + 12), kPropBytes);
        uint32_t flags = uint32_t(int32_t(int16_t(memory.Load16(prop + 48)))) & ~0xEu;
        memory.Store16(prop + 48, uint16_t(flags));
    }
    // In any case these two counters begin again
    uint32_t prop = Element(memory, ctx, tls::kProps, memory.Load32(reference + 12), kPropBytes);
    memory.Store8(prop + 78, 0);
    memory.Store8(prop + 79, 0);
    return ctx.r3.u32;
})

// Changes how much an actor's target counts as "seen", in each tick: up at once, down slowly.
//   In:  r3 prop reference; r4 state {+52 kind, +64 the number, 0 to 1}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82563F78, prop_reference_level_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kLevelThree = 0x82022518;  // 0.3
    constexpr uint32_t kLevelTwo = 0x82022514;  // 0.6
    constexpr uint32_t kLevelOther = 0x82022510;  // 0.8
    constexpr uint32_t kKeep = 0x82000BCC;  // 0.995
    constexpr uint32_t kBlend = 0x82000BD0;  // 0.004999995
    StoreOverlay memory(stores);
    uint32_t reference = ctx.r3.u32, state = ctx.r4.u32, sp = ctx.r1.u32;
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    uint32_t prop = Element(memory, ctx, tls::kProps, memory.Load32(reference + 12), kPropBytes);
    uint32_t zeroBits = objects::FloatRegisterBits(objects::Load32(kRealZero));
    if (memory.Load8(prop + 43) == 0)
    {
        memory.Store32(state + 64, zeroBits);
        return reference;
    }
    uint32_t target = memory.Load32(reference + 20);
    // If the actor follows them closely there is an own record, else what the clump knows
    uint32_t record = target != objects::kNone
        ? memory.Load32(memory.Load32(memory.Load32(ctx.r13.u32) + kTlsPropTargets) + kDataOffset) + ((target << 8) & 0x00FFFF00) + 4
        : prop + 84;
    if (memory.Load8(record + 100) != 0)
    {
        memory.Store32(state + 64, zeroBits);
        return record;
    }
    if (Real(memory, state + 64) > Real(memory, kRealOne))
        memory.Store32(state + 64, objects::FloatRegisterBits(objects::Load32(kRealOne)));
    // Where to? It depends on how well it sees them, and on the kind
    uint32_t levelAt = kRealOne;
    // In state 3 it is always the highest level
    if (memory.Load8(reference + 6) != 3)
    {
        // The upper four bits say how well the actor sees them. Below 2: it doesn't see them
        int32_t nibble = int32_t((uint32_t(memory.Load8(reference + 30)) << 24) & 0xF0000000);
        int32_t kind = int8_t(memory.Load8(state + 52));
        if (nibble < 0x20000000 || kind == 4)
            levelAt = kRealZero;
        // It does see it: the limit depends on what kind of record this is
        else if (kind == 3)
            levelAt = kLevelThree;
        else if (kind == 2)
            levelAt = kLevelTwo;
        else
            levelAt = kLevelOther;
    }
    // Down: half a percent of the way in each tick
    double level = Real(memory, levelAt);
    double current = Real(memory, state + 64);
    if (level < current)
    {
        double blended = Single(level * Real(memory, kBlend));
        memory.Store32(state + 64, SingleBits(current * Real(memory, kKeep) + blended));
        return record;
    }
    memory.Store32(state + 64, objects::FloatRegisterBits(memory.Load32(levelAt)));
    return record;
})
