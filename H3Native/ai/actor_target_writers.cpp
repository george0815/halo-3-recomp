// What an actor makes of its target: does it see it, search for it, or has it lost it? And whose turn it is for work that
// is too much for all actors in each tick.
//
// What an actor knows about somebody is a prop reference (60 bytes). What its whole group knows is a prop (196 bytes). If
// it follows somebody closely there is a larger record, too (256 bytes).
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kElements = 68;         // data array: the elements
    constexpr uint32_t kTlsActors = 92;        // 2700-byte actors
    constexpr uint32_t kTlsPropRefs = 104;     // 60-byte prop references
    constexpr uint32_t kTlsAiGlobals = 112;    // AI globals
    constexpr uint32_t kTlsProps = 144;        // 196-byte props
    constexpr uint32_t kTlsObjects = 168;      // 16-byte object headers (+3 type, +12 data)
    constexpr uint32_t kTlsGameTime = 188;     // +8 seconds per tick, +12 the tick
    constexpr uint32_t kTlsPropTargets = 360;  // 256-byte prop targets (+116 the state record)

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealTwelve = 0x8202B100;  // 12.0
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kOwnerCheckTable = 0x820239EF;  // a byte in that table (20 bytes for each entry)

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // The list of slots belongs to the thread
    uint32_t Array(const StoreOverlay& memory, uint32_t tls, uint32_t slot) { return memory.Load32(memory.Load32(tls + slot) + kElements); }

    uint32_t Element(const StoreOverlay& memory, uint32_t tls, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Array(memory, tls, slot) + (handle & 0xFFFF) * size;
    }

    // What the actor remembers of its enemy, or 0
    uint32_t TargetElement(const StoreOverlay& memory, uint32_t tls, uint32_t reference)
    {
        uint32_t target = memory.Load32(reference + 20);
        // There is none
        if (target == kNone)
            return 0;
        // The lower half of a handle is the number; 256 bytes each
        return Array(memory, tls, kTlsPropTargets) + ((target << 8) & 0x00FFFF00);
    }

    // What is known about the enemy: the actor's own memory of it, or else what all actors know. (The code of
    // prop_reference_get_target_record)
    uint32_t TargetRecord(const StoreOverlay& memory, uint32_t tls, uint32_t reference)
    {
        // Its own, if there is one, else that of the group
        if (memory.Load32(reference + 20) != kNone)
            return TargetElement(memory, tls, reference) + 4;
        return Element(memory, tls, kTlsProps, memory.Load32(reference + 12), 196) + 84;
    }

    // The part of that memory that says what the enemy is doing, or 0
    uint32_t TargetState(const StoreOverlay& memory, uint32_t tls, uint32_t reference)
    {
        uint32_t element = TargetElement(memory, tls, reference);
        // The state begins at +116
        return element != 0 ? element + 116 : 0;
    }

    // At which level (0 to 7) an actor does something in particular, or -1. (The code of
    // actor_find_slot_with_key)
    int32_t ActorFindSlot(const StoreOverlay& memory, uint32_t tls, uint32_t handle, int32_t key)
    {
        uint32_t actor = Element(memory, tls, kTlsActors, handle, 2700);
        int32_t count = int16_t(memory.Load16(actor + 644));
        // Behaviors are inside each other, 8 deep at most
        for (int32_t i = 0; i <= count; i++)
        {
            int32_t slot = -1;
            if (i < 8)
            {
                // Where in the actor is the state of this one? It begins with the behavior's number
                int32_t offset = int16_t(memory.Load16(actor + uint32_t(314 + i) * 2));
                slot = int16_t(memory.Load16(actor + uint32_t(offset) + 116));
            }
            if (slot == int32_t(int16_t(key)))
                return i;
        }
        return -1;
    }

    // Whether an actor is ready to fight: not just getting up, climbing, or the like. (The code that the original
    // calls for this)
    uint32_t ActorActive(const StoreOverlay& memory, uint32_t tls, uint32_t handle)
    {
        uint32_t actor = Element(memory, tls, kTlsActors, handle, 2700);
        // A flag, or it sits in a vehicle
        if (memory.Load8(actor + 825) != 0 || memory.Load32(actor + 904) != kNone)
            return 1;
        uint32_t object = memory.Load32(actor + 20);
        if (object == kNone)
            return 1;
        // Not a biped
        uint32_t header = Array(memory, tls, kTlsObjects) + ((object << 4) & 0x000FFFF0);
        if (memory.Load8(header + 3) != 0)
            return 1;
        uint32_t data = memory.Load32(header + 12);
        // It isn't walking on the ground
        if (memory.Load8(data + 1218) != 1)
            return 1;
        if (memory.Load8(data + 154) != 0)
            return 0;
        return ((~uint32_t(int32_t(int16_t(memory.Load16(data + 1216))))) >> 1) & 1;
    }

    // From ticks to seconds: the number of ticks, times how long one is. The original keeps the number on the
    // stack on the way; so do we
    double TicksToSeconds(StoreOverlay& memory, uint32_t tls, uint32_t frame, int64_t ticks)
    {
        // The original leaves the number on the stack; so do we
        cseries::StoreRegister(memory, frame + 80, uint64_t(ticks));
        // Ticks times seconds per tick
        return Single(Real(memory, memory.Load32(tls + kTlsGameTime) + 8) * Single(double(ticks)));
    }
}

