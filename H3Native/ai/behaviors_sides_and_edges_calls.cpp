// What AI characters do one thing after another: look for a fallen friend, wait before a search, circle around an enemy, charge, shoot at a
// place. And how a path goes on where two parts of the ground meet, such as at a wall to climb up.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/string_names.h"
#include "types/way_links.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820AE510, actor_get_current_weapon);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B57F0, objective_task_get);
H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);
H3_GAME_FUNCTION(820C2288, actor_test_danger);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C82C0, actor_slot_iterator_next);
H3_GAME_FUNCTION(820CB3C0, actor_get_presearch_properties);
H3_GAME_FUNCTION(820D1230, point_segment_distance_squared);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(8228EFF0, object_has_animation);
H3_GAME_FUNCTION(82516228, actor_test_way);
H3_GAME_FUNCTION(82528F90, actor_object_get_hoist_type);
H3_GAME_FUNCTION(825291E0, path_edge_find_crossing);
H3_GAME_FUNCTION(8252A1E8, actor_test_place);
H3_GAME_FUNCTION(8252CF50, actor_begin_charge);
H3_GAME_FUNCTION(82536BA0, actor_find_place_to_search);
H3_GAME_FUNCTION(8254F518, actor_switch_berserk_weapon);
H3_GAME_FUNCTION(8254F8B0, actor_tell_unit_alertness);
H3_GAME_FUNCTION(82553698, actor_prop_acknowledge);
H3_GAME_FUNCTION(82558F60, joint_state_new);
H3_GAME_FUNCTION(82559018, joint_state_try_to_join);
H3_GAME_FUNCTION(8255A1B8, actor_set_conversation_target);
H3_GAME_FUNCTION(82564F90, actor_say_about_known);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kSquadSize = 176, kJointSize = 204;
    constexpr uint32_t kNoneShort = 0xFFFF;

    // One of those that an actor knows
    uint32_t Known(const PPCContext& ctx, uint32_t id) { return TlsElement(ctx, kProps, id, 60); }

    // Lets an actor say something about somebody
    bool SayAbout(PPCContext& ctx, uint8_t* base, uint32_t actor, uint32_t what, uint32_t whom)
    {
        return True(Call(ctx, base, actor_say_about_known, actor, what, whom, 4u));
    }
}

