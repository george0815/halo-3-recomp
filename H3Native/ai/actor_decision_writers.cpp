// Decisions of the AI, some with a bit of luck: what to say, whom or what to shoot at, where to stand. Also flocks (birds
// and the like, 76 bytes each).
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::ai::wishes;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRealThreeFifths = 0x82022514;  // 0.6
    constexpr uint32_t kRealFive = 0x82024264;  // 5.0
    constexpr uint32_t kRealTen = 0x82022850;  // 10.0
    constexpr uint32_t kRealTwenty = 0x82032900;  // 20.0
    constexpr uint32_t kDialoguePriorities = 0x82022F3A;  // how important each kind of saying is, 24 bytes for each

    constexpr uint32_t kFlockBytes = 76, kReferenceBytes = 60, kTrackingBytes = 256;

    // The place in memory where the game's random number is kept
    uint32_t Seed(const PPCContext& ctx)
    {
        return TlsSlot(ctx, tls::kRandomState);
    }
}

// Picks one of several things (what to say, for example) at random; better ones are picked more often.
//   In:  r3 list (100 bytes each, +16 how good); r4 how many
//   Out: r3 = number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(825230C8, weighted_entry_pick, {
    const uint32_t list = ctx.r3.u32, howMany = ctx.r4.u32;
    constexpr uint32_t kEntryBytes = 100;
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t count = int16_t(howMany);
    if (count == 1)
        return 0;
    const auto Good = [&](int32_t number) { return list + uint32_t(number) * kEntryBytes + 16; };
    // How good is the best?
    double best = Real(kZero), sum = Real(kZero);
    for (int32_t i = 0; i < count; i++)
    {
        if (Real(Good(i)) > best)
            best = Real(Good(i));
    }
    // Those that aren't even 0.6 times as good don't count
    const double least = Single(best * Real(kRealThreeFifths));
    for (int32_t i = 0; i < count; i++)
    {
        if (Real(Good(i)) < least)
            StoreFloat(Good(i), Real(kZero));
        else
            sum = Single(Real(Good(i)) + sum);
    }
    // A random number from 0 to the sum of all. Go through them and add up, until it is reached
    const double chosen = Single(NextRandomUnit(Seed(ctx)) * sum);
    // The original leaves the number from 0 to 65535 on the stack; so do we
    Store64(ctx.r1.u32 - 16, Load32(Seed(ctx)) >> 16);
    double sofar = Real(kZero);
    for (int32_t i = 0; i < count; i++)
    {
        if (!(Real(Good(i)) > Real(kZero)))
            continue;
        sofar = Single(Real(Good(i)) + sofar);
        if (!(chosen > sofar))
            return uint32_t(i);
    }
    return kNone;
})

// Lets somebody wait with what they want to say until another one has finished, so that not all talk at once.
//   In:  r3 what is said {+4 who, +20 when, +28 how long, +34 how important, +72 a flag, +76 ..}; r4 what the other wants to say {the same, +2
//          which line}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(825238D8, spoken_event_delay_overlap, {
    const uint32_t said = ctx.r3.u32, other = ctx.r4.u32;
    constexpr uint32_t kLineBytes = 92, kKindBytes = 24;
    constexpr int32_t kNearly = 3, kImportant = 11;
    // The global definitions name the file with what can be said
    const uint32_t globals = Load32(kGameGlobalsTag);
    uint32_t lines = 0;
    if (globals != 0 && int32_t(Load32(globals + 200)) > 0 && Load32(Load32(globals + 204) + 120) != kNone)
        lines = TagData(Load32(Load32(globals + 204) + 120));
    // Would the other one begin while the first still speaks?
    const int32_t begins = int32_t(Load32(said + 20)), othersBegin = int32_t(Load32(other + 20)),
                  ends = int32_t(SignedShort(said + 28) + uint32_t(begins));
    if (othersBegin < begins || othersBegin >= ends)
        return said;
    // Do both begin at almost the same time?
    const bool together = int32_t(uint32_t(othersBegin) - uint32_t(begins)) < kNearly;
    const bool flag = Load8(said + 72) != 0;
    const int32_t importance = Short(said + 34), othersImportance = Short(other + 34);
    // The same person says something again, and it isn't important: that can wait in any case
    if (!flag || Load32(said + 4) != Load32(other + 4) || othersImportance >= kImportant)
    {
        // A kind of line with a rank as high as this never waits
        const uint32_t kind = SignedShort(Load32(lines + 20) + SignedShort(other + 2) * kLineBytes + 6);
        if (Short(kDialoguePriorities + kind * kKindBytes) >= importance)
            return said;
        // The other one is more important, or as important and has something at +76 that the first one hasn't
        const bool goesFirst =
            othersImportance > importance || (othersImportance == importance && Load32(other + 76) != kNone && Load32(said + 76) == kNone);
        if (!flag && together && goesFirst)
            return said;
    }
    Store32(other + 20, ends);
    return said;
})

