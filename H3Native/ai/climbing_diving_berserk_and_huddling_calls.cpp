// Functions for places where actors climb, for the list of what each kind of character can do, and for diving, going berserk, running at
// the enemy to explode, fleeing and huddling.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/behavior_names.h"
#include "types/speech_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B67E0, actor_behavior_choose_child);
H3_GAME_FUNCTION(820BBF40, prop_reference_record_initialize);
H3_GAME_FUNCTION(820C82C0, actor_slot_iterator_next);
H3_GAME_FUNCTION(820D0668, object_get_vault_markers);
H3_GAME_FUNCTION(820D06F0, object_get_mount_markers);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(8211BB78, actor_target_memory_get);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231B370, object_attach_to_bone);
H3_GAME_FUNCTION(82352F98, unit_speak);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82355538, unit_animation_available);
H3_GAME_FUNCTION(82502650, actor_destroy);
H3_GAME_FUNCTION(82515F70, actor_stay_here);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(82529F10, segment_point_nearest_inset);
H3_GAME_FUNCTION(8252A4A8, behavior_merge_children);
H3_GAME_FUNCTION(8252E560, kamikaze_drop_grenades);
H3_GAME_FUNCTION(8254F518, actor_switch_berserk_weapon);
H3_GAME_FUNCTION(8254F7D0, actor_set_weapon_raised);
H3_GAME_FUNCTION(82557C60, clump_actor_may_attack);
H3_GAME_FUNCTION(82558F60, joint_state_new);
H3_GAME_FUNCTION(82559018, joint_state_try_to_join);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    namespace behaviors = h3::native::behaviors;
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::ForgetDestination;
    using h3::native::ai::wishes::LookAt;
    namespace wishes = h3::native::ai::wishes;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kPerRandomStep = 0x82000B34;  // 0.000015259022: makes a random number of 16 bits a part of 1
    constexpr uint32_t kSteepLimit = 0x8202215C;  // 0.95: how level a place must be to climb there
    constexpr uint32_t kDives = 0x82022B1C;  // six ways to jump aside, 12 bytes each: {gesture, direction, what it is worth}
    constexpr uint32_t kHandMarkers = 0x82022B74;  // the names of the two hands: left_hand and right_hand
    constexpr uint32_t kTurnBase = 0x820242D4;  // 3.0: what a wrong direction costs at least
    constexpr uint32_t kTurnShare = 0x820242D8;  // 2.0: how much a wrong direction costs
    constexpr uint32_t kWorstDive = 0x820254E4;  // -0.5: what a dive must be worth at least
    constexpr uint32_t kNear = 0x82026484;  // 1.5: so near is "there"
    constexpr uint32_t kOwnBehaviors = 0x8272CA98;  // lists of what 25 kinds of characters do in their own way
    constexpr uint32_t kNoHandle = 0x8272D274;  // the handle of nothing
    constexpr uint32_t kChildCounts = 0x8289CE72;  // how many it has
}

// Looks for the best edge of an object where an actor can jump over it: a level one, near to the actor's head, and rather straight ahead.
//   In:  r3 actorHandle: the actor
//        r4 the object
//        r6 markerAt: where to put the edge, 112 bytes {.., +60 which way is up there, +72 along the edge, ..}
//        r7 positionAt: 0, or where to put the place on it
//        f1 inset: how far from the ends of the edge it stays
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82529978, actor_find_vault_marker, {
    constexpr uint32_t kEdgeSize = 112;
    const double inset = ctx.f1.f64;
    const uint32_t actorHandle = ctx.r3.u32, object = ctx.r4.u32, markerAt = ctx.r6.u32, positionAt = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 3776);
    const uint32_t place = frame.Address(0), direction = frame.Address(16), edges = frame.Address(32);
    const uint32_t actor = Actor(ctx, actorHandle), head = actor + 856;
    // Can this kind of character jump over things? How big it is says which edges are good for it
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
    if (movement == 0)
        return 0;
    const int32_t count = int16_t(Call(ctx, base, object_get_vault_markers, object, edges, 0u, Signed16(Load32(movement + 28))));
    double bestCost = Real(kLargest);
    int32_t best = -1;
    uint32_t bestPlace[3] = {};
    for (int32_t i = 0; i < count; ++i)
    {
        // Only an edge that looks up, also when the object has fallen over
        const uint32_t edge = edges + uint32_t(i) * kEdgeSize, up = edge + 60, along = edge + 72;
        if (!(Single(Single(Real(up + 4) + Real(up)) * Real(kZero) + Real(up + 8)) > Real(kSteepLimit)))
            continue;
        // The place on the edge that is nearest to the actor's head, and the direction from there to the head
        ctx.f1.f64 = inset;
        Call(ctx, base, segment_point_nearest_inset, edge, head, 0u, place);
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(direction + axis, Single(Real(head + axis) - Real(place + axis)));
        Call(ctx, base, vector3d_normalize, direction);
        const double distance = ctx.f1.f64;
        // An actor beside the edge, who would run along it, has the shorter way: that is divided by 1 to 3
        const double sideways = Single(Real(along + 8) * Real(direction + 8) + Single(Real(along + 4) * Real(direction + 4)));
        const double match = std::fabs(Single(Real(along) * Real(direction) + sideways));
        const double cost = Single(Single(Real(kTurnBase) / Single(match * Real(kTurnShare) + Real(kOne))) * distance);
        if (cost < bestCost)
        {
            bestCost = cost;
            best = i;
            for (uint32_t axis = 0; axis < 3; ++axis)
                bestPlace[axis] = Load32(place + axis * 4);
        }
    }
    if (best == -1)
        return 0;
    Call(ctx, base, memory_copy, markerAt, edges + uint32_t(best) * kEdgeSize, kEdgeSize);
    if (positionAt != 0)
    {
        for (uint32_t axis = 0; axis < 3; ++axis)
            Store32(positionAt + axis * 4, bestPlace[axis]);
    }
    return 1;
})