// Goes from one part of the ground to the next over the edge between them, and says from where to where a character really moves there.
// At a wall that it can climb, those are the places in which the animation begins and ends.
//   In:  r3 actor, or -1; r5 the edge {+0 kind, +4 the points of its line, +8 the direction of the wall and its upper point, +12 bits};
//        r6 where the character comes from (16 bytes); r7 on which part of the ground: the level's part in the upper half; r8 and r9
//        where to put the place at which it leaves and its part of the ground; r10 where to put the place at which it arrives. On the
//        stack: +84 where to put the point at the wall
//   Out: r3 = 1 if it can go there
// (name unconfirmed)
H3_REPLACE_INT(82529508, path_cross_edge, {
    constexpr uint32_t kMinusOne = 0x82032938, kShortWay = 0x8202B10C, kUp = 0x82022DB8;               // -1, 0.15, 0.4
    const uint32_t actor = ctx.r3.u32, index = ctx.r5.u32, from = ctx.r6.u32, ground = ctx.r7.u32, level = ground >> 16;
    const uint32_t leaves = ctx.r8.u32, leavesGround = ctx.r9.u32, arrives = ctx.r10.u32, pointTo = Load32(ctx.r1.u32 + 84);
    Store32(ctx.r1.u32 + 52, ground);  // as the original does
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t otherGround = frame.Address(16), way = frame.Address(24), start = frame.Address(48), place = frame.Address(64);
    const uint32_t paths = Call(ctx, base, structure_bsp_get_pathfinding_data, level), edge = Load32(paths + 76) + index * 20,
        kind = Load16(edge);
    // Is there room for the character while it plays an animation? Moves its begin to where it fits
    const auto Fits = [&](uint32_t animation, uint32_t at, uint32_t beginAt, uint32_t groundAt) {
        Store32(frame.Address(4), groundAt);
        return True(Call(ctx, base, actor_test_place, actor, animation, names::kEnter, at, way, 0u, beginAt));
    };
    // Where does its way cross the edge? For most edges that is all
    if (kind == way_links::kJump || kind == way_links::kWallJump)
    {
        Store32(frame.Address(4), pointTo);
        if (!True(Call(ctx, base, path_edge_find_crossing, paths, edge, from, ground, ctx.r7.u32, leaves, leavesGround, arrives)))
            return 0;
        if ((Load32(edge + 12) & way_links::kIsVault) == 0)
            return 1;
        // Down from a ledge: with one hand on it, if there is room
        Call(ctx, base, ai_point_get_world_position, leaves, start);
        Call(ctx, base, ai_point_get_world_position, arrives, place);
        StoreFloat(way, Single(Real(place) - Real(start)));
        StoreFloat(way + 4, Single(Real(place + 4) - Real(start + 4)));
        StoreFloat(way + 8, Real(kZero));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, way);
        if (!(ctx.f1.f64 > Real(kZero)))
            return 1;
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(way + i) * Real(kShortWay) + Real(start + i)));
        StoreFloat(place + 8, Single(Real(place + 8) + Real(kUp)));
        if (Fits(names::kVault, place, start, otherGround))
        {
            Copy(leaves, start, 16);
            Store32(leavesGround, Load32(otherGround));
        }
        return 1;
    }
    // Up a wall. The edge names its points by number; the direction of the wall is turned around, so that it looks at it
    if (kind != way_links::kHoist)
        return 0;

    const auto Point = [&](uint32_t which) { return Load32(paths + 52) + which * 12; };
    const uint32_t upper = Point(Load16(edge + 10)), outward = Point(Load16(edge + 8));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(way + i, Single(Real(outward + i) * Real(kMinusOne)));
    // The place at the upper end, and the point at the wall
    const auto SetEnd = [&] {
        Copy(arrives, upper, 8);
        const uint32_t part = Load16(from + 12), z = Load32(upper + 8);
        Store16(arrives + 12, part);
        Store16(arrives + 14, level);
        Store32(arrives + 8, z);
        const uint32_t point = Load16(edge + 6);
        Store16(pointTo, point == kNoneShort ? kNoneShort : level);
        Store16(pointTo + 2, point);
    };
    bool fits = false;
    if (actor != kNone && Load32(Actor(ctx, actor) + 20) != kNone)
    {
        // How high is it? There are two animations for low walls, and one for all others
        ctx.f1.f64 = Single(Real(upper + 8) - Real(Point(Load16(edge + 4)) + 8));
        const uint32_t height = Call(ctx, base, actor_object_get_hoist_type, Load32(Actor(ctx, actor) + 20));
        if (height == 1 || height == 2)
            fits = Fits(height == 1 ? names::kHoistCrouch : names::kHoistStand, upper, leaves, leavesGround);
        // No animation fits: it leaves from where it stands
        if (!fits)
            fits = Fits(names::kHoist, upper, leaves, leavesGround);
        if (fits)
            SetEnd();
    }
    if (fits)
        return 1;
    Copy(leaves, from, 16);
    Store32(leavesGround, ground);
    SetEnd();
    return 1;
})

