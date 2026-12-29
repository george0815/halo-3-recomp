// Decisions of actors (the AI's soldiers) that depend on their character: when to run away, when to look for cover, when to
// charge, and what to shoot at.
//
// What a character is like is written in its definition ("character properties"): a list with one entry for each style of
// fighting. A character that has no such list uses that of its parent.
//
// The "impulse_..." functions are asked again and again: does anything make the actor do something else now? They
// give the number of a behavior (82 run away, 66 take cover), or NONE.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_questions.h"
#include "ai/actor_wishes.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <cstdint>

H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820BF098, actor_get_engage_properties);
H3_GAME_FUNCTION(820BF208, actor_set_weapon_lowered);
H3_GAME_FUNCTION(820C00C0, prop_get_object);
H3_GAME_FUNCTION(820C3870, actor_get_cover_properties);
H3_GAME_FUNCTION(820C8F30, actor_get_retreat_properties);
H3_GAME_FUNCTION(8211BB78, actor_target_memory_get);
H3_GAME_FUNCTION(82505198, actor_flag_835_set);
H3_GAME_FUNCTION(8252CDD8, behavior_melee_charge_act);
H3_GAME_FUNCTION(82533728, actor_engage_delay_roll);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::ai::questions;
    using namespace h3::native::ai::wishes;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do

    constexpr uint32_t kOrderRows = 0x820237B4;  // 35 lines of 16 bytes, one for each order
    constexpr uint32_t kReferenceBytes = 60, kTrackingBytes = 256;
    constexpr uint32_t kSixSeconds = 0x820397E4, kSevenSeconds = 0x820397E8, kTwoSeconds = 0x820242D8;  // 6.0, 7.0, 2.0
    constexpr uint32_t kFifth = 0x8203385C, kSureEnough = 0x82022510, kNearVehicle = 0x82022850;  // 0.2, 0.8, 10.0

    // Lets an actor retreat, and notes in the state of that behavior from whom and why
    uint32_t Retreat(uint32_t state, uint32_t fromWhom, uint32_t why)
    {
        Store32(state + 40, fromWhom);
        Store16(state + 44, why);
        Store8(state + 36, 1);
        return behaviors::kRetreat;
    }

    // Lets an actor take cover, and notes in the state of that behavior from which impulse this comes. (What the 4 and the 8 mean isn't known)
    uint32_t TakeCover(uint32_t state, uint32_t impulse)
    {
        Store8(state + 12, 4);
        Store8(state + 13, 8);
        Store16(state + 16, impulse);
        return behaviors::kSelfPreservation;
    }
}

// Whether an actor runs away because it is in too much danger.
//   In:  r3 actor {+1196 its target, +1432 how much danger it is in}; r4 the state of the retreat behavior {+36 begun by an impulse, +40 from
//          whom, +44 the reason}
//   Out: r3 = 82 (retreat), or NONE
// (name from the game's own list of behaviors: "danger_retreat")
H3_REPLACE_INT(820CA5D0, impulse_danger_retreat, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kReason = 35, kEntryBytes = 12;
    GuestFrame frame(ctx, base, 32);
    const uint32_t actor = Actor(ctx, actorId), retreat = Call(ctx, base, actor_get_retreat_properties, actorId), target = Load32(actor + 1196);
    // It has nobody to run from, its character never runs, or there isn't enough danger
    if (target == kNone || retreat == 0 || Real(actor + 1432) < Real(retreat + 12))
        return kNone;
    // Is the retreat allowed now {+4 a mask, +8 a round in which it isn't allowed}, and switched on?
    const uint32_t entry = Load32(kBehaviorTable + behaviors::kRetreat * kEntryBytes), mask = Load32(kBehaviorMask);
    if (Load32(entry + 8) == Load32(kBehaviorRound) || (Load32(entry + 4) & mask) != mask)
        return kNone;
    if ((Load32(kBehaviorsAllowed + behaviors::kRetreat / 32 * 4) >> (behaviors::kRetreat % 32) & 1) == 0)
        return kNone;
    return Retreat(state, target, kReason);
})

