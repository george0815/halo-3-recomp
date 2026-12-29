// How an AI character comes to know about others: can it see them from where it is, how well, does it hear them, and what it remembers of
// where they are. Then how it obeys a command script, the orders that the people who made a level wrote for it.
//
// What a character knows about one other object is called a prop here. In short: actor_update_senses asks line_of_sight_get and
// view_zone_get, and actor_update_prop writes down what came out.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/character_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D590, collision_test_between);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADF48, object_get_aim_target_position);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFE20, actor_get_perception_properties);
H3_GAME_FUNCTION(820AFED8, actor_movement_kind);
H3_GAME_FUNCTION(820AFF38, object_aim_state_get);
H3_GAME_FUNCTION(820B00A8, actor_is_blind);
H3_GAME_FUNCTION(820B01F0, line_of_sight_get);
H3_GAME_FUNCTION(820B07D8, scenario_cluster_potentially_visible);
H3_GAME_FUNCTION(820B0F40, actor_view_zone_of_known);
H3_GAME_FUNCTION(820B1168, view_zone_get);
H3_GAME_FUNCTION(820B15B0, actor_can_hear_object);
H3_GAME_FUNCTION(820B19D8, object_get_ai_place);
H3_GAME_FUNCTION(820B2C90, aim_record_update);
H3_GAME_FUNCTION(820B3180, object_root_is_settled);
H3_GAME_FUNCTION(820B3248, unit_find_ground);
H3_GAME_FUNCTION(820B3780, actor_can_search);
H3_GAME_FUNCTION(820B3838, actor_get_posture);
H3_GAME_FUNCTION(820B3958, actor_prop_note_position);
H3_GAME_FUNCTION(820B3B40, cover_quality_get);
H3_GAME_FUNCTION(820B3C10, actor_update_prop_importance);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820B51E8, actor_check_close_enemy);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820B7B98, actor_command_script_is_busy);
H3_GAME_FUNCTION(820B8070, object_get_aim_point);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C80F0, actor_prop_set_next_look);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8211FA70, aim_get_pull);
H3_GAME_FUNCTION(821B9F00, water_find_at);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(824FD380, cs_point_reference_valid);
H3_GAME_FUNCTION(82504C30, actor_set_flag_2616_bit_11);
H3_GAME_FUNCTION(82526E48, swarm_find_nearest_creature);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(82562B10, actor_look_at_danger);
H3_GAME_FUNCTION(82562DF0, actor_consider_vehicle);
H3_GAME_FUNCTION(825630A0, actor_consider_evading);
H3_GAME_FUNCTION(82563808, actor_prop_set_noticed);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace characters = h3::native::characters;  // the kinds of characters
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kForward = 0x8203AACC;   // the direction (1, 0, 0), used when there is no better one
    constexpr uint32_t kThree = 0x820242D4;
    constexpr uint32_t kPropSize = 60, kTargetSize = 196, kSquadSize = 176;

    // What a prop has {.., +2 what kind of object, .., +12 the target, +16 its object, +20 what is remembered of it, or -1, .., +28 how it
    // is known, +29 how well it is noticed, +30 bits 0 to 3: how much is in the way, 4 to 7: in which zone of the view, +31 bits, .., +52
    // how far}
    constexpr uint32_t kPropKind = 2, kPropTarget = 12, kPropObject = 16, kPropMemory = 20, kPropStatus = 28, kPropNoticed = 29, kPropSight = 30,
                       kPropBits = 31, kPropDistance = 52;
    // The kinds of objects that can be controlled: characters, vehicles and two more
    constexpr uint32_t kUnitTypes = 0x1003;

    uint32_t Prop(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, kProps, handle, kPropSize); }
    uint32_t Target(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, kTargets, handle, kTargetSize); }
    // What is remembered of an object that was seen, or 0
    uint32_t Memory(const PPCContext& ctx, uint32_t prop)
    {
        const uint32_t handle = Load32(prop + kPropMemory);
        return handle != kNone ? TlsElement(ctx, kTrackings, handle, 256) : 0;
    }

    using namespace h3::native::cseries::vectors;
    Vector operator-(const Vector& a, const Vector& b) { return {Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)}; }
    Vector operator+(const Vector& a, const Vector& b) { return {Single(a.x + b.x), Single(a.y + b.y), Single(a.z + b.z)}; }
    Vector operator*(const Vector& a, double by) { return {Single(a.x * by), Single(a.y * by), Single(a.z * by)}; }
    // The sum of the squares, added in the order y, z, x (the order can change the last digit)
    double LengthSquared(const Vector& a)
    {
        const double sum = Single(a.z * a.z + Single(a.y * a.y));
        return Single(a.x * a.x + sum);
    }
    double Length(const Vector& a) { return Single(std::sqrt(LengthSquared(a))); }

    // Goes from an object to the one that carries it, as long as it is one that can't be seen by itself
    uint32_t VisibleCarrier(const PPCContext& ctx, uint32_t object)
    {
        constexpr uint32_t kIsPart = 26;  // which bit
        while (object != kNone)
        {
            const uint32_t data = Data(ctx, object);
            if ((Load32(data + 4) >> kIsPart & 1) == 0)
                break;
            object = Load32(data + 16);
        }
        return object;
    }
    // The outermost object that carries this one, or itself
    uint32_t OutermostCarrier(const PPCContext& ctx, uint32_t object)
    {
        uint32_t outer = kNone;
        for (uint32_t i = object; i != kNone; i = Load32(Data(ctx, i) + 16))
            outer = i;
        return outer;
    }

    // Seconds as whole ticks, rounded
    int32_t ToTicks(const PPCContext& ctx, double seconds)
    {
        const double ticksPerSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return objects::TruncateToInt32(Single(ticksPerSecond * seconds + Real(kHalf)));
    }
}