// Chooses on which side an actor goes around something: where there is a way at all, where it is better, and where it stays farther away
// from the line along which that moves.
//   In:  r3 actor {+1240 how far it has to stay away, +1244 and +1268 the line, +1256 its direction}; r4 to r7 where to put the side
//        (0 left, 1 right, -1 none), how far it goes to the side, the direction, and how good the way is
//   Out: r3 = 1 if it is far enough away there
// (name unconfirmed)
H3_REPLACE_INT(8252AED8, actor_choose_side, {
    constexpr uint32_t kSomeDistance = 0x82022518, kMinusThat = 0x820009EC, kForwardVector = 0x8203AACC;  // 0.3, -0.3
    const uint32_t handle = ctx.r3.u32, sideTo = ctx.r4.u32, radiusTo = ctx.r5.u32, directionTo = ctx.r6.u32, qualityTo = ctx.r7.u32;
    const uint32_t actor = Actor(ctx, handle), lineBegin = actor + 1244;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t direction = frame.Address(8), line = frame.Address(16);
    // How much room does it need? As much as its body, or 1 if the tag doesn't say
    double radius = Real(TagData(Load32(Data(ctx, Load32(actor + 20)))) + 400);
    if (!(radius > Real(kZero)))
        radius = Real(kOne);

    // Where is it? Against the direction of the line; else from the line's begin, else where the actor looks
    const auto Normalize = [&] {
        Call(ctx, base, vector2d_normalize, direction);
        return ctx.f1.f64;
    };
    StoreFloat(direction, -Real(actor + 1256));
    StoreFloat(direction + 4, -Real(actor + 1260));
    if (Normalize() < Real(kOne))
    {
        StoreFloat(direction, Single(Real(lineBegin) - Real(actor + 856)));
        StoreFloat(direction + 4, Single(Real(lineBegin + 4) - Real(actor + 860)));
        if (Normalize() == Real(kZero))
        {
            Copy(direction, actor + 940, 8);
            if (Normalize() == Real(kZero))
                Copy(direction, kForwardVector, 8);
        }
    }

    const double x = Real(direction), y = Real(direction + 4);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(line + i, Single(Real(actor + 1268 + i) - Real(lineBegin + i)));
    // The two sides: the way to there, the place, how good the way is
    struct Side
    {
        uint32_t way, place, qualityAt;
        bool isOpen = false, isFar = false;
        double distance = 0.0;
        uint32_t Quality() const { return Load8(qualityAt); }
    };
    Side left{ frame.Address(32), frame.Address(48), frame.Address(0) }, right{ frame.Address(64), frame.Address(80), frame.Address(1) };
    const auto SetWay = [&](const Side& side, double wayX, double wayY) {
        StoreFloat(side.way, wayX);
        StoreFloat(side.way + 4, wayY);
        StoreFloat(side.way + 8, Real(kZero));
        StoreFloat(side.place, Single(wayX * radius + Real(actor + 856)));
        StoreFloat(side.place + 4, Single(wayY * radius + Real(actor + 860)));
        StoreFloat(side.place + 8, Single(Real(actor + 864) + Single(radius * Real(kZero))));
    };
    // A quarter turn to the left, and one to the right
    SetWay(left, -y, x);
    SetWay(right, y, -x);
    const auto Test = [&](Side& side) {
        ctx.f1.f64 = radius;
        ctx.f2.f64 = Real(kZero);
        side.isOpen = True(Call(ctx, base, actor_test_way, handle, side.way, ctx.r5.u32, ctx.r6.u32, side.qualityAt, 0u));
        Call(ctx, base, point_segment_distance_squared, side.place, lineBegin, line);
        side.distance = Single(std::sqrt(ctx.f1.f64));
        side.isFar = side.isOpen && side.distance > Real(actor + 1240);
    };
    // Is the way free, and how far from the line of the danger does it end?
    Test(left);
    Test(right);

    uint32_t chosen = kNoneShort, quality = 0;
    bool isSafe = false;
    const auto Choose = [&](uint32_t which, const Side& side, bool isClear) {
        chosen = which;
        quality = side.Quality();
        isSafe = isClear || side.isFar;
    };
    // Both are free: the better one, the one that is far enough away, or the one that is farther
    if (left.isOpen && right.isOpen)
    {
        const double farther = Single(left.distance - right.distance);
        if (left.Quality() > right.Quality() || left.isFar > right.isFar || farther > Real(kSomeDistance))
            Choose(0, left, true);
        else if (right.Quality() > left.Quality() || right.isFar > left.isFar || farther < Real(kMinusThat))
            Choose(1, right, true);
        else  // both are the same: by chance
            Choose((NextRandom(TlsSlot(ctx, kRandomSeed)) & 0x80000000) != 0 ? 0 : 1, left, false);
    }
    else if (left.isOpen)
        Choose(0, left, false);
    else if (right.isOpen)
        Choose(1, right, false);
    StoreFloat(radiusTo, radius);
    Store16(sideTo, chosen);
    Store8(qualityTo, quality);
    Copy(directionTo, direction, 8);
    return isSafe ? 1 : 0;
})

