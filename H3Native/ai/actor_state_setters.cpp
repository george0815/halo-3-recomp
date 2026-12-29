// Small functions that change an actor, a squad, or the record a running behavior keeps.
//
// An "actor" is the mind of a computer-controlled character (2700 bytes, TLS 92). A "behavior" is one thing it can be
// busy with; r4 is often the behavior's record. A "squad" (176 bytes, TLS 132) is a group with common orders.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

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
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kPropReferenceBytes = 60;
    constexpr uint32_t kSquadBytes = 176;

    constexpr uint32_t kRealTen = 0x82022850;  // 10.0
    constexpr uint32_t kRealFourFifths = 0x82022510;  // 0.8
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kScoreScale = 0x82001FC8;  // -8.0
    constexpr uint32_t kChanceScale = 0x82058740;  // -0.3333333
    constexpr uint32_t kSkippedPosition = 0x8272D278;  // "right where I am", as a place to shoot from
}

// Has an actor sleep: gives it the posture (+1572) 136.
//   In:  r3 actor
//   Out: r3 as it came
// (name from the game's own list of behaviors: "fall_sleep")
H3_REPLACE_INT(825482B0, behavior_fall_sleep_act, {
    Store32(Actor(ctx, ctx.r3.u32) + 1572, 136);
    return ctx.r3.u32;
})

// Ends a leap at the enemy: notes when that was (+724).
//   In:  r3 actor
//   Out: r3 as it came
// (name from the game's own list of behaviors: "melee_leaping_charge")
H3_REPLACE_INT(8252E270, behavior_melee_leaping_charge_end, {
    Store32(Actor(ctx, ctx.r3.u32) + 724, Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    return ctx.r3.u32;
})

// The same for the field at +720.
//   In:  r3 actor
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8252D500, actor_stamp_time_720, {
    Store32(Actor(ctx, ctx.r3.u32) + 720, Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    return ctx.r3.u32;
})

// Whether an actor goes on shooting at a dead enemy. There is one count for shooting and one for the way there.
//   In:  r3 actor {+1828 how it stands with its way}; r4 the behavior's state {+36 the dead one, +40 and +42 the counts}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "shoot_corpse")
H3_REPLACE_INT(825386D8, behavior_shoot_corpse_check, {
    const uint32_t state = ctx.r4.u32;
    // It is about nobody any more: stop at once, without counting
    if (Load32(state + 36) == kNone)
        return uint32_t(-1);
    // 2 is one kind of trying, with a count of its own; all others share the second one
    const uint32_t counter = state + (Load16(Actor(ctx, ctx.r3.u32) + 1828) == 2 ? 40 : 42);
    const int16_t left = int16_t(Load16(counter) - 1);
    Store16(counter, uint16_t(left));
    return uint32_t(left > 0 ? -2 : -1);
})

// Makes an actor give up its target in an attack that several do together, so that another can take it.
//   In:  r3 actor {+1196 target}; r5 shared state {+152 who has it now}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8253A2B8, actor_target_release, {
    const uint32_t state = ctx.r5.u32;
    const uint32_t references = Load32(TlsSlot(ctx, tls::kPropReferences) + kDataOffset);
    const uint32_t reference = Load32(Actor(ctx, ctx.r3.u32) + 1196);
    if (reference != kNone)
    {
        // Flag 8 of the target's tracking record says that it is given up
        const uint32_t entry = Load32(references + (reference & 0xFFFF) * kPropReferenceBytes + 20);
        if (entry != kNone)
        {
            const uint32_t element = Load32(TlsSlot(ctx, tls::kTrackings) + kDataOffset) + ((entry << 8) & 0x00FFFF00);
            if (element != 0 && element + 116 != 0)
                Store16(element + 116, uint16_t(Load16(element + 116) | 8));
        }
    }
    // If this actor has it now, nobody does any more
    const uint32_t held = Load32(state + 152);
    if (held == kNone)
        return ctx.r3.u32;
    if (Load32(references + (held & 0xFFFF) * kPropReferenceBytes + 8) == ctx.r3.u32)
        Store32(state + 152, kNone);
    return ctx.r3.u32;
})

