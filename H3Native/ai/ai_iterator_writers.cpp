// Going through lists of the AI: all actors of a squad, all edges of an area on the map of ways, and the times an actor
// notes. And two small functions about actors.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kActorNextInSquad = 28;  // actor datum
    constexpr uint32_t kActorFilterByte = 9;    // 8211AB80 skips actors with it 0 when asked
    constexpr uint32_t kSquadBytes = 176;
    constexpr uint32_t kSquadFirstActor = 108;
    constexpr uint32_t kAiGlobalsEnabled = 1;    // byte
    constexpr uint32_t kAiGlobalsFirstActor = 20;

    // A cursor for going through the actors of a squad: which squad (NONE: all actors), the one it is at, the one
    // after it, and whether to leave some out
    constexpr uint32_t kIteratorSquad = 0;
    constexpr uint32_t kIteratorActor = 4;
    constexpr uint32_t kIteratorNext = 8;
    constexpr uint32_t kIteratorFilter = 12;
}

// Begins to go through the actors of a squad, or all actors.
//   In:  r3 cursor {+0 squad, +4 this one, +8 next one, +12 only some}; r4 squad, or NONE for all; r5 1 only those
//        whose
//        +9 is set
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8211AB20, squad_actor_iterator_new, {
    const uint32_t iterator = ctx.r3.u32, squad = ctx.r4.u32;
    const uint32_t globals = TlsSlot(ctx, tls::kAiGlobals);
    // The AI is off
    if (Load8(globals + kAiGlobalsEnabled) == 0)
        return ctx.r3.u32;
    // Which squad, which kinds of actors, and none so far
    Store32(iterator + kIteratorSquad, squad);
    Store8(iterator + kIteratorFilter, uint8_t(ctx.r5.u32));
    Store32(iterator + kIteratorActor, kNone);
    // The squad knows its first actor; the first of all is in the AI's globals
    const uint32_t first = squad == kNone
        ? globals + kAiGlobalsFirstActor
        : objects::DataArrayElement(ctx, tls::kSquads, squad, kSquadBytes) + kSquadFirstActor;
    Store32(iterator + kIteratorNext, Load32(first));
    return ctx.r3.u32;
})

// Goes on to the next actor of a squad.
//   In:  r3 cursor from squad_actor_iterator_new
//   Out: r3 = address of the actor, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(8211AB80, squad_actor_iterator_next, {
    const uint32_t iterator = ctx.r3.u32;
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + kAiGlobalsEnabled) == 0)
        return 0u;
    // At the end
    if (Load32(iterator + kIteratorNext) == kNone)
        return 0u;
    const uint8_t filter = Load8(iterator + kIteratorFilter);
    for (;;)
    {
        const uint32_t next = Load32(iterator + kIteratorNext);
        Store32(iterator + kIteratorActor, next);
        const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, next, kActorBytes);
        // Each actor knows the next one of its squad
        Store32(iterator + kIteratorNext, Load32(actor + kActorNextInSquad));
        // Is it one of those wanted?
        if (filter == 0 || Load8(actor + kActorFilterByte) != 0)
            return actor;
        Store32(iterator + kIteratorActor, kNone);
        if (Load32(iterator + kIteratorNext) == kNone)
            return 0u;
    }
})

// Lets an actor lower its weapon, or raise it again. With a lowered weapon it doesn't shoot.
//   In:  r3 actor {+1720 and +2616 flags}; r4 1 set, 0 clear
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820BF208, actor_set_weapon_lowered, {
    const uint32_t actor = objects::DataArrayElement(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    // Only the lowest byte counts
    const bool set = (ctx.r4.u32 & 0xFF) != 0;
    // 0x100: it knows itself that the weapon is lowered
    uint32_t flags = Load32(actor + 1720);
    Store32(actor + 1720, set ? (flags | 0x100) : (flags & ~0x100u));
    // 0x4000: the same for what it wants its body to do
    flags = Load32(actor + 2616);
    Store32(actor + 2616, set ? (flags | 0x4000) : (flags & ~0x4000u));
    return ctx.r3.u32;
})

// Goes on to the next edge of an area on the map of ways (the "pathfinding mesh": the ground in pieces, for finding
// a way).
// An edge is shared by the areas on both sides, and has the next edge for each of them.
//   In:  r3 cursor {+0 this edge, +2 first edge, +4 next one, +8 area, +12 its corner, +16 which side, +20 map, +24
//        how many so far}
//   Out: r3 = address of the edge (16 bytes), or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(8211F818, pathfinding_link_iterator_next, {
    const uint32_t iterator = ctx.r3.u32;
    uint32_t result = 0;
    // One step more
    const int32_t count = int16_t(uint16_t(Load16(iterator + 24) + 1));
    const uint16_t next = Load16(iterator + 4);
    Store16(iterator + 24, uint16_t(count));
    // Is there another link?
    if (next != 0xFFFF)
    {
        // Find it (16 bytes each); it also says which sector is on the other side
        const uint32_t links = Load32(iterator + 20);
        const uint32_t sector = Load32(iterator + 8);
        Store16(iterator + 0, next);
        result = Load32(links + 16) + uint32_t(next) * 16;
        // On which side of the edge is our area? It is walked in one or the other direction
        const bool forward = Load16(result + 14) == sector;
        const uint32_t vertex = Load16(result + (forward ? 0 : 2));
        const uint32_t following = Load16(result + (forward ? 10 : 8));
        const uint32_t start = Load16(iterator + 2);
        Store32(iterator + 12, vertex);
        Store8(iterator + 16, forward ? 1 : 0);
        // Around the area once: the end
        Store16(iterator + 4, following == start ? uint16_t(0xFFFF) : uint16_t(following));
    }
    // Can't be right: a list that never ends
    if (count > 2000)
        return 0u;
    return result;
})

