// AI actors: timers, searches and reactions (docs/ROADMAP.md 6.4).
//
// When an actor reacts, how long it waits or searches, and what it says or looks at: random delays converted to
// ticks, and the start of the search, cover and morph behaviours.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/variables_ai.h"

#include <climits>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820C3870, actor_get_cover_properties);
H3_GAME_FUNCTION(820C4370, tick_part_of_second);
H3_GAME_FUNCTION(820CA4E0, team_difficulty_value_get);
H3_GAME_FUNCTION(820D2588, actor_get_search_properties);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(8221A048, game_difficulty_get_real_value);
H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);

namespace
{
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    using namespace h3::native::helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;
}

// Gives the actor a random delay, stored in +2316 like actor_pick_search_delay's.
// A random time between the range's two limits, multiplied by a difficulty value for the actor's team
// (sub_820CA4E0, number 14), then converted from seconds to ticks.
//   In:  r3 actor handle; r5 range {+40 shortest, +44 longest, in seconds}
//   Out: actor +2316 = the delay in ticks; r3 is what sub_820CA4E0 left there
// (name unconfirmed: what the delay is for isn't known)
H3_REPLACE_INT(8251CF68, actor_pick_reaction_delay, {
    // The game's random numbers come from one "seed": each number is worked out from the one before. So a film
    // that starts with the same seed gets the same numbers
    uint32_t range = ctx.r5.u32, seed = objects::TlsSlot(ctx, tls::kRandomState);
    GuestFrame frame(ctx, base, 48);
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700;
    // The next random number. This formula has to be exactly the game's
    uint32_t next = Load32(seed) * 1664525u + 1013904223u;
    double delay;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // The upper 16 bits times 1/65535 make a number from 0 to 1. That says where between the two limits we are
        double least = Real(range + 40), span = Single(Real(range + 44) - least);
        Store32(seed, next);
        double unit = Single(Single(double(next >> 16)) * Real(0x82000B34));  // 1 / 65535
        delay = Single(unit * span + least);
    }
    // Harder difficulties have a different factor
    uint32_t team = uint32_t(int32_t(int16_t(Load16(actor + 32))));
    uint32_t result = Call(ctx, base, team_difficulty_value_get, 14u, team);
    // (Do the maths as the game's normal code does: keep very small numbers instead of making them 0)
    ppc::FlushModeOff flushModeOff(ctx);
    // From seconds to ticks: times the ticks a second has, plus a half to round to the nearest
    double seconds = Single(ctx.f1.f64 * delay);
    double count = Single(double(int16_t(Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4))));
    int32_t ticks = ppc::Fctiwz(Single(count * seconds + Real(kHalf)));
    // The original leaves the number on the stack before it stores it
    Store32(frame.Address(0), uint32_t(ticks));
    Store16(actor + 2316, uint32_t(ticks));
    return result;
})