// Ends the search for a lost enemy: the actor isn't searching (+831) and isn't following it with the others (+820) any more.
//   In:  r3 actor
//   Out: r3 as it came
// (name from the game's own list of behaviors: "search")
H3_REPLACE_INT(8253B338, behavior_search_end, {
    const uint32_t actor = Actor(ctx, ctx.r3.u32);
    Store8(actor + 831, 0);
    Store8(actor + 820, 0);
    return ctx.r3.u32;
})

// Turns flag 1 of an actor's byte at +835 on or off, and flag 2 off.
//   In:  r3 actor; r4 1 or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82505198, actor_flag_835_set, {
    const uint32_t actor = Actor(ctx, ctx.r3.u32);
    uint8_t flags = Load8(actor + 835);
    Store16(actor + 842, 0xFFFF);
    flags = (ctx.r4.u32 & 0xFF) != 0 ? uint8_t(flags | 1) : uint8_t(flags & ~1);
    // The original stores it twice
    Store8(actor + 835, flags);
    Store8(actor + 835, uint8_t(flags & ~2));
    return ctx.r3.u32;
})

// Starts a try of a behavior: one less is left, and the actor looks straight ahead.
//   In:  r3 actor; r4 record {+52 how many are left}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8253D888, actor_firing_mode_4_start, {
    const uint32_t actor = Actor(ctx, ctx.r3.u32);
    // One try less
    Store32(ctx.r4.u32 + 52, Load32(ctx.r4.u32 + 52) - 1);
    // Where to look: 4 = where it goes, as important as 2
    Store16(actor + 1512, 4);
    Store32(actor + 1516, 2);
    // Two marks for how it holds itself while it does that
    Store8(actor + 1628, 1);
    Store8(actor + 1629, 1);
    return ctx.r3.u32;
})

// Begins to get out of a place where the actor is stuck.
//   In:  r4 the behavior's state: three numbers are cleared
//   Out: r3 = 1
// (name from the game's own list of behaviors: "cure_isolation")
H3_REPLACE_INT(82547430, behavior_cure_isolation_begin, {
    StoreFloat(ctx.r4.u32 + 40, Real(kZero));
    Store32(ctx.r4.u32 + 36, 0);
    Store16(ctx.r4.u32 + 44, 0);
    return 1;
})

// Starts a behavior: clears one number of its record.
//   In:  r4 record
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8252BBF8, behavior_state_number_clear, {
    Store16(ctx.r4.u32 + 36, 0);
    return 1;
})

// Notes in a state that several actors share that one of them no longer leads it.
//   In:  r4 record {+36 the shared state (204 bytes)}; r5 who
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82541F98, joint_state_owner_release, {
    const uint32_t element = TlsElement(ctx, tls::kJointStates, Load32(ctx.r4.u32 + 36), 204);
    if (Load32(element + 144) == ctx.r5.u32)
        Store32(element + 144, kNone);
    return ctx.r3.u32;
})

// Decides by chance, but evens it out: after several "no" the next "yes" becomes more likely, and the other way
// round.
//   In:  r3 squad {+4 its correction}; f1 chance, 0 to 1
//   Out: r3 = 1 (yes) or 0
// (name unconfirmed)
H3_REPLACE_INT(8254D328, squad_chance_roll, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t squad = TlsElement(ctx, tls::kSquads, ctx.r3.u32, kSquadBytes);
    const uint32_t globals = TlsSlot(ctx, tls::kAiGlobals);
    const uint32_t seedAddress = TlsSlot(ctx, tls::kRandomState);
    const double chance = ctx.f1.f64;
    // There is a correction for all squads (AI globals, +28) and one for this one: use the larger
    double correction = Single(Real(globals + 28) * Real(kChanceScale));
    const double own = -Real(squad + 4);
    if (!(ppc::Abs(correction) > ppc::Abs(own)))
        correction = own;
    const double limit = Single(correction + chance);
    // The next random number; the game's own way to make them (see simulation_state_setters.cpp)
    const uint32_t seed = Load32(seedAddress) * 0x0019660Du + 0x3C6EF35Fu;
    Store32(seedAddress, seed);
    const uint32_t sp = ctx.r1.u32;
    Store32(sp - 16, 0);
    Store32(sp - 12, seed >> 16);
    // Its upper 16 bits, as a number from 0 to 1
    const double roll = Single(Single(double(seed >> 16)) * Real(kRandomToUnit));
    const uint32_t hit = roll < limit ? 1 : 0;
    const double before = Real(squad + 4);
    Store32(sp - 16, 0);
    Store32(sp - 12, hit);
    // Correct both: more than was expected lowers the next chance, less raises it
    const double change = Single(double(hit) - chance);
    StoreFloat(squad + 4, Single(before + change));
    StoreFloat(globals + 28, Single(Real(globals + 28) + change));
    return hit;
})