// Lets an AI character look and listen for something that it knows about: how much is in the way, in which part of its view it is, if it
// can be heard, and from all that how well it is noticed.
//   In:  r3 the character; r4 what it knows about the other one (prop); r5 its eyes {place, .., +36 part of the level}; r6 the other one
//        {head, +12 middle, .., +36 part of the level}
//   Out: prop +29, +30, +31, and what it remembers {+0 bits, +4 heard, +6 known otherwise, +8 in the way, +12 last noticed, +16 last seen,
//        +24 where, +100 and +102 the same for where it was last}; r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820AEFB8, actor_update_senses, {
    constexpr uint32_t kRemembered = 116;  // where these notes begin in the memory
    constexpr uint32_t kSightHidden = 4, kZoneFull = 3;
    constexpr uint32_t kMainProp = 1196, kSeenAround = 1208, kOwnObject = 20;  // in an actor
    constexpr uint32_t kClose = 0x82024448;  // 25
    const uint32_t actorHandle = ctx.r3.u32, propHandle = ctx.r4.u32, eyes = ctx.r5.u32, other = ctx.r6.u32;
    const uint32_t actor = Actor(ctx, actorHandle);
    uint32_t result = actorHandle;
    if (Load8(actor + 9) == 0)
        return result;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t seesMoreAt = frame.Address(32);
    const uint32_t prop = Prop(ctx, propHandle), now = Load32(TlsSlot(ctx, kGameTime) + 12);
    const uint32_t memory = Memory(ctx, prop), notes = memory != 0 ? memory + kRemembered : 0;
    const uint32_t target = Target(ctx, Load32(prop + kPropTarget));
    const uint32_t isBlind = result = Call(ctx, base, actor_is_blind, actorHandle);
    const bool isMain = Load32(actor + kMainProp) == propHandle;
    const uint32_t object = Load32(prop + kPropObject), ownObject = Load32(actor + kOwnObject);
    // Changes only one half of the byte that has both how much is in the way and the zone
    const auto SetSight = [&](uint32_t sight) { Store8(prop + kPropSight, (Load8(prop + kPropSight) & 0xF0) | (sight & 0x0F)); };

    // Sets what follows from all senses together
    const auto Finish = [&] {
        if (notes == 0)
            return result;
        if (Byte(prop + kPropNoticed) >= 2)
            Store32(notes + 12, now);
        if (Byte(prop + kPropSight) >> 4 > 0)
        {
            result = Call(ctx, base, object_get_ai_place, Load32(prop + kPropObject), 0u, notes + 24);
            Store32(notes + 16, now);
        }
        return result;
    };

    // Some characters (kind 15) have no eyes of their own: such a one knows what its owner knows, a turret what its gunner sees, for
    // example
    if (Load16(actor + 4) == characters::kMountedWeapon && ownObject != kNone)
    {
        const uint32_t carrier = VisibleCarrier(ctx, ownObject);
        const auto FindOwnerProp = [&]() -> uint32_t {
            if (carrier == ownObject)
                return kNone;
            const uint32_t data = Data(ctx, carrier), gunner = Load32(data + 664);
            if (gunner == ownObject)
                return kNone;
            result = Load32((gunner == kNone ? data : Data(ctx, gunner)) + 364);  // the actor that controls it
            if (result != kNone)
                result = Call(ctx, base, actor_find_prop_of_object, result, object, 0u, 0u);
            return result;
        };
        if (const uint32_t known = FindOwnerProp(); known != kNone)
        {
            const uint32_t from = Prop(ctx, known), fromMemory = Memory(ctx, from);
            const uint32_t sight = Load8(prop + kPropSight);
            Store8(prop + kPropNoticed, Load8(from + kPropNoticed));
            Store8(prop + kPropSight, (Load8(from + kPropSight) & 0xF0) | (sight & 0x0F));
            if (notes != 0)
            {
                if (fromMemory == 0)
                {
                    Store16(notes + 8, kSightHidden);
                    Store16(notes + 102, kSightHidden);
                    for (const uint32_t at : {6u, 4u, 100u})
                        Store16(notes + at, 0);
                }
                else
                {
                    for (const uint32_t at : {8u, 4u, 6u, 100u, 102u})
                        Store16(notes + at, Load16(fromMemory + kRemembered + at));
                }
            }
            return Finish();
        }
        // Nobody to learn it from: it notices nothing
        const uint32_t sight = Load8(prop + kPropSight);
        Store8(prop + kPropNoticed, 0);
        Store8(prop + kPropSight, sight & 0x0F);
        if (notes == 0)
            return result;
        Store16(notes + 8, kSightHidden);
        Store16(notes + 102, kSightHidden);
        for (const uint32_t at : {100u, 4u, 6u})
            Store16(notes + at, 0);
        return Finish();
    }

    // Neither the other one's vehicle nor the character's own may count as being in the way
    Store8(seesMoreAt, 0);
    uint32_t startOfCarrier = object;
    if (const uint32_t data = Data(ctx, object); Load8(data + 154) == 0 && Load32(data + 16) != kNone)
        startOfCarrier = Load32(data + 16);
    const uint32_t otherCarrier = VisibleCarrier(ctx, startOfCarrier);
    // A place's part of the level, or -1 if it is outside
    const auto Cluster = [](uint32_t at) { return Load8(at) == 0xFF ? kNone : uint32_t(Load16(at)); };
    // Asks how much is between the eyes and a place
    const auto LookAt = [&](uint32_t place, uint32_t cluster, uint32_t moreAt) {
        const uint32_t ownCarrier = OutermostCarrier(ctx, Load32(actor + kOwnObject));
        // Those who are searched for are looked at more carefully, also a bit to the sides (3)
        const uint32_t howCarefully = Load8(target + 45) != 0 && Load8(target + 43) != 0 ? 3 : 0;
        const uint32_t otherCluster = Cluster(cluster), ownCluster = Cluster(eyes + 36);
        Store32(frame.Address(20), isMain ? actor + kSeenAround : 0);  // the values after the eighth go on the stack
        Store8(frame.Address(7), 0);
        Store32(frame.Address(28), moreAt);
        Store8(frame.Address(15), isMain ? 0 : 1);
        return result = Call(ctx, base, line_of_sight_get, eyes, ownCluster, place, otherCluster, howCarefully, 0u, otherCarrier,
            ownCarrier);
    };
    const uint32_t sight = LookAt(other, other + 36, seesMoreAt);
    SetSight(sight);

    // The whole group remembers when one of them last saw an enemy that is near
    if (const uint32_t clump = Load32(actor + 108); Load8(target + 45) != 0 && clump != kNone && int16_t(sight) <= 1 &&
                                                    Real(prop + kPropDistance) < Real(kClose))
        Store32(TlsElement(ctx, kActorSquads, clump, 264) + 76, Load32(TlsSlot(ctx, kGameTime) + 12));
    if (notes != 0)
        Store16(notes + 8, sight);
    constexpr uint32_t kSeesMore = 4;
    const uint32_t propBits = Load8(prop + kPropBits);
    Store8(prop + kPropBits, Load8(seesMoreAt) != 0 ? propBits | kSeesMore : propBits & ~kSeesMore);

    if (Load8(target + 46) != 0 || True(isBlind))
    {
        const uint32_t sightNow = Load8(prop + kPropSight);
        Store8(prop + kPropNoticed, 0);
        Store8(prop + kPropSight, sightNow & 0x0F);
        if (notes == 0)
            return result;
        Store16(notes + 4, 0);
        Store16(notes + 6, 0);
        return Finish();
    }

    // In which part of its view is it? 0 outside, 1 at the edge, 2 and 3 in front
    Store8(seesMoreAt, 0);
    const uint32_t zone = Call(ctx, base, actor_view_zone_of_known, actorHandle, propHandle, uint32_t(Load8(target + 45)), sight, eyes,
        other, seesMoreAt);
    if (notes != 0 && Byte(prop + kPropStatus) >= 3)
    {
        // It is only remembered. So look also at the place where it should be: if that can be seen, and it isn't there, it has gone
        constexpr uint32_t kIsGone = 0x40;
        const uint32_t lastPlace = Call(ctx, base, prop_reference_position, prop);
        if ((Load16(notes) & kIsGone) == 0)
        {
            const uint32_t lastSight = LookAt(lastPlace + 56, lastPlace + 52, 0);
            Store16(notes + 102, lastSight);
            Store16(notes + 100, Call(ctx, base, view_zone_get, actorHandle, eyes, lastPlace + 56, 0u, lastSight, 1u, 0u, 0u));
        }
        else
        {
            Store16(notes + 100, kZoneFull);
            if (isMain)
                Store32(actor + kSeenAround, kNone);
        }
    }

    // Does it hear the other one? Or know of it because it was told?
    const uint32_t heard = result =
        Call(ctx, base, actor_can_hear_object, actorHandle, Load32(prop + kPropObject), eyes, other + 12, other + 36, sight);
    const auto WasTold = [&] {
        const uint32_t targetNow = Target(ctx, Load32(prop + kPropTarget));
        if (Short(targetNow + 52) > 0)
            return true;
        if (Load8(targetNow + 45) == 0 || Load8(targetNow + 43) == 0 || Load32(actor + 48) == kNone)
            return false;
        constexpr uint32_t kKnowsAll = 0x400;  // a squad that always knows where its enemies are
        return (Load16(TlsElement(ctx, tls::kSquads, Load32(actor + 48), kSquadSize) + 2) & kKnowsAll) != 0;
    };
    const uint32_t told = WasTold() ? 3 : 0;
    Store8(prop + kPropSight, (zone << 4 & 0xF0) | (Load8(prop + kPropSight) & 0x0F));
    if (notes != 0)
    {
        Store16(notes + 4, heard);
        Store16(notes + 6, told);
    }
    // The best of the three senses counts
    uint32_t noticed = int16_t(heard) > int16_t(told) ? heard : told;
    if (int16_t(zone) > int16_t(noticed))
        noticed = zone;
    Store8(prop + kPropNoticed, noticed);
    if (int8_t(noticed) == 1 && Byte(prop + kPropStatus) >= 1)
        Store8(prop + kPropNoticed, 2);  // what it knows already is easier to notice
    return Finish();
})