// Begins the search for a lost enemy, with a time limit of random length.
// The length comes from the character's search properties (sub_820D2588), or is 8 seconds without any.
//   In:  r3 actor; r4 the behavior's state
//   Out: r3 = 1; state +36 = length in ticks, +40 = the time now, +44 = NONE; actor +831 and +1445 = 1, +821 = 0, and +820 = 1
//        when the whole group may follow the enemy (pursuit_sync is allowed)
// (name from the game's own list of behaviors: "search")
H3_REPLACE_INT(8253B1D0, behavior_search_begin, {
    uint32_t handle = ctx.r3.u32, timer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (handle & 0xFFFF) * 2700;
    // How long this kind of character searches; 8 seconds if its tag doesn't say
    uint32_t range = Call(ctx, base, actor_get_search_properties, handle);
    double length = Real(0x82026480);  // 8.0
    int32_t ticks;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        if (range != 0)
        {
            // A random time between the two limits
            double least = Real(range + 4), span = Single(Real(range + 8) - least);
            length = Single(NextRandom(ctx) * span + least);
        }
        // From seconds to ticks, rounded to the nearest
        double count = Single(double(int16_t(Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4))));
        ticks = ppc::Fctiwz(Single(count * length + Real(kHalf)));
    }
    // The original leaves the number on the stack before it stores it
    Store32(frame.Address(0), uint32_t(ticks));
    Store16(timer + 36, uint32_t(ticks));
    // Start now
    uint32_t now = Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12);
    Store32(timer + 44, kNone);
    uint32_t wanted = Load32(kBehaviorRound);  // "no behavior"
    Store32(timer + 40, now);
    Store8(actor + 831, 1);
    // Is pursuit_sync (behavior 59) allowed? Its entry in the table is at 59 * 12 = 708
    // The table of the AI's behaviors, 12 bytes for each: +0 where its description is
    uint32_t game = Load32(kBehaviorTable + behaviors::kPursuitSync * 12);
    uint32_t on = 0;
    // It needs a real definition...
    if (Load32(game + 8) != wanted)
    {
        // ... with all flags that are wanted now, and its bit in the set of behaviours that are switched on (bit 59
        // is bit 27 of the second word)
        uint32_t mask = Load32(kBehaviorMask);  // which behaviors are allowed: a bit for each
        if ((Load32(game + 4) & mask) == mask && ((Load32(kBehaviorsAllowed + 4) >> 27) & 1) != 0)  // which behaviors are switched on
            on = 1;
    }
    // Then note it all in the actor
    Store8(actor + 820, on);
    Store8(actor + 1445, 1);
    Store8(actor + 821, 0);
    return 1;
})

// Gives an actor that isn't busy a random delay, stored in +2316. Busy means +1639 is set, or the actor is in state 1
// (+2342) and its prop reference (what it knows about a target) has +28 of 3 or more. The delay is a random time in
// the range, multiplied by a difficulty value (sub_8221A048, number 13), in ticks.
//   In:  r3 actor handle; r4 range {+80 shortest, +84 longest, in seconds}, or 0
//   Out: actor +2316 = the delay, or 0 when busy or without a range; r3 = 1 when not busy
// (name unconfirmed: what the delay is for isn't known)
H3_REPLACE_INT(8251D068, actor_pick_search_delay, {
    uint32_t range = ctx.r4.u32;
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700;
    // One reason to be busy is a flag...
    uint32_t busy = Load8(actor + 1639);
    // ... the other is something it knows well (+28 of 3 or more means it sees it)
    if (Load16(actor + 2342) == 1)
    {
        uint32_t propRef = Load32(objects::TlsSlot(ctx, tls::kPropReferences) + 68) + (Load32(actor + 2344) & 0xFFFF) * 60;
        if (int8_t(Load8(propRef + 28)) >= 3)
            busy = 1;
    }
    busy &= 0xFF;
    // No delay
    if (busy != 0 || range == 0)
    {
        Store16(actor + 2316, 0);
        return busy == 0 ? 1u : 0u;
    }
    GuestFrame frame(ctx, base, 16);
    double delay;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // A random time between the two limits
        double least = Real(range + 80), span = Single(Real(range + 84) - least);
        delay = Single(NextRandom(ctx) * span + least);
    }
    // In the campaign (1) use the difficulty that is being played, elsewhere normal (1)
    uint32_t game = objects::TlsSlot(ctx, tls::kGameGlobals);
    uint32_t team = Load32(game + 16) == 1 ? uint32_t(int32_t(int16_t(Load16(game + 332)))) : 1u;
    Call(ctx, base, game_difficulty_get_real_value, 13u, uint32_t(int32_t(int16_t(team))));
    int32_t ticks;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // From seconds to ticks, rounded to the nearest
        double seconds = Single(ctx.f1.f64 * delay);
        double count = Single(double(int16_t(Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4))));
        ticks = ppc::Fctiwz(Single(seconds * count + Real(kHalf)));
    }
    // The original leaves the number on the stack before it stores it
    Store32(frame.Address(0), uint32_t(ticks));
    Store16(actor + 2316, uint32_t(ticks));
    return 1;
})

