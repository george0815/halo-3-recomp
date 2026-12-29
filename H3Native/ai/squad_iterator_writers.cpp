// How the AI moves: going through the areas where an actor may be, how fast its alertness changes, and walking along a way.
//
// The map of ways of a level consists of sectors (flat pieces of ground) with edges between them. A way is a list of
// points; five at most are worked out at once.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/way_links.h"

#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820B7EB8, actor_get_destination_radius);
H3_GAME_FUNCTION(820C4E80, marker_points_vector);
H3_GAME_FUNCTION(820CC0C0, zone_get_area);
H3_GAME_FUNCTION(820CC120, squad_group_matches);
H3_GAME_FUNCTION(820E9A90, character_get_vitality_properties);  // an actor kind's properties
H3_GAME_FUNCTION(8250B318, ground_is_broken);
H3_GAME_FUNCTION(82528858, structure_bsp_find_connected_portal);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;
    namespace way_links = h3::native::way_links;

    // a1 * a2 + b1 * b2 + c1 * c2, rounded after each step as the original did
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }
}

// Goes on to the next area (a group of firing positions) that a squad, a task or a zone may use.
//   In:  r3 cursor {+0 kind: 1 squad, 2 task, 3 zone, +2 squad, +4 area, +6 next one, +8 which entry of the task, +10 zone, +12 which kinds of
//          entries, +14 which kind of area, +16 a flag that is needed or NONE, +20 only entries with their first flag, +24 the task's list}
//   Out: r3 = area, NONE at the end
// (name unconfirmed)
H3_REPLACE_INT(820CBDB0, ai_group_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    constexpr uint32_t kSquad = 1, kTask = 2, kZoneBytes = 64, kAreaBytes = 108, kSquadBytes = 176, kEntryBytes = 10;
    GuestFrame frame(ctx, base, 48);
    const uint32_t scenario = Load32(kScenario), kind = Load16(cursor), wantedArea = Load16(cursor + 14);
    const auto Zone = [&](uint32_t zone) { return Load32(scenario + 924) + zone * kZoneBytes; };  // {+52 how many areas, +56 those}
    // Note which one follows, or NONE after the last
    const auto Advance = [&](int32_t count) {
        const int32_t next = int32_t(Signed16(Load16(cursor + 6) + 1));
        Store16(cursor + 6, next < count ? uint32_t(next) : kNone);
    };
    const auto Found = [&](uint32_t area) {
        Store16(cursor + 4, area);
        return area;
    };
    while (SignedShort(cursor + 6) != kNone)
    {
        const uint32_t index = SignedShort(cursor + 6);
        if (kind == kSquad)
        {
            // What a script gave the squad {+50 how many, +52 pairs of zone and area}
            const uint32_t squad = TlsElement(ctx, tls::kSquads, Load16(cursor + 2), kSquadBytes), pair = squad + 52 + index * 4, zone = Load16(pair),
                           area = Load16(pair + 2);
            if (Short(pair + 2) < 0 || Short(pair + 2) >= int32_t(Load32(Zone(zone) + 52)))
            {
                Store16(cursor + 6, kNone);
                return Found(kNone);
            }
            Advance(int32_t(Signed8(Load8(squad + 50))));
            // Only areas of a certain kind, if that is wanted (what the two flags mean isn't known)
            const uint32_t flags = Load32(Load32(Zone(zone) + 56) + area * kAreaBytes + 32);
            if ((wantedArea == 1 && (flags & 1) == 0) || (wantedArea == 2 && (flags & 8) == 0))
                continue;
            Store16(cursor + 10, zone);
            return Found(area);
        }
        if (kind == kTask)
        {
            // What the level's builder gave a task {+0 kind, +2 flags, +4 more flags, +6 zone, +8 area}
            const uint32_t list = Load32(cursor + 24), entry = Load32(list + 4) + index * kEntryBytes, neededFlag = Load32(cursor + 16);
            Store16(cursor + 8, index);
            Advance(int32_t(Load32(list)));
            if ((ShiftBit(SignedShort(entry)) & SignedShort(cursor + 12)) == 0)
                continue;
            const uint32_t zone = Load16(entry + 6), area = Load16(entry + 8), address = Call(ctx, base, zone_get_area, zone, area);
            if (address == 0 || !True(Call(ctx, base, squad_group_matches, Load16(cursor + 14), address)))
                continue;
            if (neededFlag != kNone && (SignedShort(entry + 4) & ShiftBit(neededFlag)) == 0)
                continue;
            if (Load8(cursor + 20) != 0 && (Load16(entry + 2) & 1) == 0)
                continue;
            Store16(cursor + 10, zone);
            return Found(area);
        }
        // All areas of a zone
        const uint32_t zone = Zone(Load16(cursor + 10)), area = Load32(zone + 56) + index * kAreaBytes;
        Advance(int32_t(Load32(zone + 52)));
        if (area != 0 && True(Call(ctx, base, squad_group_matches, Load16(cursor + 14), area)))
            return Found(index & 0xFFFF);
    }
    return Found(kNone);
})

