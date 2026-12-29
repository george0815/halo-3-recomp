// Functions of the AI: climbing, searching places together, following, formations, patrols, friends who don't move, grenades during a
// retreat, and acting together.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/speech_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B4F08, actor_set_target);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820BEFB0, actor_get_current_grenade_properties);
H3_GAME_FUNCTION(820C1188, target_find_way_place);
H3_GAME_FUNCTION(820C3EC0, actor_get_grenade_delay);
H3_GAME_FUNCTION(820C4510, actor_squad_task_recently_started);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C82C0, actor_slot_iterator_next);
H3_GAME_FUNCTION(820C8F30, actor_get_retreat_properties);
H3_GAME_FUNCTION(820CB3C0, actor_get_presearch_properties);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(8211AC08, actor_choose_position_or_keep);
H3_GAME_FUNCTION(8211BBC8, actor_find_firing_places);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82515190, path_point_record_initialize);
H3_GAME_FUNCTION(82515F70, actor_stay_here);
H3_GAME_FUNCTION(82518B90, group_key_find);
H3_GAME_FUNCTION(82518DD8, actor_get_patrol_points);
H3_GAME_FUNCTION(82519000, actor_get_ready_properties);
H3_GAME_FUNCTION(82534D70, actor_get_care_distance);
H3_GAME_FUNCTION(825379B0, patrol_choose_next_point);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(82558F60, joint_state_new);
H3_GAME_FUNCTION(82559018, joint_state_try_to_join);
H3_GAME_FUNCTION(82559190, reservation_leave);
H3_GAME_FUNCTION(825592F0, ai_order_member_done);
H3_GAME_FUNCTION(82564ED8, actor_say_for_clump);
H3_GAME_FUNCTION(8256FF70, actor_try_throwing_grenade);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace speech = h3::native::speech;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::ai::wishes::ForgetDestination;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kPerRandomStep = 0x82000B34;  // 0.000015259022: makes a random number of 16 bits a part of 1
    constexpr uint32_t kSeconds3 = 0x82022850;  // 10.0: a number of seconds
    constexpr uint32_t kNearDistance = 0x82022BC4;  // 3.5: how near a friend must be
    constexpr uint32_t kSeconds2 = 0x820242D4;  // 3.0: a number of seconds
    constexpr uint32_t kSeconds1 = 0x820242D8;  // 2.0: a number of seconds
    constexpr uint32_t kPerDegree = 0x82024FD4;  // 0.017453292: makes an angle out of degrees
    constexpr uint32_t kNearlyTogether = 0x820265BC;  // 0.9: how much two directions must agree
    constexpr uint32_t kNotSet = 0x82032938;  // -1.0: a number that isn't set
    constexpr uint32_t kNoPosition = 0x8272D274;  // the handle of no position
}

// Tells whether a step on the way is as high as one of the two ways of climbing allows.
//   In:  r3 from: from where
//        r4 to: to where
//        r5 way: the way {.., +4 which ways of climbing, one bit each: 1 jumping up, 2 climbing}
//   Out: r3 = 1 if it fits
// (name unconfirmed)
H3_REPLACE_INT(82529100, climb_height_fits, {
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32, way = ctx.r5.u32;
    constexpr uint32_t kWays = 2;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // The game's settings have a list {.., +244 for each way the least height, +248 the largest one}
    const uint32_t ways = Load32(way + 4), settings = Load32(kGameGlobalsTag);
    for (uint32_t i = 0; i < kWays; ++i)
    {
        if ((ways & ShiftBit(i)) == 0 || settings == 0 || int32_t(Load32(settings + 200)) <= 0)
            continue;
        const uint32_t heights = Load32(settings + 204) + 244 + i * 8;
        const double height = Single(Real(to + 8) - Real(from + 8));
        if (!(height < Real(heights) || height > Real(heights + 4)))
            return 1;
    }
    return 0;
})