// How much is in the way between two places? For some it isn't enough to look at the middle: then lines a bit to both sides are tried, too.
//   In:  r3 from; r4 its part of the level (or -1); r5 to; r6 its part of the level; r7 how carefully: 0 one line, 1 and 2 a line on each
//        side, 3 also a lower one; r8 1: only look if something can be seen through; r9 and r10 two objects that aren't in the way; on the
//        stack: 9th 1: one kind of thing isn't in the way, 10th 1: a simple test is enough, 11th where to put the object that is in the
//        way, or 0, 12th where to put if there was something that can be seen through, or 0
//   Out: r3 = 0 nothing, 1 partly free, 2 something close to the first place, 3 something close to the second, 4 hidden
// (name unconfirmed)
H3_REPLACE_INT(820B01F0, line_of_sight_get, {
    constexpr uint32_t kFree = 0, kPartlyFree = 1, kHiddenNearStart = 2, kHiddenNearEnd = 3, kHidden = 4;
    constexpr uint32_t kFourUnits = 0x8202A1A4, kQuarter = 0x82033BC0, kTenth = 0x82022DBC;
    constexpr uint32_t kNotThroughGlass = 0x2000, kSideTest = 0x10000;          // in the first word of such a test
    const uint32_t from = ctx.r3.u32, fromCluster = ctx.r4.u32, to = ctx.r5.u32, toCluster = ctx.r6.u32;
    const int32_t howCarefully = int16_t(ctx.r7.u32);
    const bool onlySeeThrough = True(ctx.r8.u32);
    const uint32_t firstIgnored = ctx.r9.u32, secondIgnored = ctx.r10.u32, callerStack = ctx.r1.u32;
    const bool ignoresOneKind = Load8(callerStack + 87) != 0, isSimple = Load8(callerStack + 95) != 0;
    const uint32_t obstacleAt = Load32(callerStack + 100), seeThroughAt = Load32(callerStack + 108);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    // What a line hits first {.., +4 which part of the way, .., +32 where, .., +60 the object, .., +88 bits: 1 it can be seen through}
    const uint32_t side = frame.Address(8), start = frame.Address(40), hit = frame.Address(112);
    const double zero = Real(kZero), one = Real(kOne);
    uint32_t obstacle = kNone;
    double part = zero;  // of the way: how far one can see
    bool canSeeThrough = false;
    if (obstacleAt != 0)
        Store32(obstacleAt, kNone);

    // Is there something on the line between two places?
    uint32_t testKinds = 0, testMore = 0;
    const auto IsBlocked = [&](uint32_t begin, uint32_t end) {
        const uint64_t test = uint64_t(testKinds) << 32 | testMore;
        if (!True(Call(ctx, base, collision_test_between, Whole{test}, begin, end, firstIgnored, secondIgnored, hit)))
            return false;
        part = Real(hit + 4);
        obstacle = Load32(hit + 60);
        return true;
    };
    // Can one part of the level be seen from the other at all? That was worked out when the level was made
    const auto CanSeeParts = [&] {
        const uint32_t fromPart = fromCluster >> 8 & 0xFF, toPart = toCluster >> 8 & 0xFF;
        if (fromPart == 0xFF || toPart == 0xFF)
            return true;  // unknown
        const uint32_t active = Load32(kActiveParts);
        const auto IsActive = [&](uint32_t which) { return which <= 15 && (active >> which & 1) != 0; };
        return IsActive(fromPart) && IsActive(toPart)
            && True(Call(ctx, base, scenario_cluster_potentially_visible, fromCluster, toCluster));
    };
    const auto Look = [&]() -> uint32_t {
        if (!CanSeeParts())
            return kHidden;
        Store16(hit + 32, kNone);
        const uint32_t test = isSimple ? kLineTestWaySimple : kLineTestWay;
        testKinds = Load32(test);
        testMore = Load32(test + 4);
        if (ignoresOneKind)
            testMore &= ~4u;
        bool isFree = !IsBlocked(from, to);
        if (onlySeeThrough)
            canSeeThrough = !isFree && (Load8(hit + 88) & 1) != 0;
        else
        {
            testKinds |= kNotThroughGlass;
            if (!isFree && (Load8(hit + 88) & 1) != 0)
                if (!IsBlocked(from, to))
                {
                    isFree = true;
                    canSeeThrough = true;
                }
        }

        if (howCarefully != 0)
        {
            // A direction to the side: at a right angle to the way, and level
            const Vector begin = ReadVector(from), end = ReadVector(to);
            WriteVector(side, {Single(begin.y - end.y), Single(end.x - begin.x), zero});
            Call(ctx, base, vector3d_normalize, side);
            if (ctx.f1.f64 == zero)
                Copy(side, kForward, 12);
            testKinds |= kSideTest;
            if ((howCarefully == 1 && isFree) || (howCarefully == 2 && !isFree))
            {
                // From a step to the left and a step to the right
                const Vector step = ReadVector(side) * Real(kQuarter);
                WriteVector(start, begin + step);
                const uint32_t otherStart = frame.Address(24);
                WriteVector(otherStart, begin - step);
                if (isFree)
                {
                    if (IsBlocked(start, to) || IsBlocked(otherStart, to))
                        return kPartlyFree;
                }
                else
                {
                    // Here where a line ended isn't noted
                    const double partBefore = part;
                    const uint32_t obstacleBefore = obstacle;
                    const bool isOneFree = !IsBlocked(start, to) || !IsBlocked(otherStart, to);
                    part = partBefore;
                    obstacle = obstacleBefore;
                    if (isOneFree)
                        return kPartlyFree;
                }
            }
            else if (howCarefully == 3 && isFree)
            {
                // The other way round, to both sides of the end and a bit below it: is all of it free?
                const double tenth = Real(kTenth);
                const Vector step = ReadVector(side) * tenth;
                const uint32_t left = frame.Address(88), right = frame.Address(56), below = frame.Address(72);
                WriteVector(below, {end.x, end.y, Single(end.z - tenth)});
                WriteVector(left, end + step);
                WriteVector(right, end - step);
                if (IsBlocked(left, from) || IsBlocked(right, from) || IsBlocked(below, from))
                    return kPartlyFree;
            }
        }
        if (isFree)
            return kFree;
        // Close to which end is it?
        const double distance = Length(ReadVector(to) - ReadVector(from));
        if (distance < one)
            return kHidden;
        if (Single(distance * part) < one)
            return kHiddenNearStart;
        if (!isSimple && Single(Single(one - part) * distance) < Real(kFourUnits))
            return kHiddenNearEnd;
        return kHidden;
    };
    const uint32_t result = Look();
    // Who is in the way? Only told if it is less than 4 units in front of the end
    if (obstacleAt != 0 && !isSimple && int16_t(result) >= 1)
    {
        const double beyond = Single(one - part), distance = Length(ReadVector(to) - ReadVector(from));
        if (Single(distance * beyond) < Real(kFourUnits))
            Store32(obstacleAt, obstacle);
    }
    if (seeThroughAt != 0)
        Store8(seeThroughAt, canSeeThrough ? 1 : 0);
    return result;
})