// Looks for the nearest edge of an object where an actor can climb up.
//   In:  r3 actorHandle: the actor
//        r4 the object
//        r6 markerAt: where to put the edge, 112 bytes
//        r7 positionAt: 0, or where to put the place on it
//        f1 inset: how far from the ends of the edge it stays
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82529B80, actor_find_mount_marker, {
    const double inset = ctx.f1.f64;
    const uint32_t actorHandle = ctx.r3.u32, object = ctx.r4.u32, markerAt = ctx.r6.u32, positionAt = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 3664);
    constexpr uint32_t kMarkerSize = 112;
    const uint32_t actor = Actor(ctx, actorHandle), head = actor + 856, markers = frame.Address(0);
    // Can this kind of character climb onto things?
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
    if (movement == 0)
        return 0;
    // All edges of the object that are made for climbing up {.., +60 the direction to which it looks, .., +96 its middle, ..}; which ones
    // depends on how big the character is
    const uint32_t count = Call(ctx, base, object_get_mount_markers, object, markers, 0u, Signed16(Load32(movement + 28)));
    uint32_t best = kNone;
    double bestDistance = Real(kLargest);
    for (uint32_t i = 0; int32_t(i) < int16_t(count); ++i)
    {
        // Only an edge that looks up {0, 0, 1}
        const uint32_t marker = markers + i * kMarkerSize, direction = marker + 60, middle = marker + 96;
        if (!(Single(Single(Real(direction + 4) + Real(direction)) * Real(kZero) + Real(direction + 8)) > Real(kSteepLimit)))
            continue;
        // How far is its middle from the actor's head? (Squared, that is enough to compare)
        const double x = Single(Real(head) - Real(middle)), y = Single(Real(head + 4) - Real(middle + 4));
        const double z = Single(Real(head + 8) - Real(middle + 8));
        const double distance = Single(y * y + Single(x * x + Single(z * z)));
        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = i;
        }
    }
    if (best == kNone)
        return 0;
    // Give the nearest one back, and the place on it that is nearest to the actor. If the edge is too short for that, its middle
    Call(ctx, base, memory_copy, markerAt, markers + best * kMarkerSize, kMarkerSize);
    if (positionAt == 0)
        return 1;
    ctx.f1.f64 = inset;
    if (!True(Call(ctx, base, segment_point_nearest_inset, markerAt, head, 0u, positionAt)))
        Copy(positionAt, markerAt + 96, 12);
    return 1;
})

// Writes down for each kind of character which children each behavior has: the usual ones, changed by the kind's own list.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8252A348, behaviors_initialize, {
    GuestFrame frame(ctx, base, 1280);
    constexpr uint32_t kCharacterKinds = 25, kBehaviors = 197, kIsGroup = 1, kOwnEntrySize = 12;
    const uint32_t children = frame.Address(0), ownEntries = frame.Address(400);
    uint32_t used = 0;  // how many entries of the big list with all children are used
    for (uint32_t kind = 0; kind < kCharacterKinds; ++kind)
    {
        // The kind's own list: remember the entry of each behavior {(2 bytes) which behavior, ..}. The list ends with -1
        Call(ctx, base, memory_fill, ownEntries, 0u, kBehaviors * 4);
        if (const uint32_t ownList = Load32(kOwnBehaviors + kind * 4); ownList != 0)
            for (uint32_t entry = ownList; SignedShort(entry) != kNone; entry += kOwnEntrySize)
                Store32(ownEntries + SignedShort(entry) * 4, entry);
        // For each behavior: where its children begin in the big list, and how many there are
        for (uint32_t behavior = 0; behavior < kBehaviors; ++behavior)
        {
            const uint32_t firstAt = kBehaviorChildLists + (behavior * kCharacterKinds + kind) * 4,
                countAt = kChildCounts + (behavior * kCharacterKinds + kind) * 4;
            // {.., +2 (2 bytes) what it is, .., +72 (2 bytes) how many children it usually has, +76 which}. Only a group has children
            const uint32_t action = Load32(kBehaviorTable + behavior * 12);
            if (action == 0 || Load16(action + 2) != kIsGroup)
            {
                Store16(firstAt, kNone);
                Store8(countAt, 0);
                continue;
            }
            const uint32_t count = Call(ctx, base, behavior_merge_children, children, Load32(ownEntries + behavior * 4), Load32(action + 76),
                uint32_t(Load16(action + 72)));
            Store16(firstAt, used);
            Store8(countAt, count);
            if (int16_t(count) <= 0)
                continue;
            Call(ctx, base, memory_copy, kAllBehaviorChildren + used * 4, children, Signed16(count) * 4);
            used = Signed16(used + count);
        }
    }
    return ctx.r3.u32;
})