// Lets an actor go to the place that a group searches; the first one chooses it for all.
//   In:  r3 actorHandle: the actor {.., +60 (byte) 1 = it decides anew, .., +856 its place, .., +916 (byte)}
//        r4 memory: what its behavior remembers: {.., +8 since when}
//        r5 joint: what the group remembers: {.., +126 (2 bytes) how many, .., +144 the place, +148 who chooses}
//   Out: r3 = 1 as long as it goes on
// (name unconfirmed)
H3_REPLACE_INT(8252EFA0, joint_search_go_to_place, {
    const uint32_t actorHandle = ctx.r3.u32, memory = ctx.r4.u32, joint = ctx.r5.u32;
    constexpr uint32_t kSearchBytes = 5924;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6208);
    const uint32_t numberAt = frame.Address(0), point = frame.Address(8), goal = frame.Address(32), search = frame.Address(176);
    const auto Nowhere = [] { return Load32(kNoPosition); };
    // Nobody chooses yet: this actor does it
    if (Load32(joint + 148) == kNone)
        Store32(joint + 148, actorHandle);
    // After two seconds it is over if the others have left, or if there is still no place
    const uint32_t since = Load32(memory + 8), now = Load32(TlsSlot(ctx, kGameTime) + 12);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    Store64(point, uint64_t(int64_t(int32_t(ticksPerSecond))));
    Store32(numberAt, ToWhole(Single(ToReal(ticksPerSecond) * Real(kSeconds1) + Real(kHalf))));
    if (int32_t(now - since) > int32_t(Load32(numberAt)) && (Short(joint + 126) < 2 || Load32(joint + 144) == Nowhere()))
        return 0;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load8(actor + 60) == 0 || Load8(actor + 916) != 0)
        return 1;
    // This actor chooses for the group. That needs a lot of memory; there is a block that all share
    if (Load32(joint + 148) == actorHandle && Load32(joint + 144) == Nowhere())
    {
        const uint32_t sharedMemory = Call(ctx, base, shared_buffer_take);
        Store32(numberAt, sharedMemory);
        // What is looked for
        Call(ctx, base, memory_fill, search, 0u, kSearchBytes);
        Store16(search, 0);
        Store16(search + 1982, 1);
        Store8(search + 1980, 1);
        Store8(search + 21, 1);
        Store8(search + 22, 1);
        Store32(joint + 144, Call(ctx, base, actor_choose_position_or_keep, actorHandle, search, goal, point, sharedMemory, frame.Address(4)));
        Call(ctx, base, shared_buffer_release, numberAt);
    }
    const uint32_t place = Load32(joint + 144);
    if (place == Nowhere())
        return 1;
    const uint32_t placeData = Call(ctx, base, firing_position_get, place);
    if (placeData == 0)
    {
        Store32(joint + 144, Nowhere());
        return 1;
    }
    // Is it there already? Then it stays
    Call(ctx, base, ai_point_get_world_position, placeData, point);
    const double nearSquared = Real(kOne);
    const double x = Single(Real(point) - Real(actor + 856)), y = Single(Real(point + 4) - Real(actor + 860));
    if (Single(y * y + Single(x * x)) < nearSquared)
    {
        Call(ctx, base, actor_stay_here, actorHandle);
        return 1;
    }
    // Go there, as near as one unit
    SetToZero(goal, 104);
    Call(ctx, base, memory_fill, goal + 56, 0u, 48u);
    Call(ctx, base, path_point_record_initialize, goal, placeData, placeData + 24);
    StoreFloat(goal + 40, nearSquared);
    const uint32_t goesOn = Call(ctx, base, actor_set_destination, actorHandle, goal, 0u);
    // It can't go there: the search has ended for this actor
    if (!True(goesOn))
        Store8(Actor(ctx, actorHandle) + 60, 0);
    return goesOn;
})

// Wants to wait in ambush for a target that is weak just now.
//   In:  r3 actorHandle: the actor
//   Out: r3 = the behavior, or -1
// (name unconfirmed)
H3_REPLACE_INT(82531EB8, impulse_vulnerable_enemy_ambush, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t target = Load32(Actor(ctx, actorHandle) + 1196);
    if (target == kNone)
        return kNone;
    const uint32_t retreatProperties = Call(ctx, base, actor_get_retreat_properties, actorHandle);
    // The character can set a trap.
    if (retreatProperties == 0)
        return kNone;
    // What the actor knows about the target
    const uint32_t known = TlsElement(ctx, kProps, target, 60);
    const uint32_t trackingHandle = Load32(known + 20);
    if (trackingHandle == kNone)
        return kNone;
    const uint32_t tracking = TlsElement(ctx, kTrackings, trackingHandle, 256);
    if (tracking == 0)
        return kNone;
    // It must know where the target is, and the target must have lost enough of its strength
    if (int32_t((uint32_t(Load8(known + 30)) << 24) & 0xF0000000) > 0)
        return !(Real(tracking + 180) < Real(retreatProperties + 40)) ? kNone : 96;
    return kNone;
})