// Lets an actor become more alert (which one hears in the music and sees in its face) or calm down, a bit in each tick.
//   In:  r3 actor {+92 character, +768 and +770 how alert it is, +1012 and +1016 how near and how long, +1178 what it does, +1428 goal, +1432
//          now}
//   Out: r3 is a leftover
// (name unconfirmed: +1428 may be about something else that follows the state)
H3_REPLACE_INT(820AFBC8, actor_alertness_drift, {
    const uint32_t actorId = ctx.r3.u32;
    constexpr uint32_t kQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kMinusLogTwo = 0x82000BE4;  // -0.693, the logarithm of a half
    constexpr int32_t kIsHurt = 13, kFirstState = 9;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t actor = Actor(ctx, actorId), globals = Load32(kGameGlobalsTag);
    const int32_t state = Short(actor + 1178);
    double goal = Real(kZero);
    // The global definitions have a table of goals {+200 how many, +204 those}
    if (globals != 0 && int32_t(Load32(globals + 200)) > 0)
    {
        const uint32_t goals = Load32(globals + 204);
        if (state >= kIsHurt)
        {
            // Hurt: it depends on how badly and how long ago. The limits are a quarter each, unless the character has its own
            double badly = Real(kQuarter), recently = badly;
            const uint32_t character = Call(ctx, base, character_get_vitality_properties, Load32(actor + 92));
            if (character != 0 && Real(character + 96) > Real(kZero))
                badly = Real(character + 96);
            if (character != 0 && Real(character + 92) > Real(kZero))
                recently = Real(character + 92);
            const double lost = Real(actor + 1012);
            goal = Real(goals + (lost > badly ? 56 : lost > Real(kZero) ? 52 : Real(actor + 1016) > recently ? 48 : 44));
        }
        else if (state >= kFirstState)
            goal = Real(goals + 12 + uint32_t(state - kFirstState) * 8);
    }
    StoreFloat(actor + 1428, goal);
    // How many ticks until half of the way is done? A second, or a quarter of that on the way up. Rounded to the nearest. The original leaves the
    // number on the stack; so do we
    const double now = Real(actor + 1432), perSecond = ToReal(SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
    const uint32_t ticks = ToWhole(goal > now ? Single(perSecond * Real(kQuarter) + Real(kHalf)) : Single(perSecond + Real(kHalf)));
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticks))));
    // So each tick takes away the same part of what is still missing: it gets slower near the goal
    ctx.f1.f64 = Single(Real(kMinusLogTwo) / ToReal(ticks));
    Call(ctx, base, game_exp);
    StoreFloat(actor + 1432, Single(Single(goal - now) * Single(Real(kOne) - Single(ctx.f1.f64)) + now));
    // How it holds its weapon goes with how alert it is
    const int32_t alert = Short(actor + 770);
    Store16(actor + 768, alert >= 2 ? 4 : alert >= 1 ? 3 : 1);
    return ctx.r3.u32;
})

