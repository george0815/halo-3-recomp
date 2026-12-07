// Actor / prop writers (docs/ROADMAP.md 6.4 simulation, AI): firing state
// resets, prop reference unlinking and clearing, a pending action's
// countdown, a recent-target slot table and a behavior's prop-reference
// check, decompiled as H3_REPLACE_STORES (replace.h). Actors are TLS 92
// (2700 bytes), prop references TLS 104 (60 bytes), props TLS 144 (196
// bytes). None of them calls anything. 82561490 declines when the host is
// in flush mode (ppc::FlushModeOn); the others have no float arithmetic.
// Reads that follow a store go through a StoreOverlay. Every original is
// frameless and stack-free. Names are guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kDataOffset = 68;     // data array: the elements
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kPropReferenceBytes = 60;
    constexpr uint32_t kPropBytes = 196;
    constexpr uint32_t kTlsPropTargets = 360; // data array, 256-byte elements (+116 the record 82552D78 clears)

    // lis -32253 (0x82030000) + 10496: 20.0. lis -32254 (0x82020000) +
    // 10320: 10.0; - 820 more: 0.0; + 31440 more: 7.5.
    constexpr uint32_t kRealTwenty = 0x82032900;
    constexpr uint32_t kRealTen = 0x82022850;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealSevenAndHalf = 0x8202A320;
    // lis -32141 (0x82730000) - 11660: the word 82533408 compares an
    // actor's +1488 with (NONE in the image; Batch 22's 825622D8 copies it).
    constexpr uint32_t kActorWord1488Reset = 0x8272D274;

    uint32_t Element(const StoreOverlay& memory, const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return memory.Load32(memory.Load32(memory.Load32(ctx.r13.u32) + slot) + kDataOffset) + (index & 0xFFFF) * bytes;
    }
    uint32_t Element(const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return objects::Load32(objects::TlsSlot(ctx, slot) + kDataOffset) + (index & 0xFFFF) * bytes;
    }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
}

// actor_reset_firing_state_full(r3 actor) -> r3 as it came: u16 +1512 =
// 4, +1516 = 2; byte +1567 = 1 when byte +1836 is set and u16 +1828 == 1;
// then bytes +1627 / +1636 / +1630 = 1, u16 +1406 = 0 (name unconfirmed).
H3_REPLACE_STORES(8252CDD8, actor_reset_firing_state_full, {
    StoreOverlay memory(stores);
    uint32_t actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    memory.Store16(actor + 1512, 4);
    memory.Store32(actor + 1516, 2);
    actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    if (memory.Load8(actor + 1836) != 0 && memory.Load16(actor + 1828) == 1)
        memory.Store8(actor + 1567, 1);
    memory.Store8(actor + 1627, 1);
    memory.Store8(actor + 1636, 1);
    memory.Store8(actor + 1630, 1);
    memory.Store16(actor + 1406, 0);
    return ctx.r3.u32;
})

// prop_link_unlink(r3 link) -> r3 as it came: link +44 / +48 are the
// previous / next prop references. The previous one (+48 NONE: the prop
// of link +12, its +32 head) takes +44 as its next (prop reference +44);
// the next one (+44 not NONE) takes +48 as its previous (+48); then link
// +12 / +48 / +44 = NONE (name unconfirmed).
H3_REPLACE_STORES(825575D8, prop_link_unlink, {
    uint32_t link = ctx.r3.u32;
    StoreOverlay memory(stores);
    uint32_t next = memory.Load32(link + 48);
    if (next == objects::kNone)
    {
        uint32_t prop = Element(memory, ctx, tls::kProps, memory.Load32(link + 12), kPropBytes);
        memory.Store32(prop + 32, memory.Load32(link + 44));
    }
    else
    {
        uint32_t reference = Element(memory, ctx, tls::kPropReferences, next, kPropReferenceBytes);
        memory.Store32(reference + 44, memory.Load32(link + 44));
    }
    uint32_t previous = memory.Load32(link + 44);
    if (previous != objects::kNone)
    {
        uint32_t reference = Element(memory, ctx, tls::kPropReferences, previous, kPropReferenceBytes);
        memory.Store32(reference + 48, memory.Load32(link + 48));
    }
    memory.Store32(link + 12, objects::kNone);
    memory.Store32(link + 48, objects::kNone);
    memory.Store32(link + 44, objects::kNone);
    return ctx.r3.u32;
})

