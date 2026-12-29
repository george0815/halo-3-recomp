// Four functions about places and what is around them: how far away an actor wants to be, the next corner of something that is in its way,
// what a foot steps on, and which rooms are heard through the doors.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/way_links.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820BF508, prop_reference_get_state);
H3_GAME_FUNCTION(820CB738, actor_get_squad_leader_relation);
H3_GAME_FUNCTION(820F64D0, material_hit_find_effects);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82115A00, sort_values);
H3_GAME_FUNCTION(8211D200, actor_get_combat_ranges);
H3_GAME_FUNCTION(8211DF98, task_get_places_distance);
H3_GAME_FUNCTION(8211E1F8, actor_look_point_get);
H3_GAME_FUNCTION(8211F788, squad_member_before);
H3_GAME_FUNCTION(82122710, point_get_depth_in_water);
H3_GAME_FUNCTION(82122888, effects_start_three_at_place);
H3_GAME_FUNCTION(82122958, sound_play_three_at_point);
H3_GAME_FUNCTION(82127B38, structure_cluster_pair_audibility);
H3_GAME_FUNCTION(82127C50, disc_distance);
H3_GAME_FUNCTION(8250B318, ground_is_broken);
H3_GAME_FUNCTION(82528858, structure_bsp_find_connected_portal);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace way_links = h3::native::way_links;
    namespace ground_flags = h3::native::ground_flags;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    using namespace h3::native::cseries::vectors;
}