// Begins to go around the enemy. A flood creature that can change its form (the three actor types 20 to 22) may do two more
// things then: after 5 seconds it changes (perimeter@timeout_morph, 39), and with some luck (sub_82518ED8 +160) it spits out small
// ones (perimeter@infection_spew, 40), the first after 1 to 2 seconds. Both only when they are switched on.
//   In:  r3 actor; r4 the behavior's state
//   Out: r3 = 1; state +36 = ticks until it changes, +38 = until it spits, +42 = whether it does, +40 = 0; no way to go any more
// (name from the game's own list of behaviors: "perimeter")
H3_REPLACE_INT(82548FC0, behavior_perimeter_begin, {
    uint32_t handle = ctx.r3.u32, search = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (handle & 0xFFFF) * 2700;
    // The type of actor. & 63 is what the CPU does with a shift of 64 bits
    uint32_t kind = uint32_t(int32_t(int16_t(Load16(actor + 4)))) & 63;
    double half = Real(kHalf), unit = Real(0x82000B34);  // 1 / 65535
    // The next random number, 0 to 65535 (see actor_pick_reaction_delay)
    auto Random = [&]() {
        uint32_t seed = objects::TlsSlot(ctx, tls::kRandomState), next = Load32(seed) * 1664525u + 1013904223u;
        Store32(seed, next);
        return Single(double(next >> 16));
    };
    // How many ticks a second has
    auto Count = [&]() { return Single(double(int16_t(Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4)))); };
    // 0x00700000 has bits 20, 21 and 22 on: only those three types
    if (kind < 32 && ((1u << kind) & 0x00700000u) != 0)
    {
        // The set of behaviours that are switched on, 32 to a word: behaviour 39 is bit 7 of the second one
        uint32_t switchedOn = Load32(kBehaviorsAllowed + 4);
        if ((switchedOn >> 7) & 1)
        {
            int32_t ticks;
            {
                ppc::FlushModeOff flushModeOff(ctx);
                // 5 seconds in ticks, rounded to the nearest
                ticks = ppc::Fctiwz(Single(Count() * Real(0x82024264) + half));  // + 8296: 5
            }
            Store32(frame.Address(0), uint32_t(ticks));
            Store16(search + 36, uint32_t(ticks));
            switchedOn = Load32(kBehaviorsAllowed + 4);
        }
        // And behaviour 40 is bit 8
        if ((switchedOn >> 8) & 1)
        {
            uint32_t chance = Call(ctx, base, character_get_morph_properties, Load32(actor + 92));
            uint32_t roll = 0;
            if (chance != 0)
            {
                ppc::FlushModeOff flushModeOff(ctx);
                // Roll the dice: a number from 0 to 1 has to be below the chance in the tag
                roll = Single(Random() * unit) < Real(chance + 160) ? 1u : 0u;
            }
            Store8(search + 42, roll);
            if (roll != 0)
            {
                int32_t ticks;
                {
                    ppc::FlushModeOff flushModeOff(ctx);
                    // 1 to 2 seconds in ticks
                    double length = Single(Random() * unit + Real(kOne));
                    ticks = ppc::Fctiwz(Single(length * Count() + half));
                }
                Store32(frame.Address(0), uint32_t(ticks));
                Store16(search + 38, uint32_t(ticks));
            }
        }
    }
    // Forget the way the actor was going
    actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (handle & 0xFFFF) * 2700;
    Store8(actor + 1836, 0);
    Store32(actor + 1892, 0xFFFFFFFF);
    Store16(actor + 1896, 0);
    Store16(actor + 2012, 0);
    Store16(actor + 2014, 0);
    Store16(actor + 1828, 0);
    Call(ctx, base, destination_initialize, actor + 1724);
    Store16(search + 40, 0);
    return 1;
})

