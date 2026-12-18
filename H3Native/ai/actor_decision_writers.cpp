// Actor decision writers (docs/ROADMAP.md 6.4 simulation, AI; addresses
// 8252-8256): a weighted random pick, a spoken event's overlap test,
// behavior state setups with rolled delays, a firing mode choice from the
// prop target or the nearby actors, firing position scores by distance
// band, an object chain unlink and a two-level scenario table lookup,
// decompiled as H3_REPLACE_STORES (replace.h). Actors are TLS 92 (2700
// bytes), prop references TLS 104 (60 bytes), TLS 308 elements 76 bytes.
// All are leaves without a frame; what they leave in the red zone (saved
// r30 / r31, int conversions) is recorded. Float natives decline when the
// host is in flush mode and on NaN inputs. Reads that follow a store go
// through a StoreOverlay. Names are guesses ("name unconfirmed").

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

    // lis -32254 (0x82020000) + 9500: 0.0, - 8 before it 0.6; + 11712: 0.5,
    // + 5284 more 5.0, - 1392 10.0. lis -32253 (0x82030000) + 10496: 20.0.
    // lis -32256 (0x82000000) + 2868: 1 / 65535. lis -32252 (0x82040000) -
    // 21872: the zero vector.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealThreeFifths = 0x82022514;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealFive = 0x82024264;
    constexpr uint32_t kRealTen = 0x82022850;
    constexpr uint32_t kRealTwenty = 0x82032900;
    constexpr uint32_t kRandomScale = 0x82000B34;
    constexpr uint32_t kZeroVector = 0x8203AA90;
    // lis -32131 (0x827D0000) - 248: the scenario; - 2556: a globals tag;
    // lis -32254 + 12088 + 2: a 24-byte dialogue kind table's s16 +2.
    constexpr uint32_t kScenario = 0x827CFF08;
    constexpr uint32_t kGlobalsPointer = 0x827CF604;
    constexpr uint32_t kDialoguePriorities = 0x82022F3A;  // lis -32254 + 12088 + 2

    uint32_t Actor(const PPCContext& ctx, uint32_t actor)
    {
        return Load32(objects::TlsSlot(ctx, tls::kActors) + kDataOffset) + (actor & 0xFFFF) * kActorBytes;
    }

    // The game's random step (random_math.cpp): the new seed, stored.
    uint32_t RandomStep(const PPCContext& ctx, StoreOverlay& memory)
    {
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

// weighted_entry_pick(r3 entries (100 bytes, weight +16), s16 r4 count) ->
// index or -1; one entry -> 0 without a roll. Weights below 0.6 of the
// largest become 0.0; the roll (high half of the seed / 65535) x the
// sum of the rest picks the first entry whose running sum is at or past it
// (name unconfirmed).
H3_REPLACE_STORES(825230C8, weighted_entry_pick, {
    uint32_t entries = ctx.r3.u32;
    int32_t count = S16(ctx.r4.u32);
    if (count == 1)
        return 0;
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto weight = [&](int32_t i) { return double(memory.LoadFloat(entries + uint32_t(i) * 100 + 16)); };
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
        double least = Single(largest * double(memory.LoadFloat(kRealThreeFifths)));
        for (int32_t i = 0; i < count; i++)
            if (weight(i) < least)
                memory.Store32(entries + uint32_t(i) * 100 + 16, SingleBits(zero));
            else
                sum = Single(weight(i) + sum);
    }
    uint32_t seed = RandomStep(ctx, memory);
    Store64(memory, ctx.r1.u32 - 16, seed >> 16);
    double roll = Single(Single(Single(double(seed >> 16)) * double(memory.LoadFloat(kRandomScale))) * sum);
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

// spoken_event_delay_overlap(r3 event, r4 other) -> r3 as it came: when
// the other starts (+20) inside this event (+20 for s16 +28 ticks) and the
// rules let this one hold it back (kinds' priority table, s16 +34, the
// same speaker +4 with byte +72, starts within 3 ticks), the other's start
// becomes this event's end (name unconfirmed).
H3_REPLACE_STORES(825238D8, spoken_event_delay_overlap, {
    uint32_t event = ctx.r3.u32, other = ctx.r4.u32, tag = 0;
    uint32_t globals = Load32(kGlobalsPointer);
    if (globals != 0 && int32_t(Load32(globals + 200)) > 0)
    {
        uint32_t index = Load32(Load32(globals + 204) + 120);
        if (index != kNone)
            tag = objects::RawTagAddress(index);
    }
    int32_t start = int32_t(Load32(other + 20)), from = int32_t(Load32(event + 20));
    if (start < from)
        return event;
    int32_t end = int32_t(uint32_t(int32_t(LoadS16(event + 28))) + uint32_t(from));
    if (start >= end)
        return event;
    int32_t apart = int32_t(uint32_t(start) - uint32_t(from));
    bool near = int32_t(apart < 0 ? 0u - uint32_t(apart) : uint32_t(apart)) < 3;
    uint32_t definition = uint32_t(int32_t(LoadS16(other + 2)) * 92) + Load32(tag + 20);
    bool same = Load8(event + 72) != 0;
    bool delay;
    if (same && Load32(event + 4) == Load32(other + 4) && LoadS16(other + 34) < 11)
        delay = true;
    else
    {
        int32_t kind = LoadS16(definition + 6), priority = LoadS16(event + 34), theirs = LoadS16(other + 34);
        if (LoadS16(kDialoguePriorities + uint32_t(kind * 24)) >= priority)
            delay = false;
        else if (!same && theirs > priority && near)
            delay = false;
        else if (!same && theirs == priority && near && Load32(other + 76) != kNone)
            delay = Load32(event + 76) != kNone;
        else
            delay = true;
    }
    if (delay)
        stores.Store32(other + 20, uint32_t(end));
    return event;
})

// behavior_order_state_initialize(r3 TLS 308 element, r4 state, r5 s16,
// f1) -> r3 as it came: the state's fields reset (+14 = r5, +24 = f1,
// +56..+64 the zero vector); then the element's s16 +2 picks a 72-byte
// scenario record (+1552): with a count +28 above 0, u16 +16 = a random
// index below it, and byte +11 = 1 when u16 +10 has 0x8. std r31 -8 (name
// unconfirmed).
H3_REPLACE_STORES(8255AFE8, behavior_order_state_initialize, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r4.u32;
    Store64(memory, ctx.r1.u32 - 8, ctx.r31.u64);
    memory.Store16(state + 14, uint16_t(ctx.r5.u32));
    memory.Store32(state + 24, SingleBits(ctx.f1.f64));
    memory.Store32(state + 0, kNone);
    memory.Store16(state + 16, 0xFFFF);
    memory.Store8(state + 8, 0);
    memory.Store8(state + 9, 0);
    memory.Store16(state + 12, 0);
    memory.Store8(state + 11, 0);
    memory.Store16(state + 18, 0);
    memory.Store16(state + 36, 0xFFFF);
    memory.Store32(state + 28, kNone);
    memory.Store32(state + 32, kNone);
    memory.Store8(state + 10, 1);
    memory.Store16(state + 42, 0);
    memory.Store16(state + 40, 0xFFFF);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(state + 56 + i, memory.Load32(kZeroVector + i));
    uint32_t scenario = memory.Load32(kScenario);
    uint32_t element = memory.Load32(objects::TlsSlot(ctx, 308) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 76;
    uint32_t record = uint32_t(S16(memory.Load16(element + 2)) * 72) + memory.Load32(scenario + 1552);
    uint32_t count = memory.Load32(record + 28);
    if (int32_t(count) > 0)
    {
        uint32_t seed = RandomStep(ctx, memory);
        memory.Store16(state + 16, uint16_t(((seed >> 16) * uint32_t(S16(count))) >> 16));
    }
    if ((memory.Load16(record + 10) & 8) != 0)
        memory.Store8(state + 11, 1);
    return ctx.r3.u32;
})

// tls308_object_unlink(r3 element, r4 object) -> bool: takes the object
// out of the chain from the element's +8 (next at the object's s16 +374
// block +4, when its +368 is 1; otherwise at address 4, as the original
// reads it); the block's +0 = NONE, the element's u16 +12 down by one
// (name unconfirmed).
H3_REPLACE_STORES(8255BAE8, tls308_object_unlink, {
    uint32_t element = Load32(objects::TlsSlot(ctx, 308) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 76;
    uint32_t headers = Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset);
    uint32_t link = element + 8;
    for (uint32_t steps = 0; Load32(link) != kNone; steps++)
    {
        if (steps == kMaximumSteps)
            return std::nullopt;
        uint32_t object = Load32(link);
        uint32_t data = Load32(headers + ((object << 4) & 0x000FFFF0) + 12);
        uint32_t block = Load32(data + 368) == 1 ? uint32_t(int32_t(LoadS16(data + 374))) + data : 0;
        if (object != ctx.r4.u32)
        {
            link = block + 4;
            continue;
        }
        StoreOverlay memory(stores);
        memory.Store32(link, memory.Load32(block + 4));
        memory.Store32(block, kNone);
        memory.Store16(element + 12, uint16_t(memory.Load16(element + 12) - 1));
        return 1;
    }
    return 0;
})

// behavior_wait_state_initialize(r3 actor, r4 state) -> 1: u16 +40, bytes
// +44 and +47 = 0, +36 = the actor's prop reference, u16 +42 = a rolled
// delay of 10 to 15 seconds in ticks; actor +1116 = 0. std r30 / r31 -16 /
// -8, conversions at -32 / -24 (name unconfirmed).
H3_REPLACE_STORES(82539530, behavior_wait_state_initialize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, state = ctx.r4.u32;
    Store64(memory, sp - 16, ctx.r30.u64);
    Store64(memory, sp - 8, ctx.r31.u64);
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    uint32_t seed = RandomStep(ctx, memory);
    memory.Store16(state + 40, 0);
    memory.Store8(state + 44, 0);
    uint32_t reference = memory.Load32(actor + 1196);
    Store64(memory, sp - 32, seed >> 16);
    memory.Store8(state + 47, 0);
    memory.Store32(state + 36, reference);
    int32_t rate = S16(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
    Store64(memory, sp - 24, uint64_t(int64_t(rate)));
    double roll = Single(Single(double(seed >> 16)) * real(kRandomScale));
    double seconds = Single(roll * real(kRealFive) + real(kRealTen));
    double ticks = Single(Single(double(rate)) * seconds + real(kRealHalf));
    uint32_t whole = uint32_t(objects::TruncateToInt32(ticks));
    memory.Store32(sp - 32, whole);
    memory.Store16(state + 42, uint16_t(whole));
    memory.Store32(actor + 1116, 0);
    return 1;
})

// actor_firing_mode_choose(r3 actor, r5 ten 12-byte entries) -> r3 as it
// came: a prop target (reference +1196, its +20, TLS 360 +116) with s16
// +102 at or below 0 and flag 0x40 clear -> u16 +1512 = 4, +1516 = 2.
// Else the last entry naming another actor (+4) with a unit (+20) -> u16
// +1536 = 2, +1540 = 7, +1544 = that unit. Byte +1662 = 1 every way (name
// unconfirmed).
H3_REPLACE_STORES(82542F90, actor_firing_mode_choose, {
    uint32_t actors = Load32(objects::TlsSlot(ctx, tls::kActors) + kDataOffset);
    uint32_t actor = (ctx.r3.u32 & 0xFFFF) * kActorBytes + actors;
    uint32_t reference =
        Load32(objects::TlsSlot(ctx, tls::kPropReferences) + kDataOffset) + (Load32(actor + 1196) & 0xFFFF) * kPropReferenceBytes;
    uint32_t entry = Load32(reference + 20);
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
    uint32_t unit = kNone;
    for (uint32_t i = 0; i < 10; i++)
    {
        uint32_t other = Load32(ctx.r5.u32 + i * 12 + 4);
        if (other != kNone && other != ctx.r3.u32)
            unit = Load32(actors + (other & 0xFFFF) * kActorBytes + 20);
    }
    if (unit != kNone)
    {
        stores.Store16(actor + 1536, 2);
        stores.Store32(actor + 1540, 7);
        stores.Store32(actor + 1544, unit);
    }
    stores.Store8(actor + 1662, 1);
    return ctx.r3.u32;
})

// firing_positions_band_score(r4 state, s16 r5 count, r6 positions (136
// bytes)) -> r3 as it came: each position with byte +76 whose reals +40
// and +44 are both at or past state +1924: +88 += 20.0, or past state
// +1928 (above 0) 20.0 less the distance +40 beyond it, at least 0.0.
// Conversions at -16 / -8 (name unconfirmed).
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
        if (memory.Load8(position + 76) == 0)
            continue;
        double distance = real(position + 40), other = real(position + 44), score = real(position + 88);
        if (std::isnan(distance) || std::isnan(other) || std::isnan(score))
            return std::nullopt;
        int32_t from = int32_t(memory.Load32(state + 1924));
        Store64(memory, sp - 16, uint64_t(int64_t(from)));
        double least = Single(double(from));
        if (distance < least || other < least)
            continue;
        int32_t to = int32_t(memory.Load32(state + 1928));
        Store64(memory, sp - 8, uint64_t(int64_t(to)));
        double limit = Single(double(to)), add = most;
        if (limit > zero && !(distance < limit))
        {
            double left = Single(Single(limit + most) - distance);
            add = left > zero ? left : zero;
        }
        memory.Store32(position + 88, SingleBits(Single(add + score)));
    }
    return ctx.r3.u32;
})

