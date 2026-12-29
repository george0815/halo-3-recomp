// Functions of the AI: covering friends, jumping on enemies, coming back to the others, postures and falling asleep, placing squads,
// forgetting targets, and flocks.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/way_links.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820AE510, actor_get_current_weapon);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820C3870, actor_get_cover_properties);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820CC240, prop_reference_weight_get);
H3_GAME_FUNCTION(820CE180, path_node_find);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82112918, objects_collect_garbage_now);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(824FF238, actor_create);
H3_GAME_FUNCTION(8250B318, ground_is_broken);
H3_GAME_FUNCTION(82515218, destination_record_set_point);
H3_GAME_FUNCTION(8251B658, ground_find_along);
H3_GAME_FUNCTION(82542BB8, actors_near_and_search_ending);
H3_GAME_FUNCTION(82546798, way_test_steps);
H3_GAME_FUNCTION(8254AFF0, squad_place_members);
H3_GAME_FUNCTION(8254D098, scenario_lookup_nested_datum);
H3_GAME_FUNCTION(8254D148, actor_starting_location_set);
H3_GAME_FUNCTION(82558DB0, joint_invite_actor);
H3_GAME_FUNCTION(8255BAE8, flock_remove_object);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::ForgetDestination;
    using h3::native::ai::wishes::LookAt;
    namespace wishes = h3::native::ai::wishes;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace ground_flags = h3::native::ground_flags;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kSlanted1 = 0x82000930;  // -0.70710677: a part for directions between two others
    constexpr uint32_t kSecondsPerUnit = 0x82000A0C;  // 3.3333333: how long an actor needs for a distance
    constexpr uint32_t kDownwards = 0x82000A3C;  // -4.0: how far down to look
    constexpr uint32_t kPerRandomStep = 0x82000B34;  // 0.000015259022: makes a random number of 16 bits a part of 1
    constexpr uint32_t kDistanceFactor = 0x82022850;  // 10.0: how much more a unit of distance counts than a tick
    constexpr uint32_t kAboveGround = 0x82022C0C;  // 2.5: how far above the ground the place is
    constexpr uint32_t kStepUp = 0x82022DB8;  // 0.4: how far above the ground to look
    constexpr uint32_t kPostureNumbers = 0x82023238;  // the postures for each kind of command script action, ten each
    constexpr uint32_t kActionTable = 0x820237B0;  // the kinds of actions, 16 bytes each
    constexpr uint32_t kPostures = 0x820239E0;  // the postures, 20 bytes each: {.., +4 animation, .., +12 time, +14 bits}
    constexpr uint32_t kPathDistance = 0x82024264;  // 5.0: how far to look for a way
    constexpr uint32_t kThree = 0x820242D4;  // 3.0: a number of seconds
    constexpr uint32_t kTwo = 0x820242D8;  // 2.0: a distance: how near or how far
    constexpr uint32_t kNearlyTogether = 0x820265BC;  // 0.9: how much two directions must agree
    constexpr uint32_t kSlanted2 = 0x8202974C;  // 0.70710677: a part for directions between two others
    constexpr uint32_t kPostureSeconds = 0x8202A1A4;  // 4.0: how long a posture is held at least
    constexpr uint32_t kSmallStep = 0x8202B10C;  // 0.15: a small part
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0: turns a direction around
    constexpr uint32_t kLittle = 0x8203385C;  // 0.2: a distance or a number of seconds
    constexpr uint32_t kPartOfWay = 0x82033BC0;  // 0.25: the part of the way for one step
    constexpr uint32_t kSleepSeconds = 0x820397E4;  // 6.0: how long it takes to fall asleep at most
    constexpr uint32_t kUpAxis = 0x8203AAE4;  // the direction upwards
    constexpr uint32_t kDownVector = 0x8203AB18;  // the way downwards

    // In an actor: where it is, where it looks, and the order to move straight on {the direction, .., where it begins along that, how far, (2
    // bytes) how many ticks}. That order is for actors that stand where no way leads on
    constexpr uint32_t kUnitOf = 20, kPlaceOf = 856, kLooksTo = 940, kStraightWay = 2080, kStraightBegin = 2092, kStraightLength = 2096,
        kStraightTicks = 2100;
    constexpr uint32_t kGoesStraight = 1 << 5, kBit3 = 1 << 3;  // bits of an actor (+1720); the meaning of the second one isn't known
    enum WayBits : uint32_t { kNothingThere = 0, kTooSteep = 1, kOtherGround = 2, kIsBlocked = 4 };  // what way_test_steps says

    // Does this unit climb on a wall, or leap from one? Then its own "up" counts, not that of the level
    bool IsOnWall(uint32_t unitData)
    {
        const uint32_t state = Load32(unitData + SignedShort(unitData + 358));
        return state == h3::native::motor_states::kClimb || state == h3::native::motor_states::kLeap;
    }

    // Lets an actor move straight on, for as long as the way needs.
    //   direction: the direction; length: how far the way is free; scratch: 8 bytes of the stack
    void MoveStraight(PPCContext& ctx, uint32_t actorHandle, uint32_t direction, double length, uint32_t scratch)
    {
        const uint32_t actor = Actor(ctx, actorHandle), perSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        const double half = Real(kHalf), far = Single(length + half);
        Store64(scratch, uint64_t(int64_t(int32_t(perSecond))));  // as the original does
        Store32(scratch, ToWhole(Single(ToReal(perSecond) * Single(far * Real(kSecondsPerUnit)) + half)));
        Copy(actor + kStraightWay, direction, 12);
        const double x = Real(actor + kStraightWay), y = Real(actor + kStraightWay + 4), z = Real(actor + kStraightWay + 8);
        StoreFloat(actor + kStraightBegin,
            Single(Real(actor + kPlaceOf) * x + Single(z * Real(actor + kPlaceOf + 8) + Single(y * Real(actor + kPlaceOf + 4)))));
        StoreFloat(actor + kStraightLength, far);
        Store16(actor + kStraightTicks, Load32(scratch));
        Store32(actor + 1720, (Load32(actor + 1720) & ~kBit3) | kGoesStraight);
    }
}