// actor_pending_action_update(r3 actor) -> 0 or 3: s16 +1168 NONE or byte
// +60 clear -> 0; +1168 0 or 1 (unsigned compare) -> 3; other than 2 ->
// 0; 2 with s16 +1170 >= 1 -> 3; else byte +1164 = 1 when byte +1165 is
// set, then u16 +1168 / +1170 = NONE, bytes +1165 / +1166 = 0, r3 = 0
// (name unconfirmed).
H3_REPLACE_STORES(82571B68, actor_pending_action_update, {
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    int32_t state = objects::LoadS16(actor + 1168);
    if (state == -1)
        return 0;
    if (objects::Load8(actor + 60) == 0)
        return 0;
    if (uint32_t(state) < 2)
        return 3;
    if (uint32_t(state) != 2)
        return 0;
    if (objects::LoadS16(actor + 1170) >= 1)
        return 3;
    StoreOverlay memory(stores);
    if (memory.Load8(actor + 1165) != 0)
        memory.Store8(actor + 1164, 1);
    actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    memory.Store16(actor + 1168, 0xFFFF);
    memory.Store16(actor + 1170, 0xFFFF);
    memory.Store8(actor + 1165, 0);
    memory.Store8(actor + 1166, 0);
    return 0;
})

// actor_recent_target_remember(r3 actor, r4 target) -> r3 as it came:
// four (target, tick) pairs at +1076: the slot already holding r4, else
// the one with the smallest tick (signed, strictly below 0x7FFFFFFF; -1
// when none is, which writes at +1068 / +1072 as the original does) gets
// r4 and the game time (TLS 188 +12) (name unconfirmed).
H3_REPLACE_STORES(825689B8, actor_recent_target_remember, {
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t target = ctx.r4.u32;
    int32_t best = 0x7FFFFFFF;
    int32_t slot = -1;
    for (int32_t i = 0; i < 4; i++)
    {
        if (objects::Load32(actor + 1076 + 8 * uint32_t(i)) == target)
        {
            slot = i;
            break;
        }
        int32_t tick = int32_t(objects::Load32(actor + 1080 + 8 * uint32_t(i)));
        if (tick < best)
        {
            best = tick;
            slot = i;
        }
    }
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    StoreOverlay memory(stores);
    uint32_t at = actor + uint32_t(slot) * 8;
    memory.Store32(at + 1076, target);
    memory.Store32(at + 1080, memory.Load32(time + 12));
    return ctx.r3.u32;
})

// actor_search_timer_advance(r4 actor, r5 search or 0) -> r3: byte +1816
// clear -> nothing. Without a search: +1920 += 20.0, r3 = 1. With one, by
// s16 +8 (unsigned compare): 0 adds 20.0, 1 adds 10.0, else 0.0, and
// (+1820 - 7.5 below 0.0, or its square below the search's +48; a NaN
// square doesn't mark) byte +77 = 1 and, with the actor's byte +20 clear, byte +76 =
// 0; the search's +88 += the step. r3 = 1 without a search, else its byte
// +76 (name unconfirmed).
H3_REPLACE_STORES(82561490, actor_search_timer_advance, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t actor = ctx.r4.u32, search = ctx.r5.u32;
    StoreOverlay memory(stores);
    if (memory.Load8(actor + 1816) != 0)
    {
        if (search == 0)
        {
            memory.Store32(actor + 1920, SingleBits(Single(Real(memory, actor + 1920) + Real(memory, kRealTwenty))));
            return 1;
        }
        uint32_t kind = uint32_t(int32_t(int16_t(memory.Load16(search + 8))));
        double step = Real(memory, kRealZero);
        if (kind < 1)
            step = Real(memory, kRealTwenty);
        else if (kind == 1)
            step = Real(memory, kRealTen);
        else
        {
            double f0 = Single(Real(memory, actor + 1820) - Real(memory, kRealSevenAndHalf));
            bool mark = true;
            if (!(f0 < step))
            {
                f0 = Single(f0 * f0);
                if (!(Real(memory, search + 48) > f0))
                    mark = false;
            }
            if (mark)
            {
                memory.Store8(search + 77, 1);
                if (memory.Load8(actor + 20) == 0)
                    memory.Store8(search + 76, 0);
            }
        }
        memory.Store32(search + 88, SingleBits(Single(Real(memory, search + 88) + step)));
    }
    if (search == 0)
        return 1;
    return memory.Load8(search + 76);
})

