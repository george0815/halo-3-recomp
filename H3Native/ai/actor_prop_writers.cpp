// Actors and what they know about others. A "prop" is somebody as a whole group (a clump) knows them; a "prop reference"
// is what a single actor knows about them.
//
// Actors have 2700 bytes each, prop references 60, props 196.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_questions.h"
#include "ai/actor_wishes.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"

#include <cstdint>

H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(825575D8, prop_link_unlink);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::ai::questions;
    using namespace h3::native::ai::wishes;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kReferenceBytes = 60, kPropBytes = 196, kTrackingBytes = 256;
    constexpr uint32_t kNoFiringPosition = 0x8272D274;  // where the number is that means "no firing position"
}

// Lets an actor aim at its target and shoot as it likes.
//   In:  r3 actor
//   Out: r3 as it came
// (name from the game's own list of behaviors: "melee_charge")
H3_REPLACE_INT(8252CDD8, behavior_melee_charge_act, {
    const uint32_t actorId = ctx.r3.u32;
    const uint32_t actor = Actor(ctx, actorId);
    LookAt(actor, kAimsAndTurns, kEnemy);
    // While it walks along a way it can also look elsewhere
    if (IsOnItsWay(actor))
        Store8(actor + 1567, 1);
    // Three switches for this tick, and it forgets for how long it has waited
    Store8(actor + 1627, 1);
    Store8(actor + 1636, 1);
    Store8(actor + 1630, 1);
    Store16(actor + 1406, 0);
    return actorId;
})

// Takes a prop reference (what an actor knows about somebody) out of the list of all that know the same one.
//   In:  r3 prop reference {+12 prop {+32 the first of the list}, +44 the next one, +48 the one before}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(825575D8, prop_link_unlink, {
    const uint32_t reference = ctx.r3.u32;
    // Who points to it from in front? The prop itself when it is the first
    const uint32_t next = Load32(reference + 44), before = Load32(reference + 48);
    if (before == kNone)
        Store32(TlsElement(ctx, tls::kProps, Load32(reference + 12), kPropBytes) + 32, next);
    else
        Store32(TlsElement(ctx, tls::kPropReferences, before, kReferenceBytes) + 44, next);
    // And the one behind points back
    if (Load32(reference + 44) != kNone)
        Store32(TlsElement(ctx, tls::kPropReferences, Load32(reference + 44), kReferenceBytes) + 48, Load32(reference + 48));
    // It is in no list any more
    Store32(reference + 12, kNone);
    Store32(reference + 48, kNone);
    Store32(reference + 44, kNone);
    return reference;
})

// Takes an actor out of its clump. What it knows about others isn't shared with that clump any more.
//   In:  r3 clump {+16 how many actors, +32 the first one}; r4 actor {+100 the first prop reference, +108 its clump, +112 the next actor}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82555490, actor_remove_from_group, {
    const uint32_t clump = ctx.r3.u32, actorId = ctx.r4.u32;
    constexpr uint32_t kClumpBytes = 264;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = TlsElement(ctx, tls::kClumps, clump, kClumpBytes);
    // The actors of a clump form a list. Find who points to this one
    uint32_t link = data + 32;
    while (Load32(link) != kNone && Load32(link) != actorId)
        link = Actor(ctx, Load32(link)) + 112;
    if (Load32(link) == kNone)
        return clump;
    // Let that one point to the next
    const uint32_t actor = Actor(ctx, actorId);
    Store32(link, Load32(actor + 112));
    Store32(actor + 108, kNone);
    // Then go through all it knows. The next one is noted first, as in the original
    uint32_t leftover = clump;
    for (uint32_t reference = Load32(actor + 100); reference != kNone;)
    {
        const uint32_t known = TlsElement(ctx, tls::kPropReferences, reference, kReferenceBytes);
        reference = Load32(known + 36);
        leftover = Call(ctx, base, prop_link_unlink, known);
    }
    Store16(data + 16, Load16(data + 16) - 1);
    return leftover;
})