// Invites the actors of the same group who are near and have seen something lately to act together.
//   In:  r3 actorHandle: the actor who invites
//        r4 memory: what its behavior remembers
//   Out: r3 = how many come along
// (name unconfirmed)
H3_REPLACE_INT(825430B8, joint_invite_near_actors, {
    const uint32_t actorHandle = ctx.r3.u32, memory = ctx.r4.u32, actor = Actor(ctx, actorHandle), group = Load32(actor + 108);
    constexpr uint32_t kGroupBytes = 264;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    if (group == kNone)
        return 0;
    // The members of the group {.., +32 the first one} stand in a chain: each knows the next one (+112)
    const uint32_t ticksAgoAt = frame.Address(0), distanceAt = frame.Address(4);
    uint32_t count = 0;
    for (uint32_t other = Load32(TlsElement(ctx, kActorSquads, group, kGroupBytes) + 32), next = kNone; other != kNone; other = next)
    {
        const uint32_t data = Actor(ctx, other);
        next = Load32(data + 112);
        if (data == actor || !True(Call(ctx, base, actors_near_and_search_ending, actorHandle, other, distanceAt, ticksAgoAt)))
            continue;
        // How much this one is wanted: the nearer it is, and the shorter ago it saw something, the more
        const uint32_t ticksAgo = SignedShort(ticksAgoAt);
        Store64(frame.Address(8), uint64_t(int64_t(int32_t(ticksAgo))));
        ctx.f1.f64 = Single(Real(kOne) / Single(Real(distanceAt) * Real(kDistanceFactor) + ToReal(ticksAgo)));
        if (True(Call(ctx, base, joint_invite_actor, actorHandle, other, memory)))
            ++count;
    }
    return Signed16(count);
})

// Tells how much an actor wants to sit in a high place: only if its target is seen and near.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if it wants to, or -1
// (name unconfirmed)
H3_REPLACE_INT(825431D0, behavior_perch_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kWants = 3;
    const uint32_t target = Load32(Actor(ctx, actorHandle) + 1196);
    // Without a target, or without settings for cover, it doesn't want to
    if (target == kNone)
        return kNone;
    const uint32_t cover = Call(ctx, base, actor_get_cover_properties, actorHandle);
    if (cover == 0)
        return kNone;
    // What it knows about its target: {.., +28 (byte) how well: 1 or 2 is by its own eyes, .., +52 how far away it is}
    const uint32_t known = TlsElement(ctx, kProps, target, 60);
    if (const int32_t howWell = int8_t(Load8(known + 28)); howWell < 1 || howWell > 2)
        return kNone;
    // Near means: less than twice the distance in its settings
    return Real(known + 52) < Single(Real(cover + 56) * Real(kTwo)) ? kWants : kNone;
})

// Lets an actor shoot at the place where its target was seen last, to protect a friend.
//   In:  r3 actorHandle: the actor
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82543B20, behavior_cover_friend_act, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t target = Load32(actor + 1196);
    const uint32_t known = TlsElement(ctx, kProps, target, 60);
    // Where was the target seen last? What an actor remembers of a target while it isn't seen stands in a list of its own
    const uint32_t trackingHandle = Load32(known + 20);
    const uint32_t targetBody = trackingHandle != kNone ? TlsElement(ctx, kTrackings, trackingHandle, 256) + 4 : TlsElement(ctx, kTargets,
        Load32(known + 12), 196) + 84;
    uint32_t lastSeen = 0;
    const uint32_t tracking = TlsElement(ctx, kTrackings, trackingHandle, 256);
    if (trackingHandle != kNone && tracking != 0)
        lastSeen = tracking + 116;
    const uint32_t currentWeapon = Call(ctx, base, actor_get_current_weapon, actorHandle);
    const uint32_t isSeen = Load8(known + 28);
    // It sees the target itself: shoot as usual.
    if (int8_t(isSeen) >= 1 && int8_t(isSeen) <= 2)
    {
        Store8(actor + 1636, 1);
        LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
        return currentWeapon;
    }
    uint32_t result = currentWeapon;
    if (lastSeen != 0)
    {
        // Not at its feet, but as high as its head is
        const double height = Real(targetBody + 12);
        const double headHeight = Real(targetBody + 64);
        const uint32_t positionY = Load32(lastSeen + 28);
        const uint32_t positionZ = Load32(lastSeen + 32);
        const uint32_t positionFrame = Load32(lastSeen + 36);
        Store32(frame.Address(16), Load32(lastSeen + 24));
        Store32(frame.Address(20), positionY);
        Store32(frame.Address(24), positionZ);
        Store32(frame.Address(28), positionFrame);
        StoreFloat(frame.Address(24), Single(Single(headHeight - height) + Real(frame.Address(24))));
        // Look at the place and shoot there.
        Call(ctx, base, ai_point_get_world_position, frame.Address(16), frame.Address(0));
        const uint32_t lookX = Load32(frame.Address(0));
        const uint32_t lookY = Load32(frame.Address(4));
        const uint32_t lookZ = Load32(frame.Address(8));
        LookAt(actor, wishes::kAimsAndTurns, wishes::kPlace);
        const uint32_t placeX = Load32(frame.Address(16));
        const uint32_t placeY = Load32(frame.Address(20));
        const uint32_t placeZ = Load32(frame.Address(24));
        const uint32_t placeFrame = Load32(frame.Address(28));
        Store32(actor + 1520, lookX);
        Store32(actor + 1524, lookY);
        Store32(actor + 1528, lookZ);
        // Three wishes: turn the head there (+1536), look there (+1540) and shoot at that place (+1640)
        Store16(actor + 1536, 2);
        Store32(actor + 1540, 3);
        Store32(actor + 1544, lookX);
        Store32(actor + 1548, lookY);
        Store32(actor + 1552, lookZ);
        Store8(actor + 1636, 1);
        Store8(actor + 1660, 1);
        Store32(actor + 1640, 2);
        Store32(actor + 1644, placeX);
        Store32(actor + 1648, placeY);
        Store32(actor + 1652, placeZ);
        Store32(actor + 1656, placeFrame);
        result = 2;
        // It has a weapon: shoot beside the place.
        if (currentWeapon != kNone)
        {
            // How far beside the place it shoots, for each difficulty.
            const uint32_t weaponProperties = Call(ctx, base, character_get_weapon_properties, Load32(Actor(ctx, actorHandle) + 92),
                Load32(Data(ctx, currentWeapon)));
            if (weaponProperties == 0)
                return 0;
            const uint32_t difficulty = Load32(TlsSlot(ctx, kGame) + 16) == 1 ? SignedShort(TlsSlot(ctx, kGame) + 332) : 1;
            if (int16_t(difficulty) != 2)
            {
                if (int16_t(difficulty) == 3)
                {
                    StoreFloat(actor + 2328, Real(weaponProperties + 188));
                    return weaponProperties;
                }
                StoreFloat(actor + 2328, Real(weaponProperties + 164));
                return weaponProperties;
            }
            StoreFloat(actor + 2328, Real(weaponProperties + 176));
            return weaponProperties;
        }
    }
    return result;
})