// Goes over an edge from one sector into the next, when looking for a straight way: which sector is there, is it blocked, and how far is it to
// the edge?
//   In:  r3 map of ways {+4 sectors, +16 edges, +76 links}; r4 edge {+4 flags, +6 where it leads, +12 and +14 the sector on
//          each side}; r5 sector {upper half: part of the level}; r6 what the actor can do; r7 passed on; r8 where it begins; r9 direction. On the
//          stack: +84 where to put the sector, +92 where to put its map, +103 which side, +108 and +116 the edge's ends, +124 where to put the step
//          {+0 blocked, +4 where it meets the edge, +16 from which sector, +20 what was passed on, +24 how far}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820CED68, path_edge_cross, {
    const uint32_t ownMap = ctx.r3.u32, ownEdge = ctx.r4.u32, sector = ctx.r5.u32, abilities = ctx.r6.u32, passedOn = ctx.r7.u32, from = ctx.r8.u32,
                   direction = ctx.r9.u32;
    // The arguments on the caller's stack. The original also leaves the sector there; so do we
    const uint32_t sp = ctx.r1.u32, sectorOut = Load32(sp + 84), mapOut = Load32(sp + 92), second = Load32(sp + 108), first = Load32(sp + 116),
                   step = Load32(sp + 124);
    const bool isOnFirstSide = Load8(sp + 103) != 0;
    constexpr uint32_t kLeadsAway = 0x1000, kNoSector = 0xFFFF, kIsWalkedOn = 0x8001;
    Store32(sp + 36, sector);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    uint32_t map = ownMap, edge = ownEdge, part = kNone, number = kNoSector;
    const uint32_t link = SignedShort(edge + 6);
    Store32(mapOut, map);
    if ((Load16(edge + 4) & kLeadsAway) != 0)
    {
        // The edge leads to another part of the level: ask which one, and which sector there
        const uint32_t partThere = frame.Address(0), sectorThere = frame.Address(4), portal = frame.Address(8);
        if (link != kNone && True(Call(ctx, base, structure_bsp_find_connected_portal, sector >> 16, link, partThere, portal, sectorThere)))
        {
            const uint32_t other = Load32(sectorThere);
            if (SignedShort(partThere) != kNone && other != kNone && other != kNoSector)
            {
                part = Load16(partThere);
                number = other & 0xFFFF;
                map = Call(ctx, base, structure_bsp_get_pathfinding_data, part);
                Store32(mapOut, map);
            }
        }
    }
    else
    {
        // Each edge has a sector on both sides. If it was cut in two there: look at the whole one
        bool isFirst = isOnFirstSide;
        const uint32_t wayLink = Load32(map + 76) + link * way_links::kSize;
        if (link != kNone && Load16(wayLink) == way_links::kIntersection)
        {
            edge = Load32(map + 16) + Load32(wayLink + 4) * 16;
            isFirst = Load16(edge + 14) == (sector & 0xFFFF);
        }
        number = Load16(edge + (isFirst ? 12 : 14));
        part = sector >> 16;
    }
    Store16(sectorOut, number != kNoSector ? part : kNone);
    Store16(sectorOut + 2, number);
    // Can the actor go there? A sector has flags: is it walked on at all, and by whom?
    bool isBlocked = true;
    if (number != kNoSector)
    {
        const uint32_t entry = Load32(map + 4) + Signed16(number) * 8, flags = SignedShort(entry);
        if ((flags & kIsWalkedOn) != 0)
        {
            // A floor that can break: is it still there?
            const bool isGone = (flags & h3::native::ground_flags::kBreakable) != 0 && True(Call(ctx, base, ground_is_broken, part, map, entry));
            isBlocked = isGone || (flags & abilities) == 0;
        }
    }
    Store8(step, isBlocked);
    Store32(step + 16, sector);
    Store32(step + 20, passedOn);
    // Where does the straight way meet the edge? Both are lines, seen from above; the cross product tells how much their directions differ
    const double x = Single(Real(from) - Real(first)), y = Single(Real(from + 4) - Real(first + 4));
    const double edgeX = Single(Real(second) - Real(first)), edgeY = Single(Real(second + 4) - Real(first + 4));
    const double cross = Single(edgeY * Real(direction) - Single(Real(direction + 4) * edgeX));
    if (cross == Real(kZero))
    {
        // They never do
        StoreFloat(step + 24, Real(kZero));
        Copy(step + 4, from, 12);
        return ctx.r3.u32;
    }
    const double distance = Single(Single(edgeX * y - Single(x * edgeY)) / cross);
    StoreFloat(step + 24, distance > Real(kZero) ? distance : Real(kZero));
    return ctx.r3.u32;
})

