// How an AI character drives and walks: which way it steers on the ground, if something is in the way, and which sectors a straight way
// crosses. Then two small ones: what a character does on its way to a fight, and where it looks when nobody is there to look at.
//
// The ground on which characters can go is divided into sectors, areas with straight edges. Each edge knows the sector on both of its
// sides, so a straight way can be followed from one to the next: that is path_walk_sectors. path_find_obstacle uses it for a way that is
// as wide as the character, and actor_drive_update steers around what that finds.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/way_links.h"
#include "types/speech_names.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820AD658, ai_globals_get_global_dialogue);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820BB210, vector2d_angle_between);
H3_GAME_FUNCTION(820BB3B0, actor_get_driving_speed);
H3_GAME_FUNCTION(820BBBD0, vector_to_basis_local);
H3_GAME_FUNCTION(820C94A0, path_find_obstacle);
H3_GAME_FUNCTION(820C99D8, circle_nearest_hit);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820C9C20, path_walk_sectors);
H3_GAME_FUNCTION(820CED68, path_edge_cross);
H3_GAME_FUNCTION(820CF038, path_machine_reference_open);
H3_GAME_FUNCTION(820D1468, arc_cosine_clamped);
H3_GAME_FUNCTION(8211E510, object_get_point);
H3_GAME_FUNCTION(821963B0, actor_get_direction_to_goal);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8250B200, ai_direction_from_flags);
H3_GAME_FUNCTION(8251B5C0, ai_straight_path_between_points);
H3_GAME_FUNCTION(82530F30, actor_find_new_target);
H3_GAME_FUNCTION(825637A0, actor_prop_refs_clear_state_3);
H3_GAME_FUNCTION(82564F90, actor_say_about_known);
H3_GAME_FUNCTION(82568650, find_free_direction);
H3_GAME_FUNCTION(825689B8, actor_recent_target_remember);
H3_GAME_FUNCTION(82568CC0, actor_can_turn_to_direction);
H3_GAME_FUNCTION(8256E488, actor_get_aim_for_next_look);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace speech = h3::native::speech;
    namespace ground_flags = h3::native::ground_flags;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kForward = 0x8203AACC, kUp = 0x8203AAE4;  // the directions (1, 0, 0) and (0, 0, 1)
    constexpr uint32_t kMinusOne = 0x82032938, kTwo = 0x820242D8;
    constexpr uint32_t kDirections = 0x8203AB30;  // for each of the six main directions, which two of x, y and z are left: 6 bytes each
    constexpr uint32_t kNoneShort = 0xFFFF;
    // In an actor
    constexpr uint32_t kOwnObject = 20, kCharacter = 92, kPlace = 856, kFacing = 940;

    using namespace h3::native::cseries::vectors;
    // from + direction * by, rounded only once
    Vector Along(const Vector& from, const Vector& direction, double by)
    {
        return {Single(direction.x * by + from.x), Single(direction.y * by + from.y), Single(direction.z * by + from.z)};
    }
    Vector Scaled(const Vector& a, double by) { return {Single(a.x * by), Single(a.y * by), Single(a.z * by)}; }
    double Clamp(double value, double low, double high)
    {
        const double atLeast = value > low ? value : low;
        return atLeast < high ? atLeast : high;
    }
    // Properties of a character's kind come in groups. A kind that doesn't have a group takes it from its parent kind.
    //   group: where in the definition the count of this group is; its address comes after that. 0 if nobody has it
    uint32_t CharacterProperties(uint32_t character, uint32_t group)
    {
        while (character != kNone)
        {
            const uint32_t definition = TagData(character);
            if (int32_t(Load32(definition + group)) > 0)
                return Load32(definition + group + 4);
            character = Load32(definition + 16);
        }
        return 0;
    }
    bool FollowsWay(uint32_t actor) { return Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1; }
    // Seconds as whole ticks, rounded
    int32_t ToTicks(const PPCContext& ctx, double seconds)
    {
        const double ticksPerSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return objects::TruncateToInt32(Single(ticksPerSecond * seconds + Real(kHalf)));
    }

    // A sector is written as {which BSP, s16; which sector}. All bits set: none
    constexpr uint32_t kSectorSize = 8;  // {+0 bits, .., +4 its first edge}
    uint32_t SectorBits(PPCContext& ctx, uint8_t* base, uint32_t bsp, uint32_t sector)
    {
        const uint32_t map = Call(ctx, base, structure_bsp_get_pathfinding_data, bsp);
        return Load16(Load32(map + 4) + uint32_t(int32_t(int16_t(sector))) * kSectorSize);
    }
}

