// Times and states of an actor: how long it waits, where the data of its behaviors is, and which notes are out of date.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"

#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;
}

// Gives the direction that one of six flags means: up, down, left, right, forward or back.
//   In:  r3 flags, from 0x10 (up) to 0x200 (back); r4 where to put it (x, y, z)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8250B200, ai_direction_from_flags, {
    const uint32_t flags = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kMinusOne = 0x82032938, kUp = 0x10, kDirections = 6;
    ppc::FlushModeOff flushModeOff(ctx);
    // The first flag that is set counts. Two flags for each axis: first z, then y, then x; and first forward along it, then back
    for (uint32_t i = 0; i < kDirections; i++)
        if ((flags & kUp << i) != 0)
        {
            for (uint32_t axis = 0; axis < 3; axis++)
                StoreFloat(out + axis * 4, Real(axis != 2 - i / 2 ? kZero : i % 2 == 0 ? kOne : kMinusOne));
            break;
        }
    return flags;
})

// Gives at random how long an actor waits, by its character and how alert it is.
//   In:  r3 actor {+92 character, +770 how alert}; r5 1 the other times
//   Out: r3 = how many ticks
// (name unconfirmed)
H3_REPLACE_INT(82568ED0, actor_random_delay_ticks, {
    const uint32_t actorId = ctx.r3.u32, isOther = ctx.r5.u32;
    const uint32_t actor = Actor(ctx, actorId), clock = TlsSlot(ctx, tls::kGameTimeGlobals), stack = ctx.r1.u32 - 32;
    // 3 seconds, if nothing else is said. The original leaves its numbers on the stack; so do we
    const uint32_t usual = SignedShort(clock + 4) * 3;
    Store32(stack, usual);
    // A character can build on another one {+16}: go on until one has these times {+156 how many, +160 those}
    uint32_t character = Load32(actor + 92);
    while (character != kNone && int32_t(Load32(TagData(character) + 156)) <= 0)
        character = Load32(TagData(character) + 16);
    const uint32_t times = character != kNone ? Load32(TagData(character) + 160) : 0;
    if (times == 0)
        return usual;
    // Which of the four {least, most} is it?
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t pair = times + 48 + (Short(actor + 770) >= 2 ? 16 : 0) + (True(isOther) ? 8 : 0);
    const double least = Real(pair), range = Single(Real(pair + 4) - least);
    // A number from 0 to 1, and with that a time between the least and the most
    const uint32_t random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16, perSecond = SignedShort(clock + 4);
    Store64(stack + 8, random);
    Store64(stack + 16, uint64_t(int64_t(int32_t(perSecond))));
    const double seconds = Single(Single(ToReal(random) * Real(kRandomToUnit)) * range + least);
    // Seconds times ticks per second, plus a half to round to the nearest
    const uint32_t ticks = ToWhole(Single(seconds * ToReal(perSecond) + Real(kHalf)));
    Store32(stack, ticks);
    return ticks;
})

// Gives where the data of one of an actor's behaviors is. Behaviors are in each other (fight, take cover, throw a grenade), up to 8 deep, and
// their data follow each other: so a deeper one begins where the one above it ends.
//   In:  r3 address of the actor {+116 the data: each begins with the behavior's number, +628 where each begins}; r4 how deep
//   Out: r3 = address, or 0
// (name unconfirmed)
H3_REPLACE_INT(8252AB28, actor_behavior_state_at_depth, {
    const uint32_t actor = ctx.r3.u32;
    constexpr int32_t kDepths = 8;
    const int32_t depth = int32_t(Signed16(ctx.r4.u32));
    const uint32_t data = actor + 116, begins = actor + 628;
    if (depth == 0)
        Store16(begins, 0);
    else if (depth < kDepths)
    {
        // Which behavior is the one above, and how much data does it have? The table says that. The new one begins right behind it. (For numbers
        // below 0 there is no such one; the game shouldn't ask for these)
        const bool hasAbove = depth > 0;
        const uint32_t above = begins + uint32_t(depth) * 2 - 2, behavior = hasAbove ? SignedShort(data + SignedShort(above)) : kNone;
        Store16(begins + uint32_t(depth) * 2, (hasAbove ? Load16(above) : 0) + Load16(kBehaviorTable + 4 + behavior * 12));
    }
    return depth >= 0 && depth < kDepths ? data + SignedShort(begins + uint32_t(depth) * 2) : 0;
})

// Clears the notes of a group of actors that are out of date.
//   In:  r3 group ("clump", 264 bytes) {+104 ten notes: +0 which behavior, +8 what they do together, +12 until when}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820AC818, timed_entries_expire, {
    const uint32_t clumpId = ctx.r3.u32;
    constexpr uint32_t kClumpBytes = 264, kNotes = 10, kNoteBytes = 16, kJointBytes = 204;
    for (uint32_t i = 0; i < kNotes; i++)
    {
        const uint32_t note = TlsElement(ctx, tls::kClumps, clumpId, kClumpBytes) + 104 + i * kNoteBytes, jointId = Load32(note + 8),
                       end = Load32(note + 12);
        // It isn't used, it has no end, or that isn't over yet
        if (SignedShort(note) == kNone || jointId == kNone || end == kNone
            || int32_t(end) >= int32_t(Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12)))
            continue;
        // What they did together forgets it as well {+136}, and this place is empty again
        Store32(TlsElement(ctx, tls::kJointStates, jointId, kJointBytes) + 136, kNone);
        Store16(note, kNone);
        Store16(note + 2, kNone);
        Store32(note + 4, 0);
        Store32(note + 8, kNone);
        Store32(note + 12, 0);
    }
    return clumpId;
})
