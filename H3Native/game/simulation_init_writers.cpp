// Functions that fill a record with its usual values, before somebody puts the real ones in.
//
// The most important one here is an actor's "destination" (96 bytes and more): where it wants to go. Its first number says
// what kind of goal it is: 1 a point in the map of ways, 2 a point in the world, 3 a firing position, 4 somebody the actor
// knows of.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/character_names.h"
#include "types/motor_names.h"
#include "types/string_names.h"
#include "types/variables_ai.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"

#include <cstdint>
#include <initializer_list>

namespace motor_tasks = h3::native::motor_tasks;
namespace characters = h3::native::characters;  // the kinds of characters

namespace actions = h3::native::actions;

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kForwardVector = 0x8203AACC;  // (1, 0, 0): forward
    constexpr uint32_t kUpVector = 0x8203AAE4;  // (0, 0, 1): up
    constexpr uint32_t kDownVector = 0x8203AB18;  // (0, 0, -1): down
    constexpr uint32_t kBlendSeconds = 0x8202AEE0;  // 0.2666667, 8 ticks
}

// Writes down the wish for a unit's motor to get ready for a long jump: the moment when it bends its knees. See types/motor_names.h.
//   In:  r3 where to put the wish {+0 1 for "there is one", +4 task, +8 action, +12 how the unit holds itself, +16 animation, +20 a number of
//          seconds, probably, +24 whether there is a direction, +28 the direction}; r5 how it holds itself (a name's number); r8 the direction, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82102B18, motor_wish_leap_anticipation, {
    const uint32_t wish = ctx.r3.u32, stance = ctx.r5.u32, direction = ctx.r8.u32;
    constexpr uint32_t kAnticipate = 871;  // number of the name "anticipate"
    Store32(wish + 4, motor_tasks::kBipedLeapAnticipation);
    Store32(wish + 8, actions::kLeapAnticipation);
    Store32(wish + 12, stance);
    Store32(wish + 16, kAnticipate);
    Store32(wish + 20, Load32(kBlendSeconds));
    // The direction is only copied when there is one
    Store8(wish + 24, direction != 0 ? 1 : 0);
    if (direction != 0)
        Copy(wish + 28, direction, 12);
    Store8(wish, 1);
    return wish;
})

// Fills a record about an actor's look at the world around it with its usual values: nothing found.
//   In:  r3 record {+0 object or actor, +40 direction, +68 and +72 another object, +76 direction and +88 its reference frame, +92 one more,
//          +100 to +110 yes or no, one byte each}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82120098, actor_surroundings_initialize, {
    const uint32_t record = ctx.r3.u32;
    // Nobody and nothing
    for (uint32_t offset : {0u, 68u, 72u, 88u, 92u})
        Store32(record + offset, kNone);
    Store32(record + 96, 0);
    // Both directions are 0, 0, 0
    Copy(record + 40, kZeroVector, 12);
    Copy(record + 76, kZeroVector, 12);
    // All answers are "no", but for the second one
    for (uint32_t i = 100; i <= 110; i++)
        Store8(record + i, i == 101 ? 1 : 0);
    return record;
})

// Fills in the usual values of a destination: where an actor wants to go. There is none yet.
//   In:  r3 destination {+0 what kind it is, +2 flags, +4 to +20 the goal itself, +24 object, +28 to +40 distances, +44 a direction or place,
//          +68 place and +80 reference frame, +84 object, +88 direction and +100 its reference frame}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8211EAC8, destination_initialize, {
    const uint32_t destination = ctx.r3.u32;
    const uint32_t zero = Load32(kZero);
    // No goal
    Store16(destination, 0);
    Store16(destination + 2, 0);
    FillWords(destination + 4, 0, 5);
    Store32(destination + 24, kNone);
    // Nothing about how near is near enough: 0 for all distances
    FillWords(destination + 28, zero, 4);
    Copy(destination + 44, kZeroVector, 12);
    Store32(destination + 56, 0);
    Store8(destination + 60, 0);
    Store8(destination + 61, 0);
    Store16(destination + 62, 0);
    Store32(destination + 64, 0);
    // No place, and no object
    Copy(destination + 68, kZeroVector, 12);
    Store16(destination + 80, 0xFFFF);
    Store16(destination + 82, 0xFFFF);
    Store32(destination + 84, kNone);
    // Which way to look there: forward
    Copy(destination + 88, kForwardVector, 12);
    Store16(destination + 100, 0xFFFF);
    Store16(destination + 102, 0xFFFF);
    return destination;
})

