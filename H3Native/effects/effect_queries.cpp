// Effect queries on the effects data array (TLS 136, 156-byte elements)
// and their locations (TLS 200, 20-byte elements), decompiled as
// H3_REPLACE_STORES (docs/ROADMAP.md 6.3 milestone A; replace.h for the
// mechanism). Game state stays in guest memory. Names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/data_array.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>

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
H3_REPLACE_STORES(82234B98, effect_detach_from_object, {
    constexpr uint32_t kTlsEffects = 136;
    namespace cseries = h3::native::cseries;
    uint32_t effect = ctx.r3.u32;
    uint32_t element = cseries::DatumTryAndGet(objects::TlsSlot(ctx, kTlsEffects), effect);
    if (element == 0)
        return effect;
    uint32_t header = cseries::DatumTryAndGet(objects::TlsSlot(ctx, objects::kTlsObjects), objects::Load32(element + 48));
    if (header == 0)
        return 0u;
    uint32_t type = objects::Load8(header + 3) & 63u;  // slw: 32-63 give 0
    if (type >= 32)
        return 0u;
    uint32_t data = objects::Load32(header + 12);
    if (data == 0)
        return 0u;
    int32_t count = int32_t(uint32_t(int32_t(objects::LoadS16(data + 322))) >> 3);
    uint32_t entries = data + uint32_t(int32_t(objects::LoadS16(data + 324)));
    if (count > 0x10000)
        return std::nullopt;  // a negative s16 count: the original walks far
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t entry = entries + uint32_t(i) * 8;
        if (objects::Load32(entry + 4) == effect && objects::Load8(entry) == 2)
        {
            stores.Store32(entry + 4, objects::kNone);
            break;
        }
    }
    return data;
})

#endif