// In which zone of an AI character's view is a place? People see best what is in front of them, and at the edge only that something is
// there.
//   In:  r3 the character; r4 its eyes; r5 the place; r6 a second place, or 0: what matters then is where the way to that crosses the
//        character's own plane; r7 how much is in the way (see line_of_sight_get); r8 1: use its angles, 0: it sees all around; r10 where
//        to put if it was too far away, or 0
//   Out: r3 = 0 not at all, 1 at the edge, 2 well, 3 well and near
// (name unconfirmed)
H3_REPLACE_INT(820B1168, view_zone_get, {
    constexpr uint32_t kOutside = 0, kAtEdge = 1, kGood = 2, kGoodAndNear = 3;
    constexpr uint32_t kVehicle = 904, kLooksUp = 988, kLooksLeft = 976, kLooksForward = 964;  // in an actor
    constexpr uint32_t kGoodPart = 0x820226CC;                         // 0.7
    constexpr uint32_t kNearWhenCalm = kThree, kNearUsual = 0x820397E4;  // 3 and 6 units
    constexpr uint32_t kShortest = 0x82000CF8, kLeastSlope = 0x82000CF0;
    const uint32_t handle = ctx.r3.u32, eyes = ctx.r4.u32, placeAt = ctx.r5.u32, secondAt = ctx.r6.u32;
    const int32_t inTheWay = int16_t(ctx.r7.u32);
    const uint32_t usesAngles = ctx.r8.u32, tooFarAt = ctx.r10.u32;
    if (inTheWay != 0 && inTheWay != 1)
        return kOutside;  // hidden
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 992);
    const uint32_t actor = Actor(ctx, handle);
    const uint32_t senses = Call(ctx, base, actor_get_perception_properties, handle);  // how well it sees {.., +4 how far}
    if (senses == 0)
        return kOutside;
    const double zero = Real(kZero), one = Real(kOne), farthest = Real(senses + 4);
    const uint32_t way = frame.Address(48);
    const Vector eye = ReadVector(eyes), place = ReadVector(placeAt);
    Vector offset = place - eye;
    WriteVector(way, offset);

    const bool hasFixedView = Load8(actor + 7) != 0;
    if (secondAt != 0 && !hasFixedView)
    {
        const Vector change = ReadVector(secondAt) - place, up = ReadVector(actor + kLooksUp);
        if (LengthSquared(change) > Real(kShortest))
        {
            // Where does the line through both places go through the plane at the height of the eyes?
            const auto Along = [&](const Vector& a) {
                const double sum = Single(up.z * a.z + Single(up.y * a.y));
                return Single(up.x * a.x + sum);
            };
            const double slope = Along(change), height = Along(eye);
            if (std::fabs(slope) > ppc::LoadDouble(kLeastSlope))
            {
                double part = -Single(Single(Along(place) - height) / slope);
                if (part > zero)
                {
                    part = part < one ? part : one;  // not beyond the second place
                    const Vector crossing = {Single(change.x * part + place.x), Single(change.y * part + place.y),
                                             Single(change.z * part + place.z)};
                    offset = crossing - eye;
                    WriteVector(way, offset);
                }
            }
        }
    }
    // All distances are compared as squares, which saves the root. Here the order of adding is x, z, y
    double distance = Single(offset.x * offset.x);
    distance = Single(offset.z * offset.z + distance);
    distance = Single(offset.y * offset.y + distance);
    if (!(distance < Single(farthest * farthest)))
    {
        if (tooFarAt != 0)
            Store8(tooFarAt, 1);
        return kOutside;
    }

    // How far does it see in this direction, well and at all?
    double seesWell = Single(farthest * Real(kGoodPart)), seesAtAll = farthest;
    if (!hasFixedView && True(usesAngles))
    {
        const uint32_t wellAt = frame.Address(16), atAllAt = frame.Address(24);
        const auto Measure = [&](uint32_t forward, uint32_t left, uint32_t up) {
            ctx.f1.f64 = farthest;
            ctx.f2.f64 = one;
            Store32(frame.Address(4), atAllAt);  // the ninth value goes on the stack
            Call(ctx, base, aim_get_pull, handle, way, forward, left, up, 0u, 0u, wellAt);
        };
        Measure(actor + kLooksForward, actor + kLooksLeft, actor + kLooksUp);
        seesWell = Real(wellAt);
        seesAtAll = Real(atAllAt);
        if (const uint32_t vehicle = Load32(actor + kVehicle); vehicle != kNone)
        {
            // In a vehicle the others in it help: whoever sees best counts. A seat: {vehicle, +4 which seat, .. 12 bytes}
            constexpr uint32_t kMostSeats = 64;
            const uint32_t countAt = frame.Address(20), seats = frame.Address(80), left = frame.Address(32), up = frame.Address(64);
            Store16(countAt, 0);
            Call(ctx, base, vehicle_list_seats, vehicle, seats, countAt, kMostSeats, 0u);
            const int32_t count = Short(countAt);
            for (int32_t i = 0; i < count; ++i)
            {
                const uint32_t seat = seats + uint32_t(i) * 12;
                const uint32_t rider = Call(ctx, base, unit_rider_in_seat, Load32(seat), uint32_t(Load16(seat + 4)));
                if (rider == kNone || Load32(Data(ctx, rider) + 380) == kNone)
                    continue;
                // Where that one looks, and from it left and up: each is at a right angle to two others
                const uint32_t looksAt = Data(ctx, rider) + 460;
                const Vector looks = ReadVector(looksAt);
                const double zPart = Single(looks.z * zero), xPart = Single(looks.x * zero);
                WriteVector(left, {Single(zPart - looks.y), Single(looks.x - zPart), Single(looks.y * zero - xPart)});
                Call(ctx, base, vector3d_normalize, left);
                const Vector side = ReadVector(left);
                WriteVector(up, {Single(looks.y * side.z - Single(looks.z * side.y)), Single(looks.z * side.x - Single(looks.x * side.z)),
                                 Single(looks.x * side.y - Single(looks.y * side.x))});
                Measure(looksAt, left, up);
                if (Real(wellAt) > seesWell)
                    seesWell = Real(wellAt);
                if (Real(atAllAt) > seesAtAll)
                    seesAtAll = Real(atAllAt);
            }
        }
    }
    if (inTheWay == 0 && distance < Single(seesWell * seesWell))
    {
        constexpr uint32_t kCalm = 3;
        const double close = Real(Call(ctx, base, actor_movement_kind, handle) == kCalm ? kNearWhenCalm : kNearUsual);
        return distance < Single(close * close) ? kGoodAndNear : kGood;
    }
    return distance < Single(seesAtAll * seesAtAll) ? kAtEdge : kOutside;
})