// Fills in two places of an effect at the same point: one that looks down, one that looks up.
//   In:  r3 point; r4 where to put them (28 bytes each: {point, +12 direction, +24 name})
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82233C90, vector_pair_set_with_axes, {
    const uint32_t point = ctx.r3.u32, places = ctx.r4.u32;
    Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    // The names are those under which the effect's definition finds them
    Copy(places + 12, kDownVector, 12);
    Copy(places, point, 12);
    Store32(places + 24, names::kGravity);
    Copy(places + 40, kUpVector, 12);
    Copy(places + 28, point, 12);
    Store32(places + 52, names::kUp);
    return point;
})

namespace
{
    // What a destination is (its first number)
    constexpr uint32_t kIsPointOnWay = 1, kIsPoint = 2, kIsFiringPosition = 3, kIsSomebody = 4;
    constexpr uint32_t kDestinationOfActor = 1724;  // where in an actor's data its destination is

    // Lets an actor stop: no way to go, and no destination
    void ForgetWay(PPCContext& ctx, uint8_t* base, uint32_t actor)
    {
        Store8(actor + 1836, 0);
        Store32(actor + 1892, kNone);
        for (uint32_t offset : {1896u, 2012u, 2014u, 1828u})
            Store16(actor + offset, 0);
        Call(ctx, base, destination_initialize, actor + kDestinationOfActor);
    }
}

// Prepares reading a tag's data from disc into memory, in blocks of 64 KB, two at a time.
//   In:  r3 record; r4 passed on; r5 {where it begins on the disc, how much} (two numbers of 32 bits); r6 and r7 passed on
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8221AEC0, slot_table_initialize, {
    const uint32_t record = ctx.r3.u32, first = ctx.r4.u32, third = ctx.r6.u32, fourth = ctx.r7.u32;
    constexpr uint32_t kBlock = 0x10000, kMostBlocks = 2;
    // The blocks {+0 flags, +4 how many, +5 one bit for each, +12 the first: where it begins, how long it is, and one more word}
    const uint32_t blocks = record + 88, home = ctx.r1.u32 + 32;
    Store64(home, ctx.r5.u64);
    const uint32_t needed = (Load32(home + 4) + kBlock - 1) >> 16, count = needed < kMostBlocks ? needed : kMostBlocks;
    Store32(blocks, Load32(blocks) & 3);
    Store8(blocks + 6, 0);
    for (uint32_t i = 0; i < kMostBlocks; i++)
        FillWords(blocks + 12 + i * 12, 0, 2);
    // As many bits are on as there are blocks: 1 gives 1, and 2 gives 3
    Store8(blocks + 4, count);
    Store8(blocks + 5, (1u << count) - 1);
    // Each block gets where it begins and how long it is. The two go over the stack
    const uint32_t pair = ctx.r1.u32 - 32;
    for (uint32_t i = 0; i < count; i++)
    {
        Store32(pair, Load32(home) + i * kBlock);
        Store32(pair + 4, kBlock);
        Copy(blocks + 12 + i * 12, pair, 8);
    }
    // The rest: nothing is in use yet, and what the caller gave us
    FillWords(record + 120, 0, 3);
    Store32(record + 132, first);
    Store32(record + 136, third);
    Store32(record + 140, 0);  // four flags
    Store8(record + 144, fourth);
    return record;
})

