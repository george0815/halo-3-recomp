// Clusters: a level is divided into parts (BSPs), and each of them into rooms (clusters) that are connected by portals,
// such as doors and windows. With that the game knows what can be seen and heard from where.
//
// A room is named by a number: the upper byte is the part of the level, the lower byte the room in it. NONE (-1) is "outside
// of everything".
//
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "game_function.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209C078, structure_cluster_get_portal_neighbors);
H3_GAME_FUNCTION(8213B698, cluster_find_nearest_portal);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRoomBytes = 220, kPortalBytes = 40;

    // The definition of a part of the level {+112 portals, +136 sounds, +184 rooms, +436 pieces that are there several times}
    uint32_t PartOfLevel(uint32_t part)
    {
        return TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12));
    }

    // a1 * a2 + b1 * b2 + c1 * c2, rounded after each step as the original did
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }

    // Puts a room at the end of a list {how many, then two bytes for each: which part of the level, and which room in it}
    void RoomAdd(uint32_t list, uint32_t part, uint32_t room)
    {
        const uint32_t count = Load32(list);
        Store32(list, count + 1);
        Store8(list + 4 + count * 2, part);
        Store8(list + 5 + count * 2, room);
    }

    // Is it in the list already?
    bool IsInList(uint32_t list, uint32_t part, uint32_t room)
    {
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list)); i++)
            if (Signed8(Load8(list + 4 + i * 2)) == part && Load8(list + 5 + i * 2) == room)
                return true;
        return false;
    }

    // Puts the plane of a surface somewhere: three numbers for the direction that the surface looks in, and how far away it is. Two surfaces can
    // share a plane, one for each side; the highest bit in the surface says that it is the other side: turn it round.
    //   needsDistance: when false and it is turned round, the original leaves out the last number; so do we
    void PlaneGet(uint32_t out, uint32_t surfaces, uint32_t planes, uint32_t surface, bool needsDistance)
    {
        const uint32_t number = Load16(surfaces + surface * 12), plane = planes + (number & 0x7FFF) * 16;
        if ((number & 0x8000) == 0)
            Copy(out, plane, 16);
        else
            for (uint32_t i = 0; i < (needsDistance ? 16 : 12); i += 4)
                StoreFloat(out + i, -Real(plane + i));
    }
}

// Gives how it sounds in a room: with echo like a cave, for example.
//   In:  r3 room; r4 where to put a name, or 0
//   Out: r3 = address of the definition (164 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(82165860, structure_cluster_get_sound_environment, {
    const uint32_t room = ctx.r3.u32, nameOut = ctx.r4.u32;
    constexpr uint32_t kGlobalDefault = 0x8203E994;  // the text "global_default"
    constexpr uint32_t kDefinitionBytes = 164, kParts = 16;
    // The original leaves the number on the stack; so do we
    Store16(ctx.r1.u32 + 22, room);
    if (nameOut != 0)
        Store32(nameOut, 0);
    if (Load8(TlsSlot(ctx, tls::kRasterizerGameStates) + 1) == 0)
        return 0;
    // Is that part of the level loaded? One bit for each
    const uint32_t part = Signed8(room >> 8);
    if (part >= kParts || (Load32(kActiveParts) & 1u << part) == 0)
        return 0;
    // The sounds of all rooms are in one tag of the level {+52 how many, +56 those}
    const uint32_t tag = Load32(Load32(kScenario) + 1756), definitions = tag != kNone ? TagData(tag) : 0;
    if (definitions == 0)
        return 0;
    // Which one does this room use?
    const uint32_t level = PartOfLevel(part), which = Signed8(Load8(Load32(level + 184) + (room & 0xFF) * kRoomBytes + 25));
    if (which != kNone)
    {
        const uint32_t number = Load16(Load32(level + 136) + which * 8 + 4);
        return int32_t(number) < int32_t(Load32(definitions + 52)) ? Load32(definitions + 56) + number * kDefinitionBytes : 0;
    }
    // None: the first one, which is for the whole level
    if (int32_t(Load32(definitions + 52)) <= 0)
        return 0;
    if (nameOut != 0)
        Store32(nameOut, kGlobalDefault);
    return Load32(definitions + 56);
})

// Gives what is known about a room in the zone set that is loaded: which others can be seen from it, for example. (A zone set says which parts
// of the level are there at the same time.)
//   In:  r3 room; r4 where to put the first number
//   Out: r3 = the second number
// (name unconfirmed)
H3_REPLACE_INT(821550D0, structure_cluster_get_zone_set_entry, {
    const uint32_t room = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kZoneSetBytes = 36, kVisibilityBytes = 44, kPartBytes = 84, kEntryBytes = 12;
    // The original leaves the number on the stack; so do we
    Store16(ctx.r1.u32 + 22, room);
    const uint32_t scenario = Load32(kScenario), zoneSet = Load32(scenario + 88) + Load32(kZoneSet) * kZoneSetBytes;
    // The zone set {+4 which data, +12 one bit for each part} only has data for its own parts. So count the bits before this one to find its place
    const uint32_t before = ShiftBit(Signed8(room >> 8)) - 1, place = uint32_t(std::popcount(before & Load32(zoneSet + 12)));
    const uint32_t parts = Load32(Load32(scenario + 64) + Load32(zoneSet + 4) * kVisibilityBytes + 24);
    const uint32_t entry = Load32(parts + place * kPartBytes + 76) + (room & 0xFF) * kEntryBytes;
    Store32(out, Load32(entry));
    return Load32(entry + 4);
})