// Brings up to date what an AI character knows about one other object: where it is, in which direction, if it comes closer, and if it must
// react.
//   In:  r3 the character; r4 what it knows about the other one (prop); r5 its eyes {.., +12 place}; r6 how the other one is now, or 0 (see
//        aim_record_update); r7 1: do it all even if the character doesn't notice it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B2590, actor_update_prop, {
    constexpr uint32_t kSeen = 116;                      // where the notes about seeing begin in the memory
    constexpr uint32_t kHiddenKind = 6;                  // kinds of objects (+2 of a prop): this one is hidden, such as with camouflage
    constexpr uint32_t kGrenadeKind = 3, kVehicleKind = 4;
    constexpr uint32_t kFiveSeconds = 0x82024264, kFifthOfSecond = 0x8203385C;
    constexpr uint32_t kKinds = 0x8272D2BE;              // for each kind 16 bytes; 1: its place is always known
    const uint32_t handle = ctx.r3.u32, propHandle = ctx.r4.u32, eyes = ctx.r5.u32, other = ctx.r6.u32, isForced = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t scratch = frame.Address(0);
    const uint32_t prop = Prop(ctx, propHandle), target = Target(ctx, Load32(prop + kPropTarget));
    const uint32_t time = TlsSlot(ctx, kGameTime), now = Load32(time + 12);
    const uint32_t object = Data(ctx, Load32(prop + kPropObject));
    const uint32_t unit = (ShiftBit(uint32_t(Byte(object + 154))) & kUnitTypes) != 0 ? object : 0;

    const int32_t status = Byte(prop + kPropStatus);
    const bool isKnown = status >= 1 && status <= 2;
    const bool isNoticed = isKnown || (status > 2 && Byte(prop + kPropNoticed) > 0) || True(isForced);
    // What kind of thing it is. Somebody who isn't known well is only recognized as hidden after 5 seconds of being so
    if (isKnown)
        Store8(prop + kPropKind, Load16(target + 2));
    else if (const int32_t kind = Short(target + 2); Byte(prop + kPropKind) != kind && unit != 0 && kind == int32_t(kHiddenKind))
    {
        const double ticks = ToReal(now - Load32(unit + 908));
        if (Single(ticks * Real(time + 8)) > Real(kFiveSeconds))
            Store8(prop + kPropKind, uint32_t(kind));
    }

    // Where to write down its place: into the character's own memory, or if it has none, to the target itself, once in a tick
    uint32_t memory = Memory(ctx, prop);
    const uint32_t seen = memory != 0 ? memory + kSeen : 0;
    uint32_t record = 0;
    if (memory == 0)
    {
        if (Load16(kKinds + uint32_t(Short(target + 2)) * 16) == 1 && int32_t(Load32(time + 12)) > int32_t(Load32(target + 84)))
            record = target + 84;
    }
    else
        record = memory + 4;
    if (record != 0 && isNoticed)
    {
        // The target may have changed its body; those who watch it follow that
        if (seen != 0 && Load8(target + 42) != 0 && Load32(target + 36) != kNone)
        {
            const uint32_t before = Load32(prop + kPropObject);
            const uint32_t body = Call(ctx, base, swarm_find_nearest_creature, Load32(Actor(ctx, Load32(target + 36)) + 24), eyes, before);
            if (body != before)
                Store32(prop + kPropObject, body);
        }
        Call(ctx, base, aim_record_update, record, Load32(prop + kPropObject), uint32_t(Byte(prop + 6)), other);
        if (Load8(Target(ctx, Load32(prop + kPropTarget)) + 43) != 0 && Load32(record + 68) != kNone)
        {
            // An enemy in a vehicle: worth remembering
            constexpr uint32_t kEnemyInVehicle = 18;
            Call(ctx, base, actor_key_slot_set, handle, kEnemyInVehicle, 1u, 3u);
        }
    }

    // How far away is it, and in which direction? {time of the last change, or -1, +4 its place}
    memory = Memory(ctx, prop);
    const uint32_t place = memory != 0 ? memory + 4 : Target(ctx, Load32(prop + kPropTarget)) + 84;
    const uint32_t direction = seen + 40;
    if (seen == 0)
    {
        if (Load32(place) == kNone)
            StoreFloat(prop + kPropDistance, Real(kLargest));  // unknown
        else
            StoreFloat(prop + kPropDistance, Length(ReadVector(place + 4) - ReadVector(eyes + 12)));
    }
    else
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(direction + i, Single(Real(place + 4 + i) - Real(eyes + 12 + i)));
        Call(ctx, base, vector3d_normalize, direction);
        const double distance = ctx.f1.f64;
        StoreFloat(prop + kPropDistance, distance);
        if (distance == Real(kZero))
            Copy(direction, kForward, 12);
        // Things that wear off
        if (const uint32_t noticedAt = Load32(seen + 56);
            noticedAt != kNone && ToTicks(ctx, Real(kFiveSeconds)) + int32_t(noticedAt) < int32_t(now))
            Call(ctx, base, actor_prop_set_noticed, handle, propHandle, 0u, 0u);
        if (const int32_t statusNow = Byte(prop + kPropStatus); statusNow >= 1 && statusNow <= 2)
            Call(ctx, base, actor_prop_note_position, handle, propHandle);
        if (const uint32_t nextLook = Load32(seen + 60); nextLook != kNone && int32_t(nextLook) < int32_t(now))
            Call(ctx, base, actor_prop_set_next_look, handle, propHandle, 0u, 0u);

        if (isNoticed)
        {
            // Does it come closer? Its movement against the direction to it. Only after a fifth of a second it counts
            constexpr uint32_t kComesCloser = 1, kCloserTicks = 72;
            Call(ctx, base, object_get_velocities, Load32(prop + kPropObject), scratch, 0u);
            const Vector moves = ReadVector(scratch), to = ReadVector(direction);
            const double sum = Single(to.y * moves.y + Single(to.z * moves.z));
            const double closing = -Single(to.x * moves.x + sum);
            if (closing < Real(kHalf))
            {
                const uint32_t bits = Load16(seen);
                Store16(seen + kCloserTicks, 0);
                Store16(seen, bits & ~kComesCloser);
            }
            else
            {
                const int32_t ticks = int16_t(Load16(seen + kCloserTicks) + 1);
                Store16(seen + kCloserTicks, uint32_t(ticks));
                if (ticks >= ToTicks(ctx, Real(kFifthOfSecond)))
                {
                    // From then on the count stays at a whole second
                    Store16(seen + kCloserTicks, Load16(TlsSlot(ctx, kGameTime) + 4));
                    Store16(seen, Load16(seen) | kComesCloser);
                }
            }
            // Does it face the character? Somebody looks there, a thing just points there
            Copy(scratch, unit != 0 ? Data(ctx, Load32(prop + kPropObject)) + 424 : object + 96, 12);
            ctx.f1.f64 = Real(prop + kPropDistance);
            Store8(seen + 52, Call(ctx, base, cover_quality_get, direction, scratch));
        }
    }

    // How should the character react?
    if (isNoticed)
    {
        if (Load8(place + 107) == 0)
        {
            if (const int32_t kind = Byte(prop + kPropKind); kind == int32_t(kGrenadeKind))
                Call(ctx, base, actor_look_at_danger, handle, propHandle);
            else if (kind == int32_t(kVehicleKind))
                Call(ctx, base, actor_consider_vehicle, handle, propHandle);
            else if (unit != 0)
                Call(ctx, base, actor_consider_evading, handle, propHandle);
        }
        else
        {
            // It is the driver: react to the vehicle
            const uint32_t vehicle = Call(ctx, base, actor_find_prop_of_object, handle, Load32(place + 68), 0u, 0u);
            if (vehicle != kNone)
            {
                const uint32_t vehicleProp = Prop(ctx, vehicle);
                Call(ctx, base, object_get_origin, Load32(vehicleProp + kPropObject), scratch);
                StoreFloat(vehicleProp + kPropDistance, Length(ReadVector(scratch) - ReadVector(eyes + 12)));
                Call(ctx, base, actor_consider_vehicle, handle, vehicle);
            }
        }
        if (Load8(target + 45) != 0)
            Call(ctx, base, actor_check_close_enemy, handle, propHandle);
        constexpr uint32_t kWasInVehicle = 0x10;
        if (unit != 0 && Load32(unit + 16) == kNone && (Load8(prop + kPropBits) & kWasInVehicle) != 0)
            Store8(prop + kPropBits, Load8(prop + kPropBits) & ~kWasInVehicle);
    }
    const uint32_t result = Call(ctx, base, actor_update_prop_importance, handle, propHandle);
    Store16(prop + 34, 0);
    return result;
})

