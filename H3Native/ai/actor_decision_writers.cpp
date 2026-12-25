// Decisions of the AI, some with a bit of luck: what to say, whom or what to shoot at, where to stand. Also flocks (birds
// and the like, 76 bytes each).
//
// These versions keep what they want to change in "stores", and it is written at the end.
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
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kPropReferenceBytes = 60;
    constexpr uint32_t kRandomSeedSlot = 700;  // TLS: pointer to the game's random seed
    constexpr uint32_t kMaximumSteps = 1u << 16;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealThreeFifths = 0x82022514;  // 0.6
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealFive = 0x82024264;  // 5.0
    constexpr uint32_t kRealTen = 0x82022850;  // 10.0
    constexpr uint32_t kRealTwenty = 0x82032900;  // 20.0
    constexpr uint32_t kRandomScale = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kZeroVector = 0x8203AA90;  // (0, 0, 0)
    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kGlobalsPointer = 0x827CF604;  // the game's globals: values that count for the whole game
    constexpr uint32_t kDialoguePriorities = 0x82022F3A;  // how important each kind of saying is, 24 bytes for each

    uint32_t Actor(const PPCContext& ctx, uint32_t actor)
    {
        // The lower half of a handle is the number
        return Load32(objects::TlsSlot(ctx, tls::kActors) + kDataOffset) + (actor & 0xFFFF) * kActorBytes;
    }

    // The game's random step (random_math.cpp): the new seed, stored.
    uint32_t RandomStep(const PPCContext& ctx, StoreOverlay& memory)
    {
        // One multiplication and one addition give the next number
        uint32_t address = objects::TlsSlot(ctx, kRandomSeedSlot);
        uint32_t seed = memory.Load32(address) * 0x0019660Du + 0x3C6EF35Fu;
        memory.Store32(address, seed);
        return seed;
    }

    void Store64(StoreOverlay& memory, uint32_t address, uint64_t value)
    {
        memory.Store32(address, uint32_t(value >> 32));
        memory.Store32(address + 4, uint32_t(value));
    }

    int32_t S16(uint32_t value) { return int16_t(uint16_t(value)); }
}

// Picks one of several things (what to say, for example) at random; better ones are picked more often.
//   In:  r3 list (100 bytes each, +16 how good); r4 how many
//   Out: r3 = number, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(825230C8, weighted_entry_pick, {
    uint32_t entries = ctx.r3.u32;
    int32_t count = S16(ctx.r4.u32);
    if (count == 1)
        return 0;
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto weight = [&](int32_t i) { return double(memory.LoadFloat(entries + uint32_t(i) * 100 + 16)); };
    // How good is the best?
    double zero = double(memory.LoadFloat(kRealZero)), largest = zero, sum = zero;
    for (int32_t i = 0; i < count; i++)
    {
        if (std::isnan(weight(i)))
            return std::nullopt;
        if (weight(i) > largest)
            largest = weight(i);
    }
    if (count > 0)
    {
        // Those that aren't even 0.6 times as good don't count
        double least = Single(largest * double(memory.LoadFloat(kRealThreeFifths)));
        for (int32_t i = 0; i < count; i++)
            if (weight(i) < least)
                memory.Store32(entries + uint32_t(i) * 100 + 16, SingleBits(zero));
            else
                sum = Single(weight(i) + sum);
    }
    // The game's random step. The upper half is the number, 0 to 65535; make it 0 to the sum of all
    uint32_t seed = RandomStep(ctx, memory);
    // The original leaves the number on the stack; so do we
    Store64(memory, ctx.r1.u32 - 16, seed >> 16);
    double roll = Single(Single(Single(double(seed >> 16)) * double(memory.LoadFloat(kRandomScale))) * sum);
    // Go through them and add up, until the random number is reached
    double running = zero;
    for (int32_t i = 0; i < count; i++)
    {
        if (!(weight(i) > zero))
            continue;
        running = Single(weight(i) + running);
        if (!(roll > running))
            return uint32_t(i);
    }
    return kNone;
})