// Whether an actor has come past the present point of its way, so that it can go on to the next one.
//   In:  r3 actor {+1568 only the next point counts, +1726 flags: 1 and 2 it has to arrive in a direction (see +1768), +1836 its way {+4 where
//          it begins, +62 how many points, +63 which one, +76 the points, 28 bytes each}}; r4 its unit or vehicle; r5 where that is; r7 1 it flies;
//          r8 where to put whether that is the last point; r9 and r10 where to put whether there is a direction in which it goes on, and that; f1 how
//          far to the end
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820B9DD8, actor_path_step_passed, {
    const uint32_t actorId = ctx.r3.u32, object = ctx.r4.u32, position = ctx.r5.u32, isFlying = ctx.r7.u32, lastOut = ctx.r8.u32,
                   hasDirectionOut = ctx.r9.u32, directionOut = ctx.r10.u32;
    constexpr uint32_t kPassesDirection = 1, kArrivesInDirection = 2, kPointBytes = 28;
    constexpr uint32_t kAheadPart = 0x8202B128;  // 1.2
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const double left = ctx.f1.f64;
    const uint32_t actor = Actor(ctx, actorId), way = actor + 1836, flags = Load16(actor + 1726), tag = Load32(Data(ctx, object));
    const uint32_t current = Signed8(Load8(way + 63)), point = way + 76 + current * kPointBytes, direction = frame.Address(0),
                   fromBefore = frame.Address(16);
    bool isLast = int32_t(current) + 1 >= int32_t(Signed8(Load8(way + 62))), hasDirection = false, isPassed = false;
    // Makes a vector 1 long, and tells how long it was. On the ground the height doesn't count
    const auto Normalize = [&](uint32_t vector) {
        if (!True(isFlying))
            StoreFloat(vector + 8, Real(kZero));
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    };
    if (Load8(actor + 1568) != 0)
        isLast = true;
    else if (!isLast)
    {
        // It goes on from this point to the next
        Call(ctx, base, marker_points_vector, point, point + kPointBytes, direction);
        hasDirection = Normalize(direction) > Real(kAlmostNothing);
    }
    else
    {
        // At the end: is there a direction in which to arrive? And is it near enough already?
        if ((flags & (kPassesDirection | kArrivesInDirection)) != 0)
        {
            Copy(direction, actor + 1768, 12);
            hasDirection = Normalize(direction) != Real(kZero);
        }
        Call(ctx, base, actor_get_destination_radius, actorId);
        isPassed = left < ctx.f1.f64;
    }
    if (!isPassed && hasDirection && (!isLast || (flags & kPassesDirection) != 0))
    {
        // Has it crossed a line at this point? That line lies across the way to it, or at the end across the direction in which to arrive
        bool isKnown = true;
        if (!isLast)
        {
            Call(ctx, base, marker_points_vector, int32_t(current) > 0 ? point - kPointBytes : way + 4, point, fromBefore);
            isKnown = Normalize(fromBefore) > Real(kZero);
        }
        if (isKnown)
        {
            const uint32_t along = isLast ? direction : fromBefore, properties = Call(ctx, base, actor_get_vehicle_properties, actorId, tag);
            // Something large turns earlier: 1.2 times its size before the line
            double size = Real(TagData(tag) + 4);
            if (properties != 0)
                size = Real(properties + 36) > Real(properties + 40) ? Real(properties + 40) : Real(properties + 36);
            // How far along that direction is it, and how far is the point?
            const double x = Real(along), y = Real(along + 4), z = Real(along + 8);
            const double here = Sum(Real(position + 8), z, Real(position + 4), y, Real(position), x),
                         there = Sum(Real(point + 8), z, Real(point + 4), y, Real(point), x);
            isPassed = Single(there - here) < Single(size * Real(kAheadPart));
        }
    }
    Store8(lastOut, isLast);
    if (isLast && (flags & kArrivesInDirection) == 0)
    {
        Store8(hasDirectionOut, 0);
        return isPassed;
    }
    // (When only the next point counts, the original gives back whatever was on the stack; so do we)
    Store8(hasDirectionOut, hasDirection);
    Copy(directionOut, direction, 12);
    return isPassed;
})