// Starts or continues the actor's stay in cover.
// The first time (+36 bit 0 clear) it picks a random duration from the character's cover properties
// (sub_820C3870) and clears the actor's path. A negative duration sets flag 0x20 ("no limit", it seems)
// instead of being copied to +38.
//   In:  r3 actor handle; r4 behaviour state {+36 flags, +38 / +46 duration in ticks, +40, +44}
//   Out: state flag 0x40 off, +44 = 0, and flag 0x100 on when the actor has a prop reference (+1196) and its +1212 is
//        more than half a second; actor +842 = NONE, the low two bits of +835 off; r3 = 1
// (name from the game's own list of behaviors: "cover")
H3_REPLACE_INT(82530AE8, behavior_cover_begin, {
    uint32_t handle = ctx.r3.u32, search = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // How long this kind of character stays in cover
    uint32_t range = Call(ctx, base, actor_get_cover_properties, handle);
    double half = Real(kHalf);
    // The first time only
    if ((Load16(search + 36) & 1) == 0)
    {
        double least = Real(range + 4), length;
        int32_t ticks;
        {
            ppc::FlushModeOff flushModeOff(ctx);
            // A random time between the two limits (see actor_pick_reaction_delay)
            double span = Single(Real(range + 8) - least);
            uint32_t seed = objects::TlsSlot(ctx, tls::kRandomState), next = Load32(seed) * 1664525u + 1013904223u;
            Store32(seed, next);
            Store16(search + 40, 0);
            // Turn off the lowest five flags (0x1F) and 0x80, then turn on 1 and 2
            uint32_t flags = uint32_t(int32_t(int16_t(Load16(search + 36))));
            flags = (flags & ~0x9Fu) | 3;
            Store16(search + 36, flags);
            // From seconds to ticks, rounded to the nearest
            double unit = Single(Single(double(next >> 16)) * Real(0x82000B34));  // 1 / 65535
            length = Single(unit * span + least);
            double count = Single(double(int16_t(Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4))));
            ticks = ppc::Fctiwz(Single(count * length + half));
        }
        Store32(frame.Address(0), uint32_t(ticks));
        Store16(search + 46, uint32_t(ticks));
        // Forget the way the actor was going
        uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (handle & 0xFFFF) * 2700;
        Store8(actor + 1836, 0);
        Store32(actor + 1892, 0xFFFFFFFF);
        Store16(actor + 1896, 0);
        Store16(actor + 2012, 0);
        Store16(actor + 2014, 0);
        Store16(actor + 1828, 0);
        Call(ctx, base, destination_initialize, actor + 1724);
        uint32_t flags = Load16(search + 36);
        // Less than 0 means: no limit
        if (length < Real(kZero))
            flags |= 32;
        else
        {
            flags = uint32_t(int32_t(int16_t(flags))) & ~0x20u;
            Store16(search + 38, Load16(search + 46));
        }
        Store16(search + 36, flags);
    }
    // From here on: every time
    uint32_t flags = Load16(search + 36);
    Store16(search + 44, 0);
    Store16(search + 36, uint32_t(int32_t(int16_t(flags))) & ~0x40u);
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (handle & 0xFFFF) * 2700;
    // Turn off the lowest two bits (3)
    uint32_t bits = uint32_t(int32_t(int8_t(Load8(actor + 835))));
    Store16(actor + 842, 0xFFFF);
    Store8(actor + 835, bits & ~3u);
    // Is it half a second or more since something about its target (+1212)? Then turn on flag 0x100 (256)
    if (Load32(actor + 1196) == 0xFFFFFFFF)
        return 1;
    int32_t limit;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        limit = ppc::Fctiwz(Single((Single(double(int16_t(Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4))))) * half + half));
    }
    Store32(frame.Address(0), uint32_t(limit));
    if (int32_t(Load32(actor + 1212)) > limit)
        Store16(search + 36, Load16(search + 36) | 256);
    return 1;
})