// Decides in what state an actor's relation to its target is, 0 to 13: from "nothing" (0), dead (1), somebody else
// takes care (2), searching (3 to 6), seen at a distance (7, 8), up to very near (12).
//   In:  r3 owner; r4 kind of weapon; r5 prop reference
//   Out: r3 = state
// (name unconfirmed)
H3_REPLACE_STORES(82563C90, prop_reference_state_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t owner = ctx.r3.u32, reference = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 112;
    int32_t index = ctx.r4.s32;
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t record = TargetState(memory, tls, reference);
    // The state is noted if there is a record for it
    auto finish = [&](uint32_t state) -> uint32_t {
        if (record != 0)
            memory.Store16(record + 2, uint16_t(state));
        return state;
    };
    // How well does it know where the target is? 0 not at all
    int32_t kind = int8_t(memory.Load8(reference + 28));
    if (kind == 0)
        return finish(0);
    // Only enemies count
    int32_t mode = int8_t(memory.Load8(reference + 2));
    if (mode != 1 && mode != 6)
        return finish(0);
    // It is dead
    if (memory.Load8(TargetRecord(memory, tls, reference) + 100) != 0)
        return finish(1);
    if (memory.Load8(reference + 6) == 3)
        return finish(13);
    // It sees the target
    if (kind >= 1 && kind <= 2)
    {
        bool other = false;
        // Is the target itself an actor that is busy with somebody else?
        if (index > 0 && memory.Load8(kOwnerCheckTable + uint32_t(index) * 20) != 0)
        {
            // Who is the target? A prop has 196 bytes, and names its actor at +36
            uint32_t props = Array(memory, tls, kTlsProps);
            uint32_t actor = memory.Load32(props + (memory.Load32(reference + 12) & 0xFFFF) * 196 + 36);
            if (actor != kNone)
            {
                other = true;
                // And whom does that one have as its target?
                uint32_t held = memory.Load32(Element(memory, tls, kTlsActors, actor, 2700) + 1196);
                if (held != kNone)
                {
                    // It is this actor itself: then it isn't busy with somebody else
                    uint32_t heldReference = Element(memory, tls, kTlsPropRefs, held, 60);
                    if (memory.Load32(props + (memory.Load32(heldReference + 12) & 0xFFFF) * 196 + 36) == owner)
                        other = false;
                }
            }
        }
        if (other)
            return finish(2);
        // How far is it? Less than 2, less than 12, or more
        double distance = Real(memory, reference + 52);
        if (distance < Real(memory, kRealTwo))
            return finish(12);
        uint32_t state = distance < Real(memory, kRealTwelve) ? 8 : 7;
        if (record == 0)
            return state;
        // Something in between: the target hides or was seen just now
        int32_t recordKind = int8_t(memory.Load8(record + 52));
        if (recordKind > 2)
            return finish(state);
        if (memory.Load8(TargetRecord(memory, tls, reference) + 104) == 0)
            return finish(9);
        return finish(recordKind > 1 ? 10 : 11);
    }
    if (kind < 3)
        return finish(0);
    if (record == 0)
        return 3u;
    // It doesn't see the target. Has the search begun, or has it been given up?
    int32_t flags = int16_t(memory.Load16(record));
    if ((flags & 0x10) != 0)
        return finish(3);
    if ((flags & 0x40) != 0)
        return finish(4);
    uint32_t time = memory.Load32(tls + kTlsGameTime);
    // How long ago did it lose it? In the first second it still counts as almost seen
    int32_t elapsed = int32_t(memory.Load32(time + 12) - memory.Load32(record + 16));
    double seconds = TicksToSeconds(memory, tls, frame, int64_t(elapsed));
    if (seconds < Real(memory, kRealOne) && int16_t(memory.Load16(record + 2)) >= 6)
        return finish(6);
    return finish(5);
})