// Tells how much an actor wants to follow the one that its squad follows: only if it is too far away and a place nearby is free.
//   In:  r3 actorHandle: the actor
//        r5 and r6: only handed on
//   Out: r3 = 3 if it wants to, otherwise 0
// (name unconfirmed)
H3_REPLACE_INT(82534E08, behavior_follow_wants, {
    const uint32_t actorHandle = ctx.r3.u32, fourth = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 69744);
    constexpr uint32_t kSquadOf = 48, kTeamOf = 32, kPlaceOf = 856, kPositionOf = 1488, kSquadSize = 176, kPlaceSize = 136, kWants = 3;
    // Only an actor of a squad whose task says that it follows its leader
    const uint32_t actor = Actor(ctx, actorHandle), squadNumber = Load32(actor + kSquadOf);
    if (squadNumber == kNone)
        return 0;
    const uint32_t squad = TlsElement(ctx, tls::kSquads, squadNumber, kSquadSize);
    if (!True(Call(ctx, base, objective_task_reference_valid, squad)))
        return 0;
    const uint32_t objective = Load32(Load32(kScenario) + 1824) + SignedShort(squad + 96) * 20;
    const uint32_t task = Load32(objective + 12) + SignedShort(squad + 98) * 204;
    if (Load16(task + 8) == 0)
        return 0;
    // Is there a leader, and is that one no enemy (now)?
    const auto Leader = [&] { return Load32(squad + 132); };
    if (Leader() == kNone || True(Call(ctx, base, teams_are_enemies, SignedShort(actor + kTeamOf), Load32(Data(ctx, Leader()) + 376), 0u, fourth)))
        return 0;
    // How far may it be away, squared, and where is the leader?
    const uint32_t nearEnoughAt = frame.Address(0), leaderPlace = frame.Address(8), found = frame.Address(32);
    Call(ctx, base, actor_get_care_distance, actorHandle, Leader(), 0u, nearEnoughAt);
    Call(ctx, base, object_get_origin, Leader(), leaderPlace);
    const double leaderX = Real(leaderPlace), leaderY = Real(leaderPlace + 4), leaderZ = Real(leaderPlace + 8), nearEnough = Real(nearEnoughAt);
    const uint32_t own = actor + kPlaceOf;
    const double x = Single(Real(own) - leaderX), y = Single(Real(own + 4) - leaderY), z = Single(Real(own + 8) - leaderZ);
    if (!(Single(y * y + Single(z * z + Single(x * x))) > nearEnough))
        return 0;
    // It may stand in a good place away from where it goes: then the distance from that place counts
    if (const uint32_t position = Load32(actor + kPositionOf); position != Load32(kNoPosition) && (Load32(actor + 1720) & 1) != 0)
    {
        Call(ctx, base, ai_point_distance_squared_to_position, Call(ctx, base, firing_position_get, position), own);
        if (!(ctx.f1.f64 > nearEnough))
            return 0;
    }
    // It is too far away: is there a place nearer to the leader? {.., +12 the places that were found}
    constexpr uint32_t kMostPlaces = 512;
    const int32_t count = int16_t(Call(ctx, base, actor_find_firing_places, actorHandle, found, kMostPlaces, 0u));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t place = found + 12 + uint32_t(i) * kPlaceSize;
        const double fromX = Single(Real(place) - leaderX), fromY = Single(Real(place + 4) - leaderY), fromZ = Single(Real(place + 8) - leaderZ);
        if (Single(fromX * fromX + Single(fromZ * fromZ + Single(fromY * fromY))) < nearEnough)
            return kWants;
    }
    return 0;
})

// Tells whether a place in a formation can be used now: in a wedge only the side that is away from the target.
//   In:  r3 actorHandle: the leader
//        r4 number (2 bytes): which place; 0 is the leader's own
//        r5 kind (2 bytes): which formation
//        r6 formationLooks: the direction of the formation
//        r7 placeLies: the direction of the place
//   Out: r3 = 1 if it can
// (name unconfirmed)
H3_REPLACE_INT(82536310, formation_place_is_open, {
    const uint32_t actorHandle = ctx.r3.u32, kind = Signed16(ctx.r5.u32), formationLooks = ctx.r6.u32, placeLies = ctx.r7.u32;
    const int32_t number = int16_t(ctx.r4.u32);
    constexpr uint32_t kWedge = 5, kPropBytes = 60;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Only the wedge is different; in all others each place is open
    if (kind != kWedge)
        return kind < kWedge ? 1 : 0;
    if (number == 0)
        return 1;
    // The direction from the leader to the target, without the height
    const uint32_t actor = Actor(ctx, actorHandle), toTarget = frame.Address(0);
    const uint32_t target = Call(ctx, base, prop_reference_position, TlsElement(ctx, kProps, Load32(actor + 1196), kPropBytes)) + 4;
    StoreFloat(toTarget, Single(Real(target) - Real(actor + 856)));
    StoreFloat(toTarget + 4, Single(Real(target + 4) - Real(actor + 860)));
    Call(ctx, base, vector2d_normalize, toTarget);
    const double zero = Real(kZero);
    if (ctx.f1.f64 == zero)
        return 0;
    const auto TowardsTarget = [&](uint32_t direction) {
        return Single(Real(direction + 4) * Real(toTarget + 4) + Single(Real(direction) * Real(toTarget)));
    };
    // Even places are on one side of the leader, odd ones on the other
    const double lies = TowardsTarget(placeLies);
    const bool isOnTargetsSide = number % 2 == 0 ? lies > zero : lies < zero;
    if (!isOnTargetsSide)
        return 1;
    // Straight at the target: it is open, too, if the formation goes almost exactly there
    return TowardsTarget(formationLooks) < Real(kNearlyTogether) ? 0 : 1;
})