// Writes down where an object is and what can be said about it, for the AI characters that know it. Once in a tick is enough.
//   In:  r3 the record {+0 when, +4 middle, +16 head, +28 speed, +40 where it looks, +52 part of the level, +56 place, +68 its vehicle,
//        .., +92 when it last did something special, +96 weapon, +100 does it now, +101 to +110 yes or no each}; r4 the object; r5 what
//        kind of record (1: one of them); r6 how it is now {place, +12 middle, .., +36 part of the level, +40 speed}, or 0
//   Out: r3 = 1, or 0 if it was up to date already
// (name unconfirmed)
H3_REPLACE_INT(820B2C90, aim_record_update, {
    constexpr uint32_t kVehicle = 1, kCreature = 11, kTurret = 15;  // types of objects
    constexpr uint32_t kHead = 177;  // the name of a marked place on the model
    const uint32_t record = ctx.r3.u32, object = ctx.r4.u32, kind = ctx.r5.u32, now = Load32(TlsSlot(ctx, kGameTime) + 12);
    uint32_t state = ctx.r6.u32;
    if (Load32(record) == now)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t scratch = frame.Address(0);
    const uint32_t data = Data(ctx, object), type = uint32_t(Byte(data + 154));
    const bool isUnit = (ShiftBit(type) & kUnitTypes) != 0, isCreature = type == kCreature;
    // Which AI character is it, if it is one? A creature belongs to one only if it isn't part of a swarm (+368)
    uint32_t actor = kNone;
    if (isUnit)
        actor = Load32(data + 364);
    else if (isCreature && Load32(data + 368) == 0)
    {
        if (const uint32_t part = data + uint32_t(Short(data + 374)); part != 0)
            actor = Load32(part + 4);
    }

    if (state == 0)
    {
        Call(ctx, base, object_aim_state_get, object, scratch);
        state = scratch;
    }
    Copy(record + 56, state, 12);
    Copy(record + 4, state + 12, 12);
    Store16(record + 52, Load16(state + 36));
    Store16(record + 54, Load16(state + 38));
    Copy(record + 28, state + 40, 12);
    const uint32_t head = record + 16, looks = record + 40;
    if (isUnit)
    {
        Call(ctx, base, object_get_aim_target_position, object, head);
        Copy(looks, Data(ctx, object) + 424, 12);
        Store8(record + 108, Load32(data + 372) >> 8 & 1);
    }
    else
    {
        Copy(looks, kZeroVector, 12);
        if (isCreature)
        {
            Call(ctx, base, object_markers_get, object, kHead, scratch, 1u, 0u);
            Copy(head, scratch + 96, 12);  // a marker: {.., +96 its place}
        }
        else
            Copy(head, record + 4, 12);
    }
    // Is the head under water? (probably)
    Store16(scratch + 60, kNone);
    ctx.f1.f64 = Real(kZero);
    Store8(record + 109, Call(ctx, base, water_find_at, 1u, head, 0u, scratch));
    Store32(record + 68, kNone);
    Store8(record + 106, 0);
    Store8(record + 107, 0);
    Store8(record + 104, int16_t(kind) == 1 ? 1 : 0);

    // Somebody in a vehicle: what do they do there?
    if (const uint32_t parent = Load32(data + 16); parent != kNone && isUnit)
    {
        if (const uint32_t vehicle = Data(ctx, parent); Load8(vehicle + 154) == kVehicle)
        {
            const uint32_t outer = Call(ctx, base, object_or_carrying_vehicle, Load32(data + 16));
            Store32(record + 68, outer);
            const bool isGunner = Load32(vehicle + 668) == object || Load8(data + 154) == kTurret;
            Store8(record + 106, isGunner ? 1 : 0);
            // The driver, unless the vehicle is one that nobody has to be afraid of
            const bool isDriver =
                Load32(vehicle + 664) == object && (Load32(TagData(Load32(Data(ctx, outer))) + 780) >> 10 & 1) == 0;
            Store8(record + 107, isDriver ? 1 : 0);
        }
    }
    if (True(Call(ctx, base, object_root_is_settled, object)))
        Call(ctx, base, unit_find_ground, Load32(kActorNow), object, record);
    else
        Store8(record + 110, 0);

    // Does it fly? Asked of what carries it all
    const uint32_t outer = Data(ctx, OutermostCarrier(ctx, object)), outerType = uint32_t(Byte(outer + 154));
    bool isFlying = false;
    switch (outerType)
    {
    case 0:
        isFlying = Load8(outer + 1218) == 2;
        break;
    case 1:
        isFlying = (Load32(TagData(Load32(outer)) + 780) >> 6 & 1) != 0;
        break;
    case 11:
        isFlying = Load8(outer + 442) == 2;
        break;
    }
    Store8(record + 105, isFlying ? 1 : 0);

    // Note when it began something special that a bit of the object says
    const uint32_t isSpecial = Load32(data + 276) >> 2 & 1;
    if (isSpecial != 0 && Load8(record + 100) == 0 && Load32(record) != kNone)
        Store32(record + 92, Load32(TlsSlot(ctx, kGameTime) + 12));
    Store8(record + 100, isSpecial);

    // What the character is able to do now. A player, who has no actor, only counts as busy or not
    uint32_t isCalm = 0, canSearch = 0, isBusy = isSpecial == 0 ? 1 : 0, posture = 0;
    if (actor != kNone)
    {
        constexpr uint32_t kBehavior = 25;
        isCalm = Short(Actor(ctx, actor) + 768) < 4 ? 1 : 0;
        canSearch = Call(ctx, base, actor_can_search, actor);
        isBusy = int16_t(Call(ctx, base, actor_find_behavior_depth, actor, kBehavior)) != -1 ? 1 : 0;
        posture = Call(ctx, base, actor_get_posture, actor);
    }
    Store8(record + 101, isCalm);
    Store8(record + 102, canSearch);
    Store8(record + 103, isBusy);
    Store32(record + 96, posture);
    Store32(record, now);
    return 1;
})