// Lets an actor walk below or beside its target and jump on it as soon as it is near enough.
//   In:  r3 actorHandle: the actor
//        r4 memory: what the behavior remembers {.., +36 (byte) 1 = near, .., +44 since when, +48 (byte) 1 = has begun}
//   Out: r3 = 1 as long as it goes on
// (name unconfirmed)
H3_REPLACE_INT(82545198, behavior_grapple_decide, {
    const uint32_t actorHandle = ctx.r3.u32, memory = ctx.r4.u32, actor = Actor(ctx, actorHandle);
    constexpr uint32_t kGrapples = 43, kPropBytes = 60, kActionBytes = 52, kMayTouchIt = 4;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 416);
    const uint32_t known = TlsElement(ctx, kProps, Load32(actor + 1196), kPropBytes), settings = Call(ctx, base, actor_get_charge_properties,
        actorHandle);
    const uint32_t place = frame.Address(0), action = frame.Address(64);
    Call(ctx, base, object_get_origin, Load32(known + 16), place);
    Store8(memory + 36, 0);
    // How far is it to the target, seen from above?
    const double x = Single(Real(place) - Real(actor + 856)), y = Single(Real(place + 4) - Real(actor + 860)), zero = Real(kZero);
    if (Single(std::sqrt(Single(y * y + Single(x * x)))) < Real(kTwo))
    {
        Store8(memory + 36, 1);
        // The actor has to be above the target, but not too far
        const double above = Single(Real(actor + 864) - Real(place + 8));
        if (!(above < zero) && above < Real(settings + 12))
        {
            if (Load8(memory + 48) == 0)
            {
                Store8(memory + 48, 1);
                Store32(memory + 44, Load32(TlsSlot(ctx, kGameTime) + 12));
            }
            // Jump on it
            if (!True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))))
            {
                SetToZero(action, kActionBytes);
                Store32(action, kGrapples);
                Call(ctx, base, object_submit_action, Load32(actor + 20), action);
            }
        }
    }
    // It doesn't choose its way itself just now
    if (Load8(actor + 60) == 0)
        return 1;
    // Where is the ground below the target?
    constexpr uint32_t kIgnoredKind = 4;
    // hit: {.., +8 where, .., +32 (2 bytes) the material}
    const uint32_t down = frame.Address(48), wantedAt = frame.Address(16), hit = frame.Address(240);
    StoreFloat(down, zero);
    StoreFloat(down + 4, zero);
    StoreFloat(down + 8, Real(kDownwards));
    Store16(hit + 32, kNone);
    Store64(wantedAt, Load64(kLineTestFlight));
    Store32(wantedAt + 4, Load32(wantedAt + 4) & ~kIgnoredKind);
    StoreFloat(place + 8, Single(Real(place + 8) + Real(kOne)));
    if (!True(Call(ctx, base, collision_test_vector, h3::native::Whole{Load64(wantedAt)}, 0u, place, down, Load32(known + 16), Load32(actor + 20),
        kNone, hit)))
        return 0;
    // What the target sits on, or the target itself. It may be touched on the way: that isn't an obstacle
    uint32_t carrier = Load32(known + 16);
    while (carrier != kNone && Load32(Data(ctx, carrier) + 16) != kNone)
        carrier = Load32(Data(ctx, carrier) + 16);
    // Go there, a bit above the ground {x, y, z, +12 (2 bytes) and +14 (2 bytes) where in the level: not known}
    const uint32_t goal = wishes::EmptyGoal(frame.Address(128)), ground = frame.Address(16), point = frame.Address(32);
    Copy(ground, hit + 8, 8);
    StoreFloat(ground + 8, Single(Real(hit + 16) + Real(kAboveGround)));
    Copy(point, ground, 12);
    Store16(point + 12, kNone);
    Store16(point + 14, kNone);
    Call(ctx, base, destination_record_set_point, goal, point);
    Store32(goal + 24, carrier);
    Store16(goal + 2, Load16(goal + 2) | kMayTouchIt);
    return Call(ctx, base, actor_set_destination, actorHandle, goal, 0u);
})

// Lets an actor run fast toward the target as soon as it looks nearly in that direction.
//   In:  r3 actorHandle: the actor
//        r4 memory: what the behavior remembers: {.., +36 1 = near}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82545480, behavior_grapple_act, {
    const uint32_t actorHandle = ctx.r3.u32, memory = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Near: a sign for others that it is about to jump
    if (Load8(memory + 36) != 0)
    {
        const uint32_t actor = Actor(ctx, actorHandle);
        Store32(actor + 2616, Load32(actor + 2616) | 8192);
        return actorHandle;
    }
    uint32_t isOnTheWay = 0;
    const uint32_t runner = Actor(ctx, actorHandle);
    // Is it walking just now?
    if (Load8(runner + 1836) != 0 && Load16(runner + 1828) == 1)
        isOnTheWay = 1;
    if (!True(isOnTheWay))
        return actorHandle;
    const uint32_t targetPlace = Call(ctx, base, prop_reference_position, TlsElement(ctx, kProps, Load32(runner + 1196), 60));
    // The direction to the target, and the one it looks in, both seen from above and with a length of 1
    StoreFloat(frame.Address(0), Single(Real(targetPlace + 4) - Real(runner + 856)));
    StoreFloat(frame.Address(4), Single(Real(targetPlace + 8) - Real(runner + 860)));
    const uint32_t toTarget = frame.Address(0);
    Call(ctx, base, vector2d_normalize, toTarget);
    const double directionLength = ctx.f1.f64;
    const double nothing = Real(kZero);
    if (!(directionLength > nothing))
        return toTarget;
    Store64(frame.Address(8), Load64(runner + 940));
    const uint32_t look = frame.Address(8);
    Call(ctx, base, vector2d_normalize, look);
    const double lookLength = ctx.f1.f64;
    if (!(lookLength > nothing))
        return look;
    // Both together are the cosine of the angle between them: is it small?
    if (!((Single(Real(frame.Address(8)) * Real(frame.Address(0))
        + Single(Real(frame.Address(12)) * Real(frame.Address(4))))) > Real(kNearlyTogether)))
        return look;
    // Run fast
    Store8(runner + 1623, 1);
    return look;
})