// actor_behavior_check_prop_reference(r3 actor, r4 behavior, r5 state)
// -> r3: -1 when the actor's prop reference +1196 is NONE. Behavior byte
// +40 set: state bytes +37 = 1, u16 +40 = 2, +38 / +36 = 1, r3 = 5. Else
// -2 when the reference's byte +30 high nibble (signed, as << 24) is >= 2;
// -1 when actor +1488 equals the word 0x8272D274; -2 when byte +1836 is
// set and u16 +1828 == 1; else -1 (name unconfirmed).
H3_REPLACE_STORES(82533408, actor_behavior_check_prop_reference, {
    uint32_t actor = Element(ctx, tls::kActors, ctx.r3.u32, kActorBytes);
    uint32_t reference = objects::Load32(actor + 1196);
    if (reference == objects::kNone)
        return objects::kNone;
    uint32_t state = ctx.r5.u32;
    uint32_t prop = Element(ctx, tls::kPropReferences, reference, kPropReferenceBytes);
    if (objects::Load8(ctx.r4.u32 + 40) != 0)
    {
        stores.Store8(state + 37, 1);
        stores.Store16(state + 40, 2);
        stores.Store8(state + 38, 1);
        stores.Store8(state + 36, 1);
        return 5;
    }
    int32_t nibble = int32_t((uint32_t(objects::Load8(prop + 30)) << 24) & 0xF0000000u);
    if (nibble >= 0x20000000)
        return uint32_t(-2);
    if (objects::Load32(actor + 1488) == objects::Load32(kActorWord1488Reset))
        return objects::kNone;
    if (objects::Load8(actor + 1836) != 0 && objects::Load16(actor + 1828) == 1)
        return uint32_t(-2);
    return objects::kNone;
})

// prop_reference_clear_target(r3 prop reference, r4 byte clear-flags) ->
// r3 as it came: the reference's +20 target (not NONE) in TLS 360
// (256-byte elements) +116: u16 +76 / +106 / +100 = 0, u16 +0's low 7
// bits = 6; r4 set: the reference's prop (+12) s16 +48 &= ~0xE; then the
// prop's bytes +78 / +79 = 0 (name unconfirmed).
H3_REPLACE_STORES(82552D78, prop_reference_clear_target, {
    StoreOverlay memory(stores);
    uint32_t reference = Element(memory, ctx, tls::kPropReferences, ctx.r3.u32, kPropReferenceBytes);
    uint32_t target = memory.Load32(reference + 20);
    if (target != objects::kNone)
    {
        uint32_t record = Element(memory, ctx, kTlsPropTargets, target, 256);
        if (record != 0 && record + 116 != 0)
        {
            record += 116;
            uint32_t flags = uint32_t(int32_t(int16_t(memory.Load16(record + 0))));
            memory.Store16(record + 76, 0);
            memory.Store16(record + 106, 0);
            memory.Store16(record + 100, 0);
            flags = (flags & ~0x7Fu) | 6;
            memory.Store16(record + 0, uint16_t(flags));
        }
    }
    if ((ctx.r4.u32 & 0xFF) != 0)
    {
        uint32_t prop = Element(memory, ctx, tls::kProps, memory.Load32(reference + 12), kPropBytes);
        uint32_t flags = uint32_t(int32_t(int16_t(memory.Load16(prop + 48)))) & ~0xEu;
        memory.Store16(prop + 48, uint16_t(flags));
    }
    uint32_t prop = Element(memory, ctx, tls::kProps, memory.Load32(reference + 12), kPropBytes);
    memory.Store8(prop + 78, 0);
    memory.Store8(prop + 79, 0);
    return ctx.r3.u32;
})