// Makes the list of a behavior's children: the usual ones, with those that a kind of character has first, in front of or behind a
// certain one, or last.
//   In:  r3 to: where to write the list
//        r4 changes: the kind's own children, or 0: {.., +4 the entries, 44 bytes each: {where, next to which, the child}, +8 how many}
//        r5 children: the usual ones, 40 bytes each
//        r6 childCount: how many
//   Out: r3 = how many there are now
// (name unconfirmed)
H3_REPLACE_INT(8252A4A8, behavior_merge_children, {
    const uint32_t to = ctx.r3.u32, changes = ctx.r4.u32, children = ctx.r5.u32, childCount = ctx.r6.u32;
    constexpr uint32_t kMostChildren = 100, kChangeSize = 44, kChildSize = 40;
    enum : uint32_t { kFirst = 0, kInsteadOf = 2, kBehind = 3, kLast = 4 };  // where a change puts its child
    const uint32_t changeCount = changes != 0 ? uint32_t(Load16(changes + 8)) : 0;
    uint32_t child = 0, change = 0, lastChild = kNone, count = 0;
    for (; count < kMostChildren; ++count)
    {
        // Does the next change belong here? {(2 bytes) where, (2 bytes) next to which child, +4 its own child}
        bool isChange = false;
        const uint32_t entry = int16_t(change) < int16_t(changeCount) ? Load32(changes + 4) + change * kChangeSize : 0;
        if (entry != 0)
            switch (SignedShort(entry))
            {
            case kFirst:
                isChange = true;
                break;
            case kInsteadOf:
                // The usual child is left out
                isChange = Load16(children + child * kChildSize) == Load16(entry + 2);
                child += isChange ? 1 : 0;
                break;
            case kBehind:
                isChange = Signed16(lastChild) == SignedShort(entry + 2);
                break;
            case kLast:
                isChange = int16_t(child) >= int16_t(childCount);
                break;
            default:
                break;
            }
        if (isChange)
        {
            Store32(to + count * 4, entry + 4);
            ++change;
        }
        else if (int16_t(child) < int16_t(childCount))
        {
            const uint32_t usual = children + child * kChildSize;
            Store32(to + count * 4, usual);
            lastChild = Load16(usual);
            ++child;
        }
        else
            break;  // neither a child nor a change is left
    }
    return count;
})

// Chooses what an actor does while it waits hidden for the enemy.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state
//        r5 behavior: which behavior
//   Out: r3 = which child it chose; 25 if none
H3_REPLACE_INT(8252AEA8, behavior_ambush_decide, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, behavior = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t child = Call(ctx, base, actor_behavior_choose_child, actorHandle, state, behavior);
    // Is there something better to do? Otherwise it fights
    if (int16_t(child) != -1)
        return child;
    return behaviors::kEngage;
})