// Prepares the state of a creature in a flock.
//   In:  r3 flock; r4 state {+0 .., +14 its number, +16 the place where it begins, +24, +56 a direction}; r5 number; f1 a number
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8255AFE8, behavior_order_state_initialize, {
    const uint32_t flockId = ctx.r3.u32, state = ctx.r4.u32, number = ctx.r5.u32;
    constexpr uint32_t kFlockKindBytes = 72;
    ppc::FlushModeOff flushModeOff(ctx);
    Store16(state + 14, number);
    StoreFloat(state + 24, ctx.f1.f64);
    // Nothing else is known or decided yet: NONE for things, 0 for times
    Store32(state, kNone);
    Store16(state + 16, kNone);
    Store8(state + 8, 0);
    Store8(state + 9, 0);
    Store16(state + 12, 0);
    Store8(state + 11, 0);
    Store16(state + 18, 0);
    Store16(state + 36, kNone);
    Store32(state + 28, kNone);
    Store32(state + 32, kNone);
    // (What the 1 at +10 switches on isn't known)
    Store8(state + 10, 1);
    Store16(state + 42, 0);
    Store16(state + 40, kNone);
    Copy(state + 56, kZeroVector, 12);
    // The level says for each flock where its creatures can begin {+10 flags, +28 how many places}: take one at random
    const uint32_t which = SignedShort(TlsElement(ctx, tls::kFlocks, flockId, kFlockBytes) + 2);
    const uint32_t kind = Load32(Load32(kScenario) + 1552) + which * kFlockKindBytes;
    if (int32_t(Load32(kind + 28)) > 0)
        Store16(state + 16, NextRandomBelow(Seed(ctx), int16_t(Load32(kind + 28))));
    if ((Load16(kind + 10) & 8) != 0)
        Store8(state + 11, 1);
    return flockId;
})

// Takes a creature out of its flock.
//   In:  r3 flock {+8 first creature, +12 how many}; r4 object {+368 how many parts for flocks: 0 or 1, +374 where that part is {flock, next
//          creature}}
//   Out: r3 = 1, or 0 when it isn't in it
// (name unconfirmed)
H3_REPLACE_INT(8255BAE8, flock_remove_object, {
    const uint32_t flockId = ctx.r3.u32, wanted = ctx.r4.u32;
    const uint32_t flock = TlsElement(ctx, tls::kFlocks, flockId, kFlockBytes);
    // The creatures form a list. "link" is where the handle of the next one stands
    uint32_t link = flock + 8;
    while (Load32(link) != kNone)
    {
        const uint32_t creature = Load32(link), data = Data(ctx, creature);
        const uint32_t part = Load32(data + 368) == 1 ? data + SignedShort(data + 374) : 0;
        if (creature == wanted)
        {
            // Found: let the one before point to the next
            Store32(link, Load32(part + 4));
            Store32(part, kNone);
            Store16(flock + 12, Load16(flock + 12) - 1);
            return 1;
        }
        link = part + 4;
    }
    return 0;
})

// Begins to look around after a fight, for 10 to 15 seconds.
//   In:  r3 actor {+1116, +1196 its target}; r4 the behavior's state {+36 its last target, +40 how long already, +42 how long at most, in
//          ticks, +44 and +47 ..}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "postcombat")
H3_REPLACE_INT(82539530, behavior_postcombat_begin, {
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = Actor(ctx, actorId);
    Store16(state + 40, 0);
    Store8(state + 44, 0);
    Store8(state + 47, 0);
    Store32(state + 36, Load32(actor + 1196));
    // 10 seconds and a random part of 5 more, as ticks, rounded to the nearest
    const double seconds = Single(NextRandomUnit(Seed(ctx)) * Real(kRealFive) + Real(kRealTen));
    const double ticksPerSecond = ToReal(SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
    const uint32_t ticks = ToWhole(Single(ticksPerSecond * seconds + Real(kHalf)));
    Store16(state + 42, ticks);
    Store32(actor + 1116, 0);
    // The original leaves these numbers on the stack; so do we
    const uint32_t stack = ctx.r1.u32 - 32;
    Store32(stack, ticks);
    Store32(stack + 4, Load32(Seed(ctx)) >> 16);
    Store64(stack + 8, uint64_t(int64_t(Short(TlsSlot(ctx, tls::kGameTimeGlobals) + 4))));
    return 1;
})

// Decides where an actor looks: at its target if it follows that closely, else it turns the head to one of the others. In both cases
// it may lower its weapon, even in a fight.
//   In:  r3 actor {+1196 its target, +1536 how much its head turns, +1540 at what, +1544 at which one, +1662 it may lower its weapon}; r5 ten others
//        nearby (12
//          bytes each, +4 actor)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82542F90, actor_firing_mode_choose, {
    const uint32_t actorId = ctx.r3.u32, others = ctx.r5.u32;
    constexpr uint32_t kOthers = 10, kOtherBytes = 12;
    const uint32_t actor = Actor(ctx, actorId);
    Store8(actor + 1662, 1);
    // Does it keep an eye on its target {+116 flags, +218 how long it has lost it}? Then that is the one
    const uint32_t tracking = Load32(TlsElement(ctx, tls::kPropReferences, Load32(actor + 1196), kReferenceBytes) + 20);
    if (tracking != kNone)
    {
        const uint32_t data = TlsElement(ctx, tls::kTrackings, tracking, kTrackingBytes);
        if (data != 0 && data + 116 != 0 && Short(data + 218) <= 0 && (Load16(data + 116) & 0x40) == 0)
        {
            LookAt(actor, kAimsAndTurns, kEnemy);
            return actorId;
        }
    }
    // Else the last of the others that isn't this actor itself: turn the head to their body
    uint32_t body = kNone;
    for (uint32_t i = 0; i < kOthers; i++)
    {
        const uint32_t other = Load32(others + i * kOtherBytes + 4);
        if (other != kNone && other != actorId)
            body = Load32(Actor(ctx, other) + 20);
    }
    if (body != kNone)
    {
        Store16(actor + 1536, kAims);
        Store32(actor + 1540, kObject);
        Store32(actor + 1544, body);
    }
    return actorId;
})