// Works out how far away from its enemy an actor wants to be, from the weapon that it has, the task of its squad, and whether it leads its
// squad or follows.
//   In:  r3 question {+0 nearest, +4 farthest and +8 longest distance for its weapon, +12 whether they are known, .., +24 where the enemy
//        is, +36 whether that is known, +40 nearest and +44 farthest place of its task, +48 whether there are any, +52, +56 and +60 the
//        same for important ones, +62 how many follow it (s16), +64 and +68 distances, +76 who leads}; r4 actor
//   Out: r3 (bool) there is an answer: +80 farthest, +84 and +88 where it is best, +92 nearest, +96 too near, +100 too far
// (name unconfirmed)
H3_REPLACE_INT(8211DB30, actor_choose_fighting_distance, {
    constexpr uint32_t kActorSize = 2700, kSquadSize = 176;
    enum : int32_t { kNoLeader = 0, kLeads = 3 };
    constexpr uint32_t kThirdPart = 0x82022518, kMostPart = 0x82022510;          // 0.3 and 0.8
    constexpr uint32_t kLeaderSpread = 0x827C5D04, kLeaderBest = 0x827C5D00;     // can be changed by the game
    const uint32_t question = ctx.r3.u32, actor = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    if (Load8(question + 36) == 0)
    {
        const uint32_t target = Load32(TlsElement(ctx, kActors, actor, kActorSize) + 1196);
        if (target == kNone)
            return 0;
        Copy(question + 24, Call(ctx, base, prop_reference_get_state, target) + 4, 12);
        Store8(question + 36, 1);
    }
    if (Load8(question + 12) == 0)
    {
        // How far its weapon shoots well: nearest, farthest, and what is just possible
        const uint32_t isKnown = Call(ctx, base, actor_get_combat_ranges, actor, question, question + 4, question + 8);
        Store8(question + 12, isKnown);
        if (!True(isKnown))
            return 0;
    }
    if (Load8(question + 48) == 0 && actor != kNone)
        if (const uint32_t squad = Load32(TlsElement(ctx, kActors, actor, kActorSize) + 48); squad != kNone)
            if (const uint32_t data = TlsElement(ctx, tls::kSquads, squad, kSquadSize); True(Call(ctx, base, objective_task_reference_valid,
                data))) Call(ctx, base, task_get_places_distance, question, uint32_t(Load16(data + 96)), uint32_t(Load16(data + 98)));

    const int32_t rank = int16_t(Call(ctx, base, actor_get_squad_leader_relation, actor));
    const uint32_t data = TlsElement(ctx, kActors, actor, kActorSize);
    const double third = Real(kThirdPart), zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    ctx.f1.f64 = third;
    // {bits, .., +12 how near it stays to its leader}
    const uint32_t style = Call(ctx, base, character_get_general_properties, Load32(data + 92));
    double weaponNear = Real(question);
    const double weaponSpread = Single(Real(question + 4) - weaponNear);
    const bool hasVehicle = Load32(data + 904) != kNone;
    double near = weaponNear, spread = one, best = third;

    // Those who follow stay behind the one who leads, and that one stays in front
    if (Short(question + 62) > 0 && !hasVehicle && (style == 0 || (Load32(style) & 0x100) == 0) && rank != kNoLeader)
    {
        if (uint32_t(rank) >= uint32_t(kLeads))
        {
            const double place = Load8(question + 48) != 0 ? Real(question + 40) : zero, other = Real(question + 68);
            near = Single(Real(question + 64) + (other > place ? other : place));
            spread = Real(kLeaderSpread);
            best = Real(kLeaderBest);
        }
        else if (const uint32_t leader = Load32(question + 76); leader != kNone)
        {
            constexpr uint32_t kFour = 0x8202A1A4;
            const uint32_t farAt = frame.Address(0), nearAt = frame.Address(4), placeAt = frame.Address(8);
            double behind = Real(kFour);
            if (style != 0 && Real(style + 12) > zero)
                behind = Real(style + 12);
            Call(ctx, base, actor_get_combat_ranges, leader, nearAt, farAt, 0u);
            Call(ctx, base, actor_look_point_get, Load32(question + 76), placeAt);
            const double range = Single(Single(Real(farAt) - Real(nearAt)) * Real(kLeaderBest));
            const double x = Single(Real(question + 24) - Real(placeAt)), y = Single(Real(question + 28) - Real(placeAt + 4));
            const double distance = Single(std::sqrt(Single(x * x + Single(y * y))));
            const double least = Single(Single(-(range * Real(kLeaderSpread) - distance)) - behind);
            if (!(near > least))
                near = least;
        }
    }

    // It must be able to reach the places of its task. (The weapon's nearest distance is read again here)
    weaponNear = Real(question);
    double placeNear = zero, placeFar = Real(kLargest);
    if (rank == kLeads && Load8(question + 60) != 0)
    {
        placeNear = Real(question + 52);
        placeFar = Real(question + 56);
    }
    else if (Load8(question + 48) != 0)
    {
        placeNear = Real(question + 40);
        placeFar = Real(question + 44);
    }
    if (placeNear > (near > weaponNear ? near : weaponNear))
        near = placeNear;
    else if (!(near > weaponNear))
        near = weaponNear;
    double far = Single(spread * weaponSpread + near);
    // Not nearer than its weapon is good for (after the lines above, this can only be so for a rank above that of the one who leads)
    if (rank != kLeads && near < weaponNear)
        near = weaponNear;
    if (const double over = Single(far - placeFar); over > zero)
    {
        near = Single(near - over);
        far = Single(far - over);
    }
    // Nearer than its weapon is good for: makes the whole range smaller, but not to less than half
    if (rank != kLeads && near < weaponNear)
    {
        const double range = Single(far - near), rest = Single(one - Single(Single(weaponNear - near) / range));
        spread = rest < half ? half : rest;
        near = Single(Single(one - spread) * range + near);
    }
    const double halfSpread = Single(spread * half);
    if (halfSpread > near)
        near = halfSpread;
    const double tooNear = Single(near - halfSpread);
    // Hand out the numbers: the range, and where in it the actor is best (80 percent of the way at most)
    StoreFloat(question + 92, near);
    StoreFloat(question + 80, far);
    StoreFloat(question + 96, tooNear < zero ? zero : tooNear);
    const double weaponFar = Real(question + 4), most = Real(kMostPart), bestFar = Single(Single(spread * weaponSpread) * most + near);
    StoreFloat(question + 84, bestFar);
    StoreFloat(question + 100, Single(Single(far - weaponFar) + Real(question + 8)));
    const double bestRange = Single(bestFar - near), bestNear = Single(bestRange * best + near);
    StoreFloat(question + 88, bestNear);
    if (Load32(data + 904) != kNone)
    {
        const double a = Single(bestRange * most + near), b = Single(Single(weaponFar - weaponNear) * third + weaponNear);
        const double least = a > b ? b : a;
        StoreFloat(question + 88, least > bestNear ? least : bestNear);
    }
    return 1;
})