// Lets an AI character do what its command script says at the moment: where to look, where to aim, and whether to shoot.
//   In:  r3 the character {.., +940 where it looks by itself, .., +1512 aims: how firmly, +1516 what at: 0 nothing, 2 and 6 .., 3 a place,
//        5 a direction, 7 an object, +1520 that, .., +1536 looks: the same three, .., +2688 its command script, +2692 the one that it has
//        begun}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B75A0, actor_obey_command_script, {
    constexpr uint32_t kCommandScriptSize = 392;
    constexpr uint32_t kAimFirmly = 1512, kLookFirmly = 1536;               // {s16 how firmly, .., +4 kind, +8 where or what}
    constexpr uint32_t kAtPlace = 3, kInDirection = 5, kAtObject = 7;       // kinds
    constexpr uint32_t kSaysObject = 1, kSaysPlace = 2;                     // what a command in the script names
    constexpr uint32_t kTwo = 0x820242D8;
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), scriptHandle = Load32(actor + 2688);
    if (scriptHandle == kNone)
        return handle;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t place = frame.Address(0), aimPlace = frame.Address(16);
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, kCommandScriptSize);
    const bool isShooting = Load8(script + 276) != 0, isShootingAnyway = Load8(script + 331) != 0;

    // May it shoot by itself (+1662), or not (+1663)?
    if (isShooting || isShootingAnyway)
        Store8(actor + 1636, 1);
    const bool isFree = !isShooting && !isShootingAnyway && (Load8(script + 302) == 0 || Load8(script + 301) != 0);
    Store8(actor + 1662, isFree ? 1 : 0);
    Store8(actor + 1663, isFree ? 0 : 1);
    if (Load8(script + 277) != 0)
        Store8(actor + 1661, 1);

    // What this script has set firmly already stays
    const bool hasBegun = scriptHandle == Load32(actor + 2692);
    const bool keepsLook = hasBegun && Short(actor + kLookFirmly) >= 2, keepsAim = hasBegun && Short(actor + kAimFirmly) >= 2;
    const auto Set = [&](uint32_t which, uint32_t firmly, uint32_t kind) {
        Store16(actor + which, firmly);
        Store32(actor + which + 4, kind);
    };
    // Finds a place that was marked in the level: the upper half of its number says in which script's list {.., +36 places of 60 bytes},
    // the lower half which one. 0 if there is none like that
    const auto MarkedPlace = [&](uint32_t reference) -> uint32_t {
        if (!True(Call(ctx, base, cs_point_reference_valid, reference)))
            return 0;
        const uint32_t lists = Load32(Load32(Load32(kScenario) + 1064) + 4);
        return Load32(lists + (reference >> 16) * 52 + 36) + (reference & 0xFFFF) * 60 + 32;
    };

    if (!keepsLook && Load8(script + 288) != 0)
    {
        const uint32_t says = Load16(script + 292);
        bool isSet = false;
        if (says == kSaysObject)
        {
            Set(kLookFirmly, 2, kAtObject);
            Store32(actor + kLookFirmly + 8, Load32(script + 296));
            isSet = true;
        }
        else if (says == kSaysPlace)
        {
            if (const uint32_t marked = MarkedPlace(Load32(script + 296)); marked != 0)
            {
                Call(ctx, base, ai_point_get_world_position, marked, place);
                Set(kLookFirmly, 2, kAtPlace);
                Copy(actor + kLookFirmly + 8, place, 12);
                isSet = true;
            }
        }
        if (!isSet)
        {
            // Just go on looking in the same direction
            Set(kLookFirmly, 2, kInDirection);
            Copy(actor + kLookFirmly + 8, actor + 940, 12);
        }
    }

    // Aims at what the script names. False if that isn't there. The place is also left in aimPlace {place, +12 on what it stands}
    const auto AimAtNamed = [&](uint32_t firmly, bool needsPlace) {
        const uint32_t says = Load16(script + 304), what = Load32(script + 308);
        if (says == kSaysObject)
        {
            if (Call(ctx, base, object_try_and_get_and_verify_type, what, kNone) == 0)
                return false;
            Set(kAimFirmly, firmly, kAtObject);
            Store32(actor + kAimFirmly + 8, what);
            if (needsPlace)
            {
                Call(ctx, base, object_get_aim_point, what, place);
                Copy(aimPlace, place, 12);
                Store32(aimPlace + 12, kNone);
            }
            return true;
        }
        if (says != kSaysPlace)
            return false;
        const uint32_t marked = MarkedPlace(what);
        if (marked == 0)
            return false;
        Call(ctx, base, ai_point_get_world_position, marked, place);
        Set(kAimFirmly, firmly, kAtPlace);
        Copy(actor + kAimFirmly + 8, place, 12);
        if (needsPlace)
            Copy(aimPlace, marked, 16);
        return true;
    };
    if (!keepsAim)
    {
        constexpr uint32_t kVehicle = 904;
        const auto NoteHow = [&] { Store8(actor + 1567, Load8(script + 300)); };
        const bool aims = Load8(script + 302) != 0, faces = Load8(script + 303) != 0;
        if (aims || (faces && Load32(actor + kVehicle) != kNone))
        {
            if (AimAtNamed(4, true))
            {
                if (Load8(script + 276) != 0)
                {
                    // It shoots at this place, whether somebody is there or not
                    Store32(actor + 1640, 2);
                    Store8(actor + 1660, 1);
                    Store8(actor + 1639, 1);
                    Copy(actor + 1644, aimPlace, 16);
                }
            }
            else
                Set(kAimFirmly, 2, 0);
            NoteHow();
        }
        else if (faces)
        {
            if (AimAtNamed(3, false))
                NoteHow();
        }
        else if (Load8(script + 332) == 0)
            Set(kAimFirmly, 2, 0);
        else if (isShootingAnyway)
            Set(kAimFirmly, 4, 2);
        else
            Set(kAimFirmly, 2, 6);
    }

    // The other orders
    Store8(actor + 1620, Load8(script + 329));
    if (Load8(script + 328) != 0)
        Call(ctx, base, actor_set_flag_2616_bit_11, handle, 1u);
    if (Load8(script + 336) != 0)
    {
        // For at least two more seconds
        const int32_t ticks = int16_t(ToTicks(ctx, Real(kTwo)));
        const uint32_t timer = TlsSlot(ctx, tls::kAiGlobals) + 34;
        if (ticks > Short(timer))
            Store16(timer, uint32_t(ticks));
    }
    StoreFloat(actor + 1616, Real(Load8(script + 320) != 0 ? script + 324 : kZero));
    StoreFloat(actor + 1752, Real(Load8(script + 312) != 0 ? script + 316 : kZero));
    if (const uint32_t wanted = Load32(script + 348); wanted != kNone)
        Store32(actor + 1572, wanted);
    const uint32_t howItMoves = Load8(script + 281);
    Store8(actor + 1628, howItMoves);
    Store8(actor + 1629, howItMoves);
    Store8(actor + 1624, Load8(actor + 1624) | Load8(script + 280));
    const uint32_t isBusy = Call(ctx, base, actor_command_script_is_busy, handle, Load32(actor + 2688), 3u);
    if (!True(isBusy))
        Store8(actor + 1625, 1);
    return isBusy;
})
