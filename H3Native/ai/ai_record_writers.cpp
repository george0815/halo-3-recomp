// Small steps of the AI: counting down an actor's timers, adding to lists, and a sorted list ("heap") for finding ways.
//
// A heap is a list in which the smallest is always first, and which can be kept that way with little work: each element
// has two below it that aren't smaller, at twice its place and one after that. The search for ways uses it to always go on
// at the most promising place.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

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
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kSquadBytes = 176;

    // In the game's time: how many ticks a second has, and at which tick we are
    constexpr uint32_t kTimeTicksPerSecond = 4;
    constexpr uint32_t kTimeTicks = 12;

    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealMax = 0x82021694;  // the largest number there is
    constexpr uint32_t kRealMinusMax = 0x82022024;  // the lowest number there is

    constexpr uint32_t kBehaviorStamp = 0x8272DFB8;  // counts up with each new behavior
    constexpr uint32_t kBehaviorTable = 0x8272D358;  // the table of the AI's behaviors, 12 bytes for each: +0 where its description is
    constexpr uint32_t kBehaviorEntryBytes = 12;
    constexpr int32_t kBehaviorCount = 197;

    // What the original function leaves on the stack: its registers from "first" on, and the return address
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    int32_t S16(uint32_t value) { return int16_t(uint16_t(value)); }

    // The places that a search for a way still has to look at, sorted so that the best is on top (a "heap"):
    // for each the node and how good it is; the end of the list; and for each node, where in the heap it is
    constexpr uint32_t kHeapNode = 0x220B6;
    constexpr uint32_t kHeapKeyIndex = 34862;     // (i + 34862) x 4 = 0x220B8 + 4i
    constexpr uint32_t kHeapEnd = 0x220B4;        // where the heap ends
    constexpr uint32_t kHeapNodeBytes = 68;
    constexpr uint32_t kHeapNodePosition = 244;

    // Longest sift walked; past it the original runs.
    constexpr uint32_t kMaxSiftSteps = 64;
}

// Notes for each of the behaviors that an actor has now that it was used in this round.
//   In:  r3 actor {+644 the last one, +628 where the state of each is}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820AE6C8, actor_stamp_behaviors, {
    constexpr uint32_t kActorBehaviorCount = 644;
    constexpr uint32_t kActorBehaviorOffsets = 628;  // (i + 314) x 2
    constexpr uint32_t kBehaviorIndex = 116;
    constexpr uint32_t kBehaviorStampField = 12;
    StoreOverlay memory(stores);
    // Each round has a number
    uint32_t stamp = memory.Load32(kBehaviorStamp) + 1;
    memory.Store32(kBehaviorStamp, stamp);
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    // It has none
    if (memory.Load16(actor + kActorBehaviorCount) >= 0x8000)
        return ctx.r3.u32;
    for (int32_t i = 0;; i = S16(uint32_t(i + 1)))
    {
        int32_t behavior = -1;
        if (i >= 0 && i < 8)
        {
            // Behaviors are inside each other, 8 deep at most. Which one is this?
            int32_t offset = S16(memory.Load16(actor + kActorBehaviorOffsets + uint32_t(i) * 2));
            behavior = S16(memory.Load16(actor + uint32_t(offset) + kBehaviorIndex));
        }
        if (behavior >= 0 && behavior < kBehaviorCount)
        {
            // Note the round in the table of all behaviors
            uint32_t entry = memory.Load32(kBehaviorTable + uint32_t(behavior) * kBehaviorEntryBytes);
            memory.Store32(entry + kBehaviorStampField, stamp);
        }
        if (!(S16(uint32_t(i + 1)) <= S16(memory.Load16(actor + kActorBehaviorCount))))
            break;
    }
    return ctx.r3.u32;
})