// Chooses the next point of a patrol: round, there and back, or by chance, with the time and the direction that belong to it.
//   In:  r3 actorHandle: the actor
//        r4 memory: what the behavior remembers: {.., +36 the points, +38 which one, +40 how long, +42, .., +48 bits of points that are
//          done, +52 the angle, +56, +58 bits, +60}
//        r5 and r6: only handed on
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82537AC0, patrol_choose_next, {
    const uint32_t actorHandle = ctx.r3.u32, memory = ctx.r4.u32, third = ctx.r5.u32, fourth = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kSetSize = 52, kPointSize = 60, kScriptPointSize = 56;
    enum Way : int32_t { kThereAndBack = 0, kRound = 1 };  // all others: by chance
    enum : uint32_t { kGoesForward = 1, kWaits = 4 };             // bits of the memory
    enum : uint32_t { kOnlyOnce = 1 };                            // bits of a point of the script
    // The points of the level come in sets {.., +32 how many, +36 the points}
    const uint32_t scenario = Load32(kScenario);
    if (int32_t(Load32(scenario + 1060)) <= 0)
        return 0;
    const int32_t setNumber = Short(memory + 36);
    const uint32_t sets = Load32(scenario + 1064);
    if (setNumber < 0 || setNumber >= int32_t(Load32(sets)))
        return 0;
    const uint32_t set = Load32(sets + 4) + uint32_t(setNumber) * kSetSize, setPoints = set + 32;
    // A script of the squad can tell what to do at each point {how many, the list}
    const uint32_t wayAt = frame.Address(0), scratch = frame.Address(8);
    Store16(wayAt, 0);
    const uint32_t script = Call(ctx, base, actor_get_patrol_points, actorHandle, wayAt);
    const bool hasScript = script != 0 && int32_t(Load32(script)) > 0;
    const int32_t pointCount = int16_t(Load32(hasScript ? script : setPoints));
    // With one point there is nothing to choose
    const int32_t way = Short(wayAt);
    if (pointCount <= 1 || way == -1)
        return 0;

    // Go on to the next point, and again as long as it is one that is used only once and was done already
    const uint32_t pointAt = memory + 38, bitsAt = memory + 58;
    const auto IsDone = [&] { return (ShiftBit(SignedShort(pointAt)) & Load32(memory + 48)) != 0; };
    int32_t tries = 0;
    do
    {
        const uint32_t before = Load16(pointAt);
        const auto Next = [&] { return before + ((Load16(bitsAt) & kGoesForward) != 0 ? 1 : kNone); };
        if (way == kThereAndBack)
        {
            // At either end it turns around
            if (const uint32_t next = Next(); int16_t(next) < 0 || int16_t(next) >= pointCount)
                Store16(bitsAt, Load16(bitsAt) ^ kGoesForward);
            Store16(pointAt, Next());
        }
        else if (way == kRound)
            Store16(pointAt, int16_t(before + 1) >= pointCount ? 0 : before + 1);
        else
            Call(ctx, base, patrol_choose_next_point, uint32_t(pointCount), memory);
        ++tries;
    } while (IsDone() && tries < pointCount);

    // What the script says about this point {(2 bytes) which one, (2 bytes) bits, +4 how long to wait, +8 how far to look around, +12 an
    // animation, .., +52 a gesture}
    const auto AsReal = [&](uint32_t number) {
        Store64(scratch, uint64_t(int64_t(int32_t(number))));
        return ToReal(number);
    };
    const uint32_t animationAt = frame.Address(0), keyAt = frame.Address(2);
    Store16(animationAt, kNone);
    Store16(keyAt, kNone);
    const double nothing = Real(kZero);
    double angle = nothing;
    uint32_t point = Load16(pointAt), gesture = kNone;
    if (hasScript)
    {
        const uint32_t scriptPoint = Load32(script + 4) + SignedShort(pointAt) * kScriptPointSize;
        Store32(scratch, ToWhole(Single(AsReal(SignedShort(TlsSlot(ctx, kGameTime) + 4)) * Real(scriptPoint + 4) + Real(kHalf))));
        Store16(memory + 40, Load32(scratch));
        point = Load16(scriptPoint);
        if (const uint32_t animation = Load32(scriptPoint + 12); animation != 0)
            Call(ctx, base, group_key_find, animation, animationAt, keyAt);
        gesture = Load16(scriptPoint + 52);
        if ((Load16(scriptPoint + 2) & kOnlyOnce) != 0)
            Store32(memory + 48, ShiftBit(SignedShort(pointAt)) | Load32(memory + 48));
        angle = Single(Real(scriptPoint + 8) * Real(kPerDegree));
    }
    else
        Store16(memory + 40, 0);
    if (int16_t(point) < 0 || int16_t(point) >= int32_t(Load32(setPoints)))
        return 0;

    // Give the place back {.., +32 x, y, z, +44 the area, +48 two numbers of its part of the ground, +52 to where to look}
    const uint32_t entry = Load32(setPoints + 4) + Signed16(point) * kPointSize;
    Store16(fourth, Load16(entry + 48));
    Copy(third, entry + 32, 16);
    Store16(fourth + 2, Load16(entry + 50));
    if (AsReal(SignedShort(memory + 40)) > nothing)
    {
        // It waits there, and looks around by chance, up to this angle to the left and to the right. The random number comes from the game's
        // own row, so that a film plays the same again
        Store16(bitsAt, Load16(bitsAt) | kWaits);
        if (angle > nothing)
        {
            const uint32_t random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16;
            Store64(scratch, uint64_t(random));
            const double share = Single(Single(double(random)) * Real(kPerRandomStep)), least = -angle;
            StoreFloat(memory + 52, Single(Single(share * Single(angle - least) + least) + Real(entry + 52)));
        }
        else
            StoreFloat(memory + 52, Real(entry + 52));
    }
    else
        Store16(bitsAt, Load16(bitsAt) & ~uint32_t(kWaits));
    Store16(memory + 60, gesture);
    Store16(memory + 42, Load16(animationAt));
    Store16(memory + 56, Load16(keyAt));
    return 1;
})

