// Effect queries on the effects data array (TLS 136, 156-byte elements)
// and their locations (TLS 200, 20-byte elements), decompiled as
// H3_REPLACE_STORES (docs/ROADMAP.md 6.3 milestone A; replace.h for the
// mechanism). Game state stays in guest memory. Names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <initializer_list>
#include <optional>

PPC_EXTERN_FUNC(sub_82232C40);  // data array lookup in TLS 520 (recompiled, pure)

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kEffectBytes = 156;
    constexpr uint32_t kTlsEffectLocations = 200;
    constexpr uint32_t kEffectLocationBytes = 20;

    // H3_CHECK_NATIVE watches output bytes only at plausible addresses.
    constexpr uint32_t kLowestGuestAddress = 0x10000;

    // sub_82142B10: the effect's location r4 steps along its location chain
    // (+8 low 16 bits = the next) when its definition's flags (+0) have bit
    // 1, else its first location (effect +72).
    uint32_t EffectLocation(const PPCContext& ctx, uint32_t effect, int32_t steps)
    {
        uint32_t locations = objects::Load32(objects::TlsSlot(ctx, kTlsEffectLocations) + objects::kDataArrayElements);
        uint32_t location = locations + (objects::Load32(effect + 72) & 0xFFFF) * kEffectLocationBytes;
        uint32_t definitionFlags = objects::Load32(objects::RawTagAddress(objects::Load32(effect + 8)));
        if (((definitionFlags >> 1) & 1) == 0 || steps <= 0)
            return location;
        for (int32_t i = 0; i < steps; i++)
            location = locations + (objects::Load32(location + 8) & 0xFFFF) * kEffectLocationBytes;
        return location;
    }
}

// effect_get_location_progress(r3 effect, r4 location index, r5 u16 id, r6
// out real) -> 0-2: 2 (out = 1) for NONE or when the effect's location
// r4 isn't that one (u8 +3 = r4, u16 +4 = r5); else out = its +12 / +16
// (0 unless its +2 bit 0) and 0 while the location is in progress (+2
// bit 0 set, bit 1 clear) and the effect is (flag bit 12, or, with
// neither bit 5 nor bit 1, its +68 entry missing or NONE in TLS 520's
// array), else 1 + effect flags bit 22. Constants: 0x82020000 + 8700 =
// 0x820221FC (1), + 800 = 0x8202251C (0) (name unconfirmed).
H3_REPLACE_STORES(82146870, effect_get_location_progress, {
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    uint32_t effectIndex = ctx.r3.u32, out = ctx.r6.u32;
    int32_t locationIndex = int32_t(ctx.r4.u32);
    if (run == h3::native::Run::Check && out >= kLowestGuestAddress)
        stores.Watch(out, 4);
    if (effectIndex == objects::kNone)
    {
        stores.Store32(out, objects::FloatRegisterBits(objects::Load32(kRealOne)));
        return 2u;
    }
    uint32_t effect = objects::Load32(objects::TlsSlot(ctx, tls::kEffects) + objects::kDataArrayElements) +
        (effectIndex & 0xFFFF) * kEffectBytes;
    uint32_t flags = objects::Load32(effect + 4);
    bool active;
    if (((flags >> 5) & 1) || ((flags >> 1) & 1))
        active = ((flags >> 12) & 1) != 0;
    else
    {
        uint32_t entry = objects::Load32(effect + 68);
        if (entry == objects::kNone || h3::native::Call(ctx, base, sub_82232C40, entry) != 0)
            active = true;
        else
            active = ((flags >> 12) & 1) != 0;
    }
    uint32_t location = EffectLocation(ctx, effect, locationIndex);
    if (int32_t(objects::Load8(location + 3)) != locationIndex || objects::Load16(location + 4) != (ctx.r5.u32 & 0xFFFF))
    {
        stores.Store32(out, objects::FloatRegisterBits(objects::Load32(kRealOne)));
        return 2u;
    }
    uint8_t locationFlags = objects::Load8(location + 2);
    bool started = (locationFlags & 1) != 0;
    bool inProgress = started && (locationFlags & 2) == 0;
    if (started)
        stores.Store32(out, objects::SingleBits(objects::Single(
            double(objects::LoadFloat(location + 12)) / double(objects::LoadFloat(location + 16)))));
    else
        stores.Store32(out, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    if (active && inProgress)
        return 0u;
    return ((flags >> 22) & 1) ? 2u : 1u;
})

// effect_detach_from_object(r3 effect) -> r3 when the handle doesn't
// resolve in the effects array (TLS 136; datum_try_and_get's checks),
// else the effect's object's data (+48; object_try_and_get_and_verify_type
// with any type, inlined) or 0. Clears (+4 = NONE) the first of the
// object's 8-byte attachments (count s16 +322 / 8, at data + s16 +324)
// that is kind 2 (byte +0) and holds this effect (name unconfirmed).
namespace
{
    // effect_detach_from_object's body (82234B98, frameless) through
    // memory: what it stores, and r3.
    std::optional<uint32_t> EffectDetach(h3::native::cseries::StoreOverlay& memory, const PPCContext& ctx, uint32_t effect)
    {
        constexpr uint32_t kTlsEffects = 136;
        namespace cseries = h3::native::cseries;
        uint32_t element = cseries::DatumTryAndGet(objects::TlsSlot(ctx, kTlsEffects), effect);
        if (element == 0)
            return effect;
        uint32_t header = cseries::DatumTryAndGet(objects::TlsSlot(ctx, objects::kTlsObjects), memory.Load32(element + 48));
        if (header == 0)
            return 0u;
        uint32_t type = memory.Load8(header + 3) & 63u;  // slw: 32-63 give 0
        if (type >= 32)
            return 0u;
        uint32_t data = memory.Load32(header + 12);
        if (data == 0)
            return 0u;
        int32_t count = int32_t(uint32_t(int32_t(int16_t(memory.Load16(data + 322)))) >> 3);
        uint32_t entries = data + uint32_t(int32_t(int16_t(memory.Load16(data + 324))));
        if (count > 0x10000)
            return std::nullopt;  // a negative s16 count: the original walks far
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t entry = entries + uint32_t(i) * 8;
            if (memory.Load32(entry + 4) == effect && memory.Load8(entry) == 2)
            {
                memory.Store32(entry + 4, objects::kNone);
                break;
            }
        }
        return data;
    }
}