// Something is in the way of an actor: goes along its outline, from edge to edge of the map for finding ways, until it comes to the corner
// where the actor can go past, on one side.
//   In:  r3 which BSP; r4 the actor's place, seen from above (two numbers); f1 how wide it is; r6 the edge at which it is; r7 (bool) on
//        which side it goes; r8 and r9 along which axis one looks at it, and whether from the other side; ninth value: where to put the
//        corner
//   Out: r3 (bool) there is one
// (name unconfirmed)
H3_REPLACE_INT(8211EFD8, path_find_corner_of_obstacle, {
    // The map {.., +4 pieces of ground (8 bytes: bits, ..), .., +16 edges (16 bytes: two corners, .., +6 a note, +8 the next edge on each
    // side, +12 the piece of ground on each side), .., +52 corners (12 bytes), .., +76 notes (20 bytes: kind, .., +4 edge)}
    constexpr uint32_t kGroundSize = 8, kEdgeSize = 16, kCornerSize = 12, kAxes = 0x8203AB30, kTiny = 0x8202490C;
    constexpr int32_t kMostCorners = 100, kMostEdges = 50;
    const uint32_t point = ctx.r4.u32, axis = uint32_t(int32_t(int16_t(ctx.r8.u32))), isMirrored = ctx.r9.u32 & 0xFF, out = Load32(ctx.r1.u32 + 84);
    const uint32_t side = ctx.r7.u32 & 0xFF;
    uint32_t bsp = ctx.r3.u32, edge = ctx.r6.u32;
    const double width = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const double zero = Real(kZero), one = Real(kOne), tiny = Real(kTiny);
    uint32_t map = Call(ctx, base, structure_bsp_get_pathfinding_data, bsp);
    const bool allowsSome = !(axis == 2 && isMirrored != 0);
    const auto Edge = [&](uint32_t which) { return Load32(map + 16) + which * kEdgeSize; };
    const auto IsNothing = [](uint32_t which) { return which == kNone || which == 0xFFFF; };
    // Can one walk on this piece of ground?
    const auto CanWalk = [&](uint32_t which) {
        if (IsNothing(which))
            return false;
        const uint32_t ground = Load32(map + 4) + uint32_t(int32_t(int16_t(which))) * kGroundSize, bits = Load16(ground);
        if ((bits & ground_flags::kWalkable) == 0 && (!allowsSome || (bits & ground_flags::kUser) == 0))
            return false;
        return (bits & ground_flags::kBreakable) == 0 || !True(Call(ctx, base, ground_is_broken, bsp, map, ground));
    };
    const uint32_t axes = kAxes + (axis * 2 + isMirrored) * 6;
    const auto Coordinate = [&](uint32_t corner, uint32_t which) {
        return Real(Load32(map + 52) + corner * kCornerSize + uint32_t(int32_t(Short(axes + which * 2))) * 4);
    };

    // Is the edge between these two corners still in the actor's way?
    const auto IsInTheWay = [&](uint32_t from, uint32_t to) {
        const double fromX = Coordinate(from, 0), fromY = Coordinate(from, 1), toX = Coordinate(to, 0), toY = Coordinate(to, 1);
        const double x = Single(toX - fromX), y = Single(toY - fromY);
        double acrossX = y, acrossY = -x, length = Single(std::sqrt(Single(acrossY * acrossY + Single(y * y))));
        if (std::fabs(length) < tiny)
            length = zero;
        else
        {
            const double by = Single(one / length);
            acrossX = Single(by * y);
            acrossY = Single(acrossY * by);
        }
        // Both sides of the actor
        const double placeX = Real(point), placeY = Real(point + 4);
        const double rightX = Single(acrossX * width + placeX), rightY = Single(acrossY * width + placeY);
        const double leftX = Single(-width * acrossX + placeX), leftY = Single(acrossY * -width + placeY);
        const double aX = Single((side != 0 ? fromX : toX) - rightX), aY = Single((side != 0 ? fromY : toY) - rightY);
        const double bX = Single(fromX - leftX), bY = Single(fromY - leftY);
        if (length < tiny)
            return true;
        const uint32_t isBehind = Single(aY * y + Single(aX * x)) < zero ? 1 : 0;
        if (isBehind == side && Single(aX * y - Single(aY * x)) < zero)
            return true;
        return Single(bX * y - Single(bY * x)) < zero;
    };

    uint32_t ground = kNone, cameFrom = kNone;  // pieces of ground: the present one, and the one behind the last seam
    uint32_t corner = kNone;                    // the present corner
    // The edge was cut in two: the whole one has another number, which the link says
    const auto GoToWholeEdge = [&](uint32_t link) {
        const uint32_t other = Edge(Load32(link + 4));
        const bool isFirst = Load16(other + 12) == ground;
        if (!isFirst && Load16(other + 14) != ground)
            return false;
        const uint32_t which = isFirst ? 1 : 0;
        ground = Load16(other + 12 + which * 2);
        edge = Call(ctx, base, squad_member_before, map, uint32_t(Load16(other + 8 + which * 2)), ground) & 0xFFFF;
        const uint32_t at = Edge(edge), behind = Load16(at + 12) == ground ? Load16(at + 14) : Load16(at + 12);
        if (CanWalk(behind))
            cameFrom = behind;
        return true;
    };
    // The map goes on in another part of the level
    const auto GoOverSeam = [&](int32_t linkIndex) {
        const uint32_t bspOut = frame.Address(4), groundOut = frame.Address(8), edgeOut = frame.Address(24);
        Store16(bspOut, 0xFFFF);
        Store32(edgeOut, kNone);
        Store32(groundOut, ground);
        const bool isThere = True(Call(ctx, base, structure_bsp_find_connected_portal, bsp, uint32_t(linkIndex), bspOut, edgeOut, groundOut));
        if (isThere)
        {
            bsp = Load16(bspOut);
            map = Call(ctx, base, structure_bsp_get_pathfinding_data, bsp);
            edge = Load32(edgeOut);
        }
        ground = Load32(groundOut);
        return isThere;
    };
    // Does the map go on somewhere else at the present edge? Then goes there
    const auto GoOnElsewhere = [&] {
        const int32_t linkIndex = Short(Edge(edge) + 6);
        if (linkIndex == -1)
            return false;
        const uint32_t link = Load32(map + 76) + uint32_t(linkIndex) * way_links::kSize, kind = Load16(link);
        return kind == way_links::kIntersection ? GoToWholeEdge(link) : kind == way_links::kSeam && GoOverSeam(linkIndex);
    };
    // Turns around the present corner, from edge to edge, until it comes to ground on which one can't walk: there the outline goes on.
    // False if it doesn't come to such a place
    const auto TurnAround = [&] {
        const uint32_t startEdge = edge;
        for (int32_t turns = 0; turns <= kMostEdges; ++turns)
        {
            uint32_t nextCorner = corner;
            if (edge != startEdge && GoOnElsewhere())
            {
                // The corner has another number there
                const uint32_t at = Edge(edge);
                nextCorner = Load16(at + ((Load16(at + 12) == ground) == (side != 0) ? 0 : 2));
            }
            else
            {
                const uint32_t at = Edge(edge);
                ground = Load16(at + ((Load16(at + 2) == corner ? 1u : 0u) == side ? 14 : 12));
            }
            if (!CanWalk(ground) || ground == cameFrom)
                return true;
            corner = nextCorner;
            const uint32_t at = Edge(edge);
            const uint32_t following = side != 0 ? Call(ctx, base, squad_member_before, map, edge, ground) : Load16(at + (Load16(at + 14) == ground
                ? 10 : 8));
            edge = following & 0xFFFF;
            if (IsNothing(edge) || edge == startEdge)
                return false;
            if (const uint32_t then = Edge(edge); Load16(then) != nextCorner && Load16(then + 2) != nextCorner)
                return false;
        }
        return false;
    };

    uint32_t firstCorner = kNone, last = kNone, beforeLast = kNone;
    for (int32_t corners = 1;; ++corners)
    {
        // The actor stands on that side of the edge on which one can walk
        const uint32_t now = Edge(edge);
        const bool isFirstSide = CanWalk(Load16(now + 12));
        ground = Load16(now + (isFirstSide ? 12 : 14));
        if (!CanWalk(ground))
            return 0;
        const uint32_t second = Load16(now + 2), first = Load16(now);
        const bool isInTheWay = firstCorner == kNone || IsInTheWay(isFirstSide ? second : first, isFirstSide ? first : second);
        const uint32_t next = (isFirstSide != isInTheWay ? 1u : 0u) == side ? second : first;
        if (next == corner)
        {
            // Goes back to the corner from which it came: this is the one
            WriteVector(out, {Coordinate(next, 0), Coordinate(next, 1), Coordinate(next, 2)});
            return 1;
        }
        // Not when it goes in circles
        if (next == beforeLast || next == firstCorner)
            return 0;
        beforeLast = last;
        last = next;
        if (firstCorner == kNone)
            firstCorner = next;
        if (corners > kMostCorners)
            return 0;
        corner = next;
        if (!TurnAround())
            return 0;
    }
})

