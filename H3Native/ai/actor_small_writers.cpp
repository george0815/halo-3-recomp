// Small actor writers (docs/ROADMAP.md 6.4 simulation, AI): a ranged
// record's setup, a movement rate from speed and slope, a pending point
// consumed under a plane test, the search timer bump (82561490's sibling),
// behavior state clears and a counted flag release, decompiled as
// H3_REPLACE_STORES (replace.h). Actors are TLS 92 (2700 bytes), prop
// references TLS 104 (60 bytes). None of them calls anything; every
// original is frameless and stack-free (8256AF20 reads its ninth argument
// from the caller's parameter area, +84; 824FADB8 converts through the
// red zone, recorded). Batch 28 added a command script chain test and a
// timer check; Batch 29 a squad group iterator, a four-slot recent value
// ring, a pending pair test and a firing mode pick (825286C8 stores r4 in
// its caller's frame, +28: recorded). Float natives with arithmetic
// decline when the host is in flush mode (ppc::FlushModeOn); 8256AF20
// also declines non-finite inputs (two NaN operands: host order). Reads
// that follow a store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

#include "cseries/data_array.h"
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
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kPropReferenceBytes = 60;
    constexpr uint32_t kCommandScriptBytes = 392;  // TLS 148

    // lis -32254 (0x82020000) + 17108 = 0x820242D4 (3.0); from it - 7608:
    // 0.0, - 6788: 10.0, - 8408: 1.0, - 5396: 0.5, - 5400: 0.1, - 7620:
    // 0.8. lis -32253 (0x82030000) + 15296: 0.25; + 28292 more: 0.0666667.
    constexpr uint32_t kRealThree = 0x820242D4;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealTen = 0x82022850;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealTenth = 0x82022DBC;
    constexpr uint32_t kRealFourFifths = 0x82022510;
    constexpr uint32_t kRealQuarter = 0x82033BC0;
    constexpr uint32_t kRealFifteenth = 0x8203AA44;
    // lis -32254 + 16996 = 0x82024264 (5.0); from it - 5800: 15.0, -
    // 5720: 2.5. lis -32252 (0x82040000) - 26652: 6.0.
    constexpr uint32_t kRealFive = 0x82024264;
    constexpr uint32_t kRealFifteen = 0x82022BBC;
    constexpr uint32_t kRealTwoAndHalf = 0x82022C0C;
    constexpr uint32_t kRealSix = 0x820397E4;
    // lis -32253 (0x82030000) + 14428 = 0x8203385C (0.2). lis -32141
    // (0x82730000) - 11660 = 0x8272D274 (a NONE-like word).
    constexpr uint32_t kRealFifth = 0x8203385C;
    constexpr uint32_t kTargetNone = 0x8272D274;
    constexpr uint32_t kSquadBytes = 176;       // TLS 132
    constexpr uint32_t kSquadGroupBytes = 36;   // TLS 324
    constexpr uint32_t kMaximumSteps = 1u << 16;

    uint32_t Element(const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return objects::Load32(objects::TlsSlot(ctx, slot) + kDataOffset) + (index & 0xFFFF) * bytes;
    }
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
}

// ranged_record_initialize(r3 record, r4 point, r6, r7, f1 range) -> r3
// as it came: +48 = range, +52 = single(range^2), u16 +46 = r6, u16 +44 =
// r7, +60..+68 = the point (+56 / +72 = NONE before its third word); TLS
// 112's byte +1 set: +28 / +24 = NONE, +20 = the TLS 160 word; +56 = NONE
// again (name unconfirmed).
H3_REPLACE_STORES(82505260, ranged_record_initialize, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, point = ctx.r4.u32;
    double range = ctx.f1.f64;
    StoreOverlay memory(stores);
    double squared = Single(range * range);
    memory.Store32(record + 48, SingleBits(range));
    memory.Store32(record + 52, SingleBits(squared));
    memory.Store16(record + 46, uint16_t(ctx.r6.u32));
    memory.Store16(record + 44, uint16_t(ctx.r7.u32));
    uint32_t tls = memory.Load32(ctx.r13.u32);
    memory.Store32(record + 60, memory.Load32(point + 0));
    memory.Store32(record + 64, memory.Load32(point + 4));
    uint32_t z = memory.Load32(point + 8);
    memory.Store32(record + 56, 0xFFFFFFFF);
    memory.Store32(record + 72, 0xFFFFFFFF);
    memory.Store32(record + 68, z);
    if (memory.Load8(memory.Load32(tls + 112) + 1) != 0)
    {
        uint32_t word = memory.Load32(tls + 160);
        memory.Store32(record + 28, 0xFFFFFFFF);
        memory.Store32(record + 24, 0xFFFFFFFF);
        memory.Store32(record + 20, word);
    }
    memory.Store32(record + 56, 0xFFFFFFFF);
    return record;
})