// Whether a flood creature that sneaks wants to become something else.
// The three forms are 0 (shoots), 1 (tank) and 2 (sneaks). It is one that sneaks already: for that, there is nothing to do.
//   In:  r3 actor {+60 it is time to decide, +1168 into which form, or NONE, +1170 ticks that it still has to wait}
//   Out: r3 = 3 or 0
// (name from the game's own list of behaviors: "stealth_morph")
H3_REPLACE_INT(82571B68, behavior_stealth_morph_wants, {
    const uint32_t actorId = ctx.r3.u32;
    constexpr uint32_t kSneaks = 2, kWants = 3;
    const uint32_t actor = Actor(ctx, actorId), form = SignedShort(actor + 1168);
    if (form == kNone || Load8(actor + 60) == 0 || form > kSneaks)
        return 0;
    // Another form, or there is still some time left
    if (form != kSneaks || int32_t(SignedShort(actor + 1170)) >= 1)
        return kWants;
    // It is over: forget it. (What +1164 and +1165 mean isn't known)
    if (Load8(actor + 1165) != 0)
        Store8(actor + 1164, 1);
    Store16(actor + 1168, kNone);
    Store16(actor + 1170, kNone);
    Store8(actor + 1165, 0);
    Store8(actor + 1166, 0);
    return 0;
})

// Lets an actor remember whom it has had as a target, and when. Four at most; the oldest is forgotten.
//   In:  r3 actor {+1076 four times: target, tick}; r4 target
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(825689B8, actor_recent_target_remember, {
    const uint32_t actorId = ctx.r3.u32, target = ctx.r4.u32;
    constexpr uint32_t kMost = 4;
    const uint32_t first = Actor(ctx, actorId) + 1076;
    // Does it know them already? Else the one that was noted the longest time ago has to make room
    int32_t oldest = INT32_MAX;
    uint32_t place = kNone;
    for (uint32_t i = 0; i < kMost; i++)
    {
        if (Load32(first + i * 8) == target)
        {
            place = i;
            break;
        }
        const int32_t tick = Load32(first + i * 8 + 4);
        if (tick < oldest)
        {
            oldest = tick;
            place = i;
        }
    }
    // Write down whom, and when
    Store32(first + place * 8, target);
    Store32(first + place * 8 + 4, Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    return actorId;
})

// One of the last rules by which an AI character rates a place where it could stand and shoot: 20 points for the best grade, 10 for the second; one
// with a worse grade has to be near the target.
//   In:  r4 the choice {+20 keep places that are out, +1816 whether this rule counts, +1820 range, +1920 the most points possible}; r5 the
//          place {+8 a grade, 0 = best, +48 how far the target is, squared, +76 it is possible, +77 a rule speaks against it, +88 its points}, or 0:
//          then add the most points that this rule can give to +1920
//   Out: r3 = 1 it stays possible, 0 it is out
// (name unconfirmed; it is in the list of last rules at 0x82022660)
H3_REPLACE_INT(82561490, firing_position_rule_grade_or_near, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t choice = ctx.r4.u32, place = ctx.r5.u32;
    constexpr uint32_t kTwenty = 0x82032900, kTen = 0x82022850, kSevenAndHalf = 0x8202A320;  // 20.0, 10.0, 7.5
    const bool counts = Load8(choice + 1816) != 0;
    if (place == 0)
    {
        // No place: what is the most that this rule can give?
        if (counts)
            StoreFloat(choice + 1920, Single(Real(choice + 1920) + Real(kTwenty)));
        return 1;
    }
    if (counts)
    {
        // Points for a good grade. (Compared without a sign: a grade below 0 counts as a bad one)
        const uint32_t grade = SignedShort(place + 8);
        const double points = Real(grade < 1 ? kTwenty : grade == 1 ? kTen : kZero);
        if (grade > 1)
        {
            // A bad grade: only possible when the target is near, 7.5 units inside of the range. Comparing the squares saves a square root
            const double range = Single(Real(choice + 1820) - Real(kSevenAndHalf));
            if (range < Real(kZero) || Real(place + 48) > Single(range * range))
            {
                // Note it, and take the place out, unless the choice wants to keep such places
                Store8(place + 77, 1);
                if (Load8(choice + 20) == 0)
                    Store8(place + 76, 0);
            }
        }
        StoreFloat(place + 88, Single(Real(place + 88) + points));
    }
    return Load8(place + 76);
})