// Whether an actor runs away because its target has come too near.
//   In:  r3 actor {+832 whether it stays where its task wants it, +1196 its target}; r4 the state of the retreat behavior {+36 begun by an
//          impulse, +40 from whom, +44 the reason}
//   Out: r3 = 82 (retreat), or NONE
// (name from the game's own list of behaviors: "proximity_retreat")
H3_REPLACE_INT(820CA6A8, impulse_proximity_retreat, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kReason = 38;
    GuestFrame frame(ctx, base, 48);
    // Its character never runs
    const uint32_t actor = Actor(ctx, actorId), retreat = Call(ctx, base, actor_get_retreat_properties, actorId);
    if (retreat == 0)
        return kNone;
    const uint32_t target = Load32(actor + 1196);
    if (target == kNone || Load8(actor + 832) != 0)
        return kNone;
    // It has to see its target, and nearer than its character likes (+52 is how far away the target is)
    const uint32_t reference = TlsElement(ctx, tls::kPropReferences, target, kReferenceBytes);
    if (!IsSeen(reference) || !(Real(reference + 52) < Real(retreat + 16)))
        return kNone;
    return Retreat(state, target, kReason);
})

// Whether an actor runs away because its shield is almost gone.
//   In:  r3 actor {+1008 how much shield it has, +1196 its target}; r4 the state of the retreat behavior {+36 begun by an impulse, +40 from
//          whom, +44 the reason}
//   Out: r3 = 82 (retreat), or NONE
// (name from the game's own list of behaviors: "low_shield_retreat")
H3_REPLACE_INT(820C8EB0, impulse_low_shield_retreat, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kReason = 39;
    GuestFrame frame(ctx, base, 32);
    const uint32_t actor = Actor(ctx, actorId), retreat = Call(ctx, base, actor_get_retreat_properties, actorId);
    // Its character never runs, or there is still enough of it
    if (retreat == 0 || Real(actor + 1008) > Real(retreat + 4))
        return kNone;
    return Retreat(state, Load32(actor + 1196), kReason);
})

// Whether an actor takes cover because its target is too near.
//   In:  r3 actor {+832 whether it stays where its task wants it, +834 it has gone berserk, +835 flags: 1 is in cover, +1196 its target}; r4
//          the state of the cover behavior {+12 and +13 how, +16 which impulse it comes from}
//   Out: r3 = 66 (self_preservation, which leads to cover), or NONE
// (name from the game's own list of behaviors: "proximity_self_preservation")
H3_REPLACE_INT(8253C568, impulse_proximity_self_preservation, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kIsInCover = 1;
    GuestFrame frame(ctx, base, 48);
    const uint32_t actor = Actor(ctx, actorId), target = Load32(actor + 1196);
    if (Load8(actor + 834) != 0 || Load8(actor + 832) != 0 || (Load8(actor + 835) & kIsInCover) != 0 || target == kNone)
        return kNone;
    // What does its character say about taking cover?
    const uint32_t cover = Call(ctx, base, actor_get_cover_properties, actorId);
    if (cover == 0)
        return kNone;
    // It has to see its target, and nearer than its character likes (+52 is how far away the target is)
    const uint32_t reference = TlsElement(ctx, tls::kPropReferences, target, kReferenceBytes);
    if (!IsSeen(reference) || !(Real(reference + 52) < Real(cover + 56)))
        return kNone;
    return TakeCover(state, behaviors::kProximitySelfPreservation);
})

// Counts for an actor how many of its shots don't hit what they were meant for. So it notices when something is in the way.
//   In:  r3 projectile {+372 who fired it, +436 how far it flew, +502 for how many ticks}; r4 what it hit
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8251DF08, actor_prop_target_counter_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t projectile = ctx.r3.u32, hit = ctx.r4.u32;
    constexpr uint32_t kAnyType = 0xFFFFFFFF, kDoesNotCount = 0x8000;
    GuestFrame frame(ctx, base, 48);
    // Was it a biped (0) with an actor?
    const uint32_t data = Data(ctx, projectile), shooter = Call(ctx, base, object_try_and_get_and_verify_type, Load32(data + 372), kAnyType);
    if (shooter == 0 || Load8(shooter + 154) != 0 || Load32(shooter + 364) == kNone)
        return shooter;
    // Is it counting now {+2336 since when, +2342 whether, +2344 for which target}, and was the projectile fired after that began?
    const uint32_t actor = Actor(ctx, Load32(shooter + 364)), since = Load32(actor + 2336), target = Load32(actor + 2344);
    if ((Load32(actor + 1720) & kDoesNotCount) != 0 || int32_t(since) <= 0 || Load16(actor + 2342) != 1 || target == kNone)
        return shooter;
    if (int32_t(Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12) - since) < int32_t(SignedShort(data + 502)))
        return shooter;
    // When it flew far enough, that is as good as a hit
    bool isHit = Single(Real(data + 436) + Real(kHalf)) > Real(actor + 2332);
    if (!isHit && Call(ctx, base, object_try_and_get_and_verify_type, hit, kAnyType) != 0)
    {
        // Did it hit the target, or the vehicle in which the target sits? That is the outermost object that it belongs to
        uint32_t outermost = kNone;
        for (uint32_t object = hit; object != kNone; object = Load32(Data(ctx, object) + 16))
            outermost = object;
        const uint32_t reference = TlsElement(ctx, tls::kPropReferences, target, kReferenceBytes);
        isHit = outermost == Call(ctx, base, prop_get_object, Load32(reference + 12));
    }
    // A miss counts 1. A hit takes 2 away, down to 0
    Store16(actor + 2340, Load16(actor + 2340) + (isHit ? -2 : 1));
    if (isHit && int32_t(SignedShort(actor + 2340)) < 0)
        Store16(actor + 2340, 0);
    return ctx.r3.u32;
})