// Is the behavior "avoid" (getting out of the way of a danger) over? It goes on as long as there is a danger.
//   In:  r3 actor; r4 the state of this behavior
//   Out: r3 = -2 it goes on, -1 it is over
// (name from the game's own list of behaviors: "avoid")
H3_REPLACE_INT(8252B8F0, behavior_avoid_check, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kBehavior = 0x8272D694, kGoesOn = 0xFFFFFFFE;
    const uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t firstAt = frame.Address(0), secondAt = frame.Address(1);
    // Is the place it goes to in danger, or itself?
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, actor_test_danger, actor, 0u, 0u, firstAt, secondAt, 0u, 0u);
    if (Load8(firstAt) != 0 || Load8(secondAt) != 0)
        return kGoesOn;
    // Remember in which round it was, so that it doesn't come again at once
    Store32(Load32(kBehavior) + 8, Load32(kBehaviorRound));
    return kNone;
})

// The behavior "melee charge" begins: an actor runs at an enemy to hit it. It may get its weapon for that ready, and looks up to which sides
// it can hit.
//   In:  r3 actor; r4 the state of this behavior {+73 bits: is set, can hit to the back, to the left, to the right}
//   Out: r3 = 1 if it charges
// (name from the game's own list of behaviors: "melee_charge")
H3_REPLACE_INT(8252D2A8, behavior_melee_charge_begin, {
    constexpr uint32_t kChangesWeapon = 1 << 1, kKeepsWeapon = 1 << 4;  // a bit of the tag, and one of a task
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    if (Load8(actor + 896) != 0)
        return 0;
    GuestFrame frame(ctx, base, 64);
    // Not in a vehicle; and is there somebody to charge at?
    const uint32_t begins = Call(ctx, base, actor_begin_charge, handle, state, 0u);
    if (!True(begins))
        return begins;
    // Some take their weapon for close fights, unless their task forbids it
    if (const uint32_t charge = Call(ctx, base, actor_get_charge_properties, handle); charge != 0 && (Load32(charge) & kChangesWeapon) != 0)
    {
        const uint32_t task = Call(ctx, base, objective_task_get, TlsElement(ctx, tls::kSquads, Load32(actor + 48), kSquadSize));
        if (task == 0 || (Load16(task + 2) & kKeepsWeapon) == 0)
            Call(ctx, base, actor_switch_berserk_weapon, handle, 1u, 0u);
    }
    Store8(state + 73, 0);
    // For which sides does it have an animation to hit?
    const auto Has = [&](uint32_t animation) {
        const uint32_t data = Data(ctx, Load32(actor + 20)), animations = data + uint32_t(Short(data + 336));
        return Call(ctx, base, object_has_animation, animations, names::kCurrent, names::kCurrent, names::kCurrent, animation) & 0xFF;
    };
    const uint32_t back = Has(names::kMeleeBack);
    uint32_t left = Has(names::kMeleeLeft), right = Has(names::kMeleeRight);
    // These two are only useful together
    if (left != right)
        left = right = 0;
    Store8(state + 73, 1 | (back != 0 ? 2 : 0) | (left != 0 ? 4 : 0) | (right != 0 ? 8 : 0));
    return begins;
})

// The behavior "cover" ends: an actor stands up again and doesn't talk to anybody any more.
//   In:  r3 actor; r4 the state of this behavior {+36 bits}
//   Out: r3 is a leftover, which nobody uses
// (name from the game's own list of behaviors: "cover")
H3_REPLACE_INT(825316A0, behavior_cover_end, {
    constexpr uint32_t kKeepsPosture = 1 << 6, kIsPosing = 6;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 32);
    // It has no posture any more
    Store16(actor + 842, kNoneShort);
    Store8(actor + 835, (Load8(actor + 835) & ~3u) | 1);
    // (The next behavior may go on with it)
    if ((Load16(state + 36) & kKeepsPosture) != 0)
        return handle;
    const uint32_t data = Data(ctx, Load32(actor + 20));
    if (Load32(data + uint32_t(Short(data + 358))) == kIsPosing)
        Call(ctx, base, actor_tell_unit_alertness, handle);
    // It talks to nobody now, unless a scene is played
    if (Load8(actor + 34) == 0 && Load32(actor + 1452) != kNone && Load32(actor + 1360) == kNone)
        Call(ctx, base, actor_set_conversation_target, handle, kNone);
    return ctx.r3.u32;
})