// Lets an actor jump aside, by the way that fits the direction best.
//   In:  r3 actorHandle: the actor
//        r4 side (2 bytes): 0 to the one side of the danger, 1 to the other one, else straight away
//        r6 direction: the direction of the danger
//   Out: r3 = 1 if it does
// (name unconfirmed)
H3_REPLACE_INT(8252B278, actor_dive, {
    const uint32_t actorHandle = ctx.r3.u32, direction = ctx.r6.u32, actor = Actor(ctx, actorHandle);
    const int32_t side = int16_t(ctx.r4.u32);
    constexpr uint32_t kWays = kDives - 4, kWayBytes = 12;  // {the animation, +4 (2 bytes) where it leads, +8 what it is worth}
    enum : int32_t { kToOneSide = 0, kToOtherSide = 1 };
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // Not in a vehicle
    if (Load32(actor + 904) != kNone)
        return 0;
    const double x = Real(direction), y = Real(direction + 4);
    const double awayX = side == kToOneSide ? x : side == kToOtherSide ? -x : y;
    const double awayY = side == kToOneSide ? -y : side == kToOtherSide ? y : x;
    // How well do the four ways fit that lead to one side of the actor, to the other one, forward and back?
    const uint32_t fits = frame.Address(16);
    const double forwardX = Real(actor + 940), forwardY = Real(actor + 944);
    const double sideways = Single(forwardX * awayX + Single(-forwardY * awayY)), forward = Single(forwardY * awayX + Single(forwardX * awayY));
    StoreFloat(fits, sideways);
    StoreFloat(fits + 4, -sideways);
    StoreFloat(fits + 8, forward);
    StoreFloat(fits + 12, -forward);
    // Take the best one for which the body has an animation. What it is worth by itself counts too: diving 1.5, evading 0
    double best = Real(kWorstDive);
    uint32_t animation = kNone, leadsTo = kNone;
    for (uint32_t way = kWays; Load32(way) != kNone; way += kWayBytes)
    {
        const double worth = Single(Real(fits + SignedShort(way + 4) * 4) + Real(way + 8));
        const uint32_t now = Actor(ctx, actorHandle), isMirrored = frame.Address(0);
        if (!(worth > best) || Load32(now + 904) != kNone)
            continue;
        Store8(isMirrored, 0);
        if (!True(Call(ctx, base, unit_animation_available, Load32(now + 20), h3::native::names::kCurrent, Load32(way), isMirrored)))
            continue;
        animation = Load32(way);
        leadsTo = Load16(way + 4);
        best = worth;
    }
    if (animation == kNone)
        return 0;
    // The body turns so that this animation leads away from the danger
    const uint32_t facing = frame.Address(16);
    Copy(facing, kZeroVector, 12);
    if (leadsTo <= 3)
    {
        StoreFloat(facing, leadsTo == 0 ? awayX : leadsTo == 1 ? -awayX : awayY);
        StoreFloat(facing + 4, leadsTo == 0 ? -awayY : leadsTo == 1 ? awayY : awayX);
    }
    return True(Call(ctx, base, actor_make_gesture, actorHandle, animation, 0u, facing)) ? 1 : 0;
})

// An actor that can't get away any more goes berserk.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -1
H3_REPLACE_INT(8252BE38, impulse_charge_when_cornered, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, actor_switch_berserk_weapon, actorHandle, 1u, 0u);
    return kNone;
})

// An actor lost its shield: maybe it goes berserk. The nearer the enemy, the more likely.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -1
H3_REPLACE_INT(8252BE68, impulse_shield_depleted_berserk, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // In the settings: how likely it is far away, and near; and where "near" ends and "far" begins
    constexpr uint32_t kFarChance = 60, kNearChance = 64, kNear = 68, kFar = 72, kToughLuck = 1 << 2;
    const uint32_t settings = Call(ctx, base, actor_get_charge_properties, actorHandle);
    if (settings == 0)
        return kNone;
    // It must be sure where the enemy is
    const uint32_t actor = Actor(ctx, actorHandle);
    if (int16_t(Call(ctx, base, actor_target_memory_get, actor)) < 7)
        return kNone;
    // Its clump has to allow the attack; an actor that is alone may always attack
    if (const uint32_t clump = Load32(actor + 108); clump != kNone && !True(Call(ctx, base, clump_actor_may_attack, clump, actorHandle, kNone)))
        return kNone;
    // With the skull "Tough Luck" they always do it
    const uint32_t game = TlsSlot(ctx, kGame), skulls = Load32(game + 16) == 1 ? Load32(game + 340) : 0;
    if ((skulls & kToughLuck) == 0)
    {
        // The designers give two distances, and how likely it is there. In between it goes evenly from one to the other
        const double distance = Real(TlsElement(ctx, kProps, Load32(actor + 1196), 60) + 52);
        double chance = 0;
        if (distance > Real(settings + kNear))
        {
            if (distance < Real(settings + kFar))
            {
                const double near = Real(settings + kNear), far = Real(settings + kFar), farChance = Real(settings + kFarChance);
                const double part = ClampToUnit(Single(Single(distance - near) / Single(far - near)));
                chance = Single(Single(Real(settings + kNearChance) - farChance) * Single(Real(kOne) - part) + farChance);
            }
            else
                chance = Real(settings + kFarChance);
        }
        else
            chance = Real(settings + kNearChance);
        // By chance; the game's own random numbers are the same each time a film is played
        if (!(NextRandomUnit(TlsSlot(ctx, tls::kRandomState)) < chance))
            return kNone;
    }
    Call(ctx, base, actor_switch_berserk_weapon, actorHandle, 1u, 0u);
    return kNone;
})