// Gives by how much an actor aims beside its target on purpose, for example at the ground in front of it.
//   In:  r3 actor; r4 where to put the vector
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_STORES(8211BA70, actor_target_offset_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t handle = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32;
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 112, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t actor = Element(memory, tls, kTlsActors, handle, 2700);
    // In what state is it with its target? It has to see it (more than 7)
    int32_t level = 0;
    uint32_t held = memory.Load32(actor + 1196);
    if (held != kNone)
    {
        uint32_t state = TargetState(memory, tls, Element(memory, tls, kTlsPropRefs, held, 60));
        if (state != 0)
            level = int16_t(memory.Load16(state + 2));
    }
    if (level <= 7)
        return 0u;
    // And behavior 25 has to be one of those it has now
    if (ActorFindSlot(memory, tls, handle, 25) == -1)
        return 0u;
    // The time for it is over
    if (int16_t(memory.Load16(actor + 2342)) <= 0)
        return 0u;
    uint32_t y = memory.Load32(actor + 2396), x = memory.Load32(actor + 2392), z = memory.Load32(actor + 2400);
    memory.Store32(out + 4, y);
    memory.Store32(out + 0, x);
    memory.Store32(out + 8, z);
    // Is it more than 0 long? By Pythagoras, but without the root
    double fy = Real(memory, out + 4), fx = Real(memory, out + 0), fz = Real(memory, out + 8);
    double squared = Single(fy * fy);
    squared = Single(fx * fx + squared);
    squared = Single(fz * fz + squared);
    return squared > Real(memory, kRealZero) ? 1u : 0u;
})

// Decides which actor may do certain costly work in this tick. In each tick only one may, the one that has waited
// longest; but no one more often than every half second. There are two kinds of such work.
//   In:  r3 actor {+62 and +64 how long it has waited, +60 and +61 whether it is its turn}
//   Out: r3 = 1 when it does something at all, else 0
// (name unconfirmed)
H3_REPLACE_STORES(82504330, actor_activity_counters_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t handle = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 112;
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t actor = Element(memory, tls, kTlsActors, handle, 2700);
    // One tick more
    uint16_t first = uint16_t(memory.Load16(actor + 62) + 1);
    uint16_t second = uint16_t(memory.Load16(actor + 64) + 1);
    memory.Store16(actor + 64, second);
    memory.Store16(actor + 62, first);
    uint32_t active = ActorActive(memory, tls, handle);
    double half = Real(memory, kRealHalf);
    uint8_t flag = 0;
    if ((active & 0xFF) != 0)
    {
        // In the AI's globals it says whether somebody had their turn already, and how long the longest had waited
        // in the tick before
        uint32_t globals = memory.Load32(tls + kTlsAiGlobals);
        bool raised = false;
        if (memory.Load8(globals + 10) == 0 && int16_t(first) > int16_t(memory.Load16(globals + 6)) &&
            TicksToSeconds(memory, tls, frame, int16_t(first)) > half)
        {
            memory.Store16(actor + 62, 0);
            memory.Store8(globals + 10, 1);
            flag = 1;
            raised = true;
        }
        // Not its turn: note the longest time for the next tick
        if (!raised && int16_t(memory.Load16(actor + 62)) > int16_t(memory.Load16(globals + 8)))
            memory.Store16(globals + 8, memory.Load16(actor + 62));
    }
    memory.Store8(actor + 60, flag);
    // The same for the second kind
    uint32_t globals = memory.Load32(tls + kTlsAiGlobals);
    if (memory.Load8(globals + 16) == 0)
    {
        // Did this actor wait the longest, and for more than half a second? Then it is its turn
        int32_t count = int16_t(memory.Load16(actor + 64));
        if (count > int16_t(memory.Load16(globals + 12)) && TicksToSeconds(memory, tls, frame, count) > half)
        {
            memory.Store16(actor + 64, 0);
            memory.Store8(globals + 16, 1);
            memory.Store8(actor + 61, 1);
            return active;
        }
    }
    // No: remember the longest time that anybody has waited
    uint16_t now = memory.Load16(actor + 64);
    if (int16_t(now) > int16_t(memory.Load16(globals + 14)))
        memory.Store16(globals + 14, now);
    memory.Store8(actor + 61, 0);
    return active;
})