// Begins to shoot at a dead enemy, for four seconds at most. The dead one is marked (+187 bit 0), so that only one does it.
//   In:  r3 actor {+1196 the enemy}; r4 the behavior's state {+36 the enemy, +40 4 seconds and +42 15 seconds in ticks, +44 = 0}
//   Out: r3 = 1; the actor has no way to go any more
// (name from the game's own list of behaviors: "shoot_corpse")
H3_REPLACE_INT(825385A0, behavior_shoot_corpse_begin, {
    uint32_t handle = ctx.r3.u32, path = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t actor = ActorOf(ctx, handle);
    // Go from the target (a prop reference) to the object it is about
    uint32_t squad = Load32(Load32(objects::TlsSlot(ctx, tls::kPropReferences) + 68) + (Load32(actor + 1196) & 0xFFFF) * 60 + 16);
    uint32_t object = Load32(Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((squad & 0xFFFF) << 4) + 12);
    // Turn on bit 0
    Store8(object + 187, Load8(object + 187) | 1);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // 15 and 4 seconds in ticks, rounded to the nearest
        uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        double count = Single(double(int16_t(Load16(time + 4)))), half = Real(0x8202A1A4 - 29668);
        int32_t first = ppc::Fctiwz(Single(count * Real(0x8202A1A4 - 30184) + half));
        Store32(frame.Address(0), uint32_t(first));
        Store16(path + 42, uint32_t(first));
        count = Single(double(int16_t(Load16(time + 4))));
        int32_t second = ppc::Fctiwz(Single(count * Real(0x8202A1A4) + half));  // 4.0
        Store32(frame.Address(0), uint32_t(second));
        Store16(path + 40, uint32_t(second));
    }
    // Remember which target this is for
    uint32_t owner = Load32(actor + 1196);
    Store8(path + 44, 0);
    Store32(path + 36, owner);
    // Forget the way the actor was going
    actor = ActorOf(ctx, handle);
    Store8(actor + 1836, 0);
    Store32(actor + 1892, kNone);
    Store16(actor + 1896, 0);
    Store16(actor + 2012, 0);
    Store16(actor + 2014, 0);
    Store16(actor + 1828, 0);
    Call(ctx, base, destination_initialize, actor + 1724);
    return 1;
})

// Puts the actor in one of 34 emotions or actions and starts its 0.2 second timer.
// The table at 0x820237B0 says what each kind is. Kinds of type 2 have variants (counted at 0x82897E20):
// a variant out of range becomes 0, and a kind with none is refused. Other kinds get variant -1.
//   In:  r3 actor handle; r4 kind (1 to 34); r5 variant; r6 and r7 stored as they are
//   Out: actor +1352 kind, +1354 variant, +1356 r6, +1358 r7; r3 = 1, or 0 when refused
// (name unconfirmed: "emotion" is a guess from how it is used)
H3_REPLACE_INT(82518CA8, actor_set_emotion, {
    uint32_t handle = ctx.r3.u32, kind = ctx.r4.u32, variant = ctx.r5.u32;
    int32_t index = int16_t(kind);
    uint32_t actor = ActorOf(ctx, handle);
    // There are 34 of them
    if (index <= 0 || index >= 35)
        return 0;
    // Type 2 has variants
    if (Load32(0x820237B0 + uint32_t(index) * 16) == 2)  // 0.0
    {
        // None at all: refuse
        int32_t variants = int16_t(Load16(kBehaviorChildCounts + uint32_t(index) * 2));  // how many entries each line of the table has
        if (variants <= 0)
            return 0;
        // A variant that doesn't exist becomes the first one
        int32_t wanted = int16_t(variant);
        if (wanted < 0 || wanted >= variants)
            variant = 0;
    }
    else
        variant = kNone;
    // Store what was asked for
    GuestFrame frame(ctx, base, 32);
    Store16(actor + 1352, kind);
    Store16(actor + 1354, variant);
    Store16(actor + 1356, ctx.r6.u32);
    Store8(actor + 1358, ctx.r7.u32);
    int32_t ticks;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // And start the timer, number 12 of the actor's timers
        ticks = SecondsToTicks(ctx, Real(0x8203385C));  // 0.2
    }
    Store32(frame.Address(0), uint32_t(ticks));
    Call(ctx, base, actor_key_slot_set, handle, 12u, uint32_t(int32_t(int16_t(ticks))), 3u);
    return 1;
})