// Begins a list of arguments: the first is known, all others are 0.
//   In:  r3 list; r4 the first; r7 to r10 are only put on the stack, as if there could be more of them
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822197A0, argument_list_initialize, {
    const uint32_t list = ctx.r3.u32, first = ctx.r4.u32;
    // For a function with any number of arguments the compiler stores them all
    const uint32_t home = ctx.r1.u32 + 48;
    Store64(home, ctx.r7.u64);
    Store64(home + 8, ctx.r8.u64);
    Store64(home + 16, ctx.r9.u64);
    Store64(home + 24, ctx.r10.u64);
    Store32(list, first);
    FillWords(list + 4, 0, 5);
    return list;
})

// Gives a small number of a record.
//   In:  r3 record {+12 the number}; r4 where to put it
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8213F6B0, record_get_byte_12, {
    const uint32_t record = ctx.r3.u32, out = ctx.r4.u32;
    Store8(out, Load8(record + 12));
    return 0;
})

// Fills in the surface on which an effect's particles appear: how it moves.
//   In:  r3 effect; r4 source {+8 which object, +104 physics body or 0: +8 and +36 how it moves}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8223B788, effect_geometry_sample_set_from_source, {
    const uint32_t effect = ctx.r3.u32, source = ctx.r4.u32;
    // The effect knows its place in the list of surfaces {+4 the effect, +8 object, +12 and +24 how it moves, +36 0}
    const uint32_t surface = TlsElement(ctx, tls::kEffectSamples, Load32(TlsElement(ctx, tls::kEffects, effect, 156) + 124), 40),
                   body = Load32(source + 104);
    Store32(surface + 4, effect);
    Store32(surface + 8, Load32(source + 8));
    if (body == 0)
    {
        // It doesn't move. (+12 stays as it is: nobody asks for it then, probably)
        Copy(surface + 24, kZeroVector, 12);
    }
    else
    {
        Copy(surface + 12, body + 8, 12);
        Copy(surface + 24, Load32(source + 104) + 36, 12);
    }
    Store32(surface + 36, Load32(kZero));
    return effect;
})

// Works out how far something in the loading screen or a film has come: seconds divided by how long it takes.
//   In:  r3 record {+0 how long, +20 where to put it, +24 1 when it is set}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82130E28, record_rate_from_ticks, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t record = ctx.r3.u32;
    constexpr uint32_t kFirstState = 3, kLastState = 15;
    // Only while a game is loaded
    const uint32_t state = Load32(kClipState);
    if (state < kFirstState || state > kLastState)
        return record;
    // How many ticks have gone by, and how long one is
    const uint32_t ticks = Load32(kClipBegin);
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(int32_t(ticks))));
    Store8(record + 24, 1);
    const double seconds = Single(Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * Single(double(int32_t(ticks)))), length = Real(record);
    // Never divide by 0
    StoreFloat(record + 20, length < Real(kAlmostNothing) ? Real(kZero) : Single(seconds / length));
    return record;
})

namespace
{
    namespace cseries = h3::native::cseries;
}

// Makes a firing position the destination.
//   In:  r3 destination; r4 firing position
//   Out: r3 = 1, or 0 when there is no such position
// (name unconfirmed)
H3_REPLACE_INT(8211EA28, firing_position_record_initialize, {
    const uint32_t destination = ctx.r3.u32, positionId = ctx.r4.u32;
    constexpr uint32_t kFlagA = 0x20, kFlagB = 0x40, kFlagC = 4;  // what they mean isn't known
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, destination_initialize, destination);
    const uint32_t position = Call(ctx, base, firing_position_get, positionId);
    if (position == 0)
        return 0;
    Store32(destination + 4, positionId);
    Store16(destination, kIsFiringPosition);
    // Some flags of the position become flags of the destination: A as it is; and without A and B the actor gets B and C
    const uint32_t flags = Load16(position + 16);
    if ((flags & kFlagA) != 0)
        Store16(destination + 2, Load16(destination + 2) | kFlagA);
    else if ((flags & kFlagB) == 0)
        Store16(destination + 2, Load16(destination + 2) | kFlagB | kFlagC);
    return 1;
})