// Begins to look after a friend nearby who doesn't move any more; each one is looked after only once.
//   In:  r3 actorHandle: the actor
//        r4 memory: what the behavior remembers {.., +36 the friend, +40 (2 bytes) time to look, +42 (2 bytes) time to go there, +44 1 = it said
//          something, +45 1 = it goes, .., +48 the place, 16 bytes, +64 the part of the map, +68 how near}
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82538A38, behavior_check_friend_begin, {
    const uint32_t actorHandle = ctx.r3.u32, memory = ctx.r4.u32;
    constexpr uint32_t kDeadFriend = 7, kIsLookedAfter = 1;  // a kind of thing that an actor knows; a bit of an object (+187)
    constexpr uint32_t kSecondsToGo = 0x82022BBC, kSecondsToLook = 0x8202A1A4;  // 15 and 4
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t rounded = frame.Address(0);
    // Seconds as ticks. Both steps go over the stack, as in the original
    const auto Ticks = [&](double seconds) {
        const uint32_t perSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store64(rounded, uint64_t(int64_t(int32_t(perSecond))));
        Store32(rounded, ToWhole(Single(ToReal(perSecond) * seconds + Real(kHalf))));
        return Load32(rounded);
    };
    const auto Known = [&](uint32_t handle) { return TlsElement(ctx, kProps, handle, 60); };
    // A friend who died near here, whom nobody has looked after yet
    const double nearDistance = Real(kNearDistance);
    const auto MustLookAfter = [&](uint32_t known) {
        const uint32_t tracking = Load32(known + 20);
        const uint32_t diedAt = Load32(tracking != kNone ? TlsElement(ctx, kTrackings, tracking, 256) + 4 : TlsElement(ctx, kTargets,
            Load32(known + 12), 196) + 84);
        return Load8(known + 2) == kDeadFriend && Real(known + 52) < nearDistance && diedAt != kNone &&
               (Load8(Data(ctx, Load32(known + 16)) + 187) & kIsLookedAfter) == 0;
    };
    // Go through all that the actor knows
    uint32_t handle = Load32(Actor(ctx, actorHandle) + 100);
    while (handle != kNone && !MustLookAfter(Known(handle)))
        handle = Load32(Known(handle) + 36);
    if (handle == kNone)
        return 0;

    // From now on nobody else looks after this friend
    const uint32_t known = Known(handle), place = Call(ctx, base, prop_reference_position, known), friendData = Data(ctx, Load32(known + 16));
    Store8(friendData + 187, uint32_t(Load8(friendData + 187)) | kIsLookedAfter);
    Store32(memory + 36, handle);
    Store16(memory + 42, Ticks(Real(kSecondsToGo)));
    Store16(memory + 40, Ticks(Real(kSecondsToLook)));
    StoreFloat(memory + 68, Real(kOne));
    Call(ctx, base, target_find_way_place, actorHandle, handle);
    Copy(memory + 48, place + 76, 16);
    Copy(memory + 64, place + 72, 4);
    Store8(memory + 44, 0);
    Store8(memory + 45, 0);
    // Seen longer than a second ago: say something
    const uint32_t seenAt = Load32(place + 92), now = Load32(TlsSlot(ctx, kGameTime) + 12);
    if (int32_t(now - seenAt) > int32_t(Ticks(Real(kOne))))
        Call(ctx, base, actor_say_for_clump, actorHandle, speech::kAsksAboutBody, Load32(known + 16), 1u);
    ForgetDestination(ctx, base, Actor(ctx, actorHandle));
    return 1;
})

// Wants to look for a target where it was seen last, before the real search.
//   In:  r3 actorHandle: the actor
//   Out: r3 = the behavior, or -1
// (name unconfirmed)
H3_REPLACE_INT(82539840, impulse_presearch_uncover, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Only some characters do this
    const uint32_t presearchProperties = Call(ctx, base, actor_get_presearch_properties, actorHandle);
    if (presearchProperties == 0)
        return kNone;
    const uint32_t target = Load32(Actor(ctx, actorHandle) + 1196);
    if (target == kNone)
        return kNone;
    const uint32_t trackingHandle = Load32(TlsElement(ctx, kProps, target, 60) + 20);
    if (trackingHandle == kNone)
        return kNone;
    const uint32_t tracking = TlsElement(ctx, kTrackings, trackingHandle, 256);
    // Without a memory of where the target was there is nothing to look for
    if (tracking == 0)
        return kNone;
    return 57;
})