// Whether an actor goes on standing and shooting, by how well it sees its target.
//   In:  r3 actor; r4 the behavior's state {+40 it was told to guard the place}; r5 the next one's state
//   Out: r3 = 5 (guard), -2 (go on) or -1 (over)
// (name from the game's own list of behaviors: "fight")
H3_REPLACE_INT(82533408, behavior_fight_check, {
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32, next = ctx.r5.u32;
    constexpr uint32_t kGoOn = 0xFFFFFFFE, kOver = 0xFFFFFFFF;
    const uint32_t actor = Actor(ctx, actorId), target = Load32(actor + 1196);
    if (target == kNone)
        return kOver;
    // It guards this place from now on
    if (Load8(state + 40) != 0)
    {
        Store8(next + 37, 1);
        Store16(next + 40, 2);
        Store8(next + 38, 1);
        Store8(next + 36, 1);
        return behaviors::kGuard;
    }
    if (HowWellSeen(TlsElement(ctx, tls::kPropReferences, target, kReferenceBytes)) >= 2)
        return kGoOn;
    // It doesn't see it. It goes on while it is on its way to a place (+1488) to shoot from
    return Load32(actor + 1488) != Load32(kNoFiringPosition) && IsOnItsWay(actor) ? kGoOn : kOver;
})

// Lets an actor forget some of what it had noted about somebody whom it follows closely.
//   In:  r3 prop reference {+12 prop, +20 what is noted about them, or NONE}; r4 1 also clear some flags
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82552D78, prop_reference_clear_target, {
    const uint32_t referenceId = ctx.r3.u32, alsoFlags = ctx.r4.u32;
    const uint32_t reference = TlsElement(ctx, tls::kPropReferences, referenceId, kReferenceBytes), tracking = Load32(reference + 20);
    if (const uint32_t noted = tracking != kNone ? TlsElement(ctx, tls::kTrackings, tracking, kTrackingBytes) : 0; noted != 0)
    {
        // Empty a part of it. Of its lowest seven flags only 2 and 4 are on afterwards
        const uint32_t part = noted + 116;
        Store16(part + 76, 0);
        Store16(part + 106, 0);
        Store16(part + 100, 0);
        Store16(part, (Load16(part) & ~0x7F) | 2 | 4);
    }
    // The caller can ask to forget some flags of what the clump knows, too
    if (True(alsoFlags))
    {
        const uint32_t flags = TlsElement(ctx, tls::kProps, Load32(reference + 12), kPropBytes) + 48;
        Store16(flags, Load16(flags) & ~(2 | 4 | 8));
    }
    // In any case these two counters begin again
    const uint32_t prop = TlsElement(ctx, tls::kProps, Load32(reference + 12), kPropBytes);
    Store8(prop + 78, 0);
    Store8(prop + 79, 0);
    return referenceId;
})

// Changes how much an actor's target counts as "seen", in each tick: up at once, down slowly.
//   In:  r3 prop reference {+6 a state, +12 prop, +30 how well it sees them}; r4 state {+52 kind, +64 the number, 0 to 1}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82563F78, prop_reference_level_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t reference = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kLevel3 = 0x82022518, kLevel2 = 0x82022514, kLevelElse = 0x82022510;  // 0.3, 0.6, 0.8
    constexpr uint32_t kKept = 0x82000BCC, kNew = 0x82000BD0;  // 0.995 and 0.005
    GuestFrame frame(ctx, base, 16);
    // Only some of them count (what these two flags mean isn't known)
    const bool isIgnored = Load8(TlsElement(ctx, tls::kProps, Load32(reference + 12), kPropBytes) + 43) == 0;
    const uint32_t known = isIgnored ? 0 : Call(ctx, base, prop_reference_position, reference);
    if (isIgnored || Load8(known + 100) != 0)
    {
        StoreFloat(state + 64, Real(kZero));
        return ctx.r3.u32;
    }
    if (Real(state + 64) > Real(kOne))
        StoreFloat(state + 64, Real(kOne));
    // Where to? In state 3 it is always the highest level. Else it depends on whether it sees them, and on the kind
    const uint32_t kind = Signed8(Load8(state + 52));
    uint32_t level = kOne;
    if (Load8(reference + 6) != 3)
        level = HowWellSeen(reference) < 2 || kind == 4 ? kZero : kind == 3 ? kLevel3 : kind == 2 ? kLevel2 : kLevelElse;
    // Up at once. Down: half a percent of the way in each tick
    const double wanted = Real(level), now = Real(state + 64);
    StoreFloat(state + 64, wanted < now ? Single(now * Real(kKept) + Single(wanted * Real(kNew))) : wanted);
    return ctx.r3.u32;
})