// An actor lost its leader: maybe it goes berserk and runs at the enemy.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state
//   Out: r3 = 27 (melee charge) if it does, otherwise -1
H3_REPLACE_INT(8252C018, impulse_leader_abandoned_berserk, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t chargeProperties = Call(ctx, base, actor_get_charge_properties, actorHandle);
    const uint32_t actor = Actor(ctx, actorHandle);
    if (chargeProperties == 0 || Load32(actor + 1196) == kNone)
        return kNone;
    // The next random number of the game's own row, which is the same each time a film is played
    const double chance = NextRandomUnit(TlsSlot(ctx, tls::kRandomState));
    const uint32_t kindOfGame = Load32(TlsSlot(ctx, kGame) + 16);
    const uint32_t difficultyBits = kindOfGame == 1 ? Load32(TlsSlot(ctx, kGame) + 340) : 0;
    // The skull "Tough Luck" (bit 4): they always do it. Otherwise the designers say how likely it is
    if (((difficultyBits >> 2) & 1) == 0 && !(chance < Real(chargeProperties + 56)))
        return kNone;
    const uint32_t knownHandle = Load32(actor + 1196);
    const uint32_t known = TlsElement(ctx, kProps, knownHandle, 60);
    // The leader is out of sight.
    if (int32_t((uint32_t(Load8(known + 30)) << 24) & 0xF0000000) < 268435456)
        return kNone;
    const uint32_t lastState = Call(ctx, base, prop_reference_position, known);
    if (Load32(lastState + 68) != kNone)
        return kNone;
    // What it needs to know then: its reason (the leader is gone)
    Store8(state + 12, 4);
    Store16(state + 16, 36);
    return behaviors::kMeleeCharge;
})

// A grenade sticks to an actor: it goes berserk, and shouts half of the times.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -1
H3_REPLACE_INT(8252C218, impulse_stuck_with_grenade_berserk, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // The next random number of the game's own row, which is the same each time a film is played
    // Half of the times it shouts
    const double chance = NextRandomUnit(TlsSlot(ctx, tls::kRandomState));
    const uint32_t shouts = !(chance < Real(kHalf)) ? 0u : 1u;
    Call(ctx, base, actor_switch_berserk_weapon, actorHandle, 1u, shouts);
    return kNone;
})

// An actor that has lost its courage goes berserk, if its group lets it attack.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -1
H3_REPLACE_INT(8252E300, impulse_broken_berserk, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Its group can forbid it
    const uint32_t clump = Load32(Actor(ctx, actorHandle) + 108);
    if (clump != kNone)
    {
        const uint32_t mayAttack = Call(ctx, base, clump_actor_may_attack, clump, actorHandle, kNone);
        if (!True(mayAttack))
            return kNone;
    }
    Call(ctx, base, actor_switch_berserk_weapon, actorHandle, 1u, 0u);
    return kNone;
})

// The grenades in both hands of an actor go off now.
//   In:  r3 state: the behavior's state: {.., +36 the two grenades}
// (name unconfirmed)
H3_REPLACE_INT(8252E560, kamikaze_drop_grenades, {
    const uint32_t state = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double now = Real(kOne);
    for (uint32_t hand = 0; hand < 2; ++hand)
    {
        const uint32_t field = hand + 9;
        const uint32_t offset = field << 2;
        // +36 and +40: the grenade in each hand
        const uint32_t grenade = Load32(offset + state);
        if (grenade == kNone)
            continue;
        const uint32_t data = Data(ctx, grenade);
        // Its time is over: both clocks stand at the end (1), and bit 32 says that it burns
        StoreFloat(data + 428, now);
        StoreFloat(data + 412, now);
        Store32(data + 352, Load32(data + 352) | 32);
        Store32(offset + state, kNone);
    }
    return ctx.r3.u32;
})

// Puts a burning grenade into each hand of an actor.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state {.., +36 the two grenades}
//   Out: r3 = 1 if there is a new one
// (name unconfirmed)
H3_REPLACE_INT(8252E5D0, kamikaze_make_grenades, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, actorHandle), globals = Load32(kGameGlobalsTag);
    constexpr uint32_t kHands = 2, kPlaceIsKnown = 4, kNobodyMayTakeIt = 0x40000, kHangsOnBone = 2;
    GuestFrame frame(ctx, base, 640);
    const uint32_t unit = Load32(actor + 20), body = Data(ctx, unit);
    // The first kind of grenade in the game's globals {.., +64 the tag of the object}
    const uint32_t settings = Load32(globals + 284) != 0 ? Load32(globals + 288) + 68 : 0;
    // Who makes it {-1, +4 the unit, +8 (byte) its team}; that counts when it kills somebody
    const uint32_t maker = frame.Address(0), marker = frame.Address(16), description = frame.Address(128);
    Store32(maker, kNone);
    Store32(maker + 4, unit);
    Store32(maker + 8, 0);
    Store8(maker + 8, Load16(actor + 32));
    uint32_t isAnyNew = 0;
    for (uint32_t hand = 0; hand < kHands; ++hand)
    {
        const uint32_t grenadeAt = state + 36 + hand * 4;
        if (Load32(grenadeAt) != kNone)
            continue;
        // Where is this hand now {(2 bytes) the bone, .., +96 where}?
        Store16(description + 340, 0);
        Store8(description + 347, 0);
        Call(ctx, base, object_markers_get, Load32(actor + 20), Load32(kHandMarkers + hand * 4), marker, 1u, 0u);
        // Describe the new grenade {.., +24 bits, +28 where, .., +314 (byte), +316 the part of the level, ..}
        Call(ctx, base, object_description_begin, description, Load32(settings + 64), Load32(actor + 20), maker);
        Store32(description + 24, Load32(description + 24) | kPlaceIsKnown);
        Store8(description + 314, 1);
        Store32(description + 316, Load32(body + 28));
        Copy(description + 28, marker + 96, 12);
        const uint32_t grenade = Call(ctx, base, object_new, description);
        if (grenade == kNone)
            continue;
        // It sticks to the hand: it doesn't fly, and nobody can take it
        const uint32_t data = Data(ctx, grenade);
        Store32(data + 352, Load32(data + 352) | kNobodyMayTakeIt);
        Call(ctx, base, object_attach_to_bone, Load32(actor + 20), grenade, Load16(marker));
        Store8(data + 187, Load8(data + 187) | kHangsOnBone);
        Store32(grenadeAt, grenade);
        isAnyNew = 1;
    }
    return isAnyNew;
})