// movement_rate_compute(f1 a, f2 speed, r6 state, ninth argument (caller
// +84) optional pair) -> r3 as it came; state +8 = the rate. With slope
// s = state +4: rate = 10.0, divided by single(single(speed x 0.0666667) x
// 0.5 + 1.0) when speed is above 0.0 and (s below 0.0 or byte +1 set);
// by single(a x 0.1 + 1.0) when (s below 0.0) differs from byte +1; x 0.8
// when byte +1 is set; by single(|s| x 0.1 + 1.0). With the pair:
// single(single(single(single(+16 x pair +4 + single(pair +0 x +12)) +
// 3.0) x rate) x 0.25). NaN s / speed count as not below / not above
// (name unconfirmed).
H3_REPLACE_STORES(8256AF20, movement_rate_compute, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t state = ctx.r6.u32;
    double a = ctx.f1.f64, speed = ctx.f2.f64;
    double slope = Real(state + 4);
    uint32_t pair = objects::Load32(ctx.r1.u32 + 84);
    if (!std::isfinite(a) || !std::isfinite(speed) || !std::isfinite(slope))
        return std::nullopt;
    double zero = Real(kRealZero), one = Real(kRealOne);
    bool down = slope < zero;
    bool moving = speed > zero;
    uint8_t flag = objects::Load8(state + 1);
    double rate = Real(kRealTen);
    if ((down || flag != 0) && moving)
    {
        double scaled = Single(speed * Real(kRealFifteenth));
        rate = Single(rate / Single(scaled * Real(kRealHalf) + one));
    }
    double tenth = Real(kRealTenth);
    if ((flag ^ uint8_t(down)) != 0)
        rate = Single(rate / Single(a * tenth + one));
    if (flag != 0)
        rate = Single(rate * Real(kRealFourFifths));
    rate = Single(rate / Single(ppc::Abs(slope) * tenth + one));
    if (pair != 0)
    {
        double x = Real(state + 12), y = Real(state + 16), px = Real(pair + 0), py = Real(pair + 4);
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(px) || !std::isfinite(py))
            return std::nullopt;
        double sum = Single(px * x);
        sum = Single(y * py + sum);
        sum = Single(sum + Real(kRealThree));
        sum = Single(sum * rate);
        rate = Single(sum * Real(kRealQuarter));
    }
    stores.Store32(state + 8, SingleBits(rate));
    return ctx.r3.u32;
})

// actor_pending_point_consume(r3 actor index, r4 out point) -> r3: 0
// unless the actor's +1720 bit 0x20 is set. Then the point +2080..+2088
// against the plane (+856..+864, +2092): dot - +2092 above +2096 -> 0;
// count s16 +2100 == 0 -> 0; +1720 bit 0x8 set -> 0; else *out = the point
// (words), count - 1 when above 0, r3 = 1. On 0 (after the flag test):
// +1720 bit 0x20 cleared, u16 +2100 = 0. NaN doesn't fail the plane test
// (name unconfirmed).
H3_REPLACE_STORES(82515AE8, actor_pending_point_consume, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t flags = objects::Load32(actor + 1720);
    if ((flags & 0x20) == 0)
        return 0;
    double d = Single(Real(actor + 2084) * Real(actor + 860));
    d = Single(Real(actor + 2088) * Real(actor + 864) + d);
    d = Single(Real(actor + 2080) * Real(actor + 856) + d);
    d = Single(d - Real(actor + 2092));
    bool ok = false;
    if (!(d > Real(actor + 2096)))
    {
        int32_t count = int16_t(objects::Load16(actor + 2100));
        if (count != 0 && (flags & 0x8) == 0)
        {
            uint32_t x = objects::Load32(actor + 2080), y = objects::Load32(actor + 2084), z = objects::Load32(actor + 2088);
            stores.Store32(ctx.r4.u32 + 0, x);
            stores.Store32(ctx.r4.u32 + 4, y);
            stores.Store32(ctx.r4.u32 + 8, z);
            if (count > 0)
                stores.Store16(actor + 2100, uint16_t(count - 1));
            ok = true;
        }
    }
    if (ok)
        return 1;
    stores.Store32(actor + 1720, flags & ~0x20u);
    stores.Store16(actor + 2100, 0);
    return 0;
})