// Decides where a character that walks or drives goes in this tick: in which direction it turns and how it pushes itself.
//   In:  r3 the actor; r4 its body or vehicle; r5 the way that is left to go, changed when it has to go around something; r6 where to put
//        in which direction it looks; r7 where to put how it pushes (ahead, left, up, each -1 to 1); r8 0 in the first call for a tick
//   Out: r3 = 1 when it is there
// (name unconfirmed)
H3_REPLACE_INT(820C6B00, actor_drive_update, {
    constexpr uint32_t kSameDirection = 0x8202215C;  // 0.95
    // Bits at +1720: has a way to go, looks somewhere else on its way, was blocked, looks in its own direction
    constexpr uint32_t kHasWay = 1, kLooksElsewhere = 2, kIsBlocked = 0x200, kKeepsFacing = 0x400;
    constexpr uint32_t kTurnsThere = 2;  // bit at +1726
    constexpr uint32_t kLooksAt = 2068, kWasSteering = 2156;
    const uint32_t handle = ctx.r3.u32, bodyHandle = ctx.r4.u32, wayAt = ctx.r5.u32, facingOut = ctx.r6.u32, pushOut = ctx.r7.u32,
                   callNumber = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 432);
    const uint32_t facing = frame.Address(64), push = frame.Address(80), way = frame.Address(96), ownFacing = frame.Address(112),
                   aim = frame.Address(128), work = frame.Address(144), hit = frame.Address(160), place = frame.Address(200);
    const uint32_t actor = Actor(ctx, handle);
    // How it uses its vehicle {.., +36 how wide, +40 how near is near enough, +84 .., +104 most push}, and how its kind moves
    const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(Data(ctx, bodyHandle)));
    const uint32_t movement = CharacterProperties(Load32(actor + kCharacter), 360);
    const uint32_t bits = Load32(actor + 1720) & ~kIsBlocked;
    const double zero = Real(kZero), one = Real(kOne);
    Store32(actor + 1720, bits);
    if (int16_t(callNumber) == 0)
        StoreFloat(actor + 2140, Real(actor + 2148));
    Call(ctx, base, object_get_origin, bodyHandle, place);
    // On the ground only the direction as seen from above matters
    Copy(ownFacing, actor + kFacing, 8);
    StoreFloat(ownFacing + 8, zero);
    Call(ctx, base, vector3d_normalize, ownFacing);
    if (ctx.f1.f64 == zero)
        Copy(ownFacing, kForward, 12);
    if (Load8(actor + 1567) != 0)
        Store32(actor + 1720, bits | kKeepsFacing);
    Copy(way, wayAt, 8);
    StoreFloat(way + 8, zero);
    Call(ctx, base, vector3d_normalize, way);
    double distance = ctx.f1.f64;
    if (distance == zero)
        Store32(actor + 1720, Load32(actor + 1720) & ~kHasWay);
    Copy(facing, ownFacing, 12);
    Copy(push, kZeroVector, 12);

    const auto Finish = [&](uint32_t isThere) {
        Copy(facingOut, facing, 12);
        Copy(pushOut, push, 12);
        return isThere;
    };
    if (properties == 0 || movement == 0)
        return Finish(0);
    const bool hasWay = (Load32(actor + 1720) & kHasWay) != 0;
    if (!hasWay || distance < Real(properties + 40))
    {
        // Nowhere to go, or already there: it only turns
        Call(ctx, base, actor_get_aim_for_next_look, handle, bodyHandle, ownFacing, facing);
        return Finish(hasWay ? 1 : 0);
    }

    // Does it bump into an edge on one side only? Then it goes a bit to the other side
    const double width = Real(properties + 36);
    Call(ctx, base, actor_update_own_location, handle);
    Store32(frame.Address(52), 0);  // the values after the eighth go on the stack
    Store8(frame.Address(47), 0);
    Store32(frame.Address(4), way);
    Store32(frame.Address(60), hit);
    Store8(frame.Address(39), 0);
    Store8(frame.Address(31), 0);
    ctx.f1.f64 = width;
    ctx.f2.f64 = distance;
    const uint32_t ownPlace = actor + kPlace;
    const uint32_t isBlocked =
        Call(ctx, base, path_find_obstacle, 0u, 0u, kNone, 2u, 1u, ownPlace, Load32(actor + 936), Load32(kUsualPathSettings));
    const uint32_t isLeftBlocked = Load8(hit + 18), isRightBlocked = Load8(hit + 19);
    if (!True(isBlocked) && isLeftBlocked != isRightBlocked)
    {
        // From the end of the way, to the side: how far does it get?
        const Vector direction = ReadVector(way), here = ReadVector(ownPlace);
        const Vector side = isLeftBlocked != 0 ? Vector{-direction.y, direction.x, zero} : Vector{direction.y, -direction.x, zero};
        const Vector end = Along(here, direction, distance);
        WriteVector(aim, side);
        WriteVector(work, end);
        ctx.f1.f64 = width;
        Call(ctx, base, ai_sector_path_test, work, Load32(hit + 4), Load32(kUsualPathSettings), aim, 0u, 0u, hit);
        if (Load8(hit) != 0)
        {
            const Vector moved = Along(end, side, -Single(width - Real(hit + 24))), now = ReadVector(ownPlace);
            WriteVector(way, {Single(moved.x - now.x), Single(moved.y - now.y), Single(moved.z - now.z)});
            Copy(wayAt, way, 12);
            Call(ctx, base, vector3d_normalize, way);
            distance = ctx.f1.f64;
        }
    }

    // Does it still look at something else while it goes? Not if that is too much ahead, then it doesn't matter
    bool looksElsewhere = (Load32(actor + 1720) & kLooksElsewhere) != 0;
    if (looksElsewhere && distance > Real(properties + 36))
    {
        const double most = Clamp(Real(Load16(actor + kWasSteering) == 0 ? movement + 20 : movement + 16), zero, one);
        const Vector looks = ReadVector(actor + kLooksAt), toGo = ReadVector(wayAt);
        const double ahead = Single(Single(looks.y * toGo.y + Single(toGo.x * looks.x)) / distance);
        if (ahead > most)
            looksElsewhere = false;
    }
    constexpr uint32_t kMoves = 1024;  // in a body: bit 0, it slides or falls and can't steer freely (probably)
    const auto IsSliding = [&](uint32_t object) { return (Load32(Data(ctx, object) + kMoves) & 1) != 0; };
    const bool steers = IsSliding(Load32(actor + kOwnObject)) ||
                        (!looksElsewhere && (!(distance < Real(properties + 84)) || (Load16(actor + 1726) & kTurnsThere) == 0));
    if (steers)
    {
        // Looks where it goes
        Copy(facing, wayAt, 8);
        StoreFloat(facing + 8, zero);
        Call(ctx, base, vector3d_normalize, facing);
        if (ctx.f1.f64 == zero)
            Copy(facing, actor + kFacing, 12);
    }
    else
    {
        // Goes in one direction and looks in another
        Copy(aim, wayAt, 12);
        if (looksElsewhere)
        {
            const double far = Real(movement + 12), near = Real(movement + 8);
            Copy(facing, actor + kLooksAt, 12);
            if (distance < far && FollowsWay(Actor(ctx, handle)) && Load8(actor + 1836) != 0)
            {
                // Near the end it begins to look where it has to look then. Between two distances both directions are mixed
                const uint32_t step = actor + 1836 + uint32_t(Byte(actor + 1836 + 63)) * 28;
                Call(ctx, base, object_get_point, Load32(actor + kOwnObject), 1u, step + 76, 0u, 0u, 0u, hit);
                if (True(Call(ctx, base, actor_get_direction_to_goal, actor + 1516, handle, 1u, hit, work, 0u, 0u)))
                {
                    const double part = distance < near ? one : Single(one - Single(Single(distance - near) / Single(far - near)));
                    StoreFloat(facing + 8, zero);
                    StoreFloat(work + 8, zero);
                    Call(ctx, base, vector3d_normalize, facing);
                    Call(ctx, base, vector3d_normalize, work);
                    const double rest = Single(one - part);
                    const double x = Single(Single(Real(facing) * rest) + Single(Real(work) * part));
                    const double y = Single(Single(Real(facing + 4) * rest) + Single(Real(work + 4) * part));
                    StoreFloat(facing, x);
                    StoreFloat(facing + 4, y);
                }
            }
        }
        else if ((Load16(actor + 1726) & kTurnsThere) != 0)
            Copy(facing, actor + 1768, 12);
        StoreFloat(aim + 8, zero);
        StoreFloat(facing + 8, zero);
        Call(ctx, base, vector3d_normalize, facing);
        if (ctx.f1.f64 == zero)
            Copy(facing, actor + kFacing, 12);
        Call(ctx, base, vector3d_normalize, aim);
        if (ctx.f1.f64 == zero)
            Copy(aim, facing, 12);
        Call(ctx, base, vector_to_basis_local, handle, 0u, aim, ownFacing, work);
    }

    bool pushes = true;
    if (const uint32_t object = Load32(actor + kOwnObject); object != kNone && IsSliding(object))
    {
        // It may only push when it already looks in the right direction
        const double same = Single(Real(way) * Real(ownFacing) + Single(Real(way + 4) * Real(ownFacing + 4)));
        if (same < Real(kSameDirection))
        {
            pushes = false;
            Store32(actor + 1720, Load32(actor + 1720) | kKeepsFacing);
        }
    }
    if (pushes)
    {
        Vector wanted;
        if (steers)
        {
            Copy(push, kForward, 12);
            wanted = ReadVector(push);
        }
        else
        {
            // The largest of the three parts becomes a full push
            wanted = ReadVector(work);
            Copy(push, work, 12);
            const double side = std::fabs(wanted.y) > std::fabs(wanted.z) ? std::fabs(wanted.y) : std::fabs(wanted.z);
            const double most = std::fabs(wanted.x) > side ? std::fabs(wanted.x) : side;
            wanted = Scaled(wanted, Single(one / most));
        }
        ctx.f1.f64 = distance;
        Store8(frame.Address(7), steers ? 0 : 1);  // the ninth value goes on the stack
        Call(ctx, base, actor_get_driving_speed, handle, bodyHandle, place, way, facing, ownFacing, 0u);
        double speed = ctx.f1.f64;
        if (const double most = Real(properties + 104); most > zero)
            speed = Clamp(speed, -most, most);
        const Vector full = Scaled(wanted, speed);
        const double least = Real(kMinusOne);
        WriteVector(push, {Clamp(full.x, least, one), Clamp(full.y, least, one), Clamp(full.z, least, one)});
    }
    Store16(actor + kWasSteering, steers ? 1 : 0);
    return Finish(0);
})