// Makes somebody whom the actor knows of the destination.
//   In:  r3 destination; r4 prop reference {+12 prop, +16 object, +20 tracking or NONE}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(820BBF40, prop_reference_record_initialize, {
    const uint32_t destination = ctx.r3.u32, referenceId = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Does the actor follow them closely ("tracking")? Then it knows more than its group does ("prop")
    const uint32_t reference = TlsElement(ctx, tls::kPropReferences, referenceId, 60), tracking = Load32(reference + 20);
    const uint32_t known =
        tracking != kNone ? TlsElement(ctx, tls::kTrackings, tracking, 256) + 4 : TlsElement(ctx, tls::kProps, Load32(reference + 12), 196) + 84;
    Call(ctx, base, destination_initialize, destination);
    Store32(destination + 4, referenceId);
    Store16(destination, kIsSomebody);
    // In a vehicle that is the goal, else the one themself
    const uint32_t vehicle = Load32(known + 68);
    Store32(destination + 24, vehicle != kNone ? vehicle : Load32(reference + 16));
    return 1;
})

// Lets an actor stop: no way to go, and no destination.
//   In:  r3 actor
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82535068, actor_pending_record_reset, {
    const uint32_t actorId = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    ForgetWay(ctx, base, Actor(ctx, actorId));
    return 1;
})

// Begins to stand guard, and lets a marine decide at random between two ways.
//   In:  r3 actor {+4 what kind of character, +1488 firing position}; r4 the behavior's state {+39 which way, +42, +44 the firing position
//          before}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "guard")
H3_REPLACE_INT(82536800, behavior_guard_begin, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Remember the firing position it has now (two short numbers), and turn off one of its flags
    const uint32_t actor = Actor(ctx, actorId);
    Store16(state + 44, Load16(actor + 1488));
    Store16(state + 46, Load16(actor + 1490));
    Store8(actor + 1445, 0);
    ForgetWay(ctx, base, Actor(ctx, actorId));
    Store16(state + 42, 0);
    uint32_t way = 0;
    if (Load16(actor + 4) == characters::kMarine)
    {
        // A random number from 0 to 1. More than a half is "yes"
        const uint32_t random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16;
        Store64(frame.Address(0), random);
        way = Single(ToReal(random) * Real(kRandomToUnit)) > Real(kHalf) ? 1 : 0;
    }
    Store8(state + 39, way);
    return 1;
})

// Makes a point in the map of ways the destination.
//   In:  r3 destination; r4 point {place, reference frame}; r5 its sector {part of the level, number}
//   Out: r3 = 1, or 0 when there is no such sector now
// (name unconfirmed)
H3_REPLACE_INT(82515190, path_point_record_initialize, {
    const uint32_t destination = ctx.r3.u32, point = ctx.r4.u32, sector = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, destination_initialize, destination);
    // Is that part of the level loaded, has it a map of ways, and is the sector in it?
    if ((Call(ctx, base, pathfinding_sector_reference_valid, sector) & 0xFF) == 0)
        return 0;
    Store16(destination, kIsPointOnWay);
    Copy(destination + 4, point, 16);
    Store16(destination + 20, Load16(sector));
    Store16(destination + 22, Load16(sector + 2));
    return 1;
})

// Makes a point in the world the destination.
//   In:  r3 destination; r4 point {place, reference frame}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82515218, destination_record_set_point, {
    const uint32_t destination = ctx.r3.u32, point = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, destination_initialize, destination);
    Store16(destination, kIsPoint);
    Copy(destination + 4, point, 16);
    // It belongs to no sector of the map of ways
    Store16(destination + 20, 0xFFFF);
    Store16(destination + 22, 0xFFFF);
    return 1;
})

// Begins to go somewhere: forgets the old way first.
//   In:  r3 actor; r4 the behavior's state {+12 in which way it is told where to go}
//   Out: r3 = 1 when +12 is 1 (it has a place), else 0
// (name from the game's own list of behaviors: "go_to")
H3_REPLACE_INT(8252AC18, behavior_go_to_begin, {
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    ForgetWay(ctx, base, Actor(ctx, actorId));
    return Signed8(Load8(state + 12)) == 1 ? 1 : 0;
})