// actor_search_timer_bump(r4 actor, r5 search or 0) -> r3: byte +1816
// clear -> nothing. Without a search: +1920 += 6.0 (byte +1860 set) or
// 15.0, r3 = 1. With one, by s16 +8 (unsigned compare): 0 adds 6.0 / 15.0,
// 1 adds 2.5 / 5.0 (byte +1860 set / clear); else 0.0, and with byte +1860
// clear byte +77 = 1 and (actor byte +20 clear) byte +76 = 0; the
// search's +88 += the step. r3 = 1 without a search, else its byte +76
// (name unconfirmed).
H3_REPLACE_STORES(82561548, actor_search_timer_bump, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t actor = ctx.r4.u32, search = ctx.r5.u32;
    StoreOverlay memory(stores);
    if (memory.Load8(actor + 1816) != 0)
    {
        bool alert = memory.Load8(actor + 1860) != 0;
        if (search == 0)
        {
            double step = Real(memory, alert ? kRealSix : kRealFifteen);
            memory.Store32(actor + 1920, SingleBits(Single(Real(memory, actor + 1920) + step)));
            return 1;
        }
        uint32_t kind = uint32_t(int32_t(int16_t(memory.Load16(search + 8))));
        double step = Real(memory, kRealZero);
        if (kind < 1)
            step = Real(memory, alert ? kRealSix : kRealFifteen);
        else if (kind == 1)
            step = Real(memory, alert ? kRealTwoAndHalf : kRealFive);
        else if (!alert)
        {
            memory.Store8(search + 77, 1);
            if (memory.Load8(actor + 20) == 0)
                memory.Store8(search + 76, 0);
        }
        memory.Store32(search + 88, SingleBits(Single(Real(memory, search + 88) + step)));
    }
    if (search == 0)
        return 1;
    return memory.Load8(search + 76);
})

// behavior_state_clear_41_42(r4 state) -> 1: bytes +42 / +41 = 0 (name
// unconfirmed).
H3_REPLACE_STORES(82537950, behavior_state_clear_41_42, {
    stores.Store8(ctx.r4.u32 + 42, 0);
    stores.Store8(ctx.r4.u32 + 41, 0);
    return 1;
})

// actor_flag_release_counted(r4 owner, r5 counter) -> r3 as it came:
// owner u16 +70 bit 0 set: counter u16 +148 - 1, then bit 0 of +70 (read
// again) cleared (name unconfirmed).
H3_REPLACE_STORES(82541F68, actor_flag_release_counted, {
    uint32_t owner = ctx.r4.u32, counter = ctx.r5.u32;
    StoreOverlay memory(stores);
    if ((memory.Load16(owner + 70) & 1) == 0)
        return ctx.r3.u32;
    memory.Store16(counter + 148, uint16_t(memory.Load16(counter + 148) - 1));
    memory.Store16(owner + 70, uint16_t(memory.Load16(owner + 70) & 0xFFFE));
    return ctx.r3.u32;
})

// actor_prop_reference_reset_state(r3 actor index, r4 state) -> r3: 0
// when the actor's prop reference +1196 is NONE or the reference's byte
// +30 high nibble (signed, as << 24) is >= 2; else state bytes +36 / +37
// = 0, u16 +38 = 0, r3 = 1 (name unconfirmed).
H3_REPLACE_STORES(8253D9B8, actor_prop_reference_reset_state, {
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t reference = objects::Load32(actor + 1196);
    if (reference == 0xFFFFFFFF)
        return 0;
    uint32_t prop = Element(ctx, tls::kPropReferences, reference, kPropReferenceBytes);
    uint32_t nibble = (uint32_t(objects::Load8(prop + 30)) << 24) & 0xF0000000u;
    if (!(int32_t(nibble) < 0x20000000))
        return 0;
    stores.Store8(ctx.r4.u32 + 36, 0);
    stores.Store8(ctx.r4.u32 + 37, 0);
    stores.Store16(ctx.r4.u32 + 38, 0);
    return 1;
})