H3_REPLACE_STORES(82234B98, effect_detach_from_object, {
    h3::native::cseries::StoreOverlay memory(stores);
    return EffectDetach(memory, ctx, ctx.r3.u32);
})

// effect_mark_stopping(r3 effect, r4 byte detach) -> r3 (effect_detach's
// result when it ran): the effect (TLS 136, datum_try_and_get's checks;
// else nothing); detach -> effect_detach_from_object (EffectDetach, LR
// 0x820F81CC, frameless); +12 not NONE -> the TLS 4 element (28 bytes) u16
// +4 |= 2, +12 = NONE; +4 |= 0x20; +128 = definition (tag table
// 0x827CFF0C +4 of the +8 tag) +16, or +88 when +48 is not NONE (lfs /
// stfs). LR, r30 / r31 and the 112-byte frame recorded (name unconfirmed).
namespace
{
    // effect_mark_stopping's body (820F8140) called with the stack pointer
    // sp, return address lr and the caller's r30 / r31 (64 bits) at the bl:
    // what it stores (its frame included), and r3.
    std::optional<uint32_t> EffectMarkStopping(h3::native::cseries::StoreOverlay& memory, const PPCContext& ctx, uint32_t sp,
        uint32_t lr, uint64_t r30, uint64_t r31, uint32_t effect, uint32_t detach)
    {
        constexpr uint32_t kTlsEffects = 136;
        constexpr uint32_t kTlsEffectLinks = 4;
        constexpr uint32_t kTagTable = 0x827CFF0C;
        memory.Store32(sp - 8, lr);
        h3::native::cseries::StoreRegister(memory, sp - 24, r30);
        h3::native::cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(sp - 112, sp);
        uint32_t tls = memory.Load32(ctx.r13.u32);
        uint32_t element = h3::native::cseries::DatumTryAndGet(memory.Load32(tls + kTlsEffects), effect);
        if (element == 0)
            return effect;
        uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(element + 8) << 3) & 0x0007FFF8) + 4);
        uint32_t result = effect;
        if ((detach & 0xFF) != 0)
        {
            std::optional<uint32_t> detached = EffectDetach(memory, ctx, effect);
            if (!detached)
                return std::nullopt;
            result = *detached;
        }
        uint32_t link = memory.Load32(element + 12);
        if (link != 0xFFFFFFFF)
        {
            uint32_t entry = memory.Load32(memory.Load32(tls + kTlsEffectLinks) + 68) + (link & 0xFFFF) * 28;
            memory.Store16(entry + 4, uint16_t(memory.Load16(entry + 4) | 2));
            memory.Store32(element + 12, 0xFFFFFFFF);
        }
        memory.Store32(element + 4, memory.Load32(element + 4) | 32);
        uint32_t source = memory.Load32(element + 48) == 0xFFFFFFFF ? definition + 16 : definition + 88;
        memory.Store32(element + 128, objects::FloatRegisterBits(memory.Load32(source)));
        return result;
    }
}

H3_REPLACE_STORES(820F8140, effect_mark_stopping, {
    h3::native::cseries::StoreOverlay memory(stores);
    return EffectMarkStopping(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r30.u64, ctx.r31.u64, ctx.r3.u32, ctx.r4.u32);
})