// Somebody has put a foot on the ground (or something else of a body touches it): makes the dust and the sound for what is there.
//   In:  r3 object; r4 what happens, for the effect; r5 which foot; f1 how loud
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82122330, biped_foot_touches_ground, {
    constexpr uint32_t kNowhere = 0x827832DC, kDown = 0x8203AB18, kUp = 0x8203AAE4;
    constexpr uint32_t kIsInAirOrWater = 0x80;  // unconfirmed
    const uint32_t object = ctx.r3.u32, what = ctx.r4.u32, foot = ctx.r5.u32;
    double loudness = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    const uint32_t data = Data(ctx, object), definition = TagData(Load32(data));
    const auto Effects = [&] { return Load32(definition + 140); };
    const auto Kind = [&] { return uint32_t(Load8(definition + 26)); };
    if (Load8(data + 1218) != 1 || Effects() == kNone)
        return object;

    // Where the foot is, or if it has no name, the middle of the object
    const uint32_t place = frame.Address(32), marker = frame.Address(112), found = frame.Address(80);
    if (int32_t(foot) < int32_t(Load32(definition + 1088)) &&
        int16_t(Call(ctx, base, object_markers_get, object, Load32(Load32(definition + 1092) + foot * 4), marker, 1u, 0u)) != 0)
        Copy(place, marker + 96, 12);
    else
        Call(ctx, base, object_get_origin, object, place);

    const uint32_t whose = data + 28;
    const double zero = Real(kZero);
    if ((Load32(data + 172) & kIsInAirOrWater) != 0)
    {
        const uint32_t material = Load16(data + 1320), direction = data + 1324;
        Call(ctx, base, point_get_depth_in_water, place);
        if (const double height = ctx.f1.f64; !(height < zero))
        {
            const double one = Real(kOne);
            loudness = height > zero ? (height < one ? height : one) : zero;
        }
        // The plane of the ground, when it stands on the level itself
        uint32_t plane = 0;
        const int32_t bsp = Short(data + 1098);
        if (bsp != -1 && Load32(data + 1112) == kNone && Load32(data + 1120) == kNone && Load32(data + 1104) != kNone)
        {
            const uint32_t shapes = Load32(kStructureTable + (TlsSlot(ctx, tls::kThreadIndex) * 64 + uint32_t(bsp)) * 4);
            const uint32_t number = Load16(Load32(shapes + 64) + Load32(data + 1104) * 12), from = Load32(shapes + 16) + (number & 0x7FFF) * 16;
            plane = frame.Address(48);
            if ((number & 0x8000) != 0)  // seen from its other side
                for (uint32_t i = 0; i < 4; ++i)
                    StoreFloat(plane + i * 4, -Real(from + i * 4));
            else
                Copy(plane, from, 16);
        }
        Store32(frame.Address(4), found);  // the ninth value goes on the stack
        Call(ctx, base, material_hit_find_effects, 0u, place, Effects(), uint32_t(Load16(kNowhere)), material, 0u, what, Kind());
        Call(ctx, base, effects_start_three_at_place, found, place, kDown, direction, whose, plane);
        ctx.f1.f64 = loudness;
        return Call(ctx, base, sound_play_three_at_point, found, place, kDown, direction, whose, object);
    }

    // Else looks below the body whether there is water
    if (Load32(data + 16) != kNone || int32_t(Load32(TagData(Load32(definition + 64)) + 172)) <= 0)
        return ctx.r3.u32;
    constexpr uint32_t kWhatToHit = 0x82F03BA4, kTenth = 0x82022DBC, kMinusOne = 0x82032938;
    const uint32_t from = frame.Address(16), way = frame.Address(64), hit = frame.Address(224), hitMaterial = frame.Address(256);
    Copy(from, data + uint32_t(Short(data + 316)) + 40, 12);
    Store16(hitMaterial, 0xFFFF);
    WriteVector(way, {zero, zero, Real(kMinusOne)});
    StoreFloat(from + 8, Single(Real(from + 8) + Real(kTenth)));
    if (!True(Call(ctx, base, collision_test_vector, h3::native::Whole{Load64(kWhatToHit)}, 1u, from, way, kNone, kNone, kNone, hit)))
        return ctx.r3.u32;
    Store32(frame.Address(4), found);
    Call(ctx, base, material_hit_find_effects, 0u, from, Effects(), uint32_t(Load16(kNowhere)), uint32_t(Load16(hitMaterial)), 1u, what,
        Kind());
    Call(ctx, base, effects_start_three_at_place, found, from, kDown, kUp, whose, 0u);
    ctx.f1.f64 = loudness;
    return Call(ctx, base, sound_play_three_at_point, found, from, kDown, kUp, whose, object);
})