// actor_command_scripts_allow(r3 actor index, r4 script, r5 s16 limit, r6
// optional out byte) -> r3: 1 when the actor's chain of command scripts
// (TLS 148, 392 bytes; first +2688, next +16) is NONE-terminated with no
// script whose +12 is r4 and none whose s16 +32 is at or above r5's low
// half (signed); each script passed stores *r6 = 1. Else 0. Chains longer
// than the array's maximum count (stale snapshots) decline (name
// unconfirmed).
H3_REPLACE_STORES(824FBFF8, actor_command_scripts_allow, {
    StoreOverlay memory(stores);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t actors = memory.Load32(tls + tls::kActors);
    uint32_t actor = memory.Load32(actors + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kActorBytes;
    uint32_t handle = memory.Load32(actor + 2688);
    int32_t limit = int16_t(ctx.r5.u32);
    uint32_t out = ctx.r6.u32;
    for (uint32_t steps = 0; int32_t(handle) != -1; steps++)
    {
        uint32_t scripts = memory.Load32(tls + tls::kCommandScripts);
        if (steps > uint32_t(int32_t(memory.Load32(scripts + 32))) || steps > 0x10000)
            return std::nullopt;
        uint32_t script = memory.Load32(scripts + kDataOffset) + (handle & 0xFFFF) * kCommandScriptBytes;
        if (memory.Load32(script + 12) == ctx.r4.u32)
            return 0;
        if (int32_t(int16_t(memory.Load16(script + 32))) >= limit)
            return 0;
        if (out != 0)
            memory.Store8(out, 1);
        handle = memory.Load32(script + 16);
    }
    return 1;
})

// actor_timer_elapsed_check(r3 s16 index) -> r3: the TLS 388 entry (44
// bytes) with +0 NONE -> 0. Else byte +26 b; ticks = game time (TLS 188)
// +12 - entry +28; limit = fctiwz(single(single(tps s16 +4) x 5.0 + 0.5))
// (0x82024264, 0x82022DC0; tps and limit go through the red zone at -16,
// recorded): ticks below limit (signed) -> b == 0, else b (name
// unconfirmed).
H3_REPLACE_STORES(824FADB8, actor_timer_elapsed_check, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t entry = objects::Load32(tls + 388) + uint32_t(int32_t(int16_t(ctx.r3.u32)) * 44);
    if (int32_t(objects::Load32(entry + 0)) == -1)
        return 0;
    uint32_t start = objects::Load32(entry + 28);
    uint8_t flag = objects::Load8(entry + 26);
    uint32_t time = objects::Load32(tls + tls::kGameTimeGlobals);
    int64_t tps = int16_t(objects::Load16(time + 4));
    int32_t ticks = int32_t(objects::Load32(time + 12) - start);
    stores.Store64(ctx.r1.u32 - 16, uint64_t(tps));
    double scaled = Single(Single(double(tps)) * Real(kRealFive) + Real(kRealHalf));
    int32_t limit = ppc::Fctiwz(scaled);
    stores.Store32(ctx.r1.u32 - 16, uint32_t(limit));
    if (ticks < limit)
        return flag == 0 ? 1 : 0;
    return flag;
})