// effect_links_stop(r3 owner, r5 byte clear links) -> r3: LR, r30 / r31
// and the 112-byte frame recorded. Clear links: each of the +56 / +64
// TLS 4 links (28-byte elements) that is not NONE gets u16 +4 |= 2 and
// the pair +56 / +60 (+64 / +68) = NONE. Then each of the effects +72 /
// +76 / +80 that is not NONE -> effect_mark_stopping(effect, 1)
// (EffectMarkStopping, LR 0x82249F94 / AC / C4, r30 = -1, r31 = the
// owner) and the word = NONE. r3 = the last mark's result, or the last
// word read (NONE) (name unconfirmed).
H3_REPLACE_STORES(82249EE0, effect_links_stop, {
    constexpr uint32_t kTlsEffectLinks = 4;
    h3::native::cseries::StoreOverlay memory(stores);
    uint32_t owner = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 112;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    h3::native::cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    h3::native::cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    if ((ctx.r5.u32 & 0xFF) != 0)
    {
        for (uint32_t offset : { 56u, 64u })
        {
            uint32_t link = memory.Load32(owner + offset);
            if (link == 0xFFFFFFFF)
                continue;
            uint32_t entry = (link & 0xFFFF) * 28 + memory.Load32(memory.Load32(tls + kTlsEffectLinks) + 68);
            memory.Store16(entry + 4, uint16_t(memory.Load16(entry + 4) | 2));
            memory.Store32(owner + offset, 0xFFFFFFFF);
            memory.Store32(owner + offset + 4, 0xFFFFFFFF);
        }
    }
    const uint32_t returns[] = { 0x82249F94, 0x82249FAC, 0x82249FC4 };
    uint32_t result = 0;
    for (uint32_t i = 0; i < 3; i++)
    {
        uint32_t effect = memory.Load32(owner + 72 + 4 * i);
        result = effect;
        if (effect == 0xFFFFFFFF)
            continue;
        std::optional<uint32_t> marked =
            EffectMarkStopping(memory, ctx, frame, returns[i], 0xFFFFFFFFFFFFFFFFull, ctx.r3.u64, effect, 1);
        if (!marked)
            return std::nullopt;
        result = *marked;
        memory.Store32(owner + 72 + 4 * i, 0xFFFFFFFF);
    }
    return result;
})

#endif

// effect_hidden_update(r3 effect) -> whether it stopped: flag 4 = hidden:
// for first-person ones (flag 0x10000) while TLS 284's byte +3 is clear,
// else not with TLS 184's byte +5 or definition flag 0x20, and else by
// whether its cluster (+32 s8 bsp, +33; none: hidden) is in one of the
// visible sets (TLS 128 + 64056 / 63544 with definition flag 0x200). One
// newly hidden, without flags 1 and 0x200, stops and is detached. LR and
// the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(82239350, effect_hidden_update, {
    h3::native::cseries::StoreOverlay memory(stores);
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kTlsEffects = 136;
    uint32_t handle = ctx.r3.u32, frame = h3::native::cseries::PushFrame(memory, ctx, 32, 96);
    uint32_t effect = memory.Load32(objects::TlsSlot(ctx, kTlsEffects) + 68) + (handle & 0xFFFF) * 156;
    uint32_t definition = objects::RawTagAddress(memory.Load32(effect + 8)), flags = memory.Load32(effect + 4);
    uint32_t globals = objects::TlsSlot(ctx, 184);
    bool hidden = true;
    if ((flags & 0x10000) != 0)
        hidden = memory.Load8(objects::TlsSlot(ctx, 284) + 3) == 0;
    else if ((globals != 0 && memory.Load8(globals + 5) != 0) || (memory.Load32(definition) & 0x20) != 0)
        hidden = false;
    else if (memory.Load8(effect + 32) != 255)
    {
        uint32_t cluster = memory.Load8(effect + 33), sets = (memory.Load32(definition) & 0x200) != 0 ? 15886 : 16014;
        uint32_t word = uint32_t(int32_t(int8_t(memory.Load8(effect + 32))) * 8) + (cluster >> 5) + sets;
        hidden = (memory.Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + word * 4) & (1u << (cluster & 31))) == 0;
    }
    if (hidden == ((flags & 4) != 0))
        return 0;
    flags = hidden ? flags | 4 : flags & ~4u;
    memory.Store32(effect + 4, flags);
    if (!hidden || (flags & 0x201) != 0)
        return 0;
    if (!EffectMarkStopping(memory, ctx, frame, 0x8223950C, ctx.r30.u64, ctx.r31.u64, handle, 1))
        return std::nullopt;
    return 1;
})