// Tells what is in the way of a character that goes straight: an edge of the ground, also at its left and right side, or one of the
// obstacles.
//   In:  r4 obstacles (see circle_nearest_hit), or 0; r5 one that doesn't count; r6 and r7 which direction is up; r8 from; r9 its sector;
//        r10 the sector of the end; f1 how wide it is; f2 how far it goes; on the stack: 9th the direction, 10th 1: only look at
//        obstacles, 11th 1: keep its width away from the end, too, 12th passed on for the obstacles, 13th a list of edges that are
//        blocked, 14th where to put it {how far, +4 the sector there, +8 which edge, +12 its BSP, +14 +16 which obstacle, +18 and +19 left
//        and right blocked}
//   Out: r3 = 1 when something is in the way
// (name unconfirmed)
H3_REPLACE_INT(820C94A0, path_find_obstacle, {
    const uint32_t callerStack = ctx.r1.u32;
    const uint32_t obstacles = ctx.r4.u32, ignored = ctx.r5.u32, upAxis = ctx.r6.u32, upSign = ctx.r7.u32, from = ctx.r8.u32,
                   fromSector = ctx.r9.u32, toSector = ctx.r10.u32;
    const double width = ctx.f1.f64, length = ctx.f2.f64;
    const uint32_t directionAt = Load32(callerStack + 84), blockedEdges = Load32(callerStack + 132), out = Load32(callerStack + 140);
    const bool onlyObstacles = Load8(callerStack + 111) != 0, keepsAway = Load8(callerStack + 119) != 0;
    const uint32_t skipsSome = Load8(callerStack + 127);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 384);
    // What a walk over the sectors gives {found, .., +16 sector, +20 edge, +24 how far, .., 48 bytes}
    const uint32_t noSector = frame.Address(0), end = frame.Address(8), up = frame.Address(24), walk = frame.Address(48),
                   sideWalk = frame.Address(96), sideStart = frame.Address(144);
    const uint32_t fromHome = callerStack + 68, toHome = callerStack + 76;  // the places of these two values on the stack
    Store32(fromHome, fromSector);
    Store32(toHome, toSector);
    StoreFloat(out, length);
    Store16(out + 4, kNoneShort);
    Store16(out + 6, kNoneShort);
    Store32(out + 8, kNoneShort);
    for (const uint32_t at : {12u, 14u, 16u})
        Store16(out + at, kNoneShort);
    Store8(out + 18, 0);
    Store8(out + 19, 0);
    const double counts = keepsAway ? Single(length - width) : length;
    uint32_t isFound = 0;

    if (!onlyObstacles && !True(Call(ctx, base, pathfinding_sector_reference_valid, fromHome)))
        isFound = 1;  // it isn't on any ground on which one can walk
    else if (!onlyObstacles)
    {
        // Which way is up on this ground? There may be ground on walls, too
        const uint32_t bits = SectorBits(ctx, base, uint32_t(Load16(fromHome)), Load16(fromHome + 2));
        Store32(noSector, kNone);
        if ((bits & ground_flags::kStep) == 0)
            Call(ctx, base, ai_direction_from_flags, uint32_t(int32_t(int16_t(bits))), up);
        else
            Copy(up, kUp, 12);
        uint32_t allowed = bits & ground_flags::kEverySide;
        const Vector start = ReadVector(from), direction = ReadVector(directionAt);
        WriteVector(end, Along(start, direction, length));
        const uint32_t isEndKnown = Call(ctx, base, pathfinding_sector_reference_valid, toHome);
        const uint32_t endBsp = Load16(toHome), endSector = Load16(toHome + 2);
        if (True(isEndKnown))
        {
            const uint32_t endBits = SectorBits(ctx, base, endBsp, endSector);
            allowed |= endBits & ground_flags::kEverySide;
            if ((endBits & ground_flags::kStep) != 0)
                allowed |= ground_flags::kFloor;
        }

        // The middle of the way
        ctx.f1.f64 = length;
        if (True(Call(ctx, base, path_walk_sectors, from, fromSector, toSector, directionAt, 0u, allowed, blockedEdges, walk)))
        {
            const double far = Real(walk + 24);
            const uint32_t bsp = Load16(walk + 16);
            const bool hasEnd = endBsp != kNoneShort || endSector != kNoneShort;
            // Something at the very end counts too, unless it is the sector where it wants to go
            if (far < counts || (hasEnd && (bsp != endBsp || Load16(walk + 18) != endSector)))
            {
                const uint32_t edge = Load32(walk + 20);
                StoreFloat(out, far);
                isFound = 1;
                Store16(out + 12, bsp);
                Store32(out + 8, edge);
            }
        }

        // Then the same from a step to the side, and to the other side
        const Vector u = ReadVector(up), d = ReadVector(directionAt);
        const Vector side = {Single(d.z * u.y - Single(d.y * u.z)), Single(d.x * u.z - Single(d.z * u.x)), Single(d.y * u.x - Single(d.x * u.y))};
        const uint32_t nowhere = Load32(noSector);
        uint32_t reachesEnd = 0;
        const auto LookFromSide = [&](const Vector& step, uint32_t isBlockedAt, bool isFirst) {
            WriteVector(up, step);
            ctx.f1.f64 = width;
            Call(ctx, base, ai_sector_path_test, from, fromSector, nowhere, up, 0u, 0u, sideStart);
            ctx.f1.f64 = length;
            const uint32_t isHit =
                Call(ctx, base, path_walk_sectors, sideStart + 4, Load32(sideStart + 16), nowhere, directionAt, 0u, allowed, blockedEdges,
                    sideWalk);
            if (isFirst)
                reachesEnd = Load8(walk);
            if (!True(isHit))
                return;
            const double far = Real(sideWalk + 24);
            if (!(far < counts))
                return;
            Store8(out + isBlockedAt, 1);
            if (!(far < Real(out)))
                return;
            // It counts only if one can't go from there to the end in a straight line
            if (reachesEnd == 0 &&
                !True(Call(ctx, base, ai_straight_path_between_points, sideWalk + 4, Load32(sideWalk + 16), end, toSector, blockedEdges)))
                return;
            const uint32_t edge = Load32(sideWalk + 20);
            StoreFloat(out, far);
            const uint32_t bsp = Load16(sideWalk + 16);
            isFound = 1;
            Store32(out + 8, edge);
            Store16(out + 12, bsp);
        };
        LookFromSide(side, 18, true);
        LookFromSide(Scaled(side, Real(kMinusOne)), 19, false);
    }

    if (obstacles != 0)
    {
        // The obstacles are circles, seen from above: only two of the three numbers of each place are needed
        const uint32_t axes = kDirections + (uint32_t(int32_t(int16_t(upAxis))) * 2 + (upSign & 0xFF)) * 6;
        const uint32_t first = uint32_t(Short(axes)) * 4, second = uint32_t(Short(axes + 2)) * 4;
        const uint32_t nearest = frame.Address(0);  // {how far, which}
        StoreFloat(end, Real(from + first));
        StoreFloat(end + 4, Real(from + second));
        StoreFloat(up, Real(directionAt + first));
        StoreFloat(up + 4, Real(directionAt + second));
        ctx.f1.f64 = width;
        ctx.f2.f64 = length;
        if (True(Call(ctx, base, circle_nearest_hit, obstacles, ignored, end, up, 0u, 0u, skipsSome, nearest)))
        {
            if (const double far = Real(nearest); far < Real(out) && far < counts)
            {
                const uint32_t which = Load16(nearest + 4), part = Load16(nearest + 6);
                StoreFloat(out, far);
                isFound = 1;
                Store32(out + 8, kNoneShort);
                Store16(out + 12, kNoneShort);
                Store16(out + 14, which);
                Store16(out + 16, part);
            }
        }
    }
    // In which sector is that place?
    ctx.f1.f64 = Real(out);
    Call(ctx, base, ai_sector_path_test, from, fromSector, toSector, directionAt, 0u, blockedEdges, sideStart);
    Store32(out + 4, Load32(sideStart + 16));
    return isFound;
})