// Where an actor looks that goes around its enemy, and whether it shoots, by how well it sees that one.
//   In:  r3 actor {+1196 its target, +1512 how much looking matters, +1516 at what, +1636 and +1663 shoot}; r4 the behavior's state {+36 for how many
//          ticks still}
//   Out: r3 is a leftover
// (name from the game's own list of behaviors: "perimeter")
H3_REPLACE_INT(82549990, behavior_perimeter_act, {
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t actor = Actor(ctx, actorId), target = Load32(actor + 1196);
    if (target != kNone)
    {
        // Hardly seen, or not at all: then only its body turns to the target, but it doesn't aim
        uint32_t importance = kTurns;
        if (HowWellSeen(TlsElement(ctx, tls::kPropReferences, target, kReferenceBytes)) >= 1)
        {
            if (True(Call(ctx, base, actor_has_weapon_that_shoots, actorId)))
            {
                Store8(actor + 1663, 1);
                Store8(actor + 1636, 1);
                importance = kAimsAndTurns;
            }
            else
                importance = IsOnItsWay(actor) ? kTurns : kAimsAndTurns;
        }
        LookAt(actor, importance, kEnemy);
    }
    // Count down, but not while it is on its way
    const uint32_t left = SignedShort(state + 36);
    if (int32_t(left) > 0 && !IsOnItsWay(actor))
        Store16(state + 36, left - 1);
    return ctx.r3.u32;
})

// Has an actor aim while it leaps at its enemy, and tells it to throw a grenade when that is wanted.
//   In:  r3 actor {+896 whether it sees its target, +1196 its target, +1592 to +1612 the order to throw}; r4 the behavior's state {+42, +46 it
//          has thrown one, +47 throw one, +48 and +50 counts, +52 to +64 how}
//   Out: r3 is a leftover
// (name from the game's own list of behaviors: "melee_leaping_charge")
H3_REPLACE_INT(8252E118, behavior_melee_leaping_charge_act, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t actor = Actor(ctx, actorId);
    // Count for how long, with the target in view or without
    if (Load8(state + 46) != 0 && Load8(state + 42) == 0)
    {
        const uint32_t count = state + (Load8(actor + 896) != 0 ? 50 : 48);
        Store16(count, Load16(count) + 1);
    }
    // The usual state: aim, look and shoot at the target
    Call(ctx, base, behavior_melee_charge_act, actorId);
    Store8(actor + 1567, 1);
    if (Load8(state + 47) == 0)
        return ctx.r3.u32;
    // Throw a grenade at the target, as it was worked out before: which way, and how fast
    Store8(actor + 1592, 1);
    Store8(actor + 1593, 1);
    Store8(actor + 1595, 1);
    const uint32_t target = Load32(actor + 1196);
    Copy(actor + 1596, state + 52, 8);
    StoreFloat(actor + 1604, Real(state + 60));
    Store32(actor + 1612, target);
    StoreFloat(actor + 1608, Real(state + 64));
    // It is done: count anew
    Store8(state + 46, 1);
    Store8(state + 47, 0);
    Store16(state + 48, 0);
    Store16(state + 50, 0);
    return ctx.r3.u32;
})