// Fills in where the actor should look, and for how long.
// Refused when the target is the actor's own (+20) while it is busy with something (+904).
//   In:  r3 actor handle; r4 target object; r5 {+4 angle in degrees, +8 length}; r6 out record
//   Out: record +2 = 2 seconds in ticks, +6 = mode 1 (bits 5 to 7), +12 / +16 = the direction (cosine and sine of the
//        angle times the length); +8 = a third of a second in ticks, or 0 when the target needs no delay (actor +1720
//        bit 0, or the target moves fast along its facing) or the direction points backwards; r3 = 1, or 0 when
//        refused
// (name unconfirmed)
H3_REPLACE_INT(82566530, actor_set_look_target, {
    uint32_t target = ctx.r4.u32, range = ctx.r5.u32, out = ctx.r6.u32;
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700;
    // It can't look at itself while it is in a vehicle (+904)
    if (target == Load32(actor + 20) && Load32(actor + 904) != 0xFFFFFFFF)
        return 0;
    GuestFrame frame(ctx, base, 48);
    // Bits 5 to 7 (0xE0) are the mode: clear them and put in 1 (0x20)
    Store16(out + 6, (uint32_t(int32_t(int16_t(Load16(out + 6)))) & ~0xE0u) | 0x20u);
    double two = Real(0x820242D8), half = Real(kHalf);  // 2.0
    // Is there a reason not to wait?
    uint32_t facing;
    if (target == Load32(actor + 20))
        facing = Load32(actor + 1720) & 1;
    else
    {
        // Another object that isn't attached to anything: how fast does it move forward?
        uint32_t object = ObjectOf(ctx, target);
        facing = 0;
        if (Load32(object + 16) == 0xFFFFFFFF)
        {
            ppc::FlushModeOff flushModeOff(ctx);
            // The dot product of its velocity (+120) and where it faces (+96)
            double dot = Single(Real(object + 124) * Real(object + 100));
            dot = Single(Real(object + 128) * Real(object + 104) + dot);
            dot = Single(Real(object + 120) * Real(object + 96) + dot);
            facing = dot > two ? 1u : 0u;
        }
    }
    // A third of a second before, and 2 seconds of looking, both in ticks and rounded to the nearest
    int32_t delay = 0, hold;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        if ((facing & 0xFF) == 0)
            delay = ppc::Fctiwz(Single((Single(double(int16_t(Load16(time + 4))))) * Real(0x820340AC) + half));  // 0.33
        hold = ppc::Fctiwz(Single((Single(double(int16_t(Load16(time + 4))))) * two + half));
    }
    Store16(out + 8, uint32_t(delay));
    Store16(out + 2, uint32_t(hold));
    // From degrees to radians
    double scale = Real(0x82024FD4);  // + 10936
    {
        ppc::FlushModeOff flushModeOff(ctx);
        ctx.f1.f64 = Single(Real(range + 4) * scale);
    }
    // The cosine of the angle; the answer comes back in f1
    Call(ctx, base, math_cosine);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        StoreFloat(out + 12, Single(Real(range + 8) * Single(ctx.f1.f64)));
        ctx.f1.f64 = Single(Real(range + 4) * scale);
    }
    // And the sine
    Call(ctx, base, math_sine);
    ppc::FlushModeOff flushModeOff(ctx);
    double ahead = Real(out + 12);
    StoreFloat(out + 16, Single(Real(range + 8) * Single(ctx.f1.f64)));
    // Pointing backwards: don't wait
    if (ahead < Real(kZero))
        Store16(out + 8, 0);
    return 1;
})