// Lets an actor throw a grenade between itself and its target while it runs away. The behavior itself doesn't change.
//   In:  r3 actorHandle: the actor
//   Out: r3 = always -1
// (name unconfirmed)
H3_REPLACE_INT(8253A758, impulse_retreat_grenade, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t target = Load32(actor + 1204);
    if (target == kNone)
        return kNone;

    // Has it grenades at all, does it know well enough where the target is, is that far enough away, and may it throw again by now?
    const uint32_t grenades = Call(ctx, base, actor_get_current_grenade_properties, actorHandle);
    const uint32_t known = TlsElement(ctx, kProps, target, 60);
    if (grenades == 0 || Load16(grenades + 6) == 0xFFFF || int8_t(Load8(known + 30)) >> 4 < 1
        || !(Real(known + 52) > Real(grenades + 24)) || Short(actor + 2496) > 0)
        return kNone;

    // The last grenade must be long enough ago
    const uint32_t lastThrow = Load32(actor + 2500);
    if (lastThrow != kNone)
    {
        const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
        const double secondsPerTick = Real(TlsSlot(ctx, kGameTime) + 8);
        const uint32_t ticksSince = now - lastThrow;
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticksSince))));
        Call(ctx, base, actor_get_grenade_delay, actorHandle);
        const double leastSeconds = ctx.f1.f64;
        if (Single(ToReal(ticksSince) * secondsPerTick) < leastSeconds)
            return kNone;
    }

    // Whether it wants to is left to chance. With one of the skulls (bit 3) they always throw
    const uint32_t retreat = Call(ctx, base, actor_get_retreat_properties, actorHandle);
    bool wantsTo = true;
    if (retreat != 0)
    {
        const uint32_t skulls = Load32(TlsSlot(ctx, kGame) + 16) == 1 ? Load32(TlsSlot(ctx, kGame) + 340) : 0;
        if (((skulls >> 3) & 1) == 0)
        {
            // The next random number of the game's own row, which is the same each time a film is played
            const uint32_t newState = Load32(TlsSlot(ctx, tls::kRandomState)) * 0x19660D + 0x3C6EF35F;
            Store32(TlsSlot(ctx, tls::kRandomState), newState);
            const double chance = Real(retreat + 68);
            const uint32_t random = newState >> 16;
            Store64(frame.Address(0), uint64_t(random));
            wantsTo = Single(Single(double(random)) * Real(kPerRandomStep)) < chance;
        }
    }
    if (!True(Call(ctx, base, actor_squad_task_recently_started, actorHandle, wantsTo ? 1u : 0u)))
        return kNone;

    // The direction to the target, with a length of 1
    const uint32_t direction = frame.Address(0);
    const uint32_t targetPlace = Call(ctx, base, prop_reference_position, known);
    StoreFloat(direction, Single(Real(targetPlace + 4) - Real(actor + 856)));
    StoreFloat(direction + 4, Single(Real(targetPlace + 8) - Real(actor + 860)));
    StoreFloat(direction + 8, Single(Real(targetPlace + 12) - Real(actor + 864)));
    Call(ctx, base, vector3d_normalize, direction);
    const double distance = ctx.f1.f64;
    if (!(distance > Real(kZero)))
        return kNone;

    // Throw it half of the way to the target, but at least so far that the actor itself isn't hit
    const double leastDistance = Real(grenades + 24);
    double throwDistance = leastDistance;
    if (distance > Single(leastDistance * Real(kSeconds1)))
        throwDistance = Single(distance * Real(kHalf));
    // The place where it should land: x, y, z, and no part of the navigation mesh
    const uint32_t landing = frame.Address(16);
    StoreFloat(direction, Single(Real(direction) * throwDistance + Real(actor + 856)));
    StoreFloat(direction + 4, Single(Real(direction + 4) * throwDistance + Real(actor + 860)));
    StoreFloat(direction + 8, Single(Real(direction + 8) * throwDistance + Real(actor + 864)));
    Copy(landing, direction, 12);
    Store16(landing + 12, kNone);
    Store16(landing + 14, kNone);
    Call(ctx, base, actor_try_throwing_grenade, actorHandle, landing, kNone, 0u);
    return kNone;
})

// Tells whether a place was already searched for a target.
//   In:  r3 the target
//        r4 area: the area of the place
//        r5 number: the number of the place
//   Out: r3 = 1 if it was
// (name unconfirmed)
H3_REPLACE_INT(8253B518, target_place_was_searched, {
    const uint32_t target = ctx.r3.u32, area = ctx.r4.u32, number = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Area and number together make one word
    Store16(frame.Address(0), area);
    Store16(frame.Address(2), number);
    // The places that were searched already: +79 how many, from +58 on which ones
    const uint32_t targetsEntry = TlsElement(ctx, kTargets, target, 196);
    const uint32_t count = Load8(targetsEntry + 79);
    if (int8_t(count) <= 0)
        return 0;
    const uint32_t both = Load32(frame.Address(0));
    for (uint32_t index = 0; int32_t(index) < int8_t(count); ++index)
    {
        if (both == Load32((index << 2) + targetsEntry + 58))
            return 1;
    }
    return 0;
})