// scenario_table_entry_find(r3 key, r4 subkey, r5 out word) -> record or
// 0: the first scenario +1636 tag's 20-byte entry with the key: out = its
// +16; then its 24-byte record (+4 / +8) with the subkey (the first for
// 0 / NONE), whose +20 (not 0 / NONE) replaces the out word (name
// unconfirmed).
H3_REPLACE_STORES(82567CC0, scenario_table_entry_find, {
    uint32_t key = ctx.r3.u32, subkey = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t scenario = Load32(kScenario);
    if (int32_t(Load32(scenario + 1636)) <= 0)
        return 0;
    uint32_t index = Load32(Load32(scenario + 1640) + 12);
    if (index == kNone)
        return 0;
    uint32_t tag = objects::RawTagAddress(index);
    auto find = [](uint32_t elements, int32_t count, uint32_t bytes, uint32_t wanted) -> uint32_t {
        for (int32_t i = 0; i < count && i < 0x7FFF; i++)
            if (Load32(elements + uint32_t(i) * bytes) == wanted)
                return elements + uint32_t(i) * bytes;
        return 0;
    };
    int32_t count = int32_t(Load32(tag));
    if (count >= 0x7FFF)
        return std::nullopt;
    uint32_t entry = count > 0 ? find(Load32(tag + 4), count, 20, key) : 0;
    if (entry == 0)
        return 0;
    StoreOverlay memory(stores);
    int32_t records = int32_t(memory.Load32(entry + 4));
    memory.Store32(out, memory.Load32(entry + 16));
    if (records <= 0)
        return 0;
    if (records >= 0x7FFF)
        return std::nullopt;
    uint32_t record = memory.Load32(entry + 8);
    if (subkey != kNone && subkey != 0)
        record = find(record, records, 24, subkey);
    if (record == 0)
        return 0;
    uint32_t value = memory.Load32(record + 20);
    if (value != 0 && value != kNone)
        memory.Store32(out, value);
    return record;
})