// Begins the run at an enemy with grenades in both hands.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 the two grenades, +44 1 = they burn, +46 time until the next shout}
//   Out: r3 = 1
H3_REPLACE_INT(8252E760, behavior_kamikaze_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Nothing in the hands yet, and nothing said
    Store8(state + 44, 0);
    Store16(state + 46, 0);
    for (uint32_t hand = 0; hand < 2; ++hand)
        Store32(((hand + 9) << 2) + state, kNone);
    const uint32_t actor = Actor(ctx, actorHandle);
    ForgetDestination(ctx, base, actor);
    return 1;
})

// Ends the run at an enemy: the grenades fall from the hands.
//   In:  r4 state: the behavior's state: {.., +36 the two grenades}
//   Out: r3 = nothing of use
H3_REPLACE_INT(8252E7F0, behavior_kamikaze_end, {
    const uint32_t state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kHands = 2, kGrenades = 36, kMark = 0x20000;
    uint32_t answer = 0;
    for (uint32_t hand = 0; hand < kHands; ++hand)
    {
        const uint32_t grenadeAt = state + kGrenades + hand * 4, grenade = Load32(grenadeAt);
        answer = grenade;
        if (grenade == kNone)
            continue;
        // Let go of it, but leave its bit 0x20000 as it was
        const uint32_t data = Data(ctx, grenade), oldBits = Load32(data + 4);
        Store32(data + 4, oldBits & ~kMark);
        Store32(data + 172, Load32(data + 172) & ~2u);
        answer = Call(ctx, base, objects_detach, grenade);
        Store32(data + 4, (Load32(data + 4) & ~kMark) | (oldBits & kMark));
        // The hand is empty now
        Store32(grenadeAt, kNone);
    }
    return answer;
})

// Tells whether an actor still runs at an enemy with grenades. Without any enemy the grenades go off.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state
//   Out: r3 = -2 if it goes on, -1 if not
H3_REPLACE_INT(8252E898, behavior_kamikaze_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(Actor(ctx, actorHandle) + 1196) != kNone)
        return behaviors::kGoOn;
    Call(ctx, base, kamikaze_drop_grenades, state);
    return behaviors::kIsOver;
})

// Lets an actor run to its enemy with grenades; when it is there, or can't go, they go off.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +44 1 = they burn}
//   Out: r3 = 1 if it goes on
H3_REPLACE_INT(8252E8F0, behavior_kamikaze_decide, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t knownHandle = Load32(actor + 1196);
    // Nobody to run at
    if (knownHandle == kNone)
        return 0;
    // Not at the enemy yet.
    if (!(Real(TlsElement(ctx, kProps, knownHandle, 60) + 52) < Real(kNear)))
    {
        // It hasn't to decide anew just now: go on
        if (Load8(actor + 60) == 0)
            return 1;
        Store16(frame.Address(2), 0);
        Store32(frame.Address(84), 0);
        Store32(frame.Address(88), 0);
        Store32(frame.Address(92), 0);
        Store32(frame.Address(96), 0);
        Store32(frame.Address(100), 0);
        Call(ctx, base, memory_fill, frame.Address(56), 0u, 48u);
        // The goal of the way is the enemy.
        SetToZero(frame.Address(0), 104);
        Call(ctx, base, prop_reference_record_initialize, frame.Address(0), knownHandle);
        const uint32_t wishBits = Load16(frame.Address(2));
        StoreFloat(frame.Address(40), Real(kHalf));
        // (As near as half a unit)
        Store16(frame.Address(2), wishBits | 4);
        const uint32_t canGo = Call(ctx, base, actor_set_destination, actorHandle, frame.Address(0), 0u);
        if (True(canGo))
        {
            // It has begun already
            if (Load8(state + 44) != 0)
                return 1;
            // The first time: take the grenades into the hands (an animation, "kamikaze")
            const uint32_t isDone = Call(ctx, base, unit_begin_plain_task, Load32(actor + 20), 53u);
            if (True(isDone))
            {
                Store8(state + 44, 1);
                return 1;
            }
        }
        Store8(Actor(ctx, actorHandle) + 60, 0);
        Call(ctx, base, actor_stay_here, actorHandle);
    }
    // At the enemy, or no way there: they go off now
    Call(ctx, base, kamikaze_drop_grenades, state);
    return 0;
})