// Joins a group that searches for the same target, or begins one; all of the group share what they know about it.
//   In:  r3 actorHandle: the actor
//        r4 memory: what the behavior remembers: {.., +44 1 = leads the group, +48 how long}
//   Out: r3 = the group, or -1
// (name unconfirmed)
H3_REPLACE_INT(8253B588, behavior_joint_search_begin, {
    constexpr uint32_t kJointSearch = 59;  // the number of the joint search among the behaviors of a group
    const uint32_t actorHandle = ctx.r3.u32, memory = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // It needs a target, and it must know something about where that is
    const uint32_t target = Load32(Actor(ctx, actorHandle) + 1196);
    if (target == kNone)
        return kNone;
    const uint32_t known = TlsElement(ctx, kProps, target, 60);
    const uint32_t trackingHandle = Load32(known + 20);
    const uint32_t tracking = TlsElement(ctx, kTrackings, trackingHandle, 256);
    if (trackingHandle == kNone || tracking == 0)
        return kNone;

    // Go over the groups that have asked this actor: {the actor, +4 where the search is, +6 which behavior, +8 begun?}
    const uint32_t iterator = frame.Address(8);
    Store32(iterator, actorHandle);
    Store8(iterator + 8, 0);
    Store16(iterator + 6, kJointSearch);
    Store16(iterator + 4, kNone);
    uint32_t group = kNone;
    uint32_t slot = Call(ctx, base, actor_slot_iterator_next, iterator);
    while (slot != 0)
    {
        // Join the first one that searches for the same target, and tell the others that it doesn't come
        bool hasJoined = false;
        if (group == kNone && Load32(TlsElement(ctx, tls::kJointStates, Load32(slot + 8), 204) + 148) == Load32(known + 16))
        {
            group = Call(ctx, base, joint_state_try_to_join, actorHandle, slot, memory);
            hasJoined = group != kNone;
        }
        if (!hasJoined && Load32(slot + 4) == 1)
            Call(ctx, base, reservation_leave, slot);
        slot = Call(ctx, base, actor_slot_iterator_next, iterator);
    }
    // Nobody searches for it yet: begin a new group
    if (group == kNone)
        group = Call(ctx, base, joint_state_new, actorHandle, kJointSearch, memory);
    if (group == kNone)
        return kNone;

    // The leader sets up what the group knows: the target, and nothing yet about where it is
    const double notSet = Real(kNotSet);
    if (Load8(memory + 44) != 0)
    {
        const uint32_t joint = TlsElement(ctx, tls::kJointStates, group, 204);
        Store8(joint + 144, 0);
        Store16(joint + 156, 0);
        const uint32_t targetObject = Load32(known + 16);
        StoreFloat(joint + 160, notSet);
        StoreFloat(joint + 188, notSet);
        Store32(joint + 148, targetObject);
    }

    // What this actor knows counts for the whole group if it is newer: the place of the target, and then its speed if it moved
    const auto TimeOfTracking = [&]
    {
        const uint32_t time = Load32(tracking + 128);
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(time))));
        return ToReal(time);
    };
    const uint32_t joint = TlsElement(ctx, tls::kJointStates, group, 204);
    const double seenTime = Real(joint + 160);
    if (seenTime == notSet || TimeOfTracking() > seenTime)
    {
        StoreFloat(joint + 160, TimeOfTracking());
        Copy(joint + 164, tracking + 192, 24);
    }
    const double velocityY = Real(tracking + 228);
    const double velocityX = Real(tracking + 224);
    const double velocityZ = Real(tracking + 232);
    if (Single(velocityZ * velocityZ + Single(velocityX * velocityX + Single(velocityY * velocityY))) > Real(kZero))
    {
        const double movedTime = Real(joint + 188);
        if (movedTime == notSet || TimeOfTracking() > movedTime)
        {
            StoreFloat(joint + 188, TimeOfTracking());
            Copy(joint + 192, tracking + 224, 12);
        }
    }

    // By chance, how long it takes part: up to three seconds, as a number of ticks.
    // (The next random number of the game's own row, which is the same each time a film is played)
    const uint32_t newState = Load32(TlsSlot(ctx, tls::kRandomState)) * 0x19660D + 0x3C6EF35F;
    Store32(TlsSlot(ctx, tls::kRandomState), newState);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const uint32_t random = newState >> 16;
    Store64(frame.Address(0), uint64_t(random));
    Store64(frame.Address(8), uint64_t(int64_t(int32_t(ticksPerSecond))));
    const double seconds = Single(Single(Single(double(random)) * Real(kPerRandomStep)) * Real(kSeconds2));
    Store32(frame.Address(0), ToWhole(Single(seconds * ToReal(ticksPerSecond) + Real(kHalf))));
    Store16(memory + 48, Load32(frame.Address(0)));
    return group;
})