// Lets an actor look straight ahead while a certain movement plays, and lowers its weapon if that movement wants it.
//   In:  r3 actor {+20 its body, +1512 how much looking matters, +1516 at what, +1520 the direction, +1628 crouch}; r4 order {+12 kind, +16 which
//          movement}
//   Out: r3 is a leftover
// (name from the game's own list of behaviors: "activity_default")
H3_REPLACE_INT(825483F8, behavior_activity_default_act, {
    const uint32_t actorId = ctx.r3.u32, order = ctx.r4.u32;
    constexpr uint32_t kMovement = 5, kMovements = 35, kMovementBytes = 16;
    GuestFrame frame(ctx, base, 16);
    const uint32_t actor = Actor(ctx, actorId), movement = SignedShort(order + 16);
    // It is another kind of order, or there is no such movement
    if (Load8(order + 12) != kMovement || movement >= kMovements)
        return actorId;
    // A table says it for each of them
    if (Load32(kOrderRows + movement * kMovementBytes) == 1)
    {
        Store8(actor + 1628, 1);
        Call(ctx, base, actor_set_weapon_lowered, actorId, 1);
    }
    // Look where the body looks. Without a body there is no direction
    const uint32_t body = Load32(actor + 20);
    if (body == kNone)
        return ctx.r3.u32;
    LookAtVector(actor, kTurns, kDirection, Data(ctx, body) + 96);
    return ctx.r3.u32;
})

// Decides how long an actor waits until it changes its place in a fight: a random time, by its character.
//   In:  r3 actor; r4 state {+36 the time, in ticks}
//   Out: r3 = its character's properties for that, or 0
// (name unconfirmed)
H3_REPLACE_INT(82533728, actor_engage_delay_roll, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t engage = Call(ctx, base, actor_get_engage_properties, actorId);
    // 6 to 7 seconds, unless the character says something else: {+4 at most, +8 at least}, both above 0
    double least = Real(kSixSeconds), most = Real(kSevenSeconds);
    if (engage != 0 && Real(engage + 8) > Real(kZero) && Real(engage + 4) > Real(kZero))
    {
        least = Real(engage + 8);
        most = Real(engage + 4);
    }
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4), random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16;
    // Both numbers go over the stack, and so does the result
    Store64(frame.Address(0), random);
    Store64(frame.Address(8), uint64_t(int64_t(int32_t(ticksPerSecond))));
    const double part = Single(Single(double(random)) * Real(kRandomToUnit)), seconds = Single(part * Single(most - least) + least);
    // Plus a half to round to the nearest
    Store32(frame.Address(0), ToWhole(Single(seconds * Single(double(int32_t(ticksPerSecond))) + Real(kHalf))));
    Store16(state + 36, Load32(frame.Address(0)));
    return engage;
})

// Begins the fighting of an actor.
//   In:  r3 actor {+816 and +1720 flags}; r4 state {+36 to +43}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "fight")
H3_REPLACE_INT(82533350, behavior_fight_begin, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t actor = Actor(ctx, actorId), ticksPerSecond = SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    Store8(state + 40, 0);
    Store8(state + 42, 1);
    // A fifth of a second in ticks, plus a half to round to the nearest. Both numbers go over the stack
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticksPerSecond))));
    Store32(frame.Address(0), ToWhole(Single(Single(double(int32_t(ticksPerSecond))) * Real(kFifth) + Real(kHalf))));
    Store16(state + 38, Load32(frame.Address(0)));
    // Remember how it is now: does it stand (not crouch), and doesn't it see its target?
    Store8(state + 41, ~Load32(actor + 1720) >> 2 & 1);
    Store8(state + 43, ~Load32(actor + 816) >> 14 & 1);
    Call(ctx, base, actor_engage_delay_roll, actorId, state);
    return 1;
})