// What an actor does each moment while it runs with grenades: it looks at the enemy, and shouts again and again.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state {.., +44 (byte) 1 = they burn, +46 (2 bytes) time until the next shout}
//   Out: r3 = nothing of use
H3_REPLACE_INT(8252EA68, behavior_kamikaze_act, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, actorHandle);
    constexpr uint32_t kIsOnItsWay = 1, kFleeing = 145, kShout = h3::native::cries::kKamikaze, kLoudness = 13;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // While it has somewhere to go, it runs
    if (Load8(actor + 1836) != 0 && Load16(actor + 1828) == kIsOnItsWay)
        Store8(actor + 1567, 1);
    LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
    Store32(actor + 1572, kFleeing);  // its posture
    Store16(actor + 1406, 0);
    const uint32_t unit = Load32(actor + 20);
    if (Load8(state + 44) == 0 || unit == kNone)
        return actorHandle;
    // Still busy with an animation: no shouting
    const uint32_t data = Data(ctx, unit), body = data + SignedShort(data + 1022);
    if (int8_t(Load8(body + 14)) > 0)
        return actorHandle;
    if (const uint32_t timeLeft = SignedShort(state + 46); int32_t(timeLeft) > 0)
    {
        Store16(state + 46, timeLeft - 1);
        return actorHandle;
    }
    uint32_t last = Load32(Actor(ctx, actorHandle) + 20);
    if (last != kNone)
        last = Call(ctx, base, unit_speak, last, kShout, kNone, kLoudness, 0u, 0u);
    // The next shout comes in half a second to one and a half
    const double random = Single(double(NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16));
    const double seconds = Single(random * Real(kPerRandomStep) + Real(kHalf));
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    Store16(state + 46, ToWhole(Single(seconds * ToReal(ticksPerSecond) + Real(kHalf))));
    return last;
})

// One of the grenades in an actor's hands went off: the actor dies.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 the two grenades}
//        r5 grenade: which grenade
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8252EC38, kamikaze_grenade_exploded, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, grenade = ctx.r5.u32;
    constexpr uint32_t kHands = 2, kGrenades = 36;
    // In which hand was it? Forget it there, and kill the actor
    for (uint32_t hand = 0; hand < kHands; ++hand)
    {
        const uint32_t grenadeAt = state + kGrenades + hand * 4;
        // (not in this hand)
        if (Load32(grenadeAt) != grenade)
            continue;
        Store32(grenadeAt, kNone);
        return Call(ctx, base, actor_destroy, actorHandle, 1u, 1u);
    }
    return actorHandle;
})

// An actor that has lost its courage runs away from its enemy, and says so.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 84 (flee) if there is an enemy, otherwise -1
H3_REPLACE_INT(8252EC90, impulse_broken_flee, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t actor = Actor(ctx, actorHandle);
    const uint32_t knownHandle = Load32(actor + 1196);
    if (knownHandle == kNone)
        return kNone;
    const uint32_t unit = Load32(actor + 20);
    // From whom it runs
    Store32(actor + 1204, knownHandle);
    // Only one who may speak
    if (unit != kNone && ((Load32(Actor(ctx, actorHandle) + 816) >> 4) & 1) != 0)
    {
        Call(ctx, base, speech_event_begin, frame.Address(0), 37u, unit, kNone, kNone, kNone, 0u);
        Call(ctx, base, ai_dialogue_say_fitting, frame.Address(0));
    }
    return behaviors::kFlee;
})

// An actor that has lost its courage runs anywhere.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state
//   Out: r3 = 66 (self preservation) if there is an enemy, otherwise -1
H3_REPLACE_INT(8252ED30, impulse_broken_scatter, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    if (Load32(Actor(ctx, actorHandle) + 1196) == kNone)
        return kNone;
    // What it needs to know then: for how long, and its reason
    Store8(state + 12, 4);
    Store8(state + 13, 8);
    Store16(state + 16, 22);
    return behaviors::kSelfPreservation;
})

// An actor joins others of its kind who sit together in fear.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 17 (huddle) if there are some, otherwise -1
H3_REPLACE_INT(8252ED80, impulse_huddle, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + 108) == kNone)
        return kNone;
    Store32(frame.Address(0), actorHandle);
    Store16(frame.Address(4), kNone);
    // Go through all in the group who do this behavior (huddle)
    Store16(frame.Address(6), 17);
    Store8(frame.Address(8), 0);
    const uint32_t slot = Call(ctx, base, actor_slot_iterator_next, frame.Address(0));
    if (slot == 0)
        return kNone;
    for (uint32_t slotNow = slot; slotNow != 0; slotNow = Call(ctx, base, actor_slot_iterator_next, frame.Address(0)))
    {
        // Only together with its own kind
        if (Load16(TlsElement(ctx, tls::kJointStates, Load32(slotNow + 8), 204) + 152) == uint32_t(Load16(actor + 4)))
            return behaviors::kHuddleBehavior;
    }
    return kNone;
})