// Makes places to shoot from more or less attractive, for two special cases.
//   In:  r3 actor; r4 state {+1816, +1820 the first case}; r5 how many places; r6 the places (136 bytes each)
//   Out: r3 = the actor's data
// (name unconfirmed)
H3_REPLACE_INT(8255FCB0, firing_positions_score_adjust, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t state = ctx.r4.u32, positions = ctx.r6.u32, sp = ctx.r1.u32;
    const int32_t count = int16_t(ctx.r5.u32);
    // The original leaves a register on the stack
    Store64(sp - 8, ctx.r31.u64);
    const uint32_t actor = Actor(ctx, ctx.r3.u32);
    const double zero = Real(kZero), one = Real(kOne);
    // First case: the cost goes up the nearer the place is
    if (Load8(state + 1816) != 0 && Real(state + 1820) > zero)
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t position = positions + uint32_t(i) * 136;
            if (Load8(position + 76) == 0)
                continue;
            double distance = Real(position + 44), score = zero;
            if (distance < Real(kLargest))
            {
                // From 1 at no distance down to 0 at 4/5 of the range
                const double range = Single(Real(state + 1820) * Real(kRealFourFifths));
                double part = Single(one - Single(distance / range));
                part = part > zero ? (part < one ? part : one) : zero;
                score = Single(part * Real(kScoreScale));
            }
            StoreFloat(position + 92, Single(score + Real(position + 92)));
        }
    // Second case: the actor's object at +1456 is of type 3
    const uint32_t object = Load32(actor + 1456);
    if (object == kNone)
        return actor;
    const uint32_t header = ObjectEntry(ctx, object);
    if (Load8(header + 3) != 3)
        return actor;
    const double ten = Real(kRealTen);
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t position = positions + uint32_t(i) * 136;
        // Those with flag 0x8000 cost 10 more
        if (Load8(position + 76) == 0 || (Load16(position + 6) & 0x8000) == 0 ||
            Load32(position + 4) == Load32(kSkippedPosition))
            continue;
        double score = Real(position + 88);
        StoreFloat(position + 88, Single(score + ten));
    }
    return actor;
})

// Finds the point on a line that is nearest to another point, but not too close to the line's ends.
//   In:  r3 line {+84 direction, +96 start, +108 length}; r4 point; f1 how far from the ends; r6 where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82529F10, segment_point_nearest_inset, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t record = ctx.r3.u32, point = ctx.r4.u32, out = ctx.r6.u32;
    const double zero = Real(kZero), length = Real(record + 108), inset = ctx.f1.f64;
    // The line has no length: take its start
    if (!(length > zero))
    {
        Copy(out, record + 96, 12);
        return 1;
    }
    // From the start to the point
    const double dy = Single(Real(point + 4) - Real(record + 100));
    const double dx = Single(Real(point + 0) - Real(record + 96));
    const double dz = Single(Real(point + 8) - Real(record + 104));
    // The dot product with the direction says how far along the line it is
    double t = Single(Real(record + 88) * dy);
    t = Single(Real(record + 92) * dz + t);
    t = Single(Real(record + 84) * dx + t);
    // Each clamp as the original: max(t, low) against the high end first.
    auto clamp = [&](double low, double high) {
        const double raised = t > low ? t : low;
        if (!(raised < high))
            t = high;
        else if (!(t > low))
            t = low;
    };
    clamp(zero, length);
    // Keep away from the ends if the line is long enough for that
    if (length > Single(inset * Real(kRealTwo)))
        clamp(inset, Single(length - inset));
    else
        clamp(zero, length);
    // From the start, that far along the direction
    StoreFloat(out + 0, Single(Real(record + 84) * t + Real(record + 96)));
    StoreFloat(out + 4, Single(Real(record + 88) * t + Real(record + 100)));
    StoreFloat(out + 8, Single(Real(record + 92) * t + Real(record + 104)));
    return 1;
})