// Goes along a direction in four steps and tests what is there: ground where the character can walk and that it can't reach yet?
//   In:  r3 actorHandle: the actor; r4 the direction; r5 up: which direction is up; r6 friendsAt: the search for ways, with all the ground
//        it can reach now, or 0; r8 distanceAt: where to put how far it went; f1 distance: how far to test
//   Out: r3 = 0 nothing found, 1 the ground rises or falls too much, 2 there is such ground, 4 something is in the way
// (name unconfirmed)
H3_REPLACE_INT(82546798, way_test_steps, {
    const uint32_t actorHandle = ctx.r3.u32, direction = ctx.r4.u32, up = ctx.r5.u32, search = ctx.r6.u32, distanceAt = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    const double distance = ctx.f1.f64;
    constexpr uint32_t kSteps = 4, kNoNode = 0xFFFF;
    const uint32_t place = frame.Address(0), start = frame.Address(16), way = frame.Address(32), next = frame.Address(48);
    const uint32_t path = frame.Address(80), hit = frame.Address(128);  // {.., +4 place, .., +24 how far}, {.., +8 place, .., +32 what was hit}
    const double zero = Real(kZero), stepLength = Single(distance * Real(kPartOfWay));
    const uint32_t actor = Actor(ctx, actorHandle);
    const auto Unit = [&] { return Load32(actor + kUnitOf); };
    const auto IsInTheWay = [&](uint32_t from, uint32_t to) {
        return True(Call(ctx, base, collision_test_vector, h3::native::Whole{Load64(kLineTestFlight)}, 0u, from, to, Unit(), kNone, kNone, hit));
    };
    Store16(hit + 32, kNone);
    Copy(place, actor + kPlaceOf, 12);
    // Begin where the ground that it can walk on ends in this direction, right on the ground
    double walked = zero;
    if (True(Call(ctx, base, pathfinding_sector_reference_valid, actor + 936)) && !IsOnWall(Data(ctx, Unit())))
    {
        ctx.f1.f64 = Real(kPathDistance);
        Call(ctx, base, ai_sector_path_test, actor + kPlaceOf, Load32(actor + 936), Load32(kUsualPathSettings), direction, 0u, 0u, path);
        walked = Real(path + 24);
        Copy(place, path + 4, 12);
        if (IsInTheWay(place, kDownVector))
            Copy(place, hit + 8, 12);
    }
    // Test a bit above the ground, so that small stones don't count
    const double startX = Real(place), startY = Real(place + 4), startZ = Real(place + 8), little = Real(kLittle);
    StoreFloat(start, Single(Real(up) * little + startX));
    StoreFloat(start + 4, Single(Real(up + 4) * little + startY));
    StoreFloat(start + 8, Single(Real(up + 8) * little + startZ));
    // How high the ground is, along the direction that is up
    double height = Single(Real(up) * startX + Single(Real(up + 8) * startZ + Single(Real(up + 4) * startY)));

    // Is it ground where this character can walk, but which it can't reach by its ways? One that climbs on walls can also use what the level's
    // makers have drawn for it
    constexpr uint32_t kClimbs = 898;
    const auto IsOtherGround = [&](uint32_t sector) {
        if (search != 0 && (Call(ctx, base, path_node_find, search, sector) & 0xFFFF) != kNoNode)
            return false;
        const uint32_t part = sector >> 16, paths = Call(ctx, base, structure_bsp_get_pathfinding_data, part);
        const uint32_t entry = Load32(paths + 4) + Signed16(sector) * 8, bits = Load16(entry);
        if ((bits & ground_flags::kWalkable) == 0 && (Load8(actor + kClimbs) == 0 || (bits & ground_flags::kUser) == 0))
            return false;
        return (bits & ground_flags::kBreakable) == 0 || !True(Call(ctx, base, ground_is_broken, part, paths, entry));
    };
    uint32_t result = kNothingThere;
    for (uint32_t step = 1; step <= kSteps && result == kNothingThere; ++step)
    {
        Store64(frame.Address(64), step);  // as the original does
        // The next place, a fourth of the whole way farther on, a bit above the ground. Is something in the way up to there?
        const double soFar = Single(ToReal(step) * stepLength), stepUp = Real(kStepUp);
        const double toX = Single(Real(up) * stepUp + Single(Real(direction) * soFar + startX));
        const double toY = Single(Real(up + 4) * stepUp + Single(Real(direction + 4) * soFar + startY));
        const double toZ = Single(Real(up + 8) * stepUp + Single(soFar * Real(direction + 8) + startZ));
        StoreFloat(next, toX);
        StoreFloat(next + 4, toY);
        StoreFloat(next + 8, toZ);
        StoreFloat(way, Single(toX - Real(start)));
        StoreFloat(way + 4, Single(toY - Real(start + 4)));
        StoreFloat(way + 8, Single(toZ - Real(start + 8)));
        walked = Single(walked + stepLength);
        if (IsInTheWay(start, way))
        {
            result = kIsBlocked;
            break;
        }
        // Which piece of ground lies below it?
        ctx.f1.f64 = zero;
        const uint32_t sector = Call(ctx, base, ground_find_along, next, up, 0u, hit);
        Store32(place + 12, sector);
        Store32(start + 12, sector);
        if (!True(Call(ctx, base, pathfinding_sector_reference_valid, start + 12)))
            continue;
        // It mustn't rise, nor go down by more than 2 units
        const double part = Single(Real(up + 4) * Real(hit + 12) + Single(Real(up) * Real(hit + 8)));
        const double heightNow = Single(Real(up + 8) * Real(hit + 16) + part);
        if (!(heightNow < Single(height + Real(kSmallStep))) || !(std::fabs(Single(heightNow - height)) < Real(kTwo)))
            result = kTooSteep;
        else if (IsOtherGround(sector))
            result = kOtherGround;
        height = heightNow;
    }
    if (distanceAt != 0)
        StoreFloat(distanceAt, walked);
    return result;
})