// Lets somebody wait with what they want to say until another one has finished, so that not all talk at once.
//   In:  r3 what is said {+4 who, +20 when, +28 how long, +34 how important}; r4 what the other wants to say
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(825238D8, spoken_event_delay_overlap, {
    uint32_t event = ctx.r3.u32, other = ctx.r4.u32, tag = 0;
    // The global definitions name the file with what can be said
    uint32_t globals = Load32(kGlobalsPointer);
    if (globals != 0 && int32_t(Load32(globals + 200)) > 0)
    {
        uint32_t index = Load32(Load32(globals + 204) + 120);
        if (index != kNone)
            tag = objects::RawTagAddress(index);
    }
    // Would the other one begin while the first still speaks?
    int32_t start = int32_t(Load32(other + 20)), from = int32_t(Load32(event + 20));
    if (start < from)
        return event;
    int32_t end = int32_t(uint32_t(int32_t(LoadS16(event + 28))) + uint32_t(from));
    if (start >= end)
        return event;
    int32_t apart = int32_t(uint32_t(start) - uint32_t(from));
    // Do both begin at almost the same time?
    bool near = int32_t(apart < 0 ? 0u - uint32_t(apart) : uint32_t(apart)) < 3;
    uint32_t definition = uint32_t(int32_t(LoadS16(other + 2)) * 92) + Load32(tag + 20);
    bool same = Load8(event + 72) != 0;
    // Who comes first? Kinds of speech have a rank, and what is said can be more or less important
    bool delay;
    // The same person says the same thing again: that can wait
    if (same && Load32(event + 4) == Load32(other + 4) && LoadS16(other + 34) < 11)
        delay = true;
    else
    {
        // How important is each of the two?
        int32_t kind = LoadS16(definition + 6), priority = LoadS16(event + 34), theirs = LoadS16(other + 34);
        // A kind of speech with a rank as high as this never waits
        if (LoadS16(kDialoguePriorities + uint32_t(kind * 24)) >= priority)
            delay = false;
        // The other one is more important, and near
        else if (!same && theirs > priority && near)
            delay = false;
        else if (!same && theirs == priority && near && Load32(other + 76) != kNone)
            delay = Load32(event + 76) != kNone;
        else
            delay = true;
    }
    // Wait until the end
    if (delay)
        stores.Store32(other + 20, uint32_t(end));
    return event;
})

// Prepares the state of a creature in a flock.
//   In:  r3 flock; r4 state; r5 number; f1 a number
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8255AFE8, behavior_order_state_initialize, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r4.u32;
    // The original leaves its registers on the stack; so do we
    Store64(memory, ctx.r1.u32 - 8, ctx.r31.u64);
    // What the caller gives
    memory.Store16(state + 14, uint16_t(ctx.r5.u32));
    memory.Store32(state + 24, SingleBits(ctx.f1.f64));
    // And nothing else is known or decided yet: NONE for things, 0 for times
    memory.Store32(state + 0, kNone);
    memory.Store16(state + 16, 0xFFFF);
    memory.Store8(state + 8, 0);
    memory.Store8(state + 9, 0);
    memory.Store16(state + 12, 0);
    memory.Store8(state + 11, 0);
    memory.Store16(state + 18, 0);
    // 0xFFFF is NONE for a number of 16 bits
    memory.Store16(state + 36, 0xFFFF);
    memory.Store32(state + 28, kNone);
    memory.Store32(state + 32, kNone);
    memory.Store8(state + 10, 1);
    memory.Store16(state + 42, 0);
    memory.Store16(state + 40, 0xFFFF);
    // And a direction of (0, 0, 0)
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(state + 56 + i, memory.Load32(kZeroVector + i));
    // The level says for each flock where its members can go
    uint32_t scenario = memory.Load32(kScenario);
    uint32_t element = memory.Load32(objects::TlsSlot(ctx, 308) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 76;
    uint32_t record = uint32_t(S16(memory.Load16(element + 2)) * 72) + memory.Load32(scenario + 1552);
    uint32_t count = memory.Load32(record + 28);
    if (int32_t(count) > 0)
    {
        // Begin at one of these places at random: a number of 0 to 65535 times "how many", divided by 65536
        uint32_t seed = RandomStep(ctx, memory);
        memory.Store16(state + 16, uint16_t(((seed >> 16) * uint32_t(S16(count))) >> 16));
    }
    if ((memory.Load16(record + 10) & 8) != 0)
        memory.Store8(state + 11, 1);
    return ctx.r3.u32;
})