// Gives points to the places where an actor could stand: 20 for one at the right distance to the target, fewer if it is too far.
//   In:  r4 state {+1924 least, +1928 greatest distance, 0 for any}; r5 how many; r6 places (136 bytes each) {+40 and +44 two distances, +76
//          it still counts, +88 its points}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8255F1B8, firing_positions_band_score, {
    const uint32_t state = ctx.r4.u32, howMany = ctx.r5.u32, places = ctx.r6.u32;
    constexpr uint32_t kPlaceBytes = 136;
    ppc::FlushModeOff flushModeOff(ctx);
    for (int32_t i = 0; i < int16_t(howMany); i++)
    {
        // This one is out already
        const uint32_t place = places + uint32_t(i) * kPlaceBytes;
        if (Load8(place + 76) == 0)
            continue;
        // Too near. (The original leaves both limits on the stack; so do we)
        const double distance = Real(place + 40), least = ToReal(Load32(state + 1924)), most = ToReal(Load32(state + 1928));
        Store64(ctx.r1.u32 - 16, uint64_t(int64_t(int32_t(Load32(state + 1924)))));
        if (distance < least || Real(place + 44) < least)
            continue;
        Store64(ctx.r1.u32 - 8, uint64_t(int64_t(int32_t(Load32(state + 1928)))));
        // Too far: one point less for each unit, down to 0
        double points = Real(kRealTwenty);
        if (most > Real(kZero) && !(distance < most))
        {
            points = Single(Single(most + points) - distance);
            points = points > Real(kZero) ? points : Real(kZero);
        }
        StoreFloat(place + 88, Single(points + Real(place + 88)));
    }
    return ctx.r3.u32;
})

namespace
{
    // Goes through a list whose entries begin with a word, until that is the right one. Gives the entry's address, or 0
    uint32_t Find(uint32_t list, uint32_t count, uint32_t bytes, uint32_t word)
    {
        // The number is one of 16 bits, as in the original
        for (int32_t i = 0; i < int32_t(count); i = int16_t(i + 1))
        {
            if (Load32(list + uint32_t(i) * bytes) == word)
                return list + uint32_t(i) * bytes;
        }
        return 0;
    }
}

// Looks something up in a table of the level with two words: first the entry, then a part of it.
//   In:  r3 first word; r4 second word, 0 or NONE for the first part; r5 where to put a number
//   Out: r3 = address of the part, or 0
// (name unconfirmed)
H3_REPLACE_INT(82567CC0, scenario_table_entry_find, {
    const uint32_t word = ctx.r3.u32, partsWord = ctx.r4.u32, number = ctx.r5.u32;
    constexpr uint32_t kEntryBytes = 20, kPartBytes = 24;
    // Only the first such file of the level counts
    const uint32_t level = Load32(kScenario);
    if (int32_t(Load32(level + 1636)) <= 0 || Load32(Load32(level + 1640) + 12) == kNone)
        return 0;
    // Its entries {word, how many parts, the parts, .., +16 a number}
    const uint32_t table = TagData(Load32(Load32(level + 1640) + 12)), entry = Find(Load32(table + 4), Load32(table), kEntryBytes, word);
    if (entry == 0)
        return 0;
    Store32(number, Load32(entry + 16));
    if (int32_t(Load32(entry + 4)) <= 0)
        return 0;
    // Its parts {word, .., +20 a number instead of the entry's, 0 or NONE: it has none}
    const bool isFirst = partsWord == kNone || partsWord == 0;
    const uint32_t part = isFirst ? Load32(entry + 8) : Find(Load32(entry + 8), Load32(entry + 4), kPartBytes, partsWord);
    if (part != 0 && Load32(part + 20) != 0 && Load32(part + 20) != kNone)
        Store32(number, Load32(part + 20));
    return part;
})
