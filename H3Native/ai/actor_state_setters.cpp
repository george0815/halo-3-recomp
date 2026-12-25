// Small functions that change an actor, a squad, or the record a running behavior keeps.
//
// An "actor" is the mind of a computer-controlled character (2700 bytes, TLS 92). A "behavior" is one thing it can be
// busy with; r4 is often the behavior's record. A "squad" (176 bytes, TLS 132) is a group with common orders.
//
// Some functions work with numbers that aren't valid (NaN, "not a number") differently than C++ would; when they see one,
// they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Load16;
    using objects::Load32;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kPropReferenceBytes = 60;
    constexpr uint32_t kSquadBytes = 176;
    constexpr uint32_t kRandomSeedSlot = 700;  // TLS: pointer to the game's random seed

    constexpr uint32_t kRealTen = 0x82022850;  // 10.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealFourFifths = 0x82022510;  // 0.8
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kScoreDistanceLimit = 0x82021694;  // the largest number there is
    constexpr uint32_t kScoreScale = 0x82001FC8;  // -8.0
    constexpr uint32_t kRandomScale = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kChanceScale = 0x82058740;  // -0.3333333
    constexpr uint32_t kSkippedPosition = 0x8272D278;  // "right where I am", as a place to shoot from

    uint32_t Actor(const PPCContext& ctx, uint32_t actor)
    {
        return Load32(objects::TlsSlot(ctx, tls::kActors) + kDataOffset) + (actor & 0xFFFF) * kActorBytes;
    }
}

// Has an actor sleep: gives it the posture (+1572) 136.
//   In:  r3 actor
//   Out: r3 as it came
// (name from the game's own list of behaviors: "fall_sleep")
H3_REPLACE_STORES(825482B0, behavior_fall_sleep_act, {
    stores.Store32(Actor(ctx, ctx.r3.u32) + 1572, 136);
    return ctx.r3.u32;
})

// Ends a leap at the enemy: notes when that was (+724).
//   In:  r3 actor
//   Out: r3 as it came
// (name from the game's own list of behaviors: "melee_leaping_charge")
H3_REPLACE_STORES(8252E270, behavior_melee_leaping_charge_end, {
    stores.Store32(Actor(ctx, ctx.r3.u32) + 724, Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    return ctx.r3.u32;
})

// The same for the field at +720.
//   In:  r3 actor
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8252D500, actor_stamp_time_720, {
    stores.Store32(Actor(ctx, ctx.r3.u32) + 720, Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    return ctx.r3.u32;
})

// Whether an actor goes on shooting at a dead enemy. There is one count for shooting and one for the way there.
//   In:  r3 actor {+1828 how it stands with its way}; r4 the behavior's state {+36 the dead one, +40 and +42 the counts}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "shoot_corpse")
H3_REPLACE_STORES(825386D8, behavior_shoot_corpse_check, {
    uint32_t state = ctx.r4.u32;
    // It is about nobody any more: stop at once, without counting
    if (Load32(state + 36) == kNone)
        return uint32_t(-1);
    // 2 is one kind of trying, with a count of its own; all others share the second one
    uint32_t counter = state + (Load16(Actor(ctx, ctx.r3.u32) + 1828) == 2 ? 40 : 42);
    int16_t left = int16_t(Load16(counter) - 1);
    stores.Store16(counter, uint16_t(left));
    return uint32_t(left > 0 ? -2 : -1);
})

// Makes an actor give up its target in an attack that several do together, so that another can take it.
//   In:  r3 actor {+1196 target}; r5 shared state {+152 who has it now}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8253A2B8, actor_target_release, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r5.u32;
    uint32_t references = Load32(objects::TlsSlot(ctx, tls::kPropReferences) + kDataOffset);
    uint32_t reference = Load32(Actor(ctx, ctx.r3.u32) + 1196);
    if (reference != kNone)
    {
        // Flag 8 of the target's tracking record says that it is given up
        uint32_t entry = Load32(references + (reference & 0xFFFF) * kPropReferenceBytes + 20);
        if (entry != kNone)
        {
            uint32_t element = Load32(objects::TlsSlot(ctx, 360) + kDataOffset) + ((entry << 8) & 0x00FFFF00);
            if (element != 0 && element + 116 != 0)
                memory.Store16(element + 116, uint16_t(memory.Load16(element + 116) | 8));
        }
    }
    // If this actor has it now, nobody does any more
    uint32_t held = memory.Load32(state + 152);
    if (held == kNone)
        return ctx.r3.u32;
    if (memory.Load32(references + (held & 0xFFFF) * kPropReferenceBytes + 8) == ctx.r3.u32)
        memory.Store32(state + 152, kNone);
    return ctx.r3.u32;
})

