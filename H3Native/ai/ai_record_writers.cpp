// Small steps of the AI: counting down an actor's timers, adding to lists, and a sorted list ("heap") for finding ways.
//
// A heap is a list in which the smallest is always first, and which can be kept that way with little work: each element
// has two below it that aren't smaller, at twice its place and one after that. The search for ways uses it to always go on
// at the most promising place.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRealMinusMax = 0x82022024;  // the lowest number there is

    constexpr uint32_t kBehaviorStamp = 0x8272DFB8;  // counts up with each new behavior
}

// Notes for each of the behaviors that an actor has now that it was used in this round.
//   In:  r3 actor {+628 where the state of each is {+116 which behavior}, +644 the number of the last one}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820AE6C8, actor_stamp_behaviors, {
    const uint32_t actorId = ctx.r3.u32;
    constexpr int32_t kLevels = 8, kBehaviors = 197;
    constexpr uint32_t kEntryBytes = 12;
    const uint32_t actor = Actor(ctx, actorId), round = Load32(kBehaviorStamp) + 1;
    Store32(kBehaviorStamp, round);
    // Behaviors are inside each other, 8 deep at most
    for (int32_t i = 0; i < kLevels && i <= Short(actor + 644); i++)
    {
        const int32_t behavior = Short(actor + SignedShort(actor + 628 + uint32_t(i) * 2) + 116);
        if (behavior >= 0 && behavior < kBehaviors)
            Store32(Load32(kBehaviorTable + uint32_t(behavior) * kEntryBytes) + 12, round);
    }
    return actorId;
})

// Counts down an actor's timers.
//   In:  r3 actor {+776 five things that it remembers for a while {which one, +4 for how many ticks}, +816 one bit for each kind, +1316, +1344
//          something that lasts for a second, +1348 since when}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820BF420, actor_update_timers, {
    const uint32_t actorId = ctx.r3.u32;
    constexpr uint32_t kPlaces = 5, kPlaceBytes = 8;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = Actor(ctx, actorId), since = Load32(actor + 1348);
    Store8(actor + 1316, 0);
    if (since != kNone)
    {
        // Is the second over?
        const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals), perSecond = SignedShort(time + 4);
        const uint32_t ticks = ToWhole(Single(ToReal(perSecond) + Real(kHalf)));
        // The original leaves both numbers on the stack; so do we
        Store64(ctx.r1.u32 - 16, uint64_t(ticks) << 32 | perSecond);
        if (int32_t(Load32(time + 12) - since) > int32_t(ticks))
        {
            Store32(actor + 1344, kNone);
            Store32(actor + 1348, kNone);
        }
    }
    for (uint32_t i = 0; i < kPlaces; i++)
    {
        const uint32_t place = actor + 776 + i * kPlaceBytes;
        if (Load32(place) == kNone)
            continue;
        Store16(place + 4, Load16(place + 4) - 1);
        if (Short(place + 4) > 0)
            continue;
        // Over: clear its bit, too
        Store32(actor + 816, Load32(actor + 816) & ~ShiftBit(Load32(place)));
        Store32(place, kNone);
    }
    return actorId;
})

// Adds an obstacle to a list; 256 at most.
//   In:  r3 list {+2 how many, +4 how many may be skipped, +6 how many can be destroyed, +12 the obstacles, 20 bytes each {bits, +4 the
//        object, +8 x and y, +16 how large}}; r4 the object, or -1; r5 bits (what is noted about obstacles in types/way_links.h); r6 point
//        (x and y); f1 how large it is
//   Out: r3 = 1, or 0 when it is full
// (name unconfirmed)
H3_REPLACE_INT(820C9240, actor_point_list_append, {
    const uint32_t list = ctx.r3.u32, object = ctx.r4.u32, flags = ctx.r5.u32, point = ctx.r6.u32;
    constexpr uint32_t kMost = 256, kPointBytes = 20;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t number = SignedShort(list + 2), place = list + 12 + number * kPointBytes;
    if (number == kMost)
        return 0;
    // Count it, and also those that may be skipped and those that can be destroyed
    Store16(list + 2, number + 1);
    if ((flags & 1) != 0)
        Store16(list + 4, Load16(list + 4) + 1);
    if ((flags & 8) != 0)
        Store16(list + 6, Load16(list + 6) + 1);
    // Then the obstacle itself. What the NONE at +2 is for isn't known
    Store16(place, flags);
    Store16(place + 2, kNone);
    Store32(place + 4, object);
    const double x = Real(point), y = Real(point + 4);
    StoreFloat(place + 8, x);
    StoreFloat(place + 12, y);
    StoreFloat(place + 16, ctx.f1.f64);
    return 1;
})