namespace
{
    // squad_group_iterator_next's body (8254E888, a frameless leaf that
    // uses r6 .. r11 only): what it stores and returns.
    std::optional<uint32_t> SquadGroupIteratorNext(StoreOverlay& memory, const PPCContext& ctx, uint32_t iterator)
    {
        uint32_t tlsBase = memory.Load32(ctx.r13.u32);
        auto element = [&](uint32_t slot, uint32_t index, uint32_t bytes) {
            return memory.Load32(memory.Load32(tlsBase + slot) + kDataOffset) + (index & 0xFFFF) * bytes;
        };
        for (uint32_t steps = 0;; steps++)
        {
            if (steps > kMaximumSteps)
                return std::nullopt;
            if (memory.Load32(iterator + 0) == 0)
                return 0;
            if (int32_t(memory.Load32(iterator + 12)) != -1)
            {
                uint32_t index = memory.Load32(iterator + 12), previous = memory.Load32(iterator + 8);
                uint32_t squad = element(tls::kSquads, index, kSquadBytes);
                memory.Store32(iterator + 8, index);
                memory.Store32(iterator + 16, previous);
                memory.Store32(iterator + 12, uint32_t(int32_t(int16_t(memory.Load16(squad + 120)))));
                return squad;
            }
            uint32_t group = memory.Load32(iterator + 0);
            if (group == memory.Load32(iterator + 4))
            {
                memory.Store32(iterator + 0, 0);
                return 0;
            }
            uint32_t child = memory.Load32(group + 12);
            if (int32_t(child) == -1)
            {
                uint32_t next = memory.Load32(memory.Load32(iterator + 0) + 16);
                memory.Store32(iterator + 0, element(tls::kSquadGroups, next, kSquadGroupBytes));
            }
            else
            {
                do
                {
                    if (++steps > kMaximumSteps)
                        return std::nullopt;
                    uint32_t at = element(tls::kSquadGroups, child, kSquadGroupBytes);
                    memory.Store32(iterator + 0, at);
                    child = memory.Load32(at + 4);
                } while (int32_t(child) != -1);
            }
            memory.Store32(iterator + 12, memory.Load32(memory.Load32(iterator + 0) + 8));
        }
    }
}

// squad_group_iterator_next(r3 iterator) -> r3 = the next squad (TLS 132,
// 176 bytes) or 0. Iterator: +0 group (TLS 324, 36 bytes), +4 the last
// group, +8 / +16 previous squads, +12 squad index. While +0: +12 not NONE
// -> +8 = +12, +16 = the old +8, +12 = the squad's s16 +120, return the
// squad. Else +0 == +4 -> +0 = 0, return 0; else descend: the group's
// +12 NONE -> +0 = group of +16's index; else +0 = each +4 child down
// from +12 to the one whose +4 is NONE; +12 = +0's +8
// (SquadGroupIteratorNext; name unconfirmed).
H3_REPLACE_STORES(8254E888, squad_group_iterator_next, {
    StoreOverlay memory(stores);
    return SquadGroupIteratorNext(memory, ctx, ctx.r3.u32);
})

// actor_recent_value_add(r3 actor index, r4 value, r5 byte) -> r3 as the
// original leaves it (the last slot's word, or r5's byte when it
// matched). r4 == the word at 0x8272D274 -> nothing. Four 6-byte slots at
// actor +1464 (byte +0, word +2): each slot holding r4 is found (byte
// cleared when r5's byte is 0). None found: s16 +1462 = (s16 +1462 + 1)
// rem 4 (truncated); that slot's byte = r5, word = r4 (name unconfirmed).
H3_REPLACE_STORES(82562330, actor_recent_value_add, {
    int32_t value = ctx.r4.s32;
    uint8_t flag = uint8_t(ctx.r5.u32);
    StoreOverlay memory(stores);
    if (value == int32_t(memory.Load32(kTargetNone)))
        return ctx.r3.u32;
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t slots = actor + 1464;
    bool found = false;
    uint32_t result = 0;
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t slot = slots + 6 * i;
        uint32_t word = memory.Load32(slot + 2);
        result = word;
        if (int32_t(word) != value)
            continue;
        found = true;
        result = flag;
        if (flag == 0)
            memory.Store8(slot + 0, 0);
    }
    if (found)
        return result;
    int32_t next = int32_t(int16_t(memory.Load16(actor + 1462))) + 1;
    next = int32_t(int16_t(next % 4));
    memory.Store16(actor + 1462, uint16_t(next));
    memory.Store8(slots + uint32_t(next) * 6, flag);
    int32_t index = int32_t(int16_t(memory.Load16(actor + 1462)));
    memory.Store32(slots + uint32_t(index) * 6 + 2, ctx.r4.u32);
    return result;
})

namespace
{
    // actor_pending_pair_set's body (825286C8), called with the stack
    // pointer sp (it stores the pair into its caller's frame).
    void PendingPairSet(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t index, uint32_t pair, bool force)
    {
        uint32_t actor = Element(ctx, tls::kActors, index, kActorBytes);
        memory.Store32(sp + 28, pair);
        if (force)
        {
            memory.Store32(actor + 1052, pair);
            memory.Store8(actor + 1056, 0);
            return;
        }
        if (memory.Load8(actor + 1056) != 0 || memory.Load32(actor + 1052) != pair)
            return;
        memory.Store32(actor + 1052, 0);
        memory.Store32(actor + 1056, 0);
        memory.Store8(actor + 1056, 0);
        memory.Store32(actor + 1052, 0xFFFF);
    }
}