// Ends the search for a lost enemy: the actor isn't searching (+831) and isn't following it with the others (+820) any more.
//   In:  r3 actor
//   Out: r3 as it came
// (name from the game's own list of behaviors: "search")
H3_REPLACE_STORES(8253B338, behavior_search_end, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    stores.Store8(actor + 831, 0);
    stores.Store8(actor + 820, 0);
    return ctx.r3.u32;
})

// Turns flag 1 of an actor's byte at +835 on or off, and flag 2 off.
//   In:  r3 actor; r4 1 or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82505198, actor_flag_835_set, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    uint8_t flags = objects::Load8(actor + 835);
    stores.Store16(actor + 842, 0xFFFF);
    flags = (ctx.r4.u32 & 0xFF) != 0 ? uint8_t(flags | 1) : uint8_t(flags & ~1);
    // The original stores it twice
    stores.Store8(actor + 835, flags);
    stores.Store8(actor + 835, uint8_t(flags & ~2));
    return ctx.r3.u32;
})

// Starts a try of a behavior: one less is left, and the actor looks straight ahead.
//   In:  r3 actor; r4 record {+52 how many are left}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8253D888, actor_firing_mode_4_start, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    // One try less
    stores.Store32(ctx.r4.u32 + 52, Load32(ctx.r4.u32 + 52) - 1);
    // Where to look: 4 = where it goes, as important as 2
    stores.Store16(actor + 1512, 4);
    stores.Store32(actor + 1516, 2);
    // Two marks for how it holds itself while it does that
    stores.Store8(actor + 1628, 1);
    stores.Store8(actor + 1629, 1);
    return ctx.r3.u32;
})

// Begins to get out of a place where the actor is stuck.
//   In:  r4 the behavior's state: three numbers are cleared
//   Out: r3 = 1
// (name from the game's own list of behaviors: "cure_isolation")
H3_REPLACE_STORES(82547430, behavior_cure_isolation_begin, {
    stores.Store32(ctx.r4.u32 + 40, FloatRegisterBits(Load32(kRealZero)));
    stores.Store32(ctx.r4.u32 + 36, 0);
    stores.Store16(ctx.r4.u32 + 44, 0);
    return 1;
})

// Starts a behavior: clears one number of its record.
//   In:  r4 record
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(8252BBF8, behavior_state_number_clear, {
    stores.Store16(ctx.r4.u32 + 36, 0);
    return 1;
})

// Notes in a state that several actors share that one of them no longer leads it.
//   In:  r4 record {+36 the shared state (204 bytes)}; r5 who
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82541F98, joint_state_owner_release, {
    uint32_t element = Load32(objects::TlsSlot(ctx, 180) + kDataOffset) + (Load32(ctx.r4.u32 + 36) & 0xFFFF) * 204;
    if (Load32(element + 144) == ctx.r5.u32)
        stores.Store32(element + 144, kNone);
    return ctx.r3.u32;
})