// Lets an actor that is cut off (it stands where no way leads on) go straight toward the nearest friend it knows, if ground lies there
// that it can't reach on its usual ways.
//   In:  r3 actorHandle: the actor; r4 friendsAt: the search for ways, with all the ground it can reach now; f1 distance: how far to test the way
//   Out: r3 = 1 if there is a friend
// (name unconfirmed)
H3_REPLACE_INT(82546B70, isolation_go_to_friend, {
    const uint32_t actorHandle = ctx.r3.u32, search = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const double distance = ctx.f1.f64;
    const uint32_t actor = Actor(ctx, actorHandle);
    // Look for the nearest friend among those that it knows: somebody it follows with its eyes, and only a friend (the upper half of the byte at +30)
    double nearest = Real(kLargest);
    uint32_t nearestProp = kNone;
    for (uint32_t prop = Load32(actor + 100); prop != kNone;)
    {
        const uint32_t which = prop, known = TlsElement(ctx, kProps, which, 60);
        prop = Load32(known + 36);
        if (Load32(known + 20) == kNone || int8_t(Load8(known + 30)) >> 4 < 2 || !(Real(known + 52) < nearest))
            continue;
        nearest = Real(known + 52);
        nearestProp = which;
    }
    if (nearestProp == kNone)
        return 0;
    // The direction to the friend, along the ground on which it stands
    const uint32_t friendPlace = Call(ctx, base, prop_reference_position, TlsElement(ctx, kProps, nearestProp, 60)) + 4;
    const uint32_t data = Data(ctx, Load32(actor + kUnitOf)), direction = frame.Address(8), freeAt = frame.Address(0);
    const double dx = Single(Real(friendPlace) - Real(actor + kPlaceOf)), dy = Single(Real(friendPlace + 4) - Real(actor + kPlaceOf + 4));
    uint32_t upAt = kUpAxis;
    if (IsOnWall(data))
    {
        // On a wall: take away the part of the direction that goes away from the wall: up x (direction x up)
        upAt = data + 108;
        const double upX = Real(upAt), upY = Real(upAt + 4), upZ = Real(upAt + 8);
        const double dz = Single(Real(friendPlace + 8) - Real(actor + kPlaceOf + 8));
        const double crossX = Single(upY * dz - Single(upZ * dy)), crossY = Single(upZ * dx - Single(upX * dz)),
                     crossZ = Single(upX * dy - Single(upY * dx));
        StoreFloat(direction, Single(upZ * crossY - Single(upY * crossZ)));
        StoreFloat(direction + 4, Single(upX * crossZ - Single(upZ * crossX)));
        StoreFloat(direction + 8, Single(upY * crossX - Single(upX * crossY)));
    }
    else
    {
        StoreFloat(direction, dx);
        StoreFloat(direction + 4, dy);
        StoreFloat(direction + 8, Real(kZero));
    }
    // Give the direction a length of 1. If both stand at the same place there is none: then where it looks
    Call(ctx, base, vector3d_normalize, direction);
    if (ctx.f1.f64 == Real(kZero))
        Copy(direction, actor + kLooksTo, 12);
    ctx.f1.f64 = distance;
    if ((Call(ctx, base, way_test_steps, actorHandle, direction, upAt, search, 0u, freeAt) & kOtherGround) != 0)
        MoveStraight(ctx, actorHandle, direction, Real(freeAt), frame.Address(0));
    return 1;
})

// Lets an actor that is cut off go straight toward the place where it climbs into its vehicle, if that is near.
//   In:  r3 actorHandle: the actor; r4 place: the seat: {.., +8 x, +12 y}; r6 friendsAt: the search for ways, with all the ground it can reach now
//   Out: r3 = 1 if it is near enough
// (name unconfirmed)
H3_REPLACE_INT(82546E50, isolation_go_to_vehicle, {
    const uint32_t actorHandle = ctx.r3.u32, place = ctx.r4.u32, search = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t actor = Actor(ctx, actorHandle), direction = frame.Address(8), freeAt = frame.Address(0);
    const double x = Single(Real(place + 8) - Real(actor + kPlaceOf)), y = Single(Real(place + 12) - Real(actor + kPlaceOf + 4));
    StoreFloat(direction, x);
    StoreFloat(direction + 4, y);
    StoreFloat(direction + 8, Real(kZero));
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, direction);
    // Not there already, and not too far away
    const double distance = ctx.f1.f64;
    if (!(distance > Real(kZero)) || !(distance < Real(kThree)))
        return 0;
    const uint32_t data = Data(ctx, Load32(actor + kUnitOf)), upAt = IsOnWall(data) ? data + 108 : kUpAxis;
    ctx.f1.f64 = distance;
    const uint32_t found = Call(ctx, base, way_test_steps, actorHandle, direction, upAt, search, 0u, freeAt);
    // The way is free up to there, or there is other ground: go
    if ((found & kOtherGround) != 0 || !(Real(freeAt) < distance))
        MoveStraight(ctx, actorHandle, direction, Real(freeAt), frame.Address(0));
    return 1;
})