// Tells how much an actor wants to sit together with others.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 3 if it belongs to a group, otherwise 0
H3_REPLACE_INT(8252EE38, behavior_huddle_wants, {
    const uint32_t actorHandle = ctx.r3.u32;
    if (Load32(Actor(ctx, actorHandle) + 108) == kNone)
        return 0;
    return 3;
})

// An actor joins others of its kind who huddle, or begins with it.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state
//   Out: r3 = the handle of what they do together, or -1
// (name unconfirmed)
H3_REPLACE_INT(8252EE70, behavior_huddle_join, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    // a behavior; what several do together {.., +144, +148 who leads, +152 (2 bytes) of what kind}
    constexpr uint32_t kHuddles = 17, kJointBytes = 204;
    GuestFrame frame(ctx, base, 80);
    // Go through all in the group who do this behavior. Only together with its own kind
    const uint32_t walk = frame.Address(0);
    Store32(walk, actorHandle);
    Store16(walk + 6, kHuddles);
    Store16(walk + 4, kNone);
    Store8(walk + 8, 0);
    while (const uint32_t other = Call(ctx, base, actor_slot_iterator_next, walk))
    {
        const uint32_t theirs = TlsElement(ctx, tls::kJointStates, Load32(other + 8), kJointBytes);
        if (Load16(theirs + 152) != Load16(Actor(ctx, actorHandle) + 4))
            continue;
        if (const uint32_t joint = Call(ctx, base, joint_state_try_to_join, actorHandle, other, state); joint != kNone)
            return joint;
    }
    // Nobody there yet: be the first one. Without a target; this actor leads
    const uint32_t made = Call(ctx, base, joint_state_new, actorHandle, kHuddles, state);
    if (made != kNone)
    {
        const uint32_t joint = TlsElement(ctx, tls::kJointStates, made, kJointBytes);
        Store32(joint + 144, Load32(kNoHandle));
        Store32(joint + 148, actorHandle);
        Store16(joint + 152, Load16(Actor(ctx, actorHandle) + 4));
    }
    return made;
})

// An actor leaves those who huddle: if it was the first one, there is none any more.
//   In:  r3 actorHandle: the actor
//        r5 joint: what they do together: {.., +148 the first one}
// (name unconfirmed)
H3_REPLACE_INT(8252EF88, behavior_huddle_leave, {
    const uint32_t actorHandle = ctx.r3.u32, joint = ctx.r5.u32;
    if (actorHandle != Load32(joint + 148))
        return ctx.r3.u32;
    Store32(joint + 148, kNone);
    return ctx.r3.u32;
})

// What an actor does while it sits huddled together with others: it makes itself small and looks to the enemy.
//   In:  r3 actorHandle: the actor {.., +1196 its enemy, +1828 (2 bytes) 1 when it is on its way, +1836 whether it has a way}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8252F228, behavior_huddle_act, {
    const uint32_t actorHandle = ctx.r3.u32, actor = Actor(ctx, actorHandle), enemy = Load32(actor + 1196);
    constexpr uint32_t kMakesItselfSmall = 1628, kAimsAtEnemy = 1636, kHoldsWeaponUp = 1663, kIsOnItsWay = 1;
    Store8(actor + kMakesItselfSmall, 1);
    if (enemy == kNone)
        return actorHandle;
    // Not while it still walks to its place
    if (Load8(actor + 1836) != 0 && Load16(actor + 1828) == kIsOnItsWay)
        return actorHandle;
    // How well does it know where the enemy is (the upper four bits of a byte)? From 2 on it aims at them
    if (int8_t(Load8(TlsElement(ctx, kProps, enemy, 60) + 30)) >> 4 >= 2)
        Store8(actor + kAimsAtEnemy, 1);
    Store8(actor + kHoldsWeaponUp, 1);
    LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
    return actorHandle;
})

// Writes down again of what kind it is what the actors do together.
//   In:  r4 state: the behavior's state: {.., +36 what they do together}
// (name unconfirmed)
H3_REPLACE_INT(8252F2D8, behavior_huddle_set_joint_kind, {
    const uint32_t state = ctx.r4.u32;
    Store32(TlsElement(ctx, tls::kJointStates, Load32(state + 36), 204) + 144, Load32(kNoHandle));
    return ctx.r3.u32;
})

// Begins to be without courage: the actor lowers its weapon.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1
H3_REPLACE_INT(8252F308, behavior_broken_begin, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, actor_set_weapon_raised, actorHandle, 0u, 0u);
    return 1;
})