// Takes a creature out of its flock.
//   In:  r3 flock {+8 first member, +12 how many}; r4 object
//   Out: r3 = 1, or 0 when it isn't in it
// (name unconfirmed)
H3_REPLACE_STORES(8255BAE8, flock_remove_object, {
    uint32_t element = Load32(objects::TlsSlot(ctx, 308) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 76;
    uint32_t headers = Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset);
    // The members form a list; go through it. "link" is where the number of the next one stands
    uint32_t link = element + 8;
    for (uint32_t steps = 0; Load32(link) != kNone; steps++)
    {
        if (steps == kMaximumSteps)
            return std::nullopt;
        uint32_t object = Load32(link);
        uint32_t data = Load32(headers + ((object << 4) & 0x000FFFF0) + 12);
        // In a creature's data there is a part for its flock
        uint32_t block = Load32(data + 368) == 1 ? uint32_t(int32_t(LoadS16(data + 374))) + data : 0;
        if (object != ctx.r4.u32)
        {
            link = block + 4;
            continue;
        }
        // Found: let the one before point to the next
        StoreOverlay memory(stores);
        memory.Store32(link, memory.Load32(block + 4));
        memory.Store32(block, kNone);
        memory.Store16(element + 12, uint16_t(memory.Load16(element + 12) - 1));
        return 1;
    }
    return 0;
})

// Begins to look around after a fight, for 10 to 15 seconds.
//   In:  r3 actor; r4 the behavior's state {+36 its last target, +40 how long already, +42 how long at most}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "postcombat")
H3_REPLACE_STORES(82539530, behavior_postcombat_begin, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, state = ctx.r4.u32;
    // The original leaves its registers and numbers on the stack; so do we
    Store64(memory, sp - 16, ctx.r30.u64);
    Store64(memory, sp - 8, ctx.r31.u64);
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    // The game's random step. The upper half is the number, 0 to 65535
    uint32_t seed = RandomStep(ctx, memory);
    memory.Store16(state + 40, 0);
    memory.Store8(state + 44, 0);
    uint32_t reference = memory.Load32(actor + 1196);
    Store64(memory, sp - 32, seed >> 16);
    memory.Store8(state + 47, 0);
    memory.Store32(state + 36, reference);
    int32_t rate = S16(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
    Store64(memory, sp - 24, uint64_t(int64_t(rate)));
    // 0 to 1, times 5 seconds, plus 10 seconds
    double roll = Single(Single(double(seed >> 16)) * real(kRandomScale));
    double seconds = Single(roll * real(kRealFive) + real(kRealTen));
    // Seconds times ticks per second, plus a half to round to the nearest
    double ticks = Single(Single(double(rate)) * seconds + real(kRealHalf));
    uint32_t whole = uint32_t(objects::TruncateToInt32(ticks));
    memory.Store32(sp - 32, whole);
    memory.Store16(state + 42, uint16_t(whole));
    memory.Store32(actor + 1116, 0);
    return 1;
})

// Decides at what an actor shoots: at its target if it can be seen, else it covers another one.
//   In:  r3 actor; r5 ten others nearby (12 bytes each, +4 actor)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82542F90, actor_firing_mode_choose, {
    uint32_t actors = Load32(objects::TlsSlot(ctx, tls::kActors) + kDataOffset);
    uint32_t actor = (ctx.r3.u32 & 0xFFFF) * kActorBytes + actors;
    uint32_t reference =
        Load32(objects::TlsSlot(ctx, tls::kPropReferences) + kDataOffset) + (Load32(actor + 1196) & 0xFFFF) * kPropReferenceBytes;
    uint32_t entry = Load32(reference + 20);
    // Does it follow its target closely, and does it see it now? Then shoot at it
    if (entry != kNone)
    {
        uint32_t element = Load32(objects::TlsSlot(ctx, 360) + kDataOffset) + ((entry << 8) & 0x00FFFF00);
        if (element != 0 && element + 116 != 0 && LoadS16(element + 218) <= 0 && (Load16(element + 116) & 0x40) == 0)
        {
            stores.Store16(actor + 1512, 4);
            stores.Store32(actor + 1516, 2);
            stores.Store8(actor + 1662, 1);
            return ctx.r3.u32;
        }
    }
    // Else look at one of the others
    uint32_t unit = kNone;
    // There can be ten of them; the last one that isn't this actor itself is taken
    for (uint32_t i = 0; i < 10; i++)
    {
        uint32_t other = Load32(ctx.r5.u32 + i * 12 + 4);
        if (other != kNone && other != ctx.r3.u32)
            unit = Load32(actors + (other & 0xFFFF) * kActorBytes + 20);
    }
    // There is one: look at their body (2), and for which reason (7)
    if (unit != kNone)
    {
        stores.Store16(actor + 1536, 2);
        stores.Store32(actor + 1540, 7);
        stores.Store32(actor + 1544, unit);
    }
    stores.Store8(actor + 1662, 1);
    return ctx.r3.u32;
})