// actor_pending_pair_set(r3 actor index, r4 pair, r5 byte) -> r3 = 0.
// stw r4 at +28 of the caller's frame (recorded). Byte set: actor +1052 =
// r4, byte +1056 = 0. Else with byte +1056 clear and s16 +1052 / +1054 ==
// r4's high / low halves: +1052 = 0, +1056 = 0, byte +1056 = 0, +1052 =
// 0xFFFF (name unconfirmed).
H3_REPLACE_STORES(825286C8, actor_pending_pair_set, {
    StoreOverlay memory(stores);
    PendingPairSet(memory, ctx, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32, uint8_t(ctx.r5.u32) != 0);
    return 0;
})

// unit_pending_pair_reset(r3 object) -> r3 as it came, the unit's actor
// (+364) for a biped, vehicle or giant, or 0 once its pair was handed to
// actor_pending_pair_set: the pair at +92 of the block at s16 +362 (byte
// +96 clear) leaves the actor; then +92 = 0xFFFF, +96 = 0. LR and the
// 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(8237BF38, unit_pending_pair_reset, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, result = ctx.r3.u32;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    uint32_t header = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset) + ((ctx.r3.u32 << 4) & 0x000FFFF0);
    uint32_t data = memory.Load32(header + 12);
    uint32_t block = data + uint32_t(int32_t(int16_t(memory.Load16(data + 362))));
    if ((objects::ShiftBit(memory.Load8(header + 3)) & 0x1003) != 0)
    {
        result = memory.Load32(data + 364);
        if (result != 0xFFFFFFFF && memory.Load8(block + 96) == 0)
        {
            PendingPairSet(memory, ctx, sp - 96, result, memory.Load32(block + 92), false);
            result = 0;
        }
    }
    memory.Store32(block + 92, 0);
    memory.Store32(block + 96, 0);
    memory.Store8(block + 96, 0);
    memory.Store32(block + 92, 0xFFFF);
    return result;
})

// actor_firing_mode_select(r3 actor index, r4 unit, r5 source) -> r3 as
// it came. Source byte +128 clear: u16 +1512 = 2, +1516 = 2; s16 +770 at
// least 7 -> +1516 = 2, byte +1636 = 1, u16 +1512 = 4. Set, with unit s16
// +70 bits 2 and 4: u16 +1512 = 4, +1516 = 5, +1520..+1528 = source
// +152..+160, +1760 = 0.2 (0x8203385C), byte +1567 = 1. Else u16 +1536 = 2,
// +1540 = 7, +1544 = source +144 (name unconfirmed).
H3_REPLACE_STORES(82541E80, actor_firing_mode_select, {
    uint32_t unit = ctx.r4.u32, source = ctx.r5.u32;
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    StoreOverlay memory(stores);
    if (memory.Load8(source + 128) == 0)
    {
        int32_t state = int32_t(int16_t(memory.Load16(actor + 770)));
        memory.Store16(actor + 1512, 2);
        memory.Store32(actor + 1516, 2);
        if (state < 7)
            return ctx.r3.u32;
        memory.Store32(actor + 1516, 2);
        memory.Store8(actor + 1636, 1);
        memory.Store16(actor + 1512, 4);
        return ctx.r3.u32;
    }
    uint32_t flags = uint32_t(int32_t(int16_t(memory.Load16(unit + 70))));
    if ((flags & 2) != 0 && (flags & 4) != 0)
    {
        uint32_t fifth = objects::FloatRegisterBits(memory.Load32(kRealFifth));
        memory.Store16(actor + 1512, 4);
        memory.Store32(actor + 1516, 5);
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(actor + 1520 + o, memory.Load32(source + 152 + o));
        memory.Store32(actor + 1760, fifth);
        memory.Store8(actor + 1567, 1);
        return ctx.r3.u32;
    }
    memory.Store16(actor + 1536, 2);
    uint32_t value = memory.Load32(source + 144);
    memory.Store32(actor + 1540, 7);
    memory.Store32(actor + 1544, value);
    return ctx.r3.u32;
})