// Counts down an actor's timers.
//   In:  r3 actor
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820BF420, actor_update_timers, {
    constexpr uint32_t kActorFlag1316 = 1316;
    constexpr uint32_t kActorTimer1344 = 1344;
    constexpr uint32_t kActorStartTick = 1348;
    constexpr uint32_t kActorEntries = 776;  // (97 + j) x 8
    constexpr uint32_t kActorEntryBits = 816;
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t start = memory.Load32(actor + kActorStartTick);
    memory.Store8(actor + kActorFlag1316, 0);
    // Something that lasts for one second: is it over?
    if (start != objects::kNone)
    {
        uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        int32_t perSecond = S16(memory.Load16(time + kTimeTicksPerSecond));
        int32_t elapsed = int32_t(memory.Load32(time + kTimeTicks) - start);
        // The original leaves its numbers on the stack; so do we
        stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(perSecond)));
        double rate = objects::Single(double(perSecond));
        double rounded = objects::Single(rate + double(objects::LoadFloat(kRealHalf)));  // fadds
        int32_t limit = objects::TruncateToInt32(rounded);
        stores.Store32(ctx.r1.u32 - 16, uint32_t(limit));               // stfiwx
        if (elapsed > limit)
        {
            memory.Store32(actor + kActorTimer1344, objects::kNone);
            memory.Store32(actor + kActorStartTick, objects::kNone);
        }
    }
    // Five things that it remembers for a while: one tick less for each
    for (uint32_t j = 0; j < 5; j++)
    {
        uint32_t entry = actor + kActorEntries + j * 8;
        uint32_t bit = memory.Load32(entry);
        if (bit == objects::kNone)
            continue;
        int32_t count = S16(uint32_t(memory.Load16(entry + 4)) - 1);
        memory.Store16(entry + 4, uint16_t(count));
        if (count > 0)
            continue;
        // Over: clear its bit, too
        memory.Store32(actor + kActorEntryBits, memory.Load32(actor + kActorEntryBits) & ~objects::ShiftBit(bit));
        memory.Store32(entry, objects::kNone);
    }
    return ctx.r3.u32;
})

// Adds a point to a list; 256 at most.
//   In:  r3 list {+2 how many, +4 and +6 how many of certain kinds}; r4 a word; r5 flags; r6 point (x and y); f1 a
//        number
//   Out: r3 = 1, or 0 when it is full
// (name unconfirmed)
H3_REPLACE_STORES(820C9240, actor_point_list_append, {
    constexpr uint32_t kListCount = 2;
    constexpr uint32_t kListBit0Count = 4;
    constexpr uint32_t kListBit3Count = 6;
    constexpr uint32_t kListEntries = 12;
    constexpr uint32_t kEntryBytes = 20;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t list = ctx.r3.u32, flags = ctx.r5.u32, point = ctx.r6.u32;
    StoreOverlay memory(stores);
    // There is room for 256 points
    int32_t count = S16(memory.Load16(list + kListCount));
    if (count == 256)
        return 0;
    // Take the next free entry
    uint32_t entry = list + uint32_t(count) * kEntryBytes + kListEntries;
    memory.Store16(list + kListCount, uint16_t(count + 1));
    // Count those of two kinds
    if (flags & 1)
        memory.Store16(list + kListBit0Count, uint16_t(memory.Load16(list + kListBit0Count) + 1));
    if (flags & 8)
        memory.Store16(list + kListBit3Count, uint16_t(memory.Load16(list + kListBit3Count) + 1));
    // Fill in the new one
    memory.Store16(entry + 0, uint16_t(flags));
    memory.Store32(entry + 4, ctx.r4.u32);
    memory.Store16(entry + 2, 0xFFFF);
    // Where (x and y), and how large
    uint32_t y = memory.Load32(point + 4);
    uint32_t x = memory.Load32(point + 0);
    memory.Store32(entry + 8, objects::FloatRegisterBits(x));
    memory.Store32(entry + 12, objects::FloatRegisterBits(y));
    memory.Store32(entry + 16, objects::SingleBits(ctx.f1.f64));
    return 1;
})