// Joins a group that acts against the same target, or begins one; all of the group take the leader's target.
//   In:  r3 actorHandle: the actor
//        r4 memory: what the behavior remembers: {.., +44 1 = leads the group, +48 the target, +52 how long}
//   Out: r3 = the group, or -1
// (name unconfirmed)
H3_REPLACE_INT(8253D450, behavior_joint_fight_begin, {
    constexpr uint32_t kJointFight = 29;  // the number of the joint fight among the behaviors of a group
    const uint32_t actorHandle = ctx.r3.u32, memory = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Go over the groups that have asked this actor, until it can join one: {the actor, +4 where the search is, +6 which behavior, +8 begun?}
    const uint32_t iterator = frame.Address(0);
    Store32(iterator, actorHandle);
    Store16(iterator + 6, kJointFight);
    Store8(iterator + 8, 0);
    Store16(iterator + 4, kNone);
    uint32_t group = kNone;
    uint32_t slot = Call(ctx, base, actor_slot_iterator_next, iterator);
    while (slot != 0)
    {
        group = Call(ctx, base, joint_state_try_to_join, actorHandle, slot, memory);
        if (group != kNone)
            break;
        slot = Call(ctx, base, actor_slot_iterator_next, iterator);
    }
    // None of them: begin a new group
    if (group == kNone)
        group = Call(ctx, base, joint_state_new, actorHandle, kJointFight, memory);
    if (group == kNone)
        return kNone;

    const uint32_t joint = TlsElement(ctx, tls::kJointStates, group, 204);
    if (Load8(memory + 44) == 0)
    {
        // Another one takes the target of the group. If it doesn't know that one, it leaves again
        const uint32_t target = Call(ctx, base, actor_find_prop_of_object, actorHandle, Load32(joint + 144), 0u, 0u);
        if (target == kNone)
        {
            Call(ctx, base, ai_order_member_done, actorHandle, memory);
            return kNone;
        }
        Store32(memory + 48, target);
        if (target != Load32(Actor(ctx, actorHandle) + 1196))
            Call(ctx, base, actor_set_target, actorHandle, target);
    }
    else
    {
        // The leader: its target becomes the target of the group
        const uint32_t actor = Actor(ctx, actorHandle);
        Store32(joint + 144, Load32(TlsElement(ctx, kProps, Load32(actor + 1196), 60) + 16));
        Store32(memory + 48, Load32(actor + 1196));
    }
    // It takes part for ten seconds, as a number of ticks
    const double seconds = Real(kSeconds3);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticksPerSecond))));
    Store32(memory + 52, ToWhole(Single(ToReal(ticksPerSecond) * seconds + Real(kHalf))));
    return group;
})

// Lets a flying actor fly to one good place after the other.
//   In:  r3 actorHandle: the actor
//        r4 memory: what the behavior remembers: {.., +36 which place}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82540E08, behavior_flight_wander_decide, {
    const uint32_t actorHandle = ctx.r3.u32, memory = ctx.r4.u32;
    GuestFrame frame(ctx, base, 75760);
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1)
        return 1;
    // Begin with everything 0
    Call(ctx, base, memory_fill, frame.Address(144), 0u, 5924u);
    // Only places for flying ones
    Store8(frame.Address(232), 1);
    const uint32_t firingPlaces = Call(ctx, base, actor_find_firing_places, actorHandle, frame.Address(6080), 0u, frame.Address(144));
    if (int16_t(firingPlaces) <= 0)
        return 1;
    Store16(frame.Address(34), 0);
    Store32(frame.Address(116), 0);
    Store32(frame.Address(120), 0);
    Store32(frame.Address(124), 0);
    Store32(frame.Address(128), 0);
    Store32(frame.Address(132), 0);
    Call(ctx, base, memory_fill, frame.Address(88), 0u, 48u);
    // Fly there.
    SetToZero(frame.Address(32), 104);
    // After the last place comes the first one again
    if (Short(memory + 36) >= int16_t(firingPlaces))
        Store16(memory + 36, 0);
    Call(ctx, base, ai_point_get_world_position, Load32(SignedShort(memory + 36) * 136 + frame.Address(6080)), frame.Address(16));
    Store32(frame.Address(0), Load32(frame.Address(16)));
    Store32(frame.Address(4), Load32(frame.Address(20)));
    Store32(frame.Address(8), Load32(frame.Address(24)));
    Store16(frame.Address(12), kNone);
    Store16(frame.Address(14), kNone);
    Call(ctx, base, path_point_record_initialize, frame.Address(32), frame.Address(0), kUsualPathSettings);
    Store16(frame.Address(34), uint32_t(Load16(frame.Address(34))) | 4);
    Call(ctx, base, actor_set_destination, actorHandle, frame.Address(32), 0u);
    return 1;
})

// Chooses by chance how long an actor stays ready after a fight; half as long if it is excited.
//   In:  r3 actorHandle: the actor {.., +1178 (2 bytes) how far it is in a fight}
//        r4 memory: what the behavior remembers: {.., +36 (2 bytes) for how many ticks}
//   Out: r3 = 1 if it does so at all
// (name unconfirmed)
H3_REPLACE_INT(82540FE8, behavior_ready_begin, {
    const uint32_t actorHandle = ctx.r3.u32, memory = ctx.r4.u32, actor = Actor(ctx, actorHandle);
    constexpr int32_t kIsExcited = 11, kFights = 13;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // It is still in the middle of a fight
    if (Short(actor + 1178) >= kFights)
        return 0;
    // The shortest and the longest time, in seconds. Some characters never do it
    const uint32_t properties = Call(ctx, base, actor_get_ready_properties, actorHandle);
    if (properties == 0)
        return 0;
    const double most = Real(properties + 4);
    if (!(most > Real(kZero)))
        return 0;
    const double least = Real(properties);
    // A chosen time between both, in ticks of the game
    const double part = NextRandomUnit(TlsSlot(ctx, tls::kRandomState));
    const double seconds = Single(part * Single(most - least) + least);
    const double ticksPerSecond = ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4));
    const uint32_t ticks = ToWhole(Single(seconds * ticksPerSecond + Real(kHalf)));
    Store16(memory + 36, ticks);
    if (int16_t(ticks) <= 0)
        return 0;
    // Half as long if it is excited
    if (Short(actor + 1178) >= kIsExcited)
        Store16(memory + 36, uint32_t(int16_t(ticks) / 2));
    return 1;
})