// Goes straight ahead from sector to sector until the end, or until an edge can't be crossed.
//   In:  r3 from; r4 its sector; r5 the sector of the end, or none; r6 the direction; r8 bits: on which kinds of ground it can go; r9
//        edges that are blocked {bits: which of them count, how many, from +4 8 bytes each}, or 0; r10 where to put it {it was stopped, +4
//        place, +16 sector, +20 edge, +24 how far, +28 it left the plain ground, +32 there}; f1 how far
//   Out: r3 = 1 when something is in the way
// (name unconfirmed)
H3_REPLACE_INT(820C9C20, path_walk_sectors, {
    constexpr uint32_t kStartOfPlain = 0x8273A1C0;                                                        // a number that the game sets
    constexpr uint32_t kShortest = 0x82001038, kLittleBeyond = 0x82001F70, kLittleBack = 0x82000DB8, kNearEnd = 0x82000CF0;  // twice as precise
    constexpr int32_t kMostSteps = 200, kMostEdges = 2000;
    const uint32_t from = ctx.r3.u32, startSector = ctx.r4.u32, endSector = ctx.r5.u32, directionAt = ctx.r6.u32, blockedEdges = ctx.r9.u32,
                   out = ctx.r10.u32, callerStack = ctx.r1.u32;
    uint32_t allowed = ctx.r8.u32;
    double length = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    const uint32_t startHome = callerStack + 28, endHome = callerStack + 36;  // the places of these two values on the stack
    const double zero = Real(kZero);
    double reached = Real(kStartOfPlain);
    Store32(endHome, endSector);
    Store32(startHome, startSector);
    Store8(out, 0);
    Store16(out + 18, kNoneShort);
    Store16(out + 16, kNoneShort);
    StoreFloat(out + 24, length);
    StoreFloat(out + 32, Real(kLargest));
    Store32(out + 20, kNoneShort);
    Store8(out + 28, 0);
    uint32_t before = startSector;  // the sector where it is now, and later the one before

    // The place that belongs to a distance
    const auto StorePlace = [&](double far) { WriteVector(out + 4, Along(ReadVector(from), ReadVector(directionAt), far)); };
    // It went all the way
    const auto Free = [&](bool storesSector) -> uint32_t {
        if (storesSector)
            Store32(out + 16, before);
        Store32(out + 20, kNoneShort);
        Store8(out, 0);
        StoreFloat(out + 24, length);
        StorePlace(length);
        return 0;
    };
    if (startSector == endSector || !True(Call(ctx, base, pathfinding_sector_reference_valid, startHome)))
        return Free(true);

    // Which way is up in the last sector, or if that isn't known, in the first one?
    const uint32_t startBsp = startSector >> 16;
    const uint32_t startSectors = Load32(Call(ctx, base, structure_bsp_get_pathfinding_data, startBsp) + 4);
    const uint32_t startAt = startSectors + uint32_t(int32_t(int16_t(startSector))) * kSectorSize;
    const uint32_t bits =
        True(Call(ctx, base, pathfinding_sector_reference_valid, endHome)) ? SectorBits(ctx, base, endSector >> 16, endSector)
            : uint32_t(Load16(startAt));
    const uint32_t up = frame.Address(104);
    if ((bits & ground_flags::kStep) == 0)
        Call(ctx, base, ai_direction_from_flags, uint32_t(int32_t(int16_t(bits))), up);
    else
        Copy(up, kUp, 12);
    const Vector u = ReadVector(up), d = ReadVector(directionAt);
    const double upX = std::fabs(u.x), upY = std::fabs(u.y), upZ = std::fabs(u.z);
    const uint32_t axis = !(upZ < upY) && !(upZ < upX) ? 2 : upY < upX ? 0 : 1;
    const bool isPositive = Real(up + axis * 4) > zero;
    // A direction at a right angle to the way: how far a point is in that direction tells on which side of the way it is
    const Vector side = {Single(d.z * u.y - Single(d.y * u.z)), Single(d.x * u.z - Single(d.z * u.x)), Single(d.y * u.x - Single(d.x * u.y))};
    const uint32_t edgeEnd = frame.Address(72), edgeStart = frame.Address(88), direction2D = frame.Address(104), from2D = frame.Address(120);
    WriteVector(edgeEnd, side);
    const double sideLength = Single(std::sqrt(Single(side.z * side.z + Single(side.y * side.y + Single(side.x * side.x)))));
    if (!(sideLength > ppc::LoadDouble(kShortest)))
        return Free(true);  // straight up or down
    if ((allowed & ground_flags::kFloor) == 0)
    {
        if ((Load16(startAt) & ground_flags::kStep) != 0)
            allowed |= ground_flags::kFloor;
    }
    else
        allowed |= ground_flags::kStep;

    // From here on it is a flat map: only two of the three numbers of each place are used, and the third one tells the height
    const uint32_t axes = kDirections + (axis * 2 + (isPositive ? 1 : 0)) * 6;
    const auto Axis = [&](uint32_t which) { return uint32_t(Short(axes + which * 2)) * 4; };
    const uint32_t first = Axis(0), second = Axis(1);
    const double startX = Real(from + first), startY = Real(from + second), sideX = Real(edgeEnd + first), sideY = Real(edgeEnd + second);
    StoreFloat(from2D + 8, Real(from + Axis(2)));
    StoreFloat(edgeStart + 4, sideY);
    StoreFloat(from2D + 4, startY);
    StoreFloat(direction2D, Real(directionAt + first));
    StoreFloat(direction2D + 4, Real(directionAt + second));
    StoreFloat(edgeStart, sideX);
    StoreFloat(from2D, startX);
    Call(ctx, base, vector2d_normalize, direction2D);
    length = Single(ctx.f1.f64 * length);
    const double ownSide = Single(sideX * startX + Single(startY * sideY));
    // Reads a corner of a sector. Gives on which side of the way it is: more than 0 on one, less on the other
    const auto ReadCorner = [&](uint32_t map, uint32_t corner, uint32_t to) {
        const uint32_t at = Load32(map + 52) + corner * 12;
        const double y = Real(at + second);
        StoreFloat(to + 4, y);
        const double x = Real(at + first);
        StoreFloat(to, x);
        return Single(Single(x * sideX + Single(y * sideY)) - ownSide);
    };

    const uint32_t nextAt = frame.Address(52), mapAt = frame.Address(60);
    uint32_t map = Call(ctx, base, structure_bsp_get_pathfinding_data, startBsp), current = startSector;
    Store32(nextAt, startSector);
    Store32(mapAt, map);
    for (int32_t steps = 0;;)
    {
        if (current == kNone)
            return Free(true);
        // The sector where it is now
        const uint32_t last = before;
        before = current;
        const uint32_t sector = Load32(map + 4) + (current & 0xFFFF) * kSectorSize;
        if ((Load16(sector) & ground_flags::kFloor) == 0 && Load8(out + 28) == 0)
        {
            StoreFloat(out + 32, reached);
            Store8(out + 28, 1);
        }
        if (current == endSector)
            return Free(true);
        const uint32_t firstEdge = Load32(sector + 4);
        Store32(nextAt, kNone);

        // Goes around its edges until it finds the one where the way leaves it
        bool isCrossed = false, isFirst = true;
        uint32_t edge = firstEdge, edgeIndex = kNone, edgeAt = 0;
        double endSide = 0;
        for (int32_t count = 1; count <= kMostEdges && edge != kNone && edge != kNoneShort; ++count)
        {
            // An edge {corners, +4 bits, +6 what is there, such as a door, +8 +10 the next edge in the sector on each side, +12 +14 the
            // sectors}
            edgeAt = Load32(map + 16) + edge * 16;
            edgeIndex = edge;
            const bool isOtherSide = Load16(edgeAt + 14) == (current & 0xFFFF);
            const uint32_t next = Load16(edgeAt + (isOtherSide ? 10 : 8));
            const uint32_t corner = Load16(edgeAt + (isOtherSide ? 0 : 2));
            edge = next == Load32(sector + 4) ? kNoneShort : next;
            double startSide;
            if (isFirst)
            {
                startSide = ReadCorner(map, Load16(edgeAt + (isOtherSide ? 2 : 0)), edgeStart);
                isFirst = false;
            }
            else
            {
                startSide = endSide;
                Copy(edgeStart, edgeEnd, 8);
            }
            endSide = ReadCorner(map, corner, edgeEnd);
            if (startSide > zero || endSide < zero)
                continue;  // both corners on the same side, or the way comes in here

            Store32(frame.Address(4), nextAt);  // the values after the eighth go on the stack
            Store32(frame.Address(12), mapAt);
            Store8(frame.Address(23), isOtherSide ? 1 : 0);
            Store32(frame.Address(28), edgeStart);
            Store32(frame.Address(36), edgeEnd);
            Store32(frame.Address(44), out);
            Call(ctx, base, path_edge_cross, map, edgeAt, before, allowed, edgeIndex, from2D, direction2D);
            StorePlace(Real(out + 24));
            // Not back to where it came from
            if (Load8(out) == 0 && Load32(nextAt) == last)
                continue;
            isCrossed = true;
            break;
        }
        if (isCrossed)
        {
            const double far = Real(out + 24);
            if (Single(far - reached) < ppc::LoadDouble(kLittleBack) && steps > 0)
                return Free(true);  // it goes back: something is wrong with the ground here
            reached = far;
            if (Single(far - length) > ppc::LoadDouble(kLittleBeyond))
            {
                // The way ends before this edge. Is that where it should end?
                const uint32_t stopped = Load32(out + 16);
                if (endSector == kNone || stopped == endSector)
                    return Free(false);
                if (Load32(nextAt) == endSector && Single(far - length) < ppc::LoadDouble(kNearEnd))
                {
                    Store32(out + 16, Load32(nextAt));
                    return Free(false);
                }
                StoreFloat(out + 24, zero);
                Store8(out, 1);
                Store32(out + 20, kNoneShort);
                StorePlace(length);
                return 1;
            }
            if (Load8(out) != 0)
                return 1;
            const auto IsBlocked = [&] {
                constexpr uint32_t kMayBeBlocked = 0x20;
                if (blockedEdges != 0 && (Load16(edgeAt + 4) & kMayBeBlocked) != 0)
                {
                    const int32_t count = Short(blockedEdges + 2);
                    for (int32_t i = 0; i < count; ++i)
                    {
                        const uint32_t one = blockedEdges + uint32_t(i) * 8;
                        const uint32_t bit = (i & 0x3F) < 32 ? 1u << (i & 0x3F) : 0;
                        if (Load16(one + 4) == kNoneShort && Load32(one + 8) == edgeIndex && (uint32_t(Short(blockedEdges)) & bit) != 0)
                            return true;
                    }
                }
                return Load16(edgeAt + 6) != kNoneShort && !True(Call(ctx, base, path_machine_reference_open, map, edgeIndex));
            };
            if (IsBlocked())
            {
                Store8(out, 1);
                return 1;
            }
            if (steps > kMostSteps)
                return Free(true);
            ++steps;
            current = Load32(nextAt);
            map = Load32(mapAt);
            continue;
        }
        // There is no edge where it could leave this sector
        Store32(out + 16, before);
        Store8(out, 1);
        Store32(out + 20, kNoneShort);
        StoreFloat(out + 24, length);
        StorePlace(length);
        return 1;
    }
})