// Tries eight directions around an actor that is cut off, and goes straight in the first one that leads to other ground.
//   In:  r3 actorHandle: the actor; r4 friendsAt: the search for ways, with all the ground it can reach now; f1 distance: how far to test the way
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82547058, isolation_try_all_directions, {
    const uint32_t actorHandle = ctx.r3.u32, search = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const double distance = ctx.f1.f64;
    const uint32_t actor = Actor(ctx, actorHandle), data = Data(ctx, Load32(actor + kUnitOf));
    const uint32_t upAt = IsOnWall(data) ? data + 108 : kUpAxis;
    // Ahead, and to the side: up x ahead
    double ahead[3], side[3];
    for (uint32_t i = 0; i < 3; ++i)
        ahead[i] = Real(actor + kLooksTo + i * 4);
    // "Up" is the direction away from the wall for those that climb on one
    const double upX = Real(upAt), upY = Real(upAt + 4), upZ = Real(upAt + 8);
    side[0] = Single(upY * ahead[2] - Single(upZ * ahead[1]));
    side[1] = Single(upZ * ahead[0] - Single(upX * ahead[2]));
    side[2] = Single(upX * ahead[1] - Single(upY * ahead[0]));
    // The eight directions, 12 bytes each: ahead, half to one side, half to the other, to both sides, slanted backwards twice, back
    constexpr uint32_t kDirections = 8;
    const uint32_t directions = frame.Address(16), sideAt = frame.Address(0);
    const double slanted = Real(kSlanted2), slantedBack = Real(kSlanted1), minusOne = Real(kMinusOne);
    for (uint32_t i = 0; i < 3; ++i)
    {
        const auto Set = [&](uint32_t which, double value) { StoreFloat(directions + which * 12 + i * 4, value); };
        const double sidePart = Single(side[i] * slanted), aheadPart = Single(ahead[i] * slanted), backPart = Single(ahead[i] * slantedBack);
        // Number 0 is straight ahead
        Store32(directions + i * 4, Load32(actor + kLooksTo + i * 4));
        StoreFloat(sideAt + i * 4, side[i]);
        // 1 and 2: ahead, slanted to one side and to the other. 3 and 4: to the sides. 5 and 6: slanted backwards. 7: back
        Set(1, Single(sidePart + aheadPart));
        Set(2, Single(aheadPart - sidePart));
        Set(3, side[i]);
        Set(4, Single(side[i] * minusOne));
        Set(5, Single(sidePart + backPart));
        Set(6, Single(backPart - sidePart));
        Set(7, Single(ahead[i] * minusOne));
    }
    // Take the first one that leads to other ground
    const uint32_t freeAt = frame.Address(0);
    for (uint32_t i = 0; i < kDirections; ++i)
    {
        // How far can it go that way, and does the way lead to other ground?
        ctx.f1.f64 = distance;
        if ((Call(ctx, base, way_test_steps, actorHandle, directions + i * 12, upAt, search, 0u, freeAt) & kOtherGround) == 0)
            continue;
        MoveStraight(ctx, actorHandle, directions + i * 12, Real(freeAt), frame.Address(0));
        break;
    }
    return 1;
})

// Begins a posture, for example a taunt: plays its animation, for the time that belongs to it.
//   In:  r3 actorHandle: the actor
//        r4 memory: what the behavior remembers: {.., +12 what was ordered, .., +16 kind, +18 which one, .., +36 how long, +38
//          afterwards}
//   Out: r3 = 1 if it was begun
// (name unconfirmed)
H3_REPLACE_INT(82547BA8, behavior_posture_begin, {
    const uint32_t actorHandle = ctx.r3.u32, memory = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // A table says which postures belong to each kind of order {what kind of order, .., 16 bytes}; here only those of kind 2 count
    constexpr uint32_t kIsPosture = 5, kKindOfOrder = 2, kPostureSize = 20, kPerKind = 10;
    constexpr int32_t kKinds = 35;
    const uint32_t actor = Actor(ctx, actorHandle), action = frame.Address(16), scratch = frame.Address(0);
    if (Load32(actor + 20) == kNone)
        return 0;
    for (uint32_t i = 0; i < 52; i += 4)
        Store32(action + i, 0);
    const bool isOrdered = Load8(memory + 12) == kIsPosture;
    const int32_t kind = isOrdered ? Short(memory + 16) : -1, which = isOrdered ? Short(memory + 18) : -1;
    if (kind < 0 || kind >= kKinds || Load32(kActionTable + uint32_t(kind) * 16) != kKindOfOrder || which < 0
        || which >= Short(kBehaviorChildCounts + uint32_t(kind) * 2))
        return 0;
    // The posture {.., +4 its animation, .., +12 (2 bytes) for how long afterwards, or -1, +14 (byte) bits}
    const uint32_t posture = kPostures + Load32(kPostureNumbers + uint32_t(kind * int32_t(kPerKind) + which) * 4) * kPostureSize;
    if (posture == 0)
        return 0;
    // Did it wake up only a short time ago? Then its body doesn't need to become calm first
    const double half = Real(kHalf);
    uint32_t isExcited = 1;
    if (const uint32_t wokeAt = Load32(actor + 72); wokeAt != kNone)
    {
        const uint32_t time = TlsSlot(ctx, kGameTime), perSecond = SignedShort(time + 4);
        Store64(scratch, uint64_t(int64_t(int32_t(perSecond))));
        Store32(scratch, ToWhole(Single(ToReal(perSecond) * Real(kLittle) + half)));
        isExcited = int32_t(Load32(time + 12) - wokeAt) < int32_t(Load32(scratch)) ? 1 : 0;
    }
    // Ask its body to play the animation
    Store32(action, h3::native::actions::kPosture);
    Store8(action + 28, 0);
    Store32(action + 32, Load32(posture + 4));
    Store8(action + 36, isExcited);
    Store8(action + 37, Load8(posture + 14));
    const uint32_t isAccepted = Call(ctx, base, object_submit_action, Load32(actor + 20), action);
    if (!True(isAccepted))
        return isAccepted;
    // How long shall it last? 4 to 8 seconds, by chance; or only as long as the animation
    const uint32_t afterwards = Load16(posture + 12);
    Store16(memory + 36, 0);
    Store16(memory + 38, afterwards);
    if (afterwards != 0xFFFF)
    {
        const uint32_t random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16, perSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store64(scratch, random);
        Store64(scratch + 8, uint64_t(int64_t(int32_t(perSecond))));
        const double seconds = Single(Single(Single(double(random)) * Real(kPerRandomStep) + Real(kOne)) * Real(kPostureSeconds));
        Store32(scratch, ToWhole(Single(seconds * ToReal(perSecond) + half)));
        Store16(memory + 36, Load32(scratch));
    }
    ForgetDestination(ctx, base, Actor(ctx, actorHandle));
    return isAccepted;
})