// Prepares a record of 84 bytes for walking along a line in the search for a way.
//   In:  r3 record; r4 where it begins; r6 and r7 map and sector; r8 direction; r9 and r10 more; f1 how far
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820C7CE0, path_line_record_initialize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32;
    // What the original function leaves on the stack
    SaveGprLr(stores, ctx, 22);
    // Read both points first; the record could be in the same place
    uint32_t second[3], first[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        second[i] = objects::Load32(ctx.r8.u32 + 4 * i);
        first[i] = objects::Load32(ctx.r4.u32 + 4 * i);
    }
    stores.Store32(record + 12, objects::SingleBits(ctx.f1.f64));
    stores.Store32(record + 20, ctx.r6.u32);
    stores.Store32(record + 0, first[0]);
    stores.Store32(record + 4, first[1]);
    stores.Store32(record + 8, first[2]);
    // From "nothing" to "everything": a very small and a very large number, so that the first real ones replace them
    stores.Store32(record + 76, objects::FloatRegisterBits(objects::Load32(kRealMinusMax)));
    stores.Store32(record + 16, ctx.r7.u32);
    stores.Store32(record + 80, objects::FloatRegisterBits(objects::Load32(kRealMax)));
    // No results yet
    stores.Store32(record + 24, 0);
    stores.Store16(record + 28, 0);
    stores.Store16(record + 30, 0);
    stores.Store16(record + 32, 0);
    stores.Store16(record + 34, 0);
    stores.Store8(record + 36, 1);
    stores.Store8(record + 37, 1);
    stores.Store8(record + 64, 0);
    // Two boxes or points begin at the same place, the one the caller gives
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(record + 40 + 4 * i, second[i]);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(record + 52 + 4 * i, second[i]);
    // Two more things that the caller gives
    stores.Store32(record + 68, ctx.r9.u32);
    stores.Store32(record + 72, ctx.r10.u32);
    return ctx.r3.u32;
})

// Adds a squad to the list of those that can be given a task.
//   In:  r3 squad; r4 a word; r5 table of tasks (8 bytes each); r6 list (16 bytes each); r7 where it is written how
//        many
//   Out: r3 = 1, or 0 when it can't
// (name unconfirmed)
H3_REPLACE_STORES(8250DF90, squad_candidate_append, {
    constexpr uint32_t kSquad20 = 20;
    constexpr uint32_t kSquad98 = 98;
    constexpr uint32_t kSquad172 = 172;
    // The original leaves its registers on the stack; so do we
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    uint32_t squadHandle = ctx.r3.u32, counter = ctx.r7.u32;
    int32_t count = S16(memory.Load16(counter));
    uint32_t squad = objects::DataArrayElement(ctx, tls::kSquads, squadHandle, kSquadBytes);
    uint32_t out = ctx.r6.u32 + uint32_t(count) * 16;
    // Nobody is left in it
    if (S16(memory.Load16(squad + kSquad20)) <= 0)
        return 0;
    // The task it has now doesn't let it go
    int32_t index = S16(memory.Load16(squad + kSquad98));
    if (index != -1 && memory.Load8(ctx.r5.u32 + uint32_t(index) * 8 + 6) != 0)
        return 0;
    // Fill in the new one
    memory.Store16(out + 0, uint16_t(squadHandle));
    memory.Store16(out + 2, 0xFFFF);
    uint16_t value98 = memory.Load16(squad + kSquad98);
    memory.Store32(out + 8, ctx.r4.u32);
    memory.Store16(counter, uint16_t(count + 1));
    memory.Store16(out + 4, value98);
    memory.Store16(out + 6, memory.Load16(squad + kSquad172));
    return 1;
})