// The behavior "cover": what a character does while it goes to a place that protects it: it says something, makes a gesture, or gives up when
// that has become needless.
//   In:  r3 the actor; r4 its state {.., +36 bits: 2 is done, 4 has begun, 8 is over, 0x80 gesture was made, .., +40 how many ticks are
//        left}
//   Out: r3 = 1 when it goes on
// (name from the game's own list of behaviors: "cover")
H3_REPLACE_INT(820CAE58, behavior_cover_decide, {
    constexpr uint32_t kIsDone = 2, kHasBegun = 4, kIsOver = 8, kMadeGesture = 0x80;
    constexpr uint32_t kBits = 36, kTicksLeft = 40;
    constexpr uint32_t kNoPlace = 0x8272D274;  // where the number is that means no place
    constexpr uint32_t kTenSeconds = 0x82022850;  // 10.0
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    if (Load8(actor + 7) != 0 || (Load16(state + kBits) & kIsOver) != 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t targetHandle = Load32(actor + 1196);
    const uint32_t target = targetHandle != kNone ? TlsElement(ctx, kProps, targetHandle, 60) : 0;
    const uint32_t bitsBefore = Load16(state + kBits);
    const auto HasWish = [&](uint32_t which) { return Load16(actor + 1828) == which; };
    if (Short(state + kTicksLeft) > 0 || ((bitsBefore & kIsDone) == 0 && HasWish(2) && (bitsBefore & kHasBegun) == 0))
        Call(ctx, base, actor_prop_refs_clear_state_3, handle);

    // It is done when it has no place to go to any more. Or when it has begun, has a target, and its time is over: is that enough?
    const auto IsEnough = [&] {
        if (Short(actor + 1178) >= 13)
            return true;
        constexpr uint32_t kFights = 5;  // what its body does at the moment
        const uint32_t body = Data(ctx, Load32(actor + kOwnObject));
        if (Load32(body + uint32_t(Short(body + 358))) == kFights)
            return Real(target + 52) < Real(kTwo);        // near enough?
        return Byte(target + 30) >> 4 >= 1 && (Load8(target + 31) & 4) == 0;  // does it see the target, and all of it?
    };
    const bool hasPlace = Load32(actor + 1488) != Load32(kNoPlace);
    if (!hasPlace || ((Load16(state + kBits) & kHasBegun) != 0 && target != 0 && Load16(state + kTicksLeft) == 0 &&
                         !True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + kOwnObject))) && IsEnough()))
        Store16(state + kBits, (Load16(state + kBits) & ~kHasBegun) | kIsDone);

    if ((Load16(state + kBits) & kIsDone) == 0)
    {
        if (HasWish(2))
        {
            if ((Load16(state + kBits) & kHasBegun) == 0)
            {
                // Begins: half a second for it, now and then with something to say
                const uint32_t dialogue = Call(ctx, base, ai_globals_get_global_dialogue);
                Store16(state + kTicksLeft, uint32_t(ToTicks(ctx, Real(kHalf))));
                if (dialogue != 0 && target != 0 && NextRandomUnit(TlsSlot(ctx, kRandomSeed)) < Real(dialogue + 12))
                {
                    Call(ctx, base, actor_say_about_known, handle, speech::kCurses, Load32(actor + 1196), 3u);
                }
                if ((Load16(state + kBits) & kMadeGesture) == 0)
                {
                    constexpr uint32_t kGesture = 61;
                    Call(ctx, base, unit_begin_plain_task, Load32(actor + kOwnObject), kGesture);
                    Store16(state + kBits, Load16(state + kBits) | kMadeGesture);
                }
                Store16(state + kBits, Load16(state + kBits) | kHasBegun);
            }
        }
        else
        {
            const uint32_t bits = Load16(state + kBits) & ~kHasBegun;
            Store16(state + kBits, bits);
            if (!FollowsWay(actor))
                Store16(state + kBits, bits | kIsDone);
        }
    }
    uint32_t goesOn = 1;
    if (Load8(actor + 60) != 0)
    {
        goesOn = Call(ctx, base, actor_find_new_target, handle, state);
        if (!True(goesOn))
        {
            // No target any more: remember for ten seconds not to do that again
            constexpr uint32_t kDontRepeat = 14;
            Call(ctx, base, actor_key_slot_set, handle, kDontRepeat, uint32_t(int32_t(int16_t(ToTicks(ctx, Real(kTenSeconds))))), 3u);
        }
    }
    return goesOn;
})