// The behavior "investigate" begins: an actor goes to somebody who has died, to look what has happened. It says something about that once,
// and once more if it knows who has done it.
//   In:  r3 actor {+1196 whom it means}; r4 the state of this behavior
//   Out: r3 = 1 if it goes there
// (name from the game's own list of behaviors: "investigate")
H3_REPLACE_INT(82536E48, behavior_investigate_begin, {
    constexpr uint32_t kFoundBody = 23, kFoundKilled = 28;                      // what it says
    constexpr uint32_t kSaidFound = 1 << 1, kSaidKilled = 1 << 2;               // bits of the one that it means
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 96);
    const auto Whom = [&] { return Load32(actor + 1196); };
    const uint32_t known = Known(ctx, Whom()), trackingId = Load32(known + 20);
    if (trackingId == kNone)
        return 0;
    const uint32_t tracking = TlsElement(ctx, kTrackings, trackingId, 256);
    if (tracking == 0)
        return 0;
    const auto WasKilled = [&] { return Load16(tracking + 192) != 0; };
    if (!True(Call(ctx, base, actor_find_place_to_search, handle, Whom())))
    {
        if (!WasKilled())
            Call(ctx, base, actor_prop_acknowledge, handle, Whom(), 3u);  // seen that: never mind
        return 0;
    }
    Store16(state + 44, 0);
    Store8(state + 36, 0);
    Store8(state + 37, 0);
    const uint32_t target = TlsElement(ctx, kTargets, Load32(known + 12), 196), bit = WasKilled() ? kSaidKilled : kSaidFound;
    if ((Load16(target + 48) & bit) == 0)
    {
        const bool isSaid = SayAbout(ctx, base, handle, bit == kSaidKilled ? kFoundKilled : kFoundBody, Whom());
        Store16(target + 48, isSaid ? Load16(target + 48) | bit : Load16(target + 48) & ~bit);
    }
    // It forgets its old path
    Store8(actor + 1836, 0);
    Store32(actor + 1892, kNone);
    for (const uint32_t offset : { 1896u, 2012u, 2014u, 1828u })
        Store16(actor + offset, 0);
    Call(ctx, base, destination_initialize, actor + 1724);
    return 1;
})