// Whether a point is very near another, or fairly near and both look the same way.
//   In:  r3 and r5 points; r4 and r6 directions; r7 where to put the square of the distance
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82113D78, ai_point_near_or_facing, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kRealNear = 0x82033BC0;  // 0.25
    constexpr uint32_t kRealFar = 0x82022BA0;  // 16.0
    constexpr uint32_t kRealFacing = 0x82A430D0;  // above which cosine it counts as "looking the same way"
    const uint32_t a = ctx.r3.u32, u = ctx.r4.u32, b = ctx.r5.u32, v = ctx.r6.u32;
    // By Pythagoras; the square is good enough to compare
    const double dx = Single(Real(b) - Real(a));
    const double dz = Single(Real(b + 8) - Real(a + 8));
    const double dy = Single(Real(b + 4) - Real(a + 4));
    const double zz = Single(dz * dz);
    double sum = Single(dx * dx + zz);
    sum = Single(dy * dy + sum);
    StoreFloat(ctx.r7.u32, sum);
    // Nearer than half a unit
    if (sum < Real(kRealNear))
        return 1u;
    // Farther than 4 units
    if (!(sum < Real(kRealFar)))
        return 0u;  // "Not a number" (NaN) has to go the same way here as on the console
    // How much do they look the same way? 1 is just the same, 0 at right angles
    double dot = Single(Real(u + 4) * Real(v + 4));
    dot = Single(Real(u + 8) * Real(v + 8) + dot);
    dot = Single(Real(u) * Real(v) + dot);
    return dot > Real(kRealFacing) ? 1u : 0u;  // "Not a number" (NaN) has to go the same way here as on the console
})

// Goes on to the next note about when a behavior may happen again. An actor has four of them, its group (clump)
// ten.
//   In:  r3 cursor {+0 actor, +4 which one, +6 behavior, +8 0 the actor's, 1 the group's}
//   Out: r3 = address of the note (16 bytes), or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(820C82C0, actor_slot_iterator_next, {
    constexpr uint32_t kTlsActorsSlot = 92;
    constexpr uint32_t kTlsRecordsSlot = 160;
    const uint32_t iterator = ctx.r3.u32;
    auto index = [&] { return int32_t(int16_t(Load16(iterator + 4))); };
    auto actorData = [&] {
        const uint32_t actors = Load32(Load32(ctx.r13.u32) + kTlsActorsSlot);
        return Load32(actors + 68) + (Load32(iterator + 0) & 0xFFFF) * kActorBytes;
    };
    // On to the next; NONE is before the first
    auto start = [&] {
        int32_t i = index();
        Store16(iterator + 4, uint16_t(i == -1 ? 0 : i + 1));
    };
    // In use, and about this behavior?
    auto matches = [&](uint32_t slot) {
        const int32_t key = int16_t(Load16(slot + 0));
        if (key == -1 || Load32(slot + 8) == kNone)
            return false;
        return key == int32_t(int16_t(Load16(iterator + 6)));
    };
    // First the actor's own
    if (Load8(iterator + 8) == 0)
    {
        if (index() < 4)
        {
            start();
            while (index() < 4)
            {
                int32_t i = index();
                uint32_t slot = actorData() + (uint32_t(i) << 4) + 648;
                if (matches(slot))
                    return slot;
                Store16(iterator + 4, uint16_t(i + 1));
            }
        }
        // Then those of its group, from the beginning
        Store16(iterator + 4, 0xFFFF);
        Store8(iterator + 8, 1);
    }
    // There are at most ten. Past the last one it is over
    if (index() >= 10)
        return 0u;
    // Which group is the actor in? Not every actor is in one
    const uint32_t record = Load32(actorData() + 108);
    if (record == kNone)
        return 0u;
    const uint32_t records = Load32(Load32(ctx.r13.u32) + kTlsRecordsSlot);
    const uint32_t base = Load32(records + 68) + (record & 0xFFFF) * 264;
    // Go on until one fits what is looked for
    start();
    while (index() < 10)
    {
        int32_t i = index();
        uint32_t slot = base + (uint32_t(i) << 4) + 104;
        if (matches(slot))
            return slot;
        Store16(iterator + 4, uint16_t(i + 1));
    }
    return 0u;
})