// Decides by chance, but evens it out: after several "no" the next "yes" becomes more likely, and the other way
// round.
//   In:  r3 squad {+4 its correction}; f1 chance, 0 to 1
//   Out: r3 = 1 (yes) or 0
// (name unconfirmed)
H3_REPLACE_STORES(8254D328, squad_chance_roll, {
    // This version only knows the maths with very small numbers kept: let the original function handle the other
    // case
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t squad = Load32(objects::TlsSlot(ctx, tls::kSquads) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kSquadBytes;
    uint32_t globals = objects::TlsSlot(ctx, tls::kAiGlobals);
    uint32_t seedAddress = objects::TlsSlot(ctx, kRandomSeedSlot);
    double chance = ctx.f1.f64;
    if (std::isnan(chance) || std::isnan(real(globals + 28)) || std::isnan(real(squad + 4)))
        return std::nullopt;
    // There is a correction for all squads (AI globals, +28) and one for this one: use the larger
    double correction = Single(real(globals + 28) * real(kChanceScale));
    double own = -real(squad + 4);
    if (!(ppc::Abs(correction) > ppc::Abs(own)))
        correction = own;
    double limit = Single(correction + chance);
    // The next random number; the game's own way to make them (see simulation_state_setters.cpp)
    uint32_t seed = memory.Load32(seedAddress) * 0x0019660Du + 0x3C6EF35Fu;
    memory.Store32(seedAddress, seed);
    uint32_t sp = ctx.r1.u32;
    memory.Store32(sp - 16, 0);
    memory.Store32(sp - 12, seed >> 16);
    // Its upper 16 bits, as a number from 0 to 1
    double roll = Single(Single(double(seed >> 16)) * real(kRandomScale));
    if (std::isnan(limit))
        return std::nullopt;
    uint32_t hit = roll < limit ? 1 : 0;
    double before = real(squad + 4);
    memory.Store32(sp - 16, 0);
    memory.Store32(sp - 12, hit);
    // Correct both: more than was expected lowers the next chance, less raises it
    double change = Single(double(hit) - chance);
    memory.Store32(squad + 4, SingleBits(Single(before + change)));
    memory.Store32(globals + 28, SingleBits(Single(real(globals + 28) + change)));
    return hit;
})

// Makes places to shoot from more or less attractive, for two special cases.
//   In:  r3 actor; r4 state {+1816, +1820 the first case}; r5 how many places; r6 the places (136 bytes each)
//   Out: r3 = the actor's data
// (name unconfirmed)
H3_REPLACE_STORES(8255FCB0, firing_positions_score_adjust, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t state = ctx.r4.u32, positions = ctx.r6.u32, sp = ctx.r1.u32;
    int32_t count = int16_t(ctx.r5.u32);
    // The original leaves a register on the stack
    memory.Store32(sp - 8, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 4, uint32_t(ctx.r31.u64));
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    double zero = real(kRealZero), one = real(kRealOne);
    // First case: the cost goes up the nearer the place is
    if (memory.Load8(state + 1816) != 0 && real(state + 1820) > zero)
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t position = positions + uint32_t(i) * 136;
            if (memory.Load8(position + 76) == 0)
                continue;
            double distance = real(position + 44), score = zero;
            if (std::isnan(distance) || std::isnan(real(position + 92)))
                return std::nullopt;
            if (distance < real(kScoreDistanceLimit))
            {
                // From 1 at no distance down to 0 at 4/5 of the range
                double range = Single(real(state + 1820) * real(kRealFourFifths));
                double part = Single(one - Single(distance / range));
                if (std::isnan(part))
                    return std::nullopt;
                part = part > zero ? (part < one ? part : one) : zero;
                score = Single(part * real(kScoreScale));
            }
            memory.Store32(position + 92, SingleBits(Single(score + real(position + 92))));
        }
    // Second case: the actor's object at +1456 is of type 3
    uint32_t object = memory.Load32(actor + 1456);
    if (object == kNone)
        return actor;
    uint32_t header = Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset) + ((object << 4) & 0x000FFFF0);
    if (memory.Load8(header + 3) != 3)
        return actor;
    double ten = real(kRealTen);
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t position = positions + uint32_t(i) * 136;
        // Those with flag 0x8000 cost 10 more
        if (memory.Load8(position + 76) == 0 || (memory.Load16(position + 6) & 0x8000) == 0 ||
            memory.Load32(position + 4) == memory.Load32(kSkippedPosition))
            continue;
        double score = real(position + 88);
        if (std::isnan(score))
            return std::nullopt;
        memory.Store32(position + 88, SingleBits(Single(score + ten)));
    }
    return actor;
})

// Finds the point on a line that is nearest to another point, but not too close to the line's ends.
//   In:  r3 line {+84 direction, +96 start, +108 length}; r4 point; f1 how far from the ends; r6 where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(82529F10, segment_point_nearest_inset, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t record = ctx.r3.u32, point = ctx.r4.u32, out = ctx.r6.u32;
    double zero = real(kRealZero), length = real(record + 108), inset = ctx.f1.f64;
    // The line has no length: take its start
    if (!(length > zero))
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(out + i, memory.Load32(record + 96 + i));
        return 1;
    }
    // Numbers that aren't valid: let the original function handle them
    for (uint32_t i = 0; i < 24; i += 4)
        if (std::isnan(real(record + 84 + i)))
            return std::nullopt;
    for (uint32_t i = 0; i < 12; i += 4)
        if (std::isnan(real(point + i)))
            return std::nullopt;
    if (std::isnan(inset))
        return std::nullopt;
    // From the start to the point
    double dy = Single(real(point + 4) - real(record + 100));
    double dx = Single(real(point + 0) - real(record + 96));
    double dz = Single(real(point + 8) - real(record + 104));
    // The dot product with the direction says how far along the line it is
    double t = Single(real(record + 88) * dy);
    t = Single(real(record + 92) * dz + t);
    t = Single(real(record + 84) * dx + t);
    if (std::isnan(t))
        return std::nullopt;
    // Each clamp as the original: max(t, low) against the high end first.
    auto clamp = [&](double low, double high) {
        double raised = t > low ? t : low;
        if (!(raised < high))
            t = high;
        else if (!(t > low))
            t = low;
    };
    clamp(zero, length);
    // Keep away from the ends if the line is long enough for that
    if (length > Single(inset * real(kRealTwo)))
        clamp(inset, Single(length - inset));
    else
        clamp(zero, length);
    // From the start, that far along the direction
    memory.Store32(out + 0, SingleBits(Single(real(record + 84) * t + real(record + 96))));
    memory.Store32(out + 4, SingleBits(Single(real(record + 88) * t + real(record + 100))));
    memory.Store32(out + 8, SingleBits(Single(real(record + 92) * t + real(record + 104))));
    return 1;
})