// Lets an actor fall asleep: plays the animation, for a time that chance gives.
//   In:  r3 actorHandle: the actor {.., +72 when it was woken, or -1, .., +770}
//        r4 memory: what the behavior remembers {.., +38 (2 bytes) how many ticks it sleeps}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82547FF0, behavior_fall_sleep_begin, {
    const uint32_t actorHandle = ctx.r3.u32, memory = ctx.r4.u32, actor = Actor(ctx, actorHandle);
    constexpr uint32_t kPlayAnimation = 11, kFallAsleep = 912, kActionBytes = 52;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const auto TicksPerSecond = [&] { return SignedShort(TlsSlot(ctx, kGameTime) + 4); };
    Store16(memory + 38, 0);
    // A request to the body {what, .., +28 (byte), .., +32 which animation, +36 and +37 (bytes)}
    const uint32_t action = frame.Address(16), numberAt = frame.Address(0);
    SetToZero(action, kActionBytes);
    Store8(action + 28, 0);
    Store32(action, kPlayAnimation);
    Store32(action + 32, kFallAsleep);
    // It is another one if the actor was never woken, or only a short time ago
    bool isJustWoken = true;
    if (const uint32_t wokeAt = Load32(actor + 72); wokeAt != kNone)
    {
        const uint32_t ticksPerSecond = TicksPerSecond(), now = Load32(TlsSlot(ctx, kGameTime) + 12);
        Store64(numberAt, uint64_t(int64_t(int32_t(ticksPerSecond))));
        Store32(numberAt, ToWhole(Single(ToReal(ticksPerSecond) * Real(kLittle) + Real(kHalf))));
        isJustWoken = int32_t(now - wokeAt) < int32_t(Load32(numberAt));
    }
    Store8(action + 36, isJustWoken ? 1 : 0);
    Store8(action + 37, 0);
    Call(ctx, base, object_submit_action, Load32(actor + 20), action);
    // How long it sleeps
    const uint32_t random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16, ticksPerSecond = TicksPerSecond();
    Store64(numberAt, random);
    Store64(frame.Address(8), uint64_t(int64_t(int32_t(ticksPerSecond))));
    const double seconds = Single(Single(Single(double(random)) * Real(kPerRandomStep)) * Real(kSleepSeconds));
    Store32(numberAt, ToWhole(Single(seconds * ToReal(ticksPerSecond) + Real(kHalf))));
    Store16(memory + 38, Load32(numberAt));
    // Nothing keeps it awake any more
    Store16(actor + 770, 0);
    return 1;
})

// Places all squads that are to be there from the beginning of the map on.
//   In:  r3 first: only given back if there is no squad
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8254A620, ai_place_first_squads, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kSquadSize = 64, kIsThereAtFirst = 1 << 4;  // a squad as the level describes it {.., +32 bits}
    const uint32_t squadAt = frame.Address(0), squads = frame.Address(4), numberAt = frame.Address(16);
    const auto IsRunning = [&] { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; };  // is there an AI in this game at all?
    if (IsRunning())
    {
        Store32(squads + 8, kNone);
        Store32(squads + 4, kNone);
        Store32(squads, TlsSlot(ctx, tls::kSquads));
    }
    uint32_t last = first;
    while (IsRunning())
    {
        const uint32_t squad = Call(ctx, base, data_iterator_next, squads);
        Store32(squadAt, squad);
        const uint32_t number = Load32(squads + 4) & 0xFFFF;
        Store32(numberAt, number);
        last = number;
        if (squad == 0)
            break;
        // Is it there from the beginning on? Then make its members
        const uint32_t description = Load32(Load32(kScenario) + 912) + number * kSquadSize;
        if ((Load32(description + 32) & kIsThereAtFirst) != 0)
            last = Call(ctx, base, squad_place_members, number, kNone, kNone, kNone, 0u, 0u, 0u);
    }
    return last;
})

// Places one actor of a squad at one of its starting places, or at a marker of an object.
//   In:  r3 squadNumber: which squad
//        r4 cell: which group of the squad
//        r5 startNumber: which starting place
//        r6 object: the object with the marker, or -1
//        r7 isCounted: whether something is counted for it
//        r8 isInside: whether it begins inside of something
//   Out: r3 = the actor, or -1
// (name unconfirmed)
H3_REPLACE_INT(8254D1C8, squad_place_at_start, {
    const uint32_t squadNumber = ctx.r3.u32, cell = ctx.r4.u32, startNumber = ctx.r5.u32, object = ctx.r6.u32, isCounted = ctx.r7.u32;
    const uint32_t isInside = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);
    Store32(frame.Address(0), kNone);
    Call(ctx, base, scenario_lookup_nested_datum, squadNumber, cell, startNumber, frame.Address(0));
    const uint32_t datum = Load32(frame.Address(0));
    // The place of the squad's member.
    if (datum == kNone)
        return kNone;
    // The level lists for each squad (64 bytes) its groups (96), and for each group its starting places (136)
    const uint32_t placesOfGroup = Load32(Load32(((squadNumber << 6) & 0x3FFFC0) + Load32(Load32(kScenario) + 912) + 52)
        + Signed16(cell) * 96 + 88);
    const uint32_t startOffset = Signed16(startNumber) * 136;
    const uint32_t startPlace = placesOfGroup + startOffset;
    uint32_t placeUsed = startPlace;
    if (object != kNone)
    {
        const uint32_t markerCount = Call(ctx, base, object_markers_get, object, 658u, frame.Address(160), 1u, 0u);
        // It stands on an object: ask the object where that is.
        if (int16_t(markerCount) > 0)
        {
            Call(ctx, base, memory_copy, frame.Address(16), startPlace, 136u);
            const uint32_t markerX = Load32(frame.Address(256));
            Store16(frame.Address(36), kNone);
            Store16(frame.Address(38), kNone);
            // A copy of the starting place, with the marker's place and direction in it
            Store32(frame.Address(24), markerX);
            Store32(frame.Address(28), Load32(frame.Address(260)));
            Store32(frame.Address(32), Load32(frame.Address(264)));
            Call(ctx, base, vector3d_to_angles, frame.Address(40), frame.Address(220));
            StoreFloat(frame.Address(48), Real(kZero));
            placeUsed = frame.Address(16);
        }
    }
    if (True(isCounted))
        Call(ctx, base, objects_collect_garbage_now);
    // Make the actor.
    const uint32_t newActor = Call(ctx, base, actor_create, datum, squadNumber, cell, placeUsed,
        (True(isInside) ? 3u : 1u));
    if (newActor != kNone)
    {
        Call(ctx, base, actor_starting_location_set, newActor, squadNumber, cell, startNumber);
        return newActor;
    }
    return kNone;
})