// Lets an actor wait a moment before it searches for an enemy that it doesn't see any more. All who search for the same one do so together.
//   In:  r3 actor {+1196 whom it searches for}; r4 the state of this behavior {+44 it begins just now, +48 since when, +52 for whom,
//        +56 and +58 ticks to wait}
//   Out: r3 = what they do together, or -1
// (name unconfirmed)
H3_REPLACE_INT(82539B20, behavior_presearch_begin, {
    constexpr uint32_t kPresearch = 46;  // the name of this behavior
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const auto Whom = [&] { return Load32(actor + 1196); };
    const uint32_t presearch = Call(ctx, base, actor_get_presearch_properties, handle);
    if (presearch == 0 || Whom() == kNone)
        return kNone;
    const uint32_t known = Known(ctx, Whom()), time = TlsSlot(ctx, kGameTime);

    // Does somebody do this already, for the same one? Then join
    const uint32_t search = frame.Address(16);
    Store32(search, handle);
    Store16(search + 6, kPresearch);
    Store8(search + 8, 0);
    Store16(search + 4, kNoneShort);
    uint32_t together = kNone;
    while (const uint32_t other = Call(ctx, base, actor_slot_iterator_next, search))
    {
        const uint32_t whom = Load32(TlsElement(ctx, tls::kJointStates, Load32(other + 8), kJointSize) + 152);
        if (whom == kNone || Load32(Known(ctx, whom) + 16) != Load32(known + 16))
            continue;
        together = Call(ctx, base, joint_state_try_to_join, handle, other, state);
        if (together != kNone)
            break;
    }
    // Nobody does: begin it
    if (together == kNone)
        together = Call(ctx, base, joint_state_new, handle, kPresearch, state);
    if (together == kNone)
        return kNone;

    const uint32_t joint = TlsElement(ctx, tls::kJointStates, together, kJointSize);
    if (Load8(state + 44) == 0)
    {
        // The others wait as long as the first one
        Copy(state + 56, joint + 148, 4);
        // Who has seen that one last says where they were
        const uint32_t own = Call(ctx, base, prop_reference_position, known);
        uint32_t theirs = 0;
        if (Load32(joint + 152) != kNone)
            theirs = Call(ctx, base, prop_reference_position, Known(ctx, Load32(joint + 152)));
        if (theirs == 0 || int32_t(Load32(theirs)) < int32_t(Load32(own)))
            Store32(joint + 152, Whom());
    }
    else
    {
        // It is the first: how long do they wait? Both times are by chance
        const uint32_t seed = TlsSlot(ctx, kRandomSeed);
        const double first = NextRandomUnit(seed), second = NextRandomUnit(seed);
        const auto Ticks = [&](double chance, uint32_t range) {
            const double seconds = Single(chance * Single(Real(range + 4) - Real(range)) + Real(range));
            return ToWhole(Single(Single(double(Short(time + 4))) * seconds + Real(kHalf)));
        };
        Store16(state + 56, Ticks(first, presearch + 4));
        Store16(state + 58, Ticks(second, presearch + 12));
        Store32(joint + 144, Load32(time + 12));
        Copy(joint + 148, state + 56, 4);
        Store8(joint + 156, 0);
        Store32(joint + 152, Whom());
    }
    // Since when, and for whom
    Store32(state + 52, Whom());
    Store32(state + 48, Load32(time + 12));
    return together;
})

// The behavior "suppressing fire": an actor shoots at a place, not at somebody, so that nobody dares to come out there.
//   In:  r3 actor; r4 the state of this behavior {+40 the place, +56 ticks until it says something}
//   Out: r3 is a leftover, which nobody uses
// (name from the game's own list of behaviors: "suppressing fire")
H3_REPLACE_INT(8253D298, behavior_suppressing_fire_act, {
    constexpr uint32_t kSuppressing = 17, kCampaign = 1, kHeroic = 2, kLegendary = 3;
    constexpr uint32_t kAtPlace = 3;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, place = state + 40, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t position = frame.Address(0), weapon = Call(ctx, base, actor_get_current_weapon, handle);
    // When its time is over it says that it suppresses somebody
    if (const int32_t left = Short(state + 56); left > 0)
    {
        Store16(state + 56, uint32_t(left - 1));
        if (left == 1)
            SayAbout(ctx, base, handle, kSuppressing, Load32(actor + 1196));
    }
    // It looks there, turns there and shoots there
    Call(ctx, base, ai_point_get_world_position, place, position);
    Store16(actor + 1512, 4);
    Store32(actor + 1516, kAtPlace);
    Copy(actor + 1520, position, 12);
    Store16(actor + 1536, 2);
    Store32(actor + 1540, kAtPlace);
    Copy(actor + 1544, position, 12);
    Store8(actor + 1636, 1);
    Store8(actor + 1660, 1);
    Store32(actor + 1640, 2);
    Copy(actor + 1644, place, 16);
    if (weapon == kNone)
        return ctx.r3.u32;

    // How fast it shoots depends on how difficult the game is
    const uint32_t properties = Call(ctx, base, character_get_weapon_properties, Load32(actor + 92), Load32(Data(ctx, weapon)));
    if (properties == 0)
        return 0;
    const uint32_t game = TlsSlot(ctx, kGame), difficulty = Load32(game + 16) == kCampaign ? Load16(game + 332) : 1;
    const uint32_t offset = difficulty == kHeroic ? 176 : difficulty == kLegendary ? 188 : 164;
    StoreFloat(actor + 2328, Real(properties + offset));
    return properties;
})