// Whether an actor takes cover because it is in danger. Partly that is chance: the more danger (+1432), the more likely, between
// two limits that its character's cover properties (sub_820C3870) give.
//   In:  r3 actor; r4 the state of the cover behavior {+12 and +13 how, +16 which impulse it comes from}
//   Out: r3 = 66 (self_preservation, which leads to cover), or NONE
// (name from the game's own list of behaviors: "danger cover impulse")
H3_REPLACE_INT(820C3658, impulse_danger_cover, {
    uint32_t out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t actor = Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700;
    constexpr uint32_t kNone = 0xFFFFFFFF;
    // Two reasons not to
    if (Load8(actor + 834) != 0 || (Load8(actor + 835) & 1) != 0)
        return kNone;
    uint32_t propRefHandle = Load32(actor + 1196);
    if (propRefHandle == kNone)
        return kNone;
    // What the character's tag says about taking cover
    uint32_t range = Call(ctx, base, actor_get_cover_properties);
    if (range == 0)
        return kNone;
    // Three limits from the tag that the actor has to be inside
    double danger = Real(actor + 1432), least = Real(range + 24);
    if (danger < least || Real(actor + 1004) > Real(range + 16))
        return kNone;
    double distance = Real(actor + 1008);
    if (distance > Real(range + 12))
        return kNone;
    // Two more, about the target. The upper four bits of +30 are a number of their own; it has to be 1 or more
    uint32_t propRef = Load32(objects::TlsSlot(ctx, tls::kPropReferences) + 68) + (propRefHandle & 0xFFFF) * 60;
    if (Real(propRef + 52) < Real(range + 20) && int32_t((Load8(propRef + 30) << 24) & 0xF0000000u) >= 0x10000000)
        return kNone;
    // Is self_preservation (behavior 66) allowed? Its entry in the table is at 66 * 12 = 792
    // The table of the AI's behaviors, 12 bytes for each: +0 where its description is
    uint32_t game = Load32(kBehaviorTable + behaviors::kSelfPreservation * 12);
    if (Load32(game + 8) == Load32(kBehaviorRound))  // "no behavior"
        return kNone;
    // All flags that are wanted now, and its bit in the set of behaviours that are switched on (66 is bit 2 of the
    // third word)
    uint32_t mask = Load32(kBehaviorMask);  // which behaviors are allowed: a bit for each
    if ((Load32(game + 4) & mask) != mask || ((Load32(kBehaviorsAllowed + 8) >> 2) & 1) == 0)  // which behaviors are switched on
        return kNone;
    // How far is the value between the two limits? 0 at the lower, 1 at the upper
    double zero = Real(kZero), progress;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        double most = Real(range + 28);
        if (danger > most)
            progress = Real(kOne);
        else
        {
            double span = Single(most - least);
            progress = span > zero ? Single(Single(danger - least) / span) : zero;
        }
        // There are two pairs of chances. The second is for when there is a distance, and only if the tag filled it
        // in
        uint32_t pair = range + 32;
        if (distance > zero && (!(Real(range + 40) == zero) || !(Real(range + 44) == zero)))
            pair = range + 40;
        // The chance for this value, on the line between the pair's two numbers
        double from = Real(pair);
        ctx.f1.f64 = Single(Single(Real(pair + 4) - from) * progress + from);
    }
    // It is a chance per second, but we ask every tick: turn it into the chance per tick
    Call(ctx, base, tick_part_of_second);
    // Roll the dice: a random number from 0 to 1 (see actor_pick_reaction_delay)
    uint32_t seed = objects::TlsSlot(ctx, tls::kRandomState), next = Load32(seed) * 1664525u + 1013904223u;
    Store32(seed, next);
    double roll;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        roll = Single(Single(double(next >> 16)) * Real(0x82000B34));  // 1 / 65535
    }
    // Not this time
    if (!(roll < ctx.f1.f64))  // "Not a number" (NaN) has to go the same way here as on the console
        return kNone;
    // Yes. Note why: because of this impulse, number 72
    Store8(out + 12, 4);
    Store8(out + 13, 8);
    Store16(out + 16, behaviors::kDangerCoverImpulse);
    return behaviors::kSelfPreservation;
})