// Chooses where a character looks for a while: at something that interests it, or just somewhere in the directions that it can turn to.
//   In:  r3 the actor; r4 the direction in which it goes; r5 1: it aims; r6 1: it is on its way; r7 where to put the choice {kind: 5 a
//        direction, 7 an object, +4 that}
//   Out: r3 = 1, or 0 when it goes on to look where it looks now
// (name unconfirmed)
H3_REPLACE_INT(820D1508, actor_choose_where_to_look, {
    constexpr uint32_t kDirection = 5, kObject = 7;
    constexpr uint32_t kInterest = 1108, kAims = 2284;
    constexpr uint32_t kInVehicle = 0x82022514, kSeldom = 0x820340AC;                 // 0.6 and 0.33
    constexpr uint32_t kTenDegreesDown = 0x82058B98, kTenDegreesUp = 0x82001470;
    constexpr uint32_t kBodyYaw = 0x827C5488, kBodyPitch = 0x827C548C;                // how far a head turns against its body
    const uint32_t handle = ctx.r3.u32, wayAt = ctx.r4.u32, isAiming = ctx.r5.u32, isMoving = ctx.r6.u32, out = ctx.r7.u32;
    const uint32_t actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t middle = frame.Address(0), flat = frame.Address(16), work = frame.Address(32);
    const double zero = Real(kZero), one = Real(kOne);
    const auto StaysAsItIs = [&]() -> uint32_t {
        Store32(out, kDirection);
        Copy(out + 4, actor + kFacing, 12);
        return 0;
    };
    // How far its kind looks around {+0 on its way, .., +8 to the sides, +12 up and down, .., +32 when it aims, +40 when it is alert}
    const uint32_t looks = CharacterProperties(Load32(actor + kCharacter), 156);
    if (looks == 0)
        return StaysAsItIs();
    const double share = Short(actor + 908) > 1 ? Real(kInVehicle) : one;  // less in most seats
    double least = zero, most = zero, leastUp = zero, mostUp = zero;
    // The same direction without its height
    const auto Flatten = [&](uint32_t to, uint32_t direction) {
        Copy(to, direction, 8);
        StoreFloat(to + 8, zero);
        Call(ctx, base, vector3d_normalize, to);
        return ctx.f1.f64 != zero;
    };

    if (True(isMoving))
    {
        if (const uint32_t interest = Load32(actor + kInterest); interest != kNone)
        {
            // Not always at what interests it: only when that is important, or in one of three cases
            const auto WantsTo = [&] {
                if (Load8(actor + 901) != 0)
                    return false;
                return Real(actor + 1112) > Real(kHalf) || NextRandomUnit(TlsSlot(ctx, kRandomSeed)) < Real(kSeldom);
            };
            const auto CanLookThere = [&] {
                if ((Load32(actor + 1720) & 1) == 0)
                    return true;
                // On its way it can't look back: is that in a direction to which it can turn?
                const Vector there = ReadVector(Data(ctx, interest) + 84), here = ReadVector(actor + kPlace);
                WriteVector(work, {Single(there.x - here.x), Single(there.y - here.y), Single(there.z - here.z)});
                return True(Call(ctx, base, actor_can_turn_to_direction, handle, wayAt, isMoving, work));
            };
            if (WantsTo() && CanLookThere())
            {
                const uint32_t object = Load32(actor + kInterest);
                Store32(out, kObject);
                Store32(out + 4, object);
                Call(ctx, base, actor_recent_target_remember, handle, Load32(actor + kInterest));
                return 1;
            }
        }
        // To the left and right of its way
        if (!Flatten(middle, wayAt))
            Copy(middle, kForward, 12);
        most = Single(share * Real(looks));
        least = -most;
    }
    else
    {
        if (True(isAiming))
            Copy(middle, actor + kAims, 12);
        else if (!True(Call(ctx, base, actor_get_direction_to_goal, actor + 2228, handle, 2u, 0u, middle, 0u, 0u)))
            Copy(middle, actor + kFacing, 12);
        if (Flatten(flat, middle) && Flatten(work, actor + kAims))
        {
            const uint32_t range = Load16(actor + 768) == 4 ? looks + 40 : looks + 32;
            if (True(isAiming))
            {
                least = -Single(Real(range) * share);
                most = Single(Real(range + 4) * share);
                leastUp = Single(share * Real(kTenDegreesDown));
                mostUp = Single(share * Real(kTenDegreesUp));
            }
            else
            {
                // How far is it turned already, to the side and up? It doesn't look further than its kind can
                Call(ctx, base, vector2d_angle_between, work, flat);
                const double yaw = ctx.f1.f64;
                const Vector a = ReadVector(flat), b = ReadVector(middle);
                const double same = Single(a.z * b.z + Single(a.y * b.y + Single(a.x * b.x)));
                ctx.f1.f64 = Clamp(same, Real(kMinusOne), one);
                Call(ctx, base, arc_cosine_clamped);
                const double pitch = b.z < zero ? -ctx.f1.f64 : ctx.f1.f64;
                const double side = Single(Real(looks + 8) * share), up = Single(Real(looks + 12) * share);
                const double bodyYaw = Real(kBodyYaw), bodyPitch = Real(kBodyPitch);
                double right = Single(yaw - bodyYaw), left = Single(bodyYaw + yaw), low = Single(pitch - bodyPitch), high = Single(bodyPitch + pitch);
                if (!(right > -side))
                    right = -side;
                if (left > side)
                    left = side;
                if (!(low > -up))
                    low = -up;
                if (high > up)
                    high = up;
                least = Single(right - yaw);
                most = Single(left - yaw);
                leastUp = Single(low - pitch);
                mostUp = Single(high - pitch);
            }
        }
    }
    // Looks for a direction between these angles in which there is no wall right in front of it
    ctx.f1.f64 = least;
    ctx.f2.f64 = most;
    ctx.f3.f64 = leastUp;
    ctx.f4.f64 = mostUp;
    if (!True(Call(ctx, base, find_free_direction, actor + 844, middle, 1u, 0u, 0u, 0u, 0u, work)))
        return StaysAsItIs();
    Store32(out, kDirection);
    Copy(out + 4, work, 12);
    return 1;
})