namespace
{
    // squad_iterator_next_filtered's body (825063C0) called with the stack
    // pointer sp, return address lr and the caller's r30 / r31 (its frame
    // records them): what it stores, and r3. nullopt: decline.
    std::optional<uint32_t> SquadIteratorNextFiltered(StoreOverlay& memory, const PPCContext& ctx, uint32_t iterator, uint32_t sp,
        uint32_t lr, uint64_t r30, uint64_t r31)
    {
        constexpr uint32_t kTlsSquadEntries = 368;
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(sp - 112, sp);
        memory.Store32(iterator + 24, 0xFFFFFFFF);
        if (memory.Load32(iterator + 20) != 0xFFFFFFFF)
        {
            std::optional<uint32_t> squad = SquadGroupIteratorNext(memory, ctx, iterator);
            if (!squad)
                return std::nullopt;
            memory.Store32(iterator + 24, memory.Load32(iterator + 8));
            return *squad;
        }
        if (memory.Load32(iterator + 28) == 0xFFFFFFFF)
            return 0u;
        uint32_t tlsBase = memory.Load32(ctx.r13.u32);
        uint32_t entryIndex = memory.Load16(iterator + 34);
        int32_t entry = int16_t(uint16_t(entryIndex));
        for (uint32_t steps = 0;; steps++)
        {
            if (steps > kMaximumSteps)
                return std::nullopt;
            uint32_t current = memory.Load32(iterator + 28);
            memory.Store32(iterator + 24, current);
            uint32_t squad = memory.Load32(memory.Load32(tlsBase + tls::kSquads) + kDataOffset) + (current & 0xFFFF) * kSquadBytes;
            if (entry == -1)
                memory.Store32(iterator + 28, 0xFFFFFFFF);
            else
            {
                int32_t next = int16_t(memory.Load16(squad + 168));
                memory.Store32(iterator + 28, uint32_t(next));
                if (next == -1 && memory.Load8(iterator + 36) == 0)
                {
                    uint32_t element = memory.Load32(memory.Load32(tlsBase + kTlsSquadEntries) + kDataOffset) + entryIndex * 10;
                    int32_t first = int16_t(memory.Load16(element + 6));
                    memory.Store8(iterator + 36, 1);
                    memory.Store32(iterator + 28, uint32_t(first));
                }
            }
            if (squad != 0)
            {
                int32_t filter = int16_t(memory.Load16(iterator + 32));
                if (filter == -1)
                    return squad;
                uint8_t flag = memory.Load8(squad + 170);
                if (flag != 0)
                {
                    if (int16_t(memory.Load16(squad + 102)) == filter)
                        return squad;
                }
                else if (int16_t(memory.Load16(squad + 98)) == filter)
                    return squad;
            }
            memory.Store32(iterator + 24, 0xFFFFFFFF);
            if (memory.Load32(iterator + 28) == 0xFFFFFFFF)
                return 0u;
        }
    }
}

// squad_iterator_next_filtered(r3 iterator) -> the next squad or 0:
// +24 = NONE; +20 not NONE -> squad_group_iterator_next(r3) (8254E888,
// SquadGroupIteratorNext, frameless), +24 = +8, its r3. Else from +28
// (NONE -> 0): +24 = +28, squad = TLS 132 element; +28 = the squad's s16
// +168 when s16 +34 isn't -1 (else NONE); at the chain's end with byte
// +36 clear -> +36 = 1, +28 = s16 +6 of TLS 368's 10-byte element (u16
// +34). Filter s16 +32: -1, or the squad's s16 +102 (byte +170 set) / +98
// (clear) equal to it -> the squad; else +24 = NONE and on while +28
// isn't NONE (0 at the end). LR, r30 / r31 and the 112-byte frame
// recorded; chains past 0x10000 squads decline (name unconfirmed).
H3_REPLACE_STORES(825063C0, squad_iterator_next_filtered, {
    StoreOverlay memory(stores);
    return SquadIteratorNextFiltered(memory, ctx, ctx.r3.u32, ctx.r1.u32, uint32_t(ctx.lr), ctx.r30.u64, ctx.r31.u64);
})