// Whether an actor takes cover because its enemy is frightening.
//   In:  r3 actor {+834 it has gone berserk, +1196 its target}; r4 the state of the cover behavior {+12 and +13 how, +16 which impulse it
//          comes from}
//   Out: r3 = 66 (self_preservation, which leads to cover), or NONE
// (name from the game's own list of behaviors: "scary_target_cover")
H3_REPLACE_INT(820C3950, impulse_scary_target_cover, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t actor = Actor(ctx, actorId), target = Load32(actor + 1196);
    if (Load8(actor + 834) != 0 || target == kNone)
        return kNone;
    // It has to follow its target closely ("tracking"), and to be rather sure about it (+64)
    const uint32_t reference = TlsElement(ctx, tls::kPropReferences, target, kReferenceBytes),
                   known = Call(ctx, base, prop_reference_position, reference);
    if (Load32(reference + 20) == kNone)
        return kNone;
    const uint32_t tracking = TlsElement(ctx, tls::kTrackings, Load32(reference + 20), kTrackingBytes), memory = tracking + 116;
    if (tracking == 0 || memory == 0 || Real(memory + 64) < Real(kSureEnough))
        return kNone;
    // A target in a vehicle has to be near
    if (Load32(known + 68) != kNone && !(Real(reference + 52) < Real(kNearVehicle)))
        return kNone;
    // Is the enemy as frightening as the character says?
    const uint32_t cover = Call(ctx, base, actor_get_cover_properties, actorId);
    if (cover == 0 || !(Real(cover + 68) > Real(kZero)) || Real(memory + 68) < Real(cover + 68))
        return kNone;
    return TakeCover(state, behaviors::kScaryTargetCover);
})

// Decides whether an actor crouches in a fight, by how much danger there is.
//   In:  r3 actor {+1432 how much danger, +1621 don't walk, +1628 and +1629 crouch, +1720 flags: 4 crouches}
//   Out: r3 = NONE
// (name from the game's own list of behaviors: "danger crouch impulse")
H3_REPLACE_INT(820C4DA0, impulse_danger_crouch, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32;
    constexpr uint32_t kCrouches = 4, kWalksCrouched = 1;
    GuestFrame frame(ctx, base, 16);
    const uint32_t actor = Actor(ctx, actorId), engage = Call(ctx, base, actor_get_engage_properties, actorId);
    if (engage == 0)
        return kNone;
    // It begins at one number (+12) and stops at a lower one (+16): so it doesn't change all the time
    const double danger = Real(actor + 1432);
    const bool wants = (Load32(actor + 1720) & kCrouches) != 0 ? !(danger < Real(engage + 16)) : danger > Real(engage + 12);
    Store8(actor + 1628, wants);
    Store8(actor + 1629, wants);
    // Its character says whether it can also walk like that
    if (wants && (Load32(Call(ctx, base, character_get_movement_properties, Load32(actor + 92))) & kWalksCrouched) == 0)
        Store8(actor + 1621, 1);
    return kNone;
})

// Lets an actor leave its cover after a while when its target isn't seen any more.
//   In:  r3 actor {+835 flags: 1 is in cover, 2 the time runs, +842 how much is left, in ticks, +1196 its target}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82503A60, actor_cover_timer_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32;
    constexpr uint32_t kIsInCover = 1, kTimeRuns = 2;
    constexpr int32_t kEnough = 7;
    GuestFrame frame(ctx, base, 48);
    const uint32_t actor = Actor(ctx, actorId), flags = Load8(actor + 835);
    if ((flags & kIsInCover) == 0)
        return actorId;
    if ((flags & kTimeRuns) != 0)
    {
        // The time runs already: one tick less. At the end it leaves its cover
        Store16(actor + 842, Load16(actor + 842) - 1);
        return int32_t(SignedShort(actor + 842)) > 0 ? actorId : Call(ctx, base, actor_flag_835_set, actorId, 0);
    }
    // The time only begins when it has no target, or when the number at +2 of what it knows about its target is 7 or more (what that number counts
    // isn't known), and not while it is on its way
    if (Load32(actor + 1196) != kNone && int32_t(Signed16(Call(ctx, base, actor_target_memory_get, actor))) < kEnough)
        return ctx.r3.u32;
    if (IsOnItsWay(actor))
        return ctx.r3.u32;
    // 2 seconds, unless the character says something else
    const uint32_t cover = Call(ctx, base, actor_get_cover_properties, actorId);
    const double seconds = Real(cover != 0 && Real(cover + 48) > Real(kZero) ? cover + 48 : kTwoSeconds);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    Store8(actor + 835, flags | kTimeRuns);
    // Seconds times ticks per second, plus a half to round to the nearest. Both numbers go over the stack
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticksPerSecond))));
    Store32(frame.Address(0), ToWhole(Single(Single(double(int32_t(ticksPerSecond))) * seconds + Real(kHalf))));
    Store16(actor + 842, Load32(frame.Address(0)));
    return cover;
})