// Finds the rooms in other parts of the level that a room is directly connected to.
//   In:  r3 scenario; r4 room; r5 1 put itself into the list, too; r6 list {how many, then two bytes for each}, for 32 at most
//   Out: r3 = 1 when there is something in the list, else 0
// (name unconfirmed)
H3_REPLACE_INT(8209C078, structure_cluster_get_portal_neighbors, {
    const uint32_t scenario = ctx.r3.u32, room = ctx.r4.u32, withItself = ctx.r5.u32, list = ctx.r6.u32;
    constexpr uint32_t kSeamBytes = 516, kSeams = 1024, kOpeningBytes = 16, kMost = 32, kUnknown = 0xFF;
    Store16(ctx.r1.u32 + 30, room);  // the original leaves it on the stack; so do we
    const uint32_t ownPart = Signed8(room >> 8), own = room & 0xFF, level = TagData(Load32(Load32(TagData(scenario) + 24) + ownPart * 108 + 12));
    const uint32_t data = Load32(level + 184) + own * kRoomBytes;
    if (True(withItself))
        RoomAdd(list, ownPart, own);
    // Go through the seams at which this room touches other parts {+0 and +1 which part is on each side, +2 how many openings, +4 those {+12 and
    // +13 which room is on each side}}
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(data + 160)); i++)
    {
        const uint32_t seam = TlsSlot(ctx, tls::kStructureSeams) + kSeams + Signed8(Load8(Load32(data + 164) + i)) * kSeamBytes, openings = seam + 4;
        // On which side are we?
        const uint32_t side = Signed8(Load8(seam + 1)) == ownPart ? 1 : 0, other = 1 - side, otherPart = Load8(seam + other);
        if (Signed8(Load8(seam + side)) != ownPart || otherPart == kUnknown)
            continue;
        // The openings of our own room. What is on the other side isn't always known: then look at the rest below
        bool isMissing = false;
        for (uint32_t j = 0; int32_t(j) < Short(seam + 2); j++)
        {
            const uint32_t opening = openings + j * kOpeningBytes, there = Signed8(Load8(opening + 12 + other));
            if (Signed8(Load8(opening + 12 + side)) != own)
                continue;
            if (there == kNone)
                isMissing = true;
            else if (Load32(list) != kMost && !IsInList(list, Signed8(otherPart), there))
                RoomAdd(list, otherPart, there);
        }
        // Those that don't know our side: they could be ours
        for (uint32_t j = 0; isMissing && int32_t(j) < Short(seam + 2); j++)
        {
            const uint32_t opening = openings + j * kOpeningBytes;
            if (Load8(opening + 12 + side) == kUnknown && Load32(list) != kMost)
                RoomAdd(list, otherPart, Load8(opening + 12 + other));
        }
    }
    return Load32(list) != 0;
})

H3_GAME_FUNCTION(820F3050, matrix3x3_transform_vector);

// Gives which way a surface looks that something has hit: a vector that points straight away from it.
//   In:  r3 hit {+0 which surface, +8 the surface of a piece, +36 vector of the hit, +67 part of the level}; r4 where to put it
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8210C1D0, collision_result_get_surface_normal, {
    const uint32_t hit = ctx.r3.u32, out = ctx.r4.u32;
    // What was hit: the upper three bits of the surface's number
    constexpr uint32_t kLevel = 1, kPiece = 2, kPieceWithSurface = 3;
    constexpr uint32_t kThreadBytes = 256, kPieceBytes = 120, kShapeBytes = 184;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t surface = Load32(hit), type = surface >> 29, plane = frame.Address(0);
    // If it wasn't a surface of the level: the vector of the hit itself
    Copy(out, hit + 36, 12);
    if (surface == kNone || type < kLevel || type > kPieceWithSurface)
        return hit;
    const uint32_t part = Signed8(Load8(hit + 67)), index = surface & 0xFFFF,
                   tables = kStructureTable + TlsSlot(ctx, tls::kThreadIndex) * kThreadBytes;
    if (type == kLevel)
    {
        const uint32_t level = Load32(tables + part * 4);
        PlaneGet(plane, Load32(level + 64), Load32(level + 16), index, false);
    }
    else
    {
        // A piece that is there several times. It has its own surfaces, as seen from itself; so turn the vector as this piece is turned
        const uint32_t piece = Load32(PartOfLevel(part) + 436) + index * kPieceBytes, own = type == kPiece ? Load32(hit + 8) : surface >> 16 & 0x1FFF;
        const uint32_t shape = Load32(tables + 68 + part * 12) + SignedShort(piece + 52) * kShapeBytes;
        PlaneGet(plane, Load32(shape + 84), Load32(shape + 36), own, true);
        Call(ctx, base, matrix3x3_transform_vector, piece + 4, plane, plane);
    }
    Copy(out, plane, 12);
    return ctx.r3.u32;
})