// Prepares a record of 84 bytes for walking along a line in the search for a way.
//   In:  r3 record {position, +12 how far, +16 settings, +20 what the character can do, .., +40 the way's direction, +52 where it looks, ..,
//        +68 and +72 objects that don't count, +76 and +80 between which heights}; r4 where it begins; r6 what the character can do about
//        obstacles, one bit each (obstacles in types/way_links.h); r7 the settings of the search; r8 the way's direction; r9 and r10 two
//        objects that don't count, or -1; f1 how far
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820C7CE0, path_line_record_initialize, {
    const uint32_t record = ctx.r3.u32, position = ctx.r4.u32, abilities = ctx.r6.u32, settings = ctx.r7.u32, direction = ctx.r8.u32,
                   ignored = ctx.r9.u32, alsoIgnored = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Read both first; the record could be in the same place
    uint32_t begin[3], way[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        begin[i] = Load32(position + i * 4);
        way[i] = Load32(direction + i * 4);
    }
    // It begins there. As long as nothing else is known, the character also looks in the direction of the way
    for (uint32_t i = 0; i < 3; i++)
    {
        Store32(record + i * 4, begin[i]);
        Store32(record + 40 + i * 4, way[i]);
        Store32(record + 52 + i * 4, way[i]);
    }
    StoreFloat(record + 12, ctx.f1.f64);
    Store32(record + 16, settings);
    Store32(record + 20, abilities);
    // No results yet
    Store32(record + 24, 0);
    for (uint32_t at = 28; at < 36; at += 2)
        Store16(record + at, 0);
    Store8(record + 36, 1);
    Store8(record + 37, 1);
    Store8(record + 64, 0);
    Store32(record + 68, ignored);
    Store32(record + 72, alsoIgnored);
    // It may go at any height: from a very small to a very large number
    StoreFloat(record + 76, Real(kRealMinusMax));
    StoreFloat(record + 80, Real(kLargest));
    return record;
})

// Adds a squad to the list of those that can be given a task.
//   In:  r3 squad {+20 how many are left, +98 its task, +172}; r4 a word; r5 table of tasks (8 bytes each, +6 it doesn't let squads go); r6
//          list (16 bytes each); r7 where it is written how many
//   Out: r3 = 1, or 0 when it can't
// (name unconfirmed)
H3_REPLACE_INT(8250DF90, squad_candidate_append, {
    const uint32_t squadId = ctx.r3.u32, word = ctx.r4.u32, tasks = ctx.r5.u32, list = ctx.r6.u32, howMany = ctx.r7.u32;
    constexpr uint32_t kSquadBytes = 176, kTaskBytes = 8, kEntryBytes = 16;
    const uint32_t squad = TlsElement(ctx, tls::kSquads, squadId, kSquadBytes), task = SignedShort(squad + 98);
    // Nobody is left in it, or the task that it has now doesn't let it go
    if (Short(squad + 20) <= 0 || (task != kNone && Load8(tasks + task * kTaskBytes + 6) != 0))
        return 0;
    const uint32_t number = SignedShort(howMany), entry = list + number * kEntryBytes;
    // Note the squad, the word, and what the squad does now
    Store16(entry, squadId);
    Store16(entry + 2, kNone);
    Store32(entry + 8, word);
    Store16(howMany, number + 1);
    Store16(entry + 4, Load16(squad + 98));
    Store16(entry + 6, Load16(squad + 172));
    return 1;
})

namespace
{
    // The search for a way keeps the places that it still has to look at sorted so that the best is on top (a "heap"). A place in the
    // heap, from 1 on: 4 bytes {the node, +2 how far (the smaller the better)}
    uint32_t HeapPlace(uint32_t search, int32_t at)
    {
        return search + 0x220B6 + uint32_t(at) * 4;
    }
    int32_t HowFar(uint32_t search, int32_t at)
    {
        return Short(HeapPlace(search, at) + 2);
    }

    // Puts a node there. The nodes themselves (68 bytes each) know where in the heap they are
    void PutNode(uint32_t search, int32_t at, uint32_t node, uint32_t howFar)
    {
        Store16(HeapPlace(search, at), node);
        Store16(HeapPlace(search, at) + 2, howFar);
        Store16(search + 244 + Signed16(node) * 68, uint32_t(at));
    }
}

// Moves an element of the heap up to where it belongs, after it was added or has become smaller.
//   In:  r3 search with the heap; r4 place
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82551F78, ai_heap_sift_up, {
    const uint32_t search = ctx.r3.u32, place = ctx.r4.u32;
    int32_t at = int16_t(place);
    // Take it out for now
    const uint32_t node = Load16(HeapPlace(search, at));
    const int32_t howFar = HowFar(search, at);
    while (at > 1)
    {
        // The one above is at half its place. Where that is as near, it stays; else that one moves down
        const int32_t above = at >> 1;
        if (howFar >= HowFar(search, above))
            break;
        PutNode(search, at, Load16(HeapPlace(search, above)), uint32_t(HowFar(search, above)));
        at = above;
    }
    PutNode(search, at, node, uint32_t(howFar));
    return search;
})

// Moves the first element of the heap down to where it belongs, after the smallest was taken out.
//   In:  r3 search with the heap {+139444 the end of the heap}; r4 not used
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82552058, ai_heap_sift_down, {
    const uint32_t search = ctx.r3.u32, unused = ctx.r4.u32;
    // The original leaves this on the stack; so do we
    Store16(ctx.r1.u32 + 30, unused);
    // Take it out for now
    const uint32_t node = Load16(HeapPlace(search, 1));
    const int32_t howFar = HowFar(search, 1);
    int32_t at = 1;
    while (true)
    {
        // Which is the nearest: this one, or one of the two below it, at twice its place and one further?
        const int32_t end = Short(search + 0x220B4);
        int32_t best = at, nearest = howFar;
        for (int32_t which = 0; which < 2; which++)
        {
            const int32_t below = int16_t(at * 2 + which);
            if (below >= end)
                break;
            if (HowFar(search, below) < nearest)
            {
                best = below;
                nearest = HowFar(search, below);
            }
        }
        if (best == at)
            break;
        // One of those: it moves up
        PutNode(search, at, Load16(HeapPlace(search, best)), uint32_t(nearest));
        at = best;
    }
    PutNode(search, at, node, uint32_t(howFar));
    return search;
})