// squad_actors_iterator_next(r3 iterator) -> the next actor's element, or
// 0. Iterator: +0 actor handle, +4 byte single-actor mode, +5 byte done, +8
// a squad iterator (825063C0's; +32 its squad), +48 a squad actor
// iterator (8211AB20 / 8211AB80's). Done -> +0 = NONE, 0. Single -> +5 =
// 1 and the +0 actor's element (TLS 92, 2700 bytes), or 0 for NONE. Else
// squad_actor_iterator_next(+48) (frameless; as its native: nothing with
// AI off, the +28 actor chain, +9 filter byte); an actor -> +0 = +52, it;
// none -> SquadIteratorNextFiltered(+8) (LR 0x820D50F4, r30 = 0, r31 =
// r3): none -> +0 = NONE, +5 = 1, 0; else squad_actor_iterator_new(+48,
// +32, 0) (frameless) and again. __savegprlr_29 and the 112-byte frame
// recorded; more than 0x10000 squads or 4096-actor chains decline (name
// unconfirmed).
H3_REPLACE_STORES(820D5040, squad_actors_iterator_next, {
    constexpr uint32_t kAiGlobalsEnabled = 1;
    constexpr uint32_t kAiGlobalsFirstActor = 20;
    constexpr uint32_t kMaxChain = 4096;
    constexpr uint32_t kMaxSquads = 0x10000;
    uint32_t iterator = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    if (memory.Load8(iterator + 5) != 0)
    {
        memory.Store32(iterator + 0, 0xFFFFFFFF);
        return 0u;
    }
    uint32_t tlsBase = memory.Load32(ctx.r13.u32);
    if (memory.Load8(iterator + 4) != 0)
    {
        uint32_t actor = memory.Load32(iterator + 0);
        memory.Store8(iterator + 5, 1);
        if (actor == 0xFFFFFFFF)
            return 0u;
        return (actor & 0xFFFF) * kActorBytes + memory.Load32(memory.Load32(tlsBase + tls::kActors) + kDataOffset);
    }
    uint32_t actors = iterator + 48;
    uint32_t globals = memory.Load32(tlsBase + tls::kAiGlobals);
    for (uint32_t squads = 0;; squads++)
    {
        if (squads > kMaxSquads)
            return std::nullopt;
        // squad_actor_iterator_next(+48).
        if (memory.Load8(globals + kAiGlobalsEnabled) != 0 && memory.Load32(actors + 8) != 0xFFFFFFFF)
        {
            uint8_t filter = memory.Load8(actors + 12);
            for (uint32_t steps = 0;; steps++)
            {
                if (steps > kMaxChain)
                    return std::nullopt;
                uint32_t next = memory.Load32(actors + 8);
                memory.Store32(actors + 4, next);
                uint32_t actor = (next & 0xFFFF) * kActorBytes + memory.Load32(memory.Load32(tlsBase + tls::kActors) + kDataOffset);
                memory.Store32(actors + 8, memory.Load32(actor + 28));
                if (filter == 0 || memory.Load8(actor + 9) != 0)
                {
                    if (actor != 0)
                    {
                        memory.Store32(iterator + 0, memory.Load32(iterator + 52));
                        return actor;
                    }
                    break;
                }
                memory.Store32(actors + 4, 0xFFFFFFFF);
                if (memory.Load32(actors + 8) == 0xFFFFFFFF)
                    break;
            }
        }
        std::optional<uint32_t> squad = SquadIteratorNextFiltered(memory, ctx, iterator + 8, frame, 0x820D50F4, 0, ctx.r3.u64);
        if (!squad)
            return std::nullopt;
        if (*squad == 0)
        {
            memory.Store32(iterator + 0, 0xFFFFFFFF);
            memory.Store8(iterator + 5, 1);
            return 0u;
        }
        // squad_actor_iterator_new(+48, +32, 0).
        if (memory.Load8(globals + kAiGlobalsEnabled) != 0)
        {
            uint32_t handle = memory.Load32(iterator + 32);
            memory.Store32(actors + 0, handle);
            memory.Store8(actors + 12, 0);
            memory.Store32(actors + 4, 0xFFFFFFFF);
            uint32_t first = handle == 0xFFFFFFFF
                ? globals + kAiGlobalsFirstActor
                : (handle & 0xFFFF) * kSquadBytes + memory.Load32(memory.Load32(tlsBase + tls::kSquads) + kDataOffset) + 108;
            memory.Store32(actors + 8, memory.Load32(first));
        }
    }
})