// Moves an element of the heap up to where it belongs, after it was added or has become smaller.
//   In:  r3 heap; r4 place
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82551F78, ai_heap_sift_up, {
    uint32_t heap = ctx.r3.u32;
    // What the original function leaves on the stack
    SaveGprLr(stores, ctx, 27);
    StoreOverlay memory(stores);
    auto nodeAt = [&](int32_t i) { return heap + kHeapNode + uint32_t(i) * 4; };
    auto keyAt = [&](int32_t i) { return heap + (uint32_t(i) + kHeapKeyIndex) * 4; };
    uint32_t position = ctx.r4.u32;  // r4: the full register; stored as its low half
    int32_t start = S16(position);
    // Take it out for now
    uint16_t node = memory.Load16(nodeAt(start));
    uint16_t key = memory.Load16(keyAt(start));
    if (start > 1)
    {
        int32_t ownKey = S16(key);
        for (uint32_t steps = 0;; steps++)
        {
            if (steps > kMaxSiftSteps)
                return std::nullopt;
            int32_t here = S16(position);
            // The one above is at half its place
            int32_t parent = S16(uint32_t(here >> 1));
            uint16_t parentKey = memory.Load16(keyAt(parent));
            uint16_t parentNode = memory.Load16(nodeAt(parent));
            // That one isn't larger: it stays here
            if (!(ownKey < S16(parentKey)))
                break;
            // Else that one moves down, and is told where it is now
            memory.Store16(nodeAt(here), parentNode);
            memory.Store16(keyAt(here), parentKey);
            memory.Store16(heap + uint32_t(S16(parentNode)) * kHeapNodeBytes + kHeapNodePosition, uint16_t(position));
            position = uint32_t(here >> 1);  // r6: srawi of the s16
            if (!(parent > 1))
                break;
        }
    }
    // Put it in here
    int32_t at = S16(position);
    memory.Store16(nodeAt(at), node);
    memory.Store16(keyAt(at), key);
    memory.Store16(heap + uint32_t(S16(node)) * kHeapNodeBytes + kHeapNodePosition, uint16_t(position));
    return ctx.r3.u32;
})

// Moves the first element of the heap down to where it belongs, after the smallest was taken out.
//   In:  r3 heap; r4 not used
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82552058, ai_heap_sift_down, {
    uint32_t heap = ctx.r3.u32;
    // What the original function leaves on the stack
    SaveGprLr(stores, ctx, 22);
    stores.Store16(ctx.r1.u32 + 30, uint16_t(ctx.r4.u32));
    StoreOverlay memory(stores);
    auto nodeAt = [&](int32_t i) { return heap + kHeapNode + uint32_t(i) * 4; };
    auto keyAt = [&](int32_t i) { return heap + (uint32_t(i) + kHeapKeyIndex) * 4; };
    // Take it out for now
    uint16_t rootNode = memory.Load16(nodeAt(1));  // r26
    uint16_t rootKey = memory.Load16(keyAt(1));    // r25
    uint32_t position = 1;                         // r4
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxSiftSteps)
            return std::nullopt;
        int32_t end = S16(memory.Load16(heap + kHeapEnd));
        int32_t here = S16(position);
        int32_t best = here;          // r5
        uint16_t bestNode = rootNode;  // r6
        uint16_t bestKey = rootKey;    // r9
        // Which is the smallest: this one, or one of the two below it?
        for (int32_t j = 0; j < 2; j++)
        {
            int32_t child = S16(uint32_t(here * 2 + j));
            if (child >= end)
                break;
            uint16_t childKey = memory.Load16(keyAt(child));
            if (S16(childKey) < S16(bestKey))
            {
                best = child;
                bestKey = childKey;
                bestNode = memory.Load16(nodeAt(child));
            }
        }
        // This one: it stays here
        if (best == here)
            break;
        // Else the smaller one moves up, and is told where it is now
        memory.Store16(nodeAt(here), bestNode);
        memory.Store16(keyAt(here), bestKey);
        memory.Store16(heap + uint32_t(S16(bestNode)) * kHeapNodeBytes + kHeapNodePosition, uint16_t(position));
        position = uint32_t(best);
    }
    // Put it in here
    int32_t at = S16(position);
    memory.Store16(nodeAt(at), rootNode);
    memory.Store16(keyAt(at), rootKey);
    memory.Store16(heap + uint32_t(S16(rootNode)) * kHeapNodeBytes + kHeapNodePosition, uint16_t(position));
    return ctx.r3.u32;
})