// Copies where the parts of a unit's model were, for the form it changes into.
//   In:  r3 the unit
//        r4 target: where to copy them: {.., +116 which ones, +120 the places}
// (name unconfirmed)
H3_REPLACE_INT(825504F0, unit_keep_node_places, {
    const uint32_t unit = ctx.r3.u32, target = ctx.r4.u32;
    constexpr uint32_t kPlaceSize = 12, kWhich = 116, kPlaces = 120;
    const uint32_t data = Data(ctx, unit), places = data + SignedShort(data + 332);
    if (places == 0)
        return 0;
    // How many places are there? Only the first half of them is copied
    const int32_t half = int16_t(int32_t(SignedShort(data + 330) / kPlaceSize) / 2);
    for (int32_t i = 0; i < half; ++i)
    {
        Copy(target + kPlaces + uint32_t(i) * kPlaceSize, places + uint32_t(i) * kPlaceSize, kPlaceSize);
        Store32(target + kWhich, Load32(target + kWhich) | ShiftBit(uint32_t(i)));
    }
    return 0;
})

// Lets an actor forget the targets that count least, when there is no room for new ones.
//   In:  r3 actorHandle: the actor
//        f1 limit: how much a target must count at most; 0 = all
//   Out: r3 = how many were forgotten
// (name unconfirmed)
H3_REPLACE_INT(82553A90, actor_forget_old_targets, {
    const double limit = ctx.f1.f64;
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const double nothing = Real(kZero), smallStep = Real(kSmallStep);
    const uint32_t actor = Actor(ctx, actorHandle), border = actor + 104;  // who counts less than this isn't kept in mind
    const bool forgetsAll = limit == nothing;
    uint32_t count = 0, propHandle = Load32(actor + 100);
    while (forgetsAll || Real(border) < limit)
    {
        // Go through what the actor knows, as far as it follows it
        double highest = nothing;
        for (uint32_t next; propHandle != kNone; propHandle = next)
        {
            const uint32_t known = TlsElement(ctx, kProps, propHandle, 60);
            next = Load32(known + 36);
            if (Load32(known + 20) == kNone)
                continue;
            // How much does this target count for the actor? Nobody that it has to remember (+45), and only who is below the border
            Call(ctx, base, prop_reference_weight_get, propHandle);
            const double weight = ctx.f1.f64;
            if (!forgetsAll && (Load8(TlsElement(ctx, kTargets, Load32(known + 12), 196) + 45) != 0 || !(weight < Real(border))))
                continue;
            if (weight > highest)
                highest = weight;
            // It doesn't follow this one any more, but still knows that there is one
            Call(ctx, base, datum_delete, TlsSlot(ctx, kTrackings), Load32(known + 20));
            Store32(known + 20, kNone);
            if (Byte(known + 28) < 1 || Byte(known + 28) > 2)
                Store8(known + 28, 0);
            count = Signed16(count + 1);
        }
        if (forgetsAll)
            return count;
        if (int32_t(count) > 0)
        {
            // The border rises to just above the most important one that was forgotten
            const double newBorder = Single(highest + smallStep);
            if (!(Real(border) > newBorder))
                StoreFloat(border, newBorder);
            return count;
        }
        // Nothing was forgotten: raise the border a little and try again. (The original doesn't go back to the beginning of the list, so from now
        // on it only raises the border, up to the limit)
        StoreFloat(border, Single(Real(border) + smallStep));
    }
    return count;
})

// A member of a flock is hit or dies: the others of the flock fly away from that place for a while.
//   In:  r3 object: the animal
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8255DD08, flock_member_died, {
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kIsAnimal = 1, kFlockSize = 76;
    // In a flock: its fright {from where, .., how strong, (2 bytes) how many ticks longer}
    constexpr uint32_t kFrightPlace = 32, kFrightStrength = 44, kFrightTicks = 48;
    // Is it an animal of a flock? {.., +374 (2 bytes) where in it that is}
    const uint32_t data = Data(ctx, object);
    if (Load32(data + 368) != kIsAnimal)
        return object;
    const uint32_t member = data + SignedShort(data + 374);
    if (member == 0 || Load32(member) == kNone)
        return object;
    // It belongs to the flock no longer
    const uint32_t flockHandle = Load32(member), place = frame.Address(0);
    Call(ctx, base, object_get_origin, object, place);
    const uint32_t isRemoved = Call(ctx, base, flock_remove_object, flockHandle, object);
    if (!True(isRemoved))
        return isRemoved;
    // If they aren't frightened already, the others are now, for three seconds
    const uint32_t flock = TlsElement(ctx, tls::kFlocks, flockHandle, kFlockSize);
    if (Short(flock + kFrightTicks) > 0)
        return isRemoved;
    const int32_t perSecond = Short(TlsSlot(ctx, kGameTime) + 4);
    StoreFloat(flock + kFrightStrength, Real(kOne));
    Copy(flock + kFrightPlace, place, 12);
    Store64(place, uint64_t(int64_t(perSecond)));
    Store32(place, ToWhole(Single(Single(double(perSecond)) * Real(kThree) + Real(kHalf))));
    Store16(flock + kFrightTicks, Load32(place));
    return isRemoved;
})

// Finds a flock by its name.
//   In:  r3 the name
//   Out: r3 = the flock, or -1
// (name unconfirmed)
H3_REPLACE_INT(8255E0E8, flock_find_by_name, {
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kDescriptionSize = 72;
    const uint32_t scenario = Load32(kScenario);
    const uint32_t flockAt = frame.Address(0), flocks = frame.Address(4), handleAt = frame.Address(16);
    const auto IsRunning = [&] { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; };  // is there an AI in this game at all?
    if (IsRunning())
    {
        Store32(flocks + 8, kNone);
        Store32(flocks + 4, kNone);
        Store32(flocks, TlsSlot(ctx, tls::kFlocks));
    }
    // Go through all flocks
    while (IsRunning())
    {
        const uint32_t flock = Call(ctx, base, data_iterator_next, flocks);
        Store32(flockAt, flock);
        const uint32_t handle = Load32(flocks + 4);
        Store32(handleAt, handle);
        if (flock == 0)
            break;
        // Its number in the level's list of flocks; there stands its name
        const int32_t number = Short(flock + 2);
        if (number >= 0 && number < int32_t(Load32(scenario + 1548))
            && Load32(Load32(scenario + 1552) + uint32_t(number) * kDescriptionSize) == name)
            return handle;
    }
    return kNone;
})