// Finds out which background sounds are heard at a place: that of the room itself, and those of rooms near it, which come through the
// doors and get quieter with the distance.
//   In:  r3 scenario tag; r4 the room {BSP (s8), number (u8)}; r5 {.., +40 the place}; r8 where to put the sounds, the loudest first (32
//        bits each); r9 where to put how loud they are in decibels, or 0; r10 where to put the doors through which they come, or 0; ninth
//        value: where to put the rooms, or 0; tenth: where to put how many, or 0 (then the rest of the 64 places is filled with NONE)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82127618, structure_get_background_sounds, {
    constexpr uint32_t kBspSize = 108, kRoomSize = 220, kDoorSize = 40, kSoundSize = 84, kMost = 64, kSilence = 0xC2800000;  // -64 decibels
    constexpr uint32_t kIsNearer = 0x8228E050;  // the function that compares two sounds when they are sorted
    const uint32_t scenario = ctx.r3.u32, where = ctx.r4.u32, place = ctx.r5.u32 + 40, soundsOut = ctx.r8.u32, loudnessOut = ctx.r9.u32,
                   doorsOut = ctx.r10.u32, roomsOut = Load32(ctx.r1.u32 + 84), countOut = Load32(ctx.r1.u32 + 92);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1264);
    const double zero = Real(kZero), one = Real(kOne), endless = Real(kLargest);
    const uint32_t room = Load8(where + 1);
    const uint32_t structure = TagData(Load32(Load32(TagData(scenario) + 24) + uint32_t(int32_t(int8_t(Load8(where)))) * kBspSize + 12));
    const auto Room = [&](uint32_t which) { return Load32(structure + 184) + which * kRoomSize; };
    const auto SoundRange = [&](uint32_t sound) { return Real(Load32(structure + 268) + sound * kSoundSize + 60); };

    // For each sound: has it been found (one bit), how far away it is, through which door and from which room it comes
    const uint32_t foundBits = frame.Address(0), distances = frame.Address(16), doors = frame.Address(272), order = frame.Address(528),
                   rooms = frame.Address(784);
    const auto IsFound = [&](uint32_t sound) { return (Load32(foundBits + uint32_t(int32_t(sound) >> 5) * 4) & ShiftBit(sound & 31)) != 0; };
    const auto Found = [&](uint32_t sound, double distance, uint32_t door, uint32_t from) {
        const uint32_t word = foundBits + uint32_t(int32_t(sound) >> 5) * 4;
        StoreFloat(distances + sound * 4, distance);
        Store32(doors + sound * 4, door);
        Store32(rooms + sound * 4, from);
        Store32(word, Load32(word) | ShiftBit(sound & 31));
    };
    Store64(foundBits, 0);
    // The room's own sound isn't far away at all
    const uint32_t own = uint32_t(int32_t(Short(Room(room) + 28)));
    if (own != kNone)
        Found(own, zero, kNone, room);

    // Every door from which one comes to this room
    const uint32_t nearDoors = Load32(structure + 592) + uint32_t(int32_t(Short(Room(room) + 30))) * 28;
    double nearest = endless;
    for (int32_t i = 0; i < int32_t(Load32(nearDoors + 4)); ++i)
    {
        enum : uint32_t { kIsClosed = 8, kIsNoDoor = 32 };  // names unconfirmed
        const uint32_t number = Load16(Load32(nearDoors + 8) + uint32_t(i) * 2), door = number & 0x7FFF,
                       data = Load32(structure + 112) + door * kDoorSize;
        const uint32_t other = uint32_t(int32_t(Short(data + ((number & 0x8000) != 0 ? 2 : 0)))), bits = Load32(data + 24);
        const uint32_t sound = uint32_t(int32_t(Short(Room(other) + 28)));
        if ((bits & (kIsClosed | kIsNoDoor)) != 0 || sound == own)
            continue;
        Call(ctx, base, structure_cluster_pair_audibility, structure, room, other);
        const double around = ctx.f1.f64;
        Call(ctx, base, disc_distance, structure, data, place);
        const double distance = Single(ctx.f1.f64 + around);
        if (!(distance > nearest) && own != kNone)
        {
            nearest = distance;
            Store32(doors + own * 4, door);
        }
        if (sound == kNone || around > SoundRange(sound))
            continue;
        // It must be nearer than through the doors before, and near enough at all
        if (distance > (IsFound(sound) ? Real(distances + sound * 4) : SoundRange(sound)))
            continue;
        Found(sound, distance, door, other);
    }

    // Sorts them, the nearest first
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(structure + 264)); ++i)
    {
        Store32(order + i * 4, i);
        if (!IsFound(i))
            StoreFloat(distances + i * 4, endless);
    }
    if (const uint32_t count = Load32(structure + 264); count >= 2)
        Call(ctx, base, sort_values, order, count, kIsNearer, distances);
    if (countOut != 0)
        Store32(countOut, 0);

    // How loud: gets quieter first slowly, then fast, then slowly again
    const auto Loudness = [&](uint32_t sound) {
        constexpr uint32_t kLeastRange = 0x8203AA78, kTiny = 0x8202490C, kPerDecibel = 0x820009BC, kThree = 0x820242D4, kTwo = 0x820242D8;
        double range = SoundRange(sound);
        if (const double least = Real(kLeastRange); !(range > least))
            range = least;
        const double distance = Real(distances + sound * 4);
        double t;
        if (std::fabs(range) < Real(kTiny))
            t = distance < range ? one : zero;
        else
        {
            t = Single(Single(distance - range) / -range);
            t = t > zero ? (t < one ? t : one) : zero;
        }
        const auto Gain = [&](double decibels) {
            ctx.f1.f64 = Single(decibels * Real(kPerDecibel));
            Call(ctx, base, game_exp);
            return Single(ctx.f1.f64);
        };
        const double silent = Gain(-64.0), full = Gain(0.0), square = Single(t * t);
        double smooth = Single(square * Real(kThree) - Single(Single(square * t) * Real(kTwo)));
        smooth = smooth > zero ? (smooth < one ? smooth : one) : zero;
        ctx.f1.f64 = Single(Single(full - silent) * smooth + silent);
        return Call(ctx, base, gain_to_decibels);
    };
    const int32_t all = int32_t(Load32(structure + 264)), count = all < int32_t(kMost) ? all : int32_t(kMost);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t at = uint32_t(i) * 4, sound = Load32(order + at);
        const bool isFound = IsFound(sound);
        if (!isFound && countOut != 0)
            break;
        Store32(soundsOut + at, isFound ? sound : kNone);
        if (loudnessOut != 0)
            Store32(loudnessOut + at, isFound && sound != kNone ? Loudness(sound) : kSilence);
        if (doorsOut != 0)
            Store32(doorsOut + at, isFound ? Load32(doors + sound * 4) : kNone);
        if (roomsOut != 0)
            Store32(roomsOut + at, isFound ? Load32(rooms + sound * 4) : kNone);
        if (countOut != 0)
            Store32(countOut, Load32(countOut) + 1);
    }
    return ctx.r3.u32;
})