// Gives points to the places where an actor could stand: 20 for one at the right distance to the target, fewer if it
// is too far.
//   In:  r4 state {+1924 least, +1928 greatest distance}; r5 how many; r6 places (136 bytes each)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8255F1B8, firing_positions_band_score, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t state = ctx.r4.u32, sp = ctx.r1.u32;
    double zero = real(kRealZero), most = real(kRealTwenty);
    for (int32_t i = 0; i < S16(ctx.r5.u32); i++)
    {
        uint32_t position = ctx.r6.u32 + uint32_t(i) * 136;
        // This one is out already
        if (memory.Load8(position + 76) == 0)
            continue;
        double distance = real(position + 40), other = real(position + 44), score = real(position + 88);
        if (std::isnan(distance) || std::isnan(other) || std::isnan(score))
            return std::nullopt;
        int32_t from = int32_t(memory.Load32(state + 1924));
        // The original leaves its numbers on the stack; so do we
        Store64(memory, sp - 16, uint64_t(int64_t(from)));
        double least = Single(double(from));
        // Too near
        if (distance < least || other < least)
            continue;
        int32_t to = int32_t(memory.Load32(state + 1928));
        Store64(memory, sp - 8, uint64_t(int64_t(to)));
        double limit = Single(double(to)), add = most;
        // Too far: one point less for each unit, down to 0
        if (limit > zero && !(distance < limit))
        {
            double left = Single(Single(limit + most) - distance);
            add = left > zero ? left : zero;
        }
        memory.Store32(position + 88, SingleBits(Single(add + score)));
    }
    return ctx.r3.u32;
})

// Looks something up in a table of the level with two words: first the entry, then a part of it.
//   In:  r3 first word; r4 second word, 0 or NONE for the first part; r5 where to put a number
//   Out: r3 = address of the part, or 0
// (name unconfirmed)
H3_REPLACE_STORES(82567CC0, scenario_table_entry_find, {
    uint32_t key = ctx.r3.u32, subkey = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t scenario = Load32(kScenario);
    if (int32_t(Load32(scenario + 1636)) <= 0)
        return 0;
    // Only the first such file of the level counts
    uint32_t index = Load32(Load32(scenario + 1640) + 12);
    if (index == kNone)
        return 0;
    uint32_t tag = objects::RawTagAddress(index);
    // Go through a list until the word is right
    auto find = [](uint32_t elements, int32_t count, uint32_t bytes, uint32_t wanted) -> uint32_t {
        for (int32_t i = 0; i < count && i < 0x7FFF; i++)
            if (Load32(elements + uint32_t(i) * bytes) == wanted)
                return elements + uint32_t(i) * bytes;
        return 0;
    };
    // Nothing at all in the list, or not this word: 0
    int32_t count = int32_t(Load32(tag));
    if (count >= 0x7FFF)
        return std::nullopt;
    uint32_t entry = count > 0 ? find(Load32(tag + 4), count, 20, key) : 0;
    if (entry == 0)
        return 0;
    StoreOverlay memory(stores);
    int32_t records = int32_t(memory.Load32(entry + 4));
    // The entry's number, unless the part has its own
    memory.Store32(out, memory.Load32(entry + 16));
    if (records <= 0)
        return 0;
    if (records >= 0x7FFF)
        return std::nullopt;
    // Has the entry its own records? Then look for the one with this number; without a number it is the first
    uint32_t record = memory.Load32(entry + 8);
    if (subkey != kNone && subkey != 0)
        record = find(record, records, 24, subkey);
    if (record == 0)
        return 0;
    // The record may name something else instead
    uint32_t value = memory.Load32(record + 20);
    if (value != 0 && value != kNone)
        memory.Store32(out, value);
    return record;
})
