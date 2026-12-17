// Actor / prop writers (docs/ROADMAP.md 6.4 simulation, AI): firing state
// resets, prop reference unlinking and clearing, a pending action's
// countdown, a recent-target slot table and a behavior's prop-reference
// check, decompiled as H3_REPLACE_STORES (replace.h). Actors are TLS 92
// (2700 bytes), prop references TLS 104 (60 bytes), props TLS 144 (196
// bytes). None of them calls anything. 82561490 declines when the host is
// in flush mode (ppc::FlushModeOn); the others have no float arithmetic.
// Reads that follow a store go through a StoreOverlay. Every original is
// frameless and stack-free. Names are guesses ("name unconfirmed").

#include "cseries/data_array.h"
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
namespace
{
    // prop_link_unlink's body (825575D8, frameless) through memory.
    void PropLinkUnlink(StoreOverlay& memory, const PPCContext& ctx, uint32_t link)
    {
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
    }
}

H3_REPLACE_STORES(825575D8, prop_link_unlink, {
    StoreOverlay memory(stores);
    PropLinkUnlink(memory, ctx, ctx.r3.u32);
    return ctx.r3.u32;
})

// actor_remove_from_group(r3 group handle, r4 actor handle) -> r3 (the
// last unlinked prop reference when any ran): the TLS 160 group (264
// bytes) +32 actor chain (actor +112 links; step cap): the actor found ->
// its link = its +112, +108 = NONE; then every prop reference of the
// actor's +100 list (TLS 104, 60 bytes, +36 next read before the call)
// goes through prop_link_unlink (PropLinkUnlink, frameless), and the
// group's u16 +16 - 1. Not found: nothing. LR, r31 and the 96-byte frame
// recorded (name unconfirmed).
H3_REPLACE_STORES(82555490, actor_remove_from_group, {
    constexpr uint32_t kTlsGroups = 160;
    constexpr uint32_t kMaxChain = 4096;
    uint32_t actorHandle = ctx.r4.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    h3::native::cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 96, sp);
    uint32_t group = Element(memory, ctx, kTlsGroups, ctx.r3.u32, 264);
    uint32_t link = group + 32;
    if (memory.Load32(link) == objects::kNone)
        return ctx.r3.u32;
    uint32_t actor = 0;
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t handle = memory.Load32(link);
        actor = Element(memory, ctx, tls::kActors, handle, kActorBytes);
        if (handle == actorHandle)
            break;
        link = actor + 112;
        if (memory.Load32(link) == objects::kNone)
            return ctx.r3.u32;
    }
    memory.Store32(link, memory.Load32(actor + 112));
    memory.Store32(actor + 108, objects::kNone);
    uint32_t result = ctx.r3.u32;
    uint32_t reference = memory.Load32(Element(memory, ctx, tls::kActors, actorHandle, kActorBytes) + 100);
    for (uint32_t steps = 0; reference != objects::kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t element = Element(memory, ctx, tls::kPropReferences, reference, kPropReferenceBytes);
        reference = memory.Load32(element + 36);
        PropLinkUnlink(memory, ctx, element);
        result = element;
    }
    memory.Store16(group + 16, uint16_t(memory.Load16(group + 16) - 1));
    return result;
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

// prop_reference_level_update(r3 prop reference, r4 state) -> r3 as it
// came, or prop_reference_get_target_record's result (820AF9F0, inlined:
// TLS 360 element of +20 (256 bytes) + 4, or the +12 prop's element + 84
// when +20 is NONE) once it ran. LR and the 96-byte frame recorded. The
// +12 prop's byte +43 clear, or the record's byte +100 set -> state +64 =
// 0.0. Else state +64 above 1.0 (`ble`: NaN not) -> 1.0; the target:
// byte r3 +6 == 3 -> 1.0, else the high nibble of byte r3 +30 as a signed
// << 24 below 0x20000000 or s8 state +52 == 4 -> 0.0, 3 -> 0.3 (0x82022518),
// 2 -> 0.6 (0x82022514), else 0.8 (0x82022510); target < +64 (`bge` skips:
// NaN takes the target) -> +64 = single(+64 x 0.995 + single(target x
// 0.005)) (0x82000BCC / 0x82000BD0, fmuls then fmadds), else +64 = the
// target (name unconfirmed).
H3_REPLACE_STORES(82563F78, prop_reference_level_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kLevelThree = 0x82022518;
    constexpr uint32_t kLevelTwo = 0x82022514;
    constexpr uint32_t kLevelOther = 0x82022510;
    constexpr uint32_t kKeep = 0x82000BCC;
    constexpr uint32_t kBlend = 0x82000BD0;
    StoreOverlay memory(stores);
    uint32_t reference = ctx.r3.u32, state = ctx.r4.u32, sp = ctx.r1.u32;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    uint32_t prop = Element(memory, ctx, tls::kProps, memory.Load32(reference + 12), kPropBytes);
    uint32_t zeroBits = objects::FloatRegisterBits(objects::Load32(kRealZero));
    if (memory.Load8(prop + 43) == 0)
    {
        memory.Store32(state + 64, zeroBits);
        return reference;
    }
    uint32_t target = memory.Load32(reference + 20);
    uint32_t record = target != objects::kNone
        ? memory.Load32(memory.Load32(memory.Load32(ctx.r13.u32) + kTlsPropTargets) + kDataOffset) + ((target << 8) & 0x00FFFF00) + 4
        : prop + 84;
    if (memory.Load8(record + 100) != 0)
    {
        memory.Store32(state + 64, zeroBits);
        return record;
    }
    if (Real(memory, state + 64) > Real(memory, kRealOne))
        memory.Store32(state + 64, objects::FloatRegisterBits(objects::Load32(kRealOne)));
    uint32_t levelAt = kRealOne;
    if (memory.Load8(reference + 6) != 3)
    {
        int32_t nibble = int32_t((uint32_t(memory.Load8(reference + 30)) << 24) & 0xF0000000);
        int32_t kind = int8_t(memory.Load8(state + 52));
        if (nibble < 0x20000000 || kind == 4)
            levelAt = kRealZero;
        else if (kind == 3)
            levelAt = kLevelThree;
        else if (kind == 2)
            levelAt = kLevelTwo;
        else
            levelAt = kLevelOther;
    }
    double level = Real(memory, levelAt);
    double current = Real(memory, state + 64);
    if (level < current)
    {
        double blended = Single(level * Real(memory, kBlend));
        memory.Store32(state + 64, SingleBits(current * Real(memory, kKeep) + blended));
        return record;
    }
    memory.Store32(state + 64, objects::FloatRegisterBits(memory.Load32(levelAt)));
    return record;
})