H3_GAME_FUNCTION(82127C50, disc_distance);

// Finds the portal (door, window) that is nearest to a point: among those of a room, and of the rooms next to it in other parts of the level.
//   In:  r3 point; r4 room; r5 where to put how far it is
//   Out: r3 = portal {upper 6 bits part of the level, lower 10 bits number}, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8213B698, cluster_find_nearest_portal, {
    const uint32_t point = ctx.r3.u32, room = ctx.r4.u32, distanceOut = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    StoreFloat(distanceOut, Real(kLargest));
    const uint32_t list = frame.Address(16), copy = frame.Address(96);
    Store32(copy, 0);
    Store32(list, 0);
    Call(ctx, base, structure_cluster_get_portal_neighbors, Load32(kScenarioTagNumber), room, 1u, list);
    // The original makes a copy of the list, and also leaves the last room at the beginning of its frame; so do we
    const uint32_t count = Load32(list);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); i++)
    {
        Store32(copy, i + 1);
        Store16(copy + 4 + i * 2, Load16(list + 4 + i * 2));
    }
    // Go through the portals of each of these rooms
    uint32_t nearest = kNone;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); i++)
    {
        const uint32_t entry = copy + 4 + i * 2, part = Signed8(Load8(entry)), level = PartOfLevel(part);
        Store16(frame.Address(0), Load16(entry));
        const uint32_t data = Load32(level + 184) + Load8(entry + 1) * kRoomBytes, portals = Load32(data + 60);
        if (int32_t(portals) <= 0)
            continue;
        // The best so far is where the caller wants it
        double least = Real(distanceOut);
        for (uint32_t j = 0; j < portals; j++)
        {
            // How far is the point from the middle of the portal? By Pythagoras
            const uint32_t number = SignedShort(Load32(data + 64) + j * 2), portal = Load32(level + 112) + number * kPortalBytes;
            const double x = Single(Real(point) - Real(portal + 8)), y = Single(Real(point + 4) - Real(portal + 12)),
                         z = Single(Real(point + 8) - Real(portal + 16));
            const double distance = Single(std::sqrt(Sum(z, z, x, x, y, y)));
            if (least > distance)
            {
                least = distance;
                nearest = Signed16(part << 10 | (number & 0x3FF));
            }
        }
        StoreFloat(distanceOut, least);
    }
    return nearest;
})

// Works out how well something can be heard that is in another room: through the nearest portal.
//   In:  r3 for each part of the level, from +8 on, the address of a table: which number a room has; r4 how loud each of these numbers is; r5
//          where the sound is; r6 its room; r7 where the listener is; r8 their room; r9 where to put {how much is muffled, how loud}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821FBD20, cluster_portal_get_audibility, {
    const uint32_t tables = ctx.r3.u32, loudness = ctx.r4.u32, point = ctx.r5.u32, room = ctx.r6.u32, listener = ctx.r7.u32,
                   listenerRoom = ctx.r8.u32, out = ctx.r9.u32;
    Store16(ctx.r1.u32 + 62, listenerRoom);  // the original leaves it on the stack; so do we
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t portalId = Call(ctx, base, cluster_find_nearest_portal, point, room, frame.Address(0)),
                   part = uint32_t(int32_t(Signed16(portalId)) >> 10);
    // There is no portal: completely muffled
    if (part == kNone)
    {
        StoreFloat(out, Real(kOne));
        StoreFloat(out + 4, Real(kZero));
        return ctx.r3.u32;
    }
    // How loud is it in the room of the listener?
    uint32_t number = kNone;
    if (Load32(tables) != 0)
        number = SignedShort(Load32(tables + 8 + Signed8(listenerRoom >> 8) * 8) + (listenerRoom & 0xFF) * 2);
    const double loud = Real(loudness + number * 4);
    // How far is the listener from the portal? Measured by how large the portal is. The portal's number is the lower 10 bits, with its sign
    const uint32_t level = PartOfLevel(part), portal = Load32(level + 112) + uint32_t(int32_t(portalId << 22) >> 22) * kPortalBytes;
    Call(ctx, base, disc_distance, level, portal, listener);
    const double ratio = Single(ctx.f1.f64 / Real(portal + 20));
    StoreFloat(out + 4, loud);
    // 1 - 1 / (1 + ratio): 0 right at the portal, where it isn't muffled at all, and nearly 1 far away from it
    StoreFloat(out, Single(1.0 - Single(Real(kOne) / Single(ratio + Real(kOne)))));
    return ctx.r3.u32;
})

#endif
