// Object queries that write their answer to caller-provided outputs (the
// caller's stack, mostly), decompiled as H3_REPLACE_STORES, and readers
// that need a stack buffer for a recompiled callee (docs/ROADMAP.md 6.3
// milestone A; replace.h for the mechanism). Game state stays in guest
// memory; tags are read the way the originals read them (RawTagAddress, no
// checks). Names are guesses unless a comment says otherwise.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_8210DF38);  // object_get_early_mover_index (recompiled, pure)
PPC_EXTERN_FUNC(sub_820DA2E8);  // object real getter (recompiled, pure; f1)
PPC_EXTERN_FUNC(sub_8209A080);
PPC_EXTERN_FUNC(sub_820EBA28);  // object_get_timer_fraction_remaining (native, object_queries.cpp; f1)  // object_get_origin (r3 object, r4 point out) (recompiled; writes the point only)

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    // H3_CHECK_NATIVE watches output bytes only at plausible addresses.
    constexpr uint32_t kLowestGuestAddress = 0x10000;

    // Constants in the image (lis + offset, recomputed with python):
    // 0x82020000 + 9500 = 0x8202251C (0), + 8700 = 0x820221FC (1),
    // 0x8202251C + 9200 = 0x8202490C (0.0001), 0x820221FC + 17344 =
    // 0x820265BC (0.9), 0x82040000 - 21896 = 0x8203AA78 (0.001),
    // 0x8202251C + 796 = 0x82022838 (0.05), 0x82060000 - 30640 =
    // 0x82058850 (double 0.15), 0x82030000 - 20212 = 0x8202B10C (0.15),
    // 0x82060000 - 30952 = 0x82058718 (6.6667).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealTenThousandth = 0x8202490C;
    constexpr uint32_t kRealNineTenths = 0x820265BC;
    constexpr uint32_t kRealThousandth = 0x8203AA78;
    constexpr uint32_t kRealTwentieth = 0x82022838;
    constexpr uint32_t kDoubleFifteenHundredths = 0x82058850;
    constexpr uint32_t kRealFifteenHundredths = 0x8202B10C;
    constexpr uint32_t kRealTwentyThirds = 0x82058718;

    // 0x827D0000 - 2556: the game globals tag ('matg') address.
    constexpr uint32_t kGlobalGameGlobals = 0x827CF604;
    // 0x827D0000 - 248: the global scenario tag address.
    constexpr uint32_t kGlobalScenario = 0x827CFF08;

    // Object types 0, 1 and 12 (andi. 4099 of 1 << type): biped, vehicle
    // and giant probably (the unit types).
    constexpr uint32_t kUnitTypeMask = 4099;

    uint32_t DefinitionTag(const PPCContext& ctx, uint32_t object)
    {
        return objects::RawTagAddress(objects::Load32(objects::ObjectData(ctx, object)));
    }

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    double Double(uint32_t address)
    {
        uint64_t bits = (uint64_t(objects::Load32(address)) << 32) | objects::Load32(address + 4);
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    void WatchOut(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= kLowestGuestAddress)
            stores.Watch(address, size);
    }

    // sub_820C7F60 inlined (as weapons/weapon_zoom.cpp): whether the
    // object or one of its parents has header flag bit 4 or data +4 bit 0
    // set (nullopt past a long chain).
    std::optional<bool> HiddenWithParents(const PPCContext& ctx, uint32_t object)
    {
        for (int i = 0; i < 65536; i++)
        {
            uint32_t header = objects::ObjectHeader(ctx, object);
            uint32_t data = objects::Load32(header + 12);
            if ((objects::Load8(header + 2) & 0x10) || (objects::Load32(data + 4) & 1))
                return true;
            object = objects::Load32(data + 16);
            if (object == objects::kNone)
                return false;
        }
        return std::nullopt;
    }

    // sub_820E3938 inlined: an object's render flags (u16). 1 hidden
    // itself (header flag bit 4 or data +4 bit 0), 2 data +4 bit 20, 4 data
    // +4 bit 22 clear, 8 byte +187 bit 2, 256 / 1024 data +172 bits 21 /
    // 22, 16 data +4 bit 31 clear; by type (s8 +154): 0: 32 = +276 bit 2,
    // 10: 64 = +352 bit 1, 6: 128 = +352 bit 3; 512 for types in 7307.
    uint32_t RenderFlags(const PPCContext& ctx, uint32_t object)
    {
        uint32_t header = objects::ObjectHeader(ctx, object);
        uint32_t data = objects::Load32(header + 12);
        int32_t type = objects::LoadS8(data + 154);
        uint32_t word4 = objects::Load32(data + 4), word172 = objects::Load32(data + 172);
        uint32_t flags = ((objects::Load8(header + 2) & 0x10) || (word4 & 1)) ? 1 : 0;
        if ((word4 >> 20) & 1)
            flags |= 2;
        if (((word4 >> 22) & 1) == 0)
            flags |= 4;
        if (objects::Load8(data + 187) & 4)
            flags |= 8;
        if ((word172 >> 21) & 1)
            flags |= 256;
        if ((word172 >> 22) & 1)
            flags |= 1024;
        if (((word4 >> 31) & 1) == 0)
            flags |= 16;
        if (type == 0 && ((objects::Load32(data + 276) >> 2) & 1))
            flags |= 32;
        else if (type == 10 && ((objects::Load32(data + 352) >> 1) & 1))
            flags |= 64;
        else if (type == 6 && (objects::Load32(data + 352) & 8))
            flags |= 128;
        uint32_t shift = uint32_t(type) & 63;  // slw: 32-63 give 0
        if (shift < 32 && ((1u << shift) & 7307))
            flags |= 512;
        return flags;
    }
}

// object_early_mover_transform_point(r3 object, r4 point, r5 out point, r6
// out vector, r7 check definition flag, r8 use first frame) -> 1 when the
// object (+172 bit 3) belongs to an early mover (sub_8210DF38's index into
// TLS 264 "object early movers", 304-byte entries, +265 byte set; with r7,
// the mover object's definition flags bit 7, localized physics): out point
// = origin + axis x (point - reference) and out vector = axis, from the
// entry's +0/+12/+24 (r8 set) or +72/+96/+48 (r8 clear) vectors; else 0
// (name unconfirmed).
H3_REPLACE_STORES(8209FF18, object_early_mover_transform_point, {
    constexpr uint32_t kEarlyMoverBytes = 304;
    constexpr uint32_t kEarlyMoverObjects = 9728;
    uint32_t object = ctx.r3.u32, point = ctx.r4.u32, outPoint = ctx.r5.u32, outVector = ctx.r6.u32;
    bool checkDefinition = (ctx.r7.u32 & 0xFF) != 0, firstFrame = (ctx.r8.u32 & 0xFF) != 0;
    if (((objects::Load32(objects::ObjectData(ctx, object) + 172) >> 3) & 1) == 0)
        return 0u;
    uint32_t index = h3::native::Call(ctx, base, sub_8210DF38, object);
    if (index == objects::kNone)
        return 0u;
    uint32_t movers = objects::TlsSlot(ctx, 264);
    uint32_t entry = movers + index * kEarlyMoverBytes;
    if (checkDefinition)
    {
        uint32_t mover = objects::Load32(movers + (index + kEarlyMoverObjects / 4) * 4);
        if (((objects::Load16(DefinitionTag(ctx, mover) + 2) >> 7) & 1) == 0)
            return 0u;
    }
    if (objects::Load8(entry + 265) == 0)
        return 0u;
    uint32_t axis = firstFrame ? entry + 12 : entry + 96;
    uint32_t origin = firstFrame ? entry : entry + 72;
    uint32_t reference = firstFrame ? entry + 24 : entry + 48;
    double d0 = Single(Real(point) - Real(reference));
    double d1 = Single(Real(point + 4) - Real(reference + 4));
    double d2 = Single(Real(point + 8) - Real(reference + 8));
    double a0 = Real(axis), a1 = Real(axis + 4), a2 = Real(axis + 8);
    double f8 = Single(a1 * d0), f6 = Single(a2 * d1), f7 = Single(a0 * d2);
    double z = Single(a0 * d1 - f8);
    double x = Single(a1 * d2 - f6);
    double y = Single(a2 * d0 - f7);
    WatchOut(stores, run, outPoint, 12);
    WatchOut(stores, run, outVector, 12);
    stores.Store32(outPoint + 8, objects::SingleBits(z));
    stores.Store32(outPoint, objects::SingleBits(x));
    stores.Store32(outPoint + 4, objects::SingleBits(y));
    stores.Store32(outPoint, objects::SingleBits(Single(Real(origin) + x)));
    stores.Store32(outPoint + 4, objects::SingleBits(Single(Real(origin + 4) + y)));
    stores.Store32(outPoint + 8, objects::SingleBits(Single(Real(origin + 8) + z)));
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(outVector + i, objects::Load32(axis + i));
    return 1u;
})

// object_get_export_function_value(r3 object, r4 function, r6 out real,
// r7 out bool) -> 1 for the functions it knows (132, 133, 504-507, 581),
// storing the value clamped to [0, 1] and whether it's above 0; 0
// otherwise, storing nothing. 132 / 133: object reals +372 / +360; 504:
// |+364| / definition +252; 505: |+376| over |+404| (flags +352 bit 3;
// none with bit 5) or definition +260; 506: 1 when +360 is 0 or, for
// type 7, flags of +552 / the TLS 296 entry at +368 say so (0 with +372
// = 1 or +552 bit 4); 507: s16 +380 ticks in seconds over definition
// +376; 581: +372 at most 0.9 (name unconfirmed).
H3_REPLACE_STORES(82117260, object_get_export_function_value, {
    uint32_t object = ctx.r3.u32, outValue = ctx.r6.u32, outPositive = ctx.r7.u32;
    int32_t function = int32_t(ctx.r4.u32);
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t tag = objects::RawTagAddress(objects::Load32(data));
    const double zero = Real(kRealZero), one = Real(kRealOne);
    double value = zero;
    bool none = false;  // 821174D4: the result is 0 without the clamp
    switch (function)
    {
    case 132:
        value = Real(data + 372);
        break;
    case 133:
        value = Real(data + 360);
        break;
    case 504:
    {
        double amount = Real(data + 364);
        double scale = Real(tag + 252);
        if (amount == zero || scale == zero)
            none = true;
        else
            value = Single(std::fabs(amount) / scale);
        break;
    }
    case 505:
    {
        double amount = Real(data + 376);
        if (amount == zero)
        {
            none = true;
            break;
        }
        uint32_t flags = objects::Load32(data + 352);
        double epsilon = Real(kRealTenThousandth);
        if (flags & 8)
        {
            double scale = Real(data + 404);
            if ((flags & 0x20) || std::fabs(scale) < epsilon)
                none = true;
            else
                value = Single(std::fabs(amount) / std::fabs(scale));
        }
        else
        {
            double scale = Real(tag + 260);
            if (std::fabs(scale) < epsilon)
                none = true;
            else
                value = Single(std::fabs(amount) / scale);
        }
        break;
    }
    case 506:
    {
        if (Real(data + 360) == zero)
            value = one;
        if (objects::Load8(data + 154) != 7)
            break;
        uint32_t index = objects::Load32(data + 368);
        if (index == objects::kNone)
            break;
        uint32_t entry = objects::Load32(objects::TlsSlot(ctx, 296) + 68) + (index & 0xFFFF) * 12;
        uint32_t flags = objects::Load32(data + 552);
        if (flags & (1 | 4 | 8 | 0x80))
            value = one;
        uint16_t entryFlags = objects::Load16(entry + 2);
        if ((entryFlags & 1) && (entryFlags & 2))
            value = one;
        if (Real(data + 372) == one || (flags & 0x10))
            none = true;
        break;
    }
    case 507:
    {
        double seconds = Real(tag + 376);
        if (!(seconds > zero))
        {
            none = true;
            break;
        }
        double ticks = Single(double(objects::LoadS16(data + 380)));
        double secondsPerTick = Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
        value = Single(Single(secondsPerTick * ticks) / seconds);
        break;
    }
    case 581:
        value = Real(data + 372) > Real(kRealNineTenths) ? 0.0 : 1.0;
        break;
    default:
        return 0u;
    }
    if (none)
        value = zero;
    else if (value > zero)
        value = value < one ? value : one;
    else
        value = zero;
    WatchOut(stores, run, outValue, 4);
    WatchOut(stores, run, outPositive, 1);
    stores.Store32(outValue, objects::SingleBits(value));
    stores.Store8(outPositive, value > zero ? 1 : 0);
    return 1u;
})

// object_get_lighting_reals(r3 object, r4 out 10 reals) -> 1: the 40
// bytes of the definition's +96 tag (for a unit type whose +716 tag is
// set and sub_820DA2E8's real isn't 0: that one), reals at most 0 taken
// from the game globals' +1336 tag; without a tag, the globals' own
// (0 if none either, nothing more stored). Then reals 2 / 6 are capped at
// reals 3 / 7 less 0.001 and, with the object's u8 +183 set, 2, 3, 6, 7
// scaled by 0.05 x that (name unconfirmed).
H3_REPLACE_STORES(82262000, object_get_lighting_reals, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t header = objects::ObjectHeader(ctx, object);
    uint32_t data = objects::Load32(header + 12);
    uint32_t tag = objects::RawTagAddress(objects::Load32(data));
    const double zero = Real(kRealZero);
    uint32_t datum = objects::Load32(tag + 96);
    if (objects::ShiftBit(objects::Load8(header + 3)) & kUnitTypeMask)
    {
        uint32_t alternate = objects::Load32(tag + 716);
        if (alternate != objects::kNone)
        {
            h3::native::Call(ctx, base, sub_820DA2E8, object);
            if (!(ctx.f1.f64 == zero))
                datum = alternate;
        }
    }
    uint32_t fallback = objects::Load32(objects::Load32(kGlobalGameGlobals) + 1336);
    uint32_t words[10];
    WatchOut(stores, run, out, 40);
    if (datum != objects::kNone)
    {
        uint32_t source = objects::RawTagAddress(datum);
        for (uint32_t i = 0; i < 10; i++)
        {
            words[i] = objects::Load32(source + i * 4);
            stores.Store32(out + i * 4, words[i]);
        }
        if (fallback != objects::kNone)
        {
            uint32_t defaults = objects::RawTagAddress(fallback);
            for (uint32_t i = 0; i < 10; i++)
            {
                float value;
                std::memcpy(&value, &words[i], sizeof(value));
                if (double(value) > zero)
                    continue;
                words[i] = objects::FloatRegisterBits(objects::Load32(defaults + i * 4));
                stores.Store32(out + i * 4, words[i]);
            }
        }
    }
    else
    {
        if (fallback == objects::kNone)
            return 0u;
        uint32_t source = objects::RawTagAddress(fallback);
        for (uint32_t i = 0; i < 10; i++)
        {
            words[i] = objects::Load32(source + i * 4);
            stores.Store32(out + i * 4, words[i]);
        }
    }
    auto real = [&](uint32_t i) {
        float value;
        std::memcpy(&value, &words[i], sizeof(value));
        return double(value);
    };
    double margin = Real(kRealThousandth);
    double f10 = real(3), f12 = real(7);
    double f11 = Single(f10 - margin);
    uint32_t bits2 = objects::SingleBits(f11);
    if (real(2) < f11)
        f11 = real(2), bits2 = objects::FloatRegisterBits(words[2]);
    double f13 = Single(f12 - margin);
    uint32_t bits6 = objects::SingleBits(f13);
    if (real(6) < f13)
        f13 = real(6), bits6 = objects::FloatRegisterBits(words[6]);
    stores.Store32(out + 8, bits2);
    stores.Store32(out + 24, bits6);
    uint8_t scale = objects::Load8(data + 183);
    if (scale == 0)
        return 1u;
    double factor = Single(Single(double(scale)) * Real(kRealTwentieth));
    stores.Store32(out + 8, objects::SingleBits(Single(f11 * factor)));
    stores.Store32(out + 12, objects::SingleBits(Single(f10 * factor)));
    stores.Store32(out + 24, objects::SingleBits(Single(f13 * factor)));
    stores.Store32(out + 28, objects::SingleBits(Single(f12 * factor)));
    return 1u;
})

// object_get_physics_function_value(r3 state, r4 object, r5 function, r6
// out real) -> 1 for functions 555 (state +4), 558 (the larger of |state
// +8| / |entry +20| and |state +16| / |entry +36|, each 0 below 0.001)
// and 559 ((state +4 x |velocity| / entry +20 - 0.15) x 6.67, velocity =
// object +120..+128) where entry = the definition's +836 address; 0
// otherwise, storing nothing (name unconfirmed).
H3_REPLACE_STORES(82373B80, object_get_physics_function_value, {
    uint32_t state = ctx.r3.u32, object = ctx.r4.u32, out = ctx.r6.u32;
    int32_t function = int32_t(ctx.r5.u32);
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t entry = objects::Load32(objects::RawTagAddress(objects::Load32(data)) + 836);
    uint32_t bits;
    if (function == 555)
        bits = objects::FloatRegisterBits(objects::Load32(state + 4));
    else if (function == 558)
    {
        double zero = Real(kRealZero), epsilon = Real(kRealThousandth);
        double f11 = zero, f0 = zero;
        double divisor = std::fabs(Real(entry + 20));
        if (std::fabs(divisor) > epsilon)
            f11 = Single(std::fabs(Real(state + 8)) / divisor);
        divisor = std::fabs(Real(entry + 36));
        if (std::fabs(divisor) > epsilon)
            f0 = Single(std::fabs(Real(state + 16)) / divisor);
        bits = objects::SingleBits(f11 > f0 ? f11 : f0);
    }
    else if (function == 559)
    {
        double zero = Real(kRealZero), epsilon = Real(kRealThousandth);
        double divisor = Real(entry + 20);
        double f13 = zero;
        if (std::fabs(divisor) > epsilon)
        {
            double y = Real(data + 124);
            double sum = Single(y * y);
            double x = Real(data + 120), z = Real(data + 128);
            sum = Single(x * x + sum);
            sum = Single(z * z + sum);
            f13 = Single(Single(std::sqrt(sum)) / divisor);
        }
        if (!(std::fabs(Double(kDoubleFifteenHundredths)) > epsilon))
            bits = objects::SingleBits(zero);
        else
        {
            f13 = Single(Real(state + 4) * f13 - Real(kRealFifteenHundredths));
            bits = objects::SingleBits(Single(f13 * Real(kRealTwentyThirds)));
        }
    }
    else
        return 0u;
    WatchOut(stores, run, out, 4);
    stores.Store32(out, bits);
    return 1u;
})

// object_get_model_region_name(r3 out u16, r4 object, r5 index): the u16
// at 0x827832DC (lis -32136 = 0x82780000 + 13020; a default string id
// probably), or, for an object whose definition's +64 tag is set, the u16
// +16 of that tag's +128 block element r5 (20 bytes) (name unconfirmed).
H3_REPLACE_STORES(820C1DC8, object_get_model_region_name, {
    constexpr uint32_t kDefault = 0x827832DC;
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32, index = ctx.r5.u32;
    WatchOut(stores, run, out, 2);
    stores.Store16(out, objects::Load16(kDefault));
    if (object == objects::kNone)
        return out;
    uint32_t model = objects::Load32(DefinitionTag(ctx, object) + 64);
    if (model == objects::kNone)
        return out;
    stores.Store16(out, objects::Load16(objects::Load32(objects::RawTagAddress(model) + 128) + index * 20 + 16));
    return out;
})

// object_reference_get_region_name(r3 out u16, r4 reference): the u16 at
// 0x82A430D4 (lis -32092 = 0x82A40000 + 12500), or for a reference with a
// tag (+32) the u16 +16 of that tag's +128 block element s16 +28 (20
// bytes); without a tag, element s16 +28 (24 bytes) of the +40 block of
// the scenario's bsp s16 +24 (structure bsps block, 108 bytes, +12 tag)
// (nothing more for -1) (name unconfirmed).
H3_REPLACE_STORES(82106610, object_reference_get_region_name, {
    constexpr uint32_t kDefault = 0x82A430D4;
    uint32_t out = ctx.r3.u32, reference = ctx.r4.u32;
    WatchOut(stores, run, out, 2);
    stores.Store16(out, objects::Load16(kDefault));
    uint32_t datum = objects::Load32(reference + 32);
    int32_t index = objects::LoadS16(reference + 28);
    if (datum != objects::kNone)
    {
        uint32_t element = objects::Load32(objects::RawTagAddress(datum) + 128) + uint32_t(index) * 20;
        stores.Store16(out, objects::Load16(element + 16));
        return out;
    }
    if (index == -1)
        return out;
    int32_t bsp = objects::LoadS16(reference + 24);
    uint32_t structures = objects::Load32(objects::Load32(kGlobalScenario) + 24);
    uint32_t sbsp = objects::RawTagAddress(objects::Load32(structures + uint32_t(bsp) * 108 + 12));
    stores.Store16(out, objects::Load16(objects::Load32(sbsp + 40) + uint32_t(index) * 24 + 16));
    return out;
})

namespace
{
    // sub_82327B38: whether seat (s16) of the unit's definition (+672 count,
    // +676 seats of 228 bytes) has flag bit.
    uint32_t UnitSeatHasFlag(const PPCContext& ctx, uint32_t unit, uint32_t seat, uint32_t bit)
    {
        int32_t index = int16_t(uint16_t(seat));
        uint32_t tag = DefinitionTag(ctx, unit);
        if (index < 0 || index >= int32_t(objects::Load32(tag + 672)))
            return 0;
        uint32_t flags = objects::Load32(objects::Load32(tag + 676) + uint32_t(index) * 228);
        return (flags & objects::ShiftBit(bit)) != 0 ? 1 : 0;
    }

    // sub_82261D50's body for one object: adds it (unless it's a unit type
    // riding in a seat with flag 11) to the list (s32 count, then object
    // datums; at most 512), then recurses into its unit-type children.
    // Returns the r3 the original leaves.
    uint32_t CollectUnits(const PPCContext& ctx, uint32_t object, uint32_t list, int32_t& count, GuestStores& stores)
    {
        constexpr int32_t kMaximum = 512;
        constexpr uint32_t kSeatFlag = 11;
        uint32_t header = objects::ObjectHeader(ctx, object);
        uint32_t data = objects::Load32(header + 12);
        uint32_t r3 = objects::Load32(data + 16);  // parent
        uint32_t child = objects::Load32(data + 12);
        bool add = true;
        if (r3 != objects::kNone)
        {
            uint16_t seat = objects::Load16(data + 582);
            if ((objects::ShiftBit(objects::Load8(header + 3)) & kUnitTypeMask) == 0 || seat == 0xFFFF)
                add = false;
            else
            {
                r3 = UnitSeatHasFlag(ctx, r3, seat, kSeatFlag);
                add = r3 == 0;
            }
        }
        if (add && count != kMaximum)
        {
            count++;
            stores.Store32(list, uint32_t(count));
            stores.Store32(list + uint32_t(count) * 4, object);
        }
        while (child != objects::kNone)
        {
            uint32_t childHeader = objects::ObjectHeader(ctx, child);
            uint32_t childData = objects::Load32(childHeader + 12);
            if (objects::ShiftBit(objects::Load8(childHeader + 3)) & kUnitTypeMask)
                r3 = CollectUnits(ctx, child, list, count, stores);
            child = objects::Load32(childData + 8);
        }
        return r3;
    }
}

// object_collect_unit_tree(r3 object, r4 list): appends the object and
// its unit-type descendants to the list (s32 count, object datums after
// it, at most 512), leaving out units riding in seats with flag 11 (Boarding
// Seat, as actor_queries.cpp names it) (name unconfirmed).
H3_REPLACE_STORES(82261D50, object_collect_unit_tree, {
    uint32_t list = ctx.r4.u32;
    int32_t count = int32_t(objects::Load32(list));
    int32_t start = count;
    uint32_t r3 = CollectUnits(ctx, ctx.r3.u32, list, count, stores);
    if (run == Run::Check && list >= kLowestGuestAddress && start >= 0 && count >= start && count <= 512)
        stores.Watch(list, 4 + uint32_t(count) * 4);
    return r3;
})

// object_get_seat_entry_reals(r3 object, r4 out point, r5 out real, r6 out
// real) -> r4: the object's origin (sub_8209A080) raised by the
// definition's +920 unless +908 bit 0; r6 = +920; r5 = 0 with +908 bit 1,
// else max(0, -((+920 x 2) - ((+916 - +912) x (1 with object +372 bit 22,
// else 0) + +912))) (name unconfirmed).
H3_REPLACE_STORES(8210AB90, object_get_seat_entry_reals, {
    constexpr uint32_t kRealTwo = 0x820242D8;  // 0x82020000 + 17112 (2)
    uint32_t object = ctx.r3.u32, outPoint = ctx.r4.u32, outReal = ctx.r5.u32, outHeight = ctx.r6.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t tag = objects::RawTagAddress(objects::Load32(data));
    uint32_t point[3];
    {
        h3::native::GuestFrame frame(ctx, base, 16);
        h3::native::Call(ctx, base, sub_8209A080, object, frame.Address(0));
        for (uint32_t i = 0; i < 3; i++)
            point[i] = objects::Load32(frame.Address(i * 4));
    }
    WatchOut(stores, run, outPoint, 12);
    WatchOut(stores, run, outReal, 4);
    WatchOut(stores, run, outHeight, 4);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(outPoint + i * 4, point[i]);
    uint32_t flags = objects::Load32(tag + 908);
    if ((flags & 1) == 0)
    {
        float z;
        std::memcpy(&z, &point[2], sizeof(z));
        stores.Store32(outPoint + 8, objects::SingleBits(Single(Real(tag + 920) + double(z))));
    }
    double zero = Real(kRealZero);
    uint32_t height = objects::FloatRegisterBits(objects::Load32(tag + 920));
    if (flags & 2)
    {
        stores.Store32(outReal, objects::SingleBits(zero));
        stores.Store32(outHeight, height);
        return outPoint;
    }
    double blend = ((objects::Load32(data + 372) >> 22) & 1) ? Real(kRealOne) : zero;
    double low = Real(tag + 912);
    double range = Single(Real(tag + 916) - low);
    double value = Single(range * blend + low);
    value = Single(-(Real(tag + 920) * Real(kRealTwo) - value));
    stores.Store32(outReal, objects::SingleBits(value));
    stores.Store32(outReal, objects::SingleBits(value > zero ? value : zero));
    stores.Store32(outHeight, height);
    return outPoint;
})

// object_animation_modes_resolve(r3 source, r4-r7 modes, r8 out 4 words)
// -> the +140 block element found (or 0): out = r4-r7, where 226 takes
// the source's +132..+144 word; then defaults: mode 0 is 138 for 1 (and
// for -1 from the source), mode 1 135 for 1 / -1, mode 2 200 for 1 / -1,
// mode 3 12 for 1 (and -1 from the source). Mode 1 becomes the value (+4)
// of mode 2's entry in the sorted 8-byte +140 block of the source's +124
// tag, unless that's -1 or 200 or mode 1 is 486 (name unconfirmed).
H3_REPLACE_STORES(820E8710, object_animation_modes_resolve, {
    constexpr int32_t kFromSource = 226;
    uint32_t source = ctx.r3.u32, out = ctx.r8.u32;
    if (out + 16 > source + 124 && out < source + 148)
        return std::nullopt;  // the stores would change what it reads
    int32_t modes[4] = { int32_t(ctx.r4.u32), int32_t(ctx.r5.u32), int32_t(ctx.r6.u32), int32_t(ctx.r7.u32) };
    WatchOut(stores, run, out, 16);
    for (uint32_t i = 0; i < 4; i++)
        stores.Store32(out + i * 4, uint32_t(modes[i]));
    int32_t mode = modes[0];
    bool fromSourceNone = false;
    if (mode == kFromSource)
    {
        mode = int32_t(objects::Load32(source + 132));
        stores.Store32(out, uint32_t(mode));
        fromSourceNone = mode == -1;
    }
    if (fromSourceNone || mode == 1)
        stores.Store32(out, 138u);
    int32_t mode1 = modes[1];
    if (modes[1] == kFromSource)
    {
        mode1 = int32_t(objects::Load32(source + 136));
        stores.Store32(out + 4, uint32_t(mode1));
    }
    if (mode1 == 1 || mode1 == -1)
    {
        mode1 = 135;
        stores.Store32(out + 4, 135u);
    }
    int32_t mode2 = modes[2];
    if (modes[2] == kFromSource)
    {
        mode2 = int32_t(objects::Load32(source + 140));
        stores.Store32(out + 8, uint32_t(mode2));
    }
    if (mode2 == 1 || mode2 == -1)
    {
        mode2 = 200;
        stores.Store32(out + 8, 200u);
    }
    // sub_820E8850: binary search of the block (count, elements; 8 bytes,
    // s32 key first) for mode 2.
    uint32_t block = objects::RawTagAddress(objects::Load32(source + 124)) + 140;
    uint32_t found = 0;
    {
        int32_t low = 0, high = int32_t(objects::Load32(block)) - 1;
        uint32_t elements = objects::Load32(block + 4);
        bool last = false;
        do
        {
            if (last || high < low)
                break;
            int32_t middle = (high + low) >> 1;
            last = high - low == 0;
            uint32_t element = elements + uint32_t(middle) * 8;
            int32_t key = int32_t(objects::Load32(element));
            if (key == mode2)
                found = element;
            else if (key > mode2)
                high = middle - 1;
            else
                low = middle + 1;
        } while (found == 0);
    }
    if (found != 0)
    {
        int32_t value = int32_t(objects::Load32(found + 4));
        if (value != -1 && value != 200 && mode1 != 486)
            mode1 = value;
    }
    stores.Store32(out + 4, uint32_t(mode1));
    int32_t mode3 = modes[3];
    if (modes[3] == kFromSource)
    {
        mode3 = int32_t(objects::Load32(source + 144));
        stores.Store32(out + 12, uint32_t(mode3));
        if (mode3 == -1)
        {
            mode3 = 12;
            stores.Store32(out + 12, 12u);
        }
    }
    if (mode3 == 1)
        stores.Store32(out + 12, 12u);
    return found;
})

PPC_EXTERN_FUNC(sub_8209CB80);  // object_get_velocities (r3 object, r4 out linear, r5 out angular) (recompiled; writes the outs only)

// object_is_moving(r3 object) -> whether its speed (the root
// mover's velocity, sub_8209CB80; z x 0.33, x / y halved for a unit
// type with +380 set and +372 bit 22) is at least 0.03 (0x82042914), or for
// such a unit at least the game globals' +348 entry's +20 x 1.05
// (0x82000A78); speed 0 with physics flags +172 bit 9 (name unconfirmed).
H3_REPLACE_INT(821342C8, object_is_moving, {
    constexpr uint32_t kRealHalf = 0x82022DC0;      // lis -32254 = 0x82020000 + 11712
    constexpr uint32_t kRealThird = 0x820340AC;     // lis -32253 = 0x82030000 + 16556 (0.33)
    constexpr uint32_t kRealLimitScale = 0x82000A78;  // lis -32256 = 0x82000000 + 2680 (1.05)
    constexpr uint32_t kRealSlow = 0x82042914;      // lis -32252 = 0x82040000 + 10516 (0.03)
    uint32_t object = ctx.r3.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    double speed = Real(kRealZero);
    auto unitWithRider = [&] {
        return (objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(data + 154)))) & kUnitTypeMask) != 0 &&
            objects::Load32(data + 380) != objects::kNone;
    };
    if (((objects::Load32(data + 172) >> 9) & 1) == 0)
    {
        double vx, vy, vz;
        {
            h3::native::GuestFrame frame(ctx, base, 16);
            h3::native::Call(ctx, base, sub_8209CB80, object, frame.Address(0), 0u);
            vx = Real(frame.Address(0)), vy = Real(frame.Address(4)), vz = Real(frame.Address(8));
        }
        double f12 = Single(vz * Real(kRealThird));
        double f13 = vx, f0 = vy;
        if (unitWithRider() && ((objects::Load32(data + 372) >> 22) & 1))
        {
            double half = Real(kRealHalf);
            f13 = Single(vx * half);
            f0 = Single(vy * half);
        }
        f13 = Single(f13 * f13);
        f0 = Single(f0 * f0 + f13);
        f0 = Single(f12 * f12 + f0);
        speed = Single(std::sqrt(f0));
    }
    if (unitWithRider())
    {
        double limit = Real(objects::Load32(objects::Load32(kGlobalGameGlobals) + 348) + 20);
        return speed < Single(limit * Real(kRealLimitScale)) ? 0u : 1u;
    }
    return !(speed < Real(kRealSlow)) ? 1u : 0u;
})

namespace
{
    // sub_8209A2C8's walk (recursive): the object's word at +608 + s8
    // +602 x 4 (r4 = the object when it's set), else the same for each
    // child (data +12, siblings +8) of a unit type whose definition has
    // flag +248 bit 27 set; nullopt past kMaxDepth.
    std::optional<uint32_t> FindSeatedObjectWord(const PPCContext& ctx, GuestStores& stores, uint32_t object, uint32_t out,
        int depth)
    {
        constexpr int kMaxDepth = 64;
        if (depth > kMaxDepth)
            return std::nullopt;
        uint32_t data = objects::ObjectData(ctx, object);
        int32_t slot = objects::LoadS8(data + 602);
        uint32_t value = objects::kNone;
        if (slot != -1)
            value = objects::Load32(data + uint32_t(slot + 152) * 4);
        if (value != objects::kNone)
        {
            if (out != 0)
                stores.Store32(out, object);
            return value;
        }
        for (uint32_t child = objects::Load32(data + 12); child != objects::kNone;)
        {
            uint32_t childData = objects::ObjectData(ctx, child);
            uint32_t type = uint32_t(int32_t(objects::LoadS8(childData + 154)));
            if ((objects::ShiftBit(type) & kUnitTypeMask) != 0 &&
                ((objects::Load32(objects::RawTagAddress(objects::Load32(childData)) + 248) >> 27) & 1) != 0)
            {
                std::optional<uint32_t> found = FindSeatedObjectWord(ctx, stores, child, out, depth + 1);
                if (!found || *found != objects::kNone)
                    return found;
            }
            child = objects::Load32(childData + 8);
        }
        return objects::kNone;
    }
}

// object_find_seat_value(r3 object, r4 out object or null) -> the word at
// the object's +608 + s8 +602 x 4 (r4 = the object), else the first such
// word among its unit children (types 0 / 1 / 12) whose definitions set
// +248 bit 27, depth first; NONE (r4 untouched) when none has one (name
// unconfirmed; +608 is the unit weapon array, so probably the current
// weapon of the object or a unit it carries).
H3_REPLACE_STORES(8209A2C8, object_find_seat_value, {
    uint32_t out = ctx.r4.u32;
    if (out != 0)
        WatchOut(stores, run, out, 4);
    return FindSeatedObjectWord(ctx, stores, ctx.r3.u32, out, 0);
})

// object_get_seat_mode(r3 object, r4 out mode) -> bool: out = 0, then
// with a parent (data +16) mode 2, or 3 for seat label +144 (with +128
// bit 6 of the object's +336 entry) 85 or 1190, or 1 when sub_820ED230
// (inlined: types 0 / 1 / 12: the label is one of five at 0x8273D504,
// else it's 84), but only when the parent is a unit with the seat (s16
// +582, the definition's +676 block, 228 bytes) flag bit 6 set (else 2);
// mode 4 when the +602 slot's object's definition has +428 bit 21. True
// for modes 1, 3 and 4, else whether the seat's flag bit 4 is set (name
// unconfirmed).
H3_REPLACE_STORES(8209A3C8, object_get_seat_mode, {
    constexpr uint32_t kSeatLabels = 0x8273D504;  // lis -32140 = 0x82740000 - 11004
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    WatchOut(stores, run, out, 4);
    stores.Store32(out, 0);
    uint32_t mode = 0, result = 0;
    if (object == objects::kNone)
        return 0u;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t parent = objects::Load32(data + 16);
    if (parent != objects::kNone)
    {
        uint32_t parentData = objects::ObjectData(ctx, parent);
        uint32_t entry = data + uint32_t(int32_t(objects::LoadS16(data + 336)));
        uint32_t label = objects::kNone;
        if ((objects::Load16(entry + 128) >> 6) & 1)
            label = objects::Load32(entry + 144);
        uint32_t seatFlag6 = 0;
        if (objects::ShiftBit(uint32_t(int32_t(objects::LoadS8(parentData + 154)))) & kUnitTypeMask)
        {
            int32_t seat = objects::LoadS16(data + 582);
            if (seat != -1)
            {
                uint32_t tag = objects::RawTagAddress(objects::Load32(parentData));
                uint32_t flags = objects::Load32(objects::Load32(tag + 676) + uint32_t(seat) * 228);
                seatFlag6 = (flags >> 6) & 1;
                if ((flags >> 4) & 1)
                    result = 1;
            }
        }
        if (seatFlag6 == 0)
            mode = 2;
        else
        {
            // sub_820ED230(object)
            uint32_t header = objects::ObjectHeader(ctx, object);
            uint32_t own = objects::Load32(header + 12);
            uint32_t ownLabel = objects::Load32(own + uint32_t(int32_t(objects::LoadS16(own + 336))) + 144);
            bool listed = false;
            if (objects::ShiftBit(objects::Load8(header + 3)) & kUnitTypeMask)
            {
                for (uint32_t i = 0; i < 5 && !listed; i++)
                    listed = objects::Load32(kSeatLabels + i * 4) == ownLabel;
            }
            else
                listed = ownLabel == 84;
            if (listed)
                mode = 1;
            else
                mode = (label == 85 || label == 1190) ? 3 : 2;
        }
        stores.Store32(out, mode);
    }
    int32_t slot = objects::LoadS8(data + 602);
    if (slot != -1)
    {
        uint32_t held = objects::Load32(data + uint32_t(slot + 152) * 4);
        if (held != objects::kNone && ((objects::Load32(DefinitionTag(ctx, held) + 428) >> 21) & 1))
        {
            stores.Store32(out, 4);
            return 1u;
        }
    }
    if (mode == 1 || mode == 3 || mode == 4)
        return 1u;
    return result;
})

// light_get_shape(r3 light datum, r4 out 124 bytes) -> r4: out zeroed,
// then the shape type (s16) and its reals from the light's 'ligh' tag
// (TLS 232 "lights", 228 bytes: +4 tag, +8 scenario Light Volumes index)
// or, when the light has a Light Volumes element (scenario +468, 140
// bytes) with +94 bit 0, from that element: type 0 (sphere) the maximum
// distance twice; else the frustum near width (at least 0.0001, lis
// -32254 = 0x82020000 + 18700 = 0x8202490C), height scale, field of view
// and the maximum distance twice (name unconfirmed).
H3_REPLACE_STORES(821105C0, light_get_shape, {
    uint32_t out = ctx.r4.u32;
    uint32_t light = objects::DataArrayElement(ctx, tls::kLights, ctx.r3.u32, 228);
    uint32_t volumeIndex = objects::Load32(light + 8);
    uint32_t tag = objects::RawTagAddress(objects::Load32(light + 4));
    uint32_t volume = 0;
    if (volumeIndex != objects::kNone)
    {
        uint32_t element = objects::Load32(objects::Load32(kGlobalScenario) + 468) + volumeIndex * 140;
        if (objects::Load16(element + 94) & 1)
            volume = element;
    }
    // The sources of out +4..+20 (the sphere's two radius stores in the
    // original's order: tag +8 to out +8 then +4, volume +136 to +4 then
    // +8).
    uint32_t type = uint32_t(int32_t(objects::LoadS16(volume ? volume + 92 : tag + 4)));
    uint32_t sources[5];
    if (volume)
        sources[0] = volume + 120, sources[1] = volume + 124, sources[2] = volume + 128, sources[3] = volume + 132,
        sources[4] = volume + 136;
    else
        sources[0] = tag + 12, sources[1] = tag + 16, sources[2] = tag + 20, sources[3] = tag + 8, sources[4] = tag + 8;
    WatchOut(stores, run, out, 124);
    // memset (sub_8258E5C0): bytes up to a word boundary, then words.
    uint32_t head = (4 - (out & 3)) & 3;
    for (uint32_t i = 0; i < head; i++)
        stores.Store8(out + i, 0);
    for (uint32_t i = head; i + 4 <= 124; i += 4)
        stores.Store32(out + i, 0);
    for (uint32_t i = head + ((124 - head) & ~3u); i < 124; i++)
        stores.Store8(out + i, 0);
    stores.Store32(out, type);
    auto bits = [](uint32_t address) { return objects::FloatRegisterBits(objects::Load32(address)); };
    if (type == 0)
    {
        uint32_t radius = bits(sources[4]);
        stores.Store32(out + (volume ? 4 : 8), radius);
        stores.Store32(out + (volume ? 8 : 4), radius);
        return out;
    }
    uint32_t nearWidth = bits(sources[0]);
    if (!(Real(sources[0]) > Real(kRealTenThousandth)))
        nearWidth = bits(kRealTenThousandth);
    stores.Store32(out + 4, nearWidth);
    for (uint32_t i = 1; i < 5; i++)
        stores.Store32(out + 4 + i * 4, bits(sources[i]));
    return out;
})

// object_get_weapon_slot_flags(r3 object, r4 out 12 bytes) -> r3: out
// zeroed; with a weapon in the s8 +602 slot (+608 array) out +9 = 1 when
// the s8 +603 slot holds one too, else out +8 = 1; with a parent (+16)
// and a seat (s16 +582: the parent definition's +676 block, 228 bytes)
// out +10 = seat flags bit 5 clear (name unconfirmed).
H3_REPLACE_STORES(8212F438, object_get_weapon_slot_flags, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    WatchOut(stores, run, out, 12);
    // The byte stores into the third word are recorded as that word
    // (Match compares stores of the same size).
    stores.Store32(out, 0);
    stores.Store32(out + 4, 0);
    uint8_t bytes[4] = { 0, 0, 0, 0 };
    auto finish = [&] {
        stores.Store32(out + 8, (uint32_t(bytes[0]) << 24) | (uint32_t(bytes[1]) << 16) | (uint32_t(bytes[2]) << 8));
        return object;
    };
    uint32_t data = objects::ObjectData(ctx, object);
    auto slotHolds = [&](uint32_t offset) {
        int32_t slot = objects::LoadS8(data + offset);
        return slot != -1 && objects::Load32(data + uint32_t(slot + 152) * 4) != objects::kNone;
    };
    if (slotHolds(602))
        bytes[slotHolds(603) ? 1 : 0] = 1;
    uint32_t parent = objects::Load32(data + 16);
    if (parent == objects::kNone)
        return finish();
    int32_t seat = objects::LoadS16(data + 582);
    if (seat == -1)
        return finish();
    uint32_t flags = objects::Load32(objects::Load32(DefinitionTag(ctx, parent) + 676) + uint32_t(seat) * 228);
    bytes[2] = uint8_t((~flags >> 5) & 1);
    return finish();
})

// object_get_damage_reaction(r3 object, r4 out type, r5 out real, r6
// mode, r7 damage type, f1 scale) -> the object's type (header +3): modes
// 6 / 7: type 0, real f1 x 0x82022DB8. Else type 5 and f1 x 0x82022DB8
// (at least 0x82022DBC when TLS 128 +16 is 1), then by object type:
// biped (0) unless data +276 bit 2: type 7, f1 x 0x8203385C; types 2 / 3:
// 5; vehicle (1): 5, and the real 0x8203AA48 with definition +780 bit 11;
// others: 3 for damage types 17 / 18 (name unconfirmed).
H3_REPLACE_STORES(82258740, object_get_damage_reaction, {
    constexpr uint32_t kScale = 0x82022DB8;      // lis -32254 = 0x82020000 + 11708 - 4
    constexpr uint32_t kMinimum = 0x82022DBC;    // + 11708
    constexpr uint32_t kBipedScale = 0x8203385C; // lis -32252 = 0x82040000 - 21944 - 29164
    constexpr uint32_t kVehicleReal = 0x8203AA48; // - 21944
    uint32_t outType = ctx.r4.u32, outReal = ctx.r5.u32;
    int32_t mode = int32_t(ctx.r6.u32), damage = int32_t(ctx.r7.u32);
    double scale = ctx.f1.f64;
    WatchOut(stores, run, outType, 4);
    WatchOut(stores, run, outReal, 4);
    uint32_t header = objects::ObjectHeader(ctx, ctx.r3.u32);
    uint32_t data = objects::Load32(header + 12);
    uint32_t type = objects::Load8(header + 3);
    if (mode == 7 || mode == 6)
    {
        stores.Store32(outType, 0);
        stores.Store32(outReal, objects::SingleBits(Single(scale * Real(kScale))));
        return type;
    }
    stores.Store32(outType, 5);
    double value = Single(scale * Real(kScale));
    stores.Store32(outReal, objects::SingleBits(value));
    if (objects::Load32(objects::TlsSlot(ctx, 128) + 16) == 1)
    {
        double minimum = Real(kMinimum);
        if (!(value > minimum))
            value = minimum;
        stores.Store32(outReal, objects::SingleBits(value));
    }
    uint32_t mask = objects::ShiftBit(type);
    if (mask & 1)
    {
        if ((objects::Load32(data + 276) >> 2) & 1)
            return type;
        stores.Store32(outType, 7);
        stores.Store32(outReal, objects::SingleBits(Single(scale * Real(kBipedScale))));
        return type;
    }
    if (mask & 0xC)
    {
        stores.Store32(outType, 5);
        return type;
    }
    if (mask & 2)
    {
        stores.Store32(outType, 5);
        if (((objects::Load32(objects::RawTagAddress(objects::Load32(data)) + 780) >> 11) & 1) == 0)
            return type;
        stores.Store32(outReal, objects::FloatRegisterBits(objects::Load32(kVehicleReal)));
        return type;
    }
    if (damage == 17 || damage == 18)
        stores.Store32(outType, 3);
    return type;
})

// object_get_timer_function_value(r3 object, r4 function, r6 out real,
// r7 out bool) -> whether the function is one of two timers: 529, the
// seconds since data +372 (game time +12 ticks x +8 seconds per tick, TLS
// 188) x 0x8203385C; 530 (definitions with +488 set), 1 - max(0, the
// definition's +492 +36 real - seconds since +376) x 0x8203385C. Out =
// the value clamped to 0..1, out bool = above 0 (name unconfirmed).
H3_REPLACE_STORES(820EC0F8, object_get_timer_function_value, {
    constexpr uint32_t kScale = 0x8203385C;  // lis -32253 = 0x82030000 + 14428
    uint32_t object = ctx.r3.u32, outValue = ctx.r6.u32, outFlag = ctx.r7.u32;
    int32_t function = int32_t(ctx.r4.u32);
    double zero = Real(kRealZero), one = Real(kRealOne);
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    auto seconds = [&](uint32_t since) {
        int32_t ticks = int32_t(objects::Load32(time + 12) - objects::Load32(data + since));
        return Single(double(float(double(int64_t(ticks)))) * Real(time + 8));
    };
    double value;
    if (function == 529)
        value = Single(seconds(372) * Real(kScale));
    else if (function == 530)
    {
        uint32_t tag = DefinitionTag(ctx, object);
        if (objects::Load32(tag + 488) == 0)
            return 0u;
        double left = Single(Real(objects::Load32(tag + 492) + 36) - seconds(376));
        if (!(left > zero))
            left = zero;
        value = Single(-(left * Real(kScale) - one));
    }
    else
        return 0u;
    if (value > zero)
    {
        if (!(value < one))
            value = one;
    }
    else
        value = zero;
    WatchOut(stores, run, outValue, 4);
    WatchOut(stores, run, outFlag, 1);
    stores.Store32(outValue, objects::SingleBits(value));
    stores.Store8(outFlag, value > zero ? 1 : 0);
    return 1u;
})

// object_get_flag_function_value(r3 object, r4 function, r6 out real, r7
// out bool) -> whether the function is 1185: out = 1 when bit 5 of the
// object's u16 +384 is set, else 0 (clamped to 0..1 like the timer
// functions above, which leaves it as is), out bool = above 0 (name
// unconfirmed).
H3_REPLACE_STORES(820E4F78, object_get_flag_function_value, {
    uint32_t object = ctx.r3.u32, outValue = ctx.r6.u32, outFlag = ctx.r7.u32;
    if (int32_t(ctx.r4.u32) != 1185)
        return 0u;
    double zero = Real(kRealZero), one = Real(kRealOne);
    uint32_t data = objects::ObjectData(ctx, object);
    double value = (objects::Load16(data + 384) & 0x20) != 0 ? one : zero;
    if (value > zero)
    {
        if (!(value < one))
            value = one;
    }
    else
        value = zero;
    WatchOut(stores, run, outValue, 4);
    WatchOut(stores, run, outFlag, 1);
    stores.Store32(outValue, objects::SingleBits(value));
    stores.Store8(outFlag, value > zero ? 1 : 0);
    return 1u;
})

// object_get_orientation(r3 object, r4 out forward, r5 out up): either out
// may be 0. Without a parent (data +16 NONE) the forward (data +96) and up
// (+108) vectors as they are; with one, both rotated by the parent's node
// matrix (node s8 data +20; the parent's 52-byte node matrices at its s16
// +316, rows at +4, +16 and +28): out.i = row0.i x + row1.i y + row2.i z,
// as fmuls + two fmadds (name unconfirmed).
H3_REPLACE_STORES(820A1B48, object_get_orientation, {
    uint32_t object = ctx.r3.u32, outForward = ctx.r4.u32, outUp = ctx.r5.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t parent = objects::Load32(data + 16);
    WatchOut(stores, run, outForward, 12);
    WatchOut(stores, run, outUp, 12);
    if (parent == objects::kNone)
    {
        for (uint32_t i = 0; i < 12 && outForward != 0; i += 4)
            stores.Store32(outForward + i, objects::Load32(data + 96 + i));
        for (uint32_t i = 0; i < 12 && outUp != 0; i += 4)
            stores.Store32(outUp + i, objects::Load32(data + 108 + i));
        return ctx.r3.u32;
    }
    uint32_t parentData = objects::ObjectData(ctx, parent);
    uint32_t matrix = parentData + uint32_t(int32_t(objects::LoadS16(parentData + 316)) + int32_t(objects::LoadS8(data + 20)) * 52);
    auto rotate = [&](uint32_t vector, uint32_t out) {
        double x = Real(vector), y = Real(vector + 4), z = Real(vector + 8);
        for (uint32_t i = 0; i < 12; i += 4)
        {
            double value = Single(Real(matrix + 16 + i) * y);
            value = Single(Real(matrix + 28 + i) * z + value);
            value = Single(Real(matrix + 4 + i) * x + value);
            stores.Store32(out + i, objects::SingleBits(value));
        }
    };
    if (outForward != 0)
        rotate(data + 96, outForward);
    if (outUp != 0)
        rotate(data + 108, outUp);
    return ctx.r3.u32;
})

// object_seat_target_initialize(r3 object, r4, r5 out) -> out + 4 (what
// object_get_seat_entry_reals returns). Out: +4 the seat entry point
// (8210AB90, its reals into a frame here) with x / y replaced by the
// object's first node matrix position (+40 / +44 of the 52-byte matrix at
// data + s16 +316); +0 byte = whether the entry real is 0; +16, +20 = 0;
// +24 the entry real; +28 = r4; +36 the entry height + 0.15; +32 the
// object (name unconfirmed).
H3_REPLACE_STORES(824F85F0, object_seat_target_initialize, {
    uint32_t object = ctx.r3.u32, other = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t matrix = data + uint32_t(int32_t(objects::LoadS16(data + 316)));
    uint32_t point[3], real, height;
    {
        h3::native::GuestFrame frame(ctx, base, 32);
        h3::native::Call(ctx, base, sub_8210AB90, object, frame.Address(0), frame.Address(12), frame.Address(16));
        for (uint32_t i = 0; i < 3; i++)
            point[i] = objects::Load32(frame.Address(i * 4));
        real = objects::Load32(frame.Address(12));
        height = objects::Load32(frame.Address(16));
    }
    WatchOut(stores, run, out, 40);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(out + 4 + i * 4, point[i]);
    stores.Store32(out + 4, objects::Load32(matrix + 40));
    stores.Store32(out + 8, objects::Load32(matrix + 44));
    double zero = Real(kRealZero);
    float realValue;
    std::memcpy(&realValue, &real, sizeof(realValue));
    stores.Store8(out, double(realValue) == zero ? 1 : 0);
    stores.Store32(out + 16, objects::SingleBits(zero));
    stores.Store32(out + 20, objects::SingleBits(zero));
    stores.Store32(out + 24, real);
    stores.Store32(out + 28, other);
    float heightValue;
    std::memcpy(&heightValue, &height, sizeof(heightValue));
    stores.Store32(out + 36, objects::SingleBits(Single(double(heightValue) + Real(kRealFifteenHundredths))));
    stores.Store32(out + 32, object);
    return out + 4;
})

// object_render_state_quantize(r3 object, r4 render info) -> 0 (r3 when
// the info's +72 record is null). Record bytes: for units (type mask
// 4099) +570 / +571 / +572 = byte(fctidz(clamp01(x) x 0x82000A2C)) of
// data +856, (data +252 - 1) x 0x8203385C and data +256 (the first clamp
// takes NaN to 0, as do the others); +571 at least 127 when the object at
// data +640 has a definition with +536 set and
// object_get_timer_fraction_remaining of it is above 1e-4. Others: 0.
// Then +569 = 0, +576..+588 = data +32..+44, info +68 = the bits of the
// TLS 156 entries (+4020 count, 132 bytes from +4024: +32 count, +36
// handles) that list this object when data +4 bit 15 is set, and +570 =
// 255 when the definition's +64 tag has bit 0 of +232 (name unconfirmed).
H3_REPLACE_STORES(8215A908, object_render_state_quantize, {
    constexpr uint32_t kQuantizeScale = 0x82000A2C;  // lis -32256 + 2604
    constexpr uint32_t kOffsetScale = 0x8203385C;    // lis -32253 + 14428
    uint32_t object = ctx.r3.u32, info = ctx.r4.u32;
    uint32_t record = objects::Load32(info + 72);
    if (record == 0)
        return object;
    uint32_t header = objects::ObjectHeader(ctx, object);
    uint32_t data = objects::Load32(header + 12);
    uint32_t definition = objects::RawTagAddress(objects::Load32(data));
    WatchOut(stores, run, record + 569, 4);
    WatchOut(stores, run, info + 68, 4);
    double zero = Real(kRealZero), one = Real(kRealOne);
    auto quantize = [&](double value) {
        double scaled = Single(value * Real(kQuantizeScale));
        return uint8_t(int64_t(std::trunc(scaled)) & 0xFF);
    };
    uint32_t type = objects::Load8(header + 3) & 63u;
    uint8_t b0 = 0, b1 = 0, b2 = 0;
    if (type < 32 && ((1u << type) & kUnitTypeMask) != 0)
    {
        double v = Real(data + 856);
        v = v > zero ? (v >= one ? one : v) : zero;
        b0 = quantize(v);
        stores.Store8(record + 570, b0);
        auto clampNanToZero = [&](double w) { return w > zero ? (w < one ? w : one) : zero; };
        double w = Single(Single(Real(data + 252) - one) * Real(kOffsetScale));
        b1 = quantize(clampNanToZero(w));
        stores.Store8(record + 571, b1);
        b2 = quantize(clampNanToZero(Real(data + 256)));
        stores.Store8(record + 572, b2);
        uint32_t other = objects::Load32(data + 640);
        if (other != objects::kNone)
        {
            double fraction = zero;
            if (objects::Load32(objects::RawTagAddress(objects::ObjectDefinition(ctx, other)) + 536) != 0)
            {
                h3::native::Call(ctx, base, sub_820EBA28, other);
                fraction = ctx.f1.f64;
            }
            if (fraction > Real(kRealTenThousandth))  // fcmpu + ble: NaN skips
                stores.Store8(record + 571, b1 > 127 ? b1 : uint8_t(127));
        }
    }
    else
    {
        stores.Store8(record + 570, 0);
        stores.Store8(record + 571, 0);
        stores.Store8(record + 572, 0);
    }
    stores.Store8(record + 569, 0);
    for (uint32_t i = 0; i < 16; i += 4)
        stores.Store32(record + 576 + i, objects::Load32(data + 32 + i));
    uint32_t mask = 0;
    stores.Store32(info + 68, mask);
    if ((objects::Load32(data + 4) >> 15) & 1)
    {
        uint32_t table = objects::TlsSlot(ctx, 156);
        int32_t count = int32_t(objects::Load32(table + 4020));
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t entry = table + 4024 + uint32_t(i) * 132;
            int32_t listed = int32_t(objects::Load32(entry + 32));
            for (int32_t j = 0; j < listed; j++)
                if (objects::Load32(entry + 36 + uint32_t(j) * 4) == object)
                {
                    mask |= i < 32 ? 1u << i : 0u;
                    stores.Store32(info + 68, mask);
                    break;
                }
        }
    }
    uint32_t effect = objects::Load32(definition + 64);
    if (effect != objects::kNone && (objects::Load32(objects::RawTagAddress(effect) + 232) & 1))
        stores.Store8(record + 570, 255);
    return 0u;
})

// object_get_render_description(r3 object, r4 out) -> whether the object
// or a parent is hidden (sub_820C7F60, its second call). Out: +0 byte the
// type (data +154), +1 byte flags, +2 u16 RenderFlags with data +4 bit 9
// (else 0), +4 data +48..+56, +16 data +60. Flags: 2 unless the
// definition (not flagged by data u16 +4 bit 0 or definition u16 +2 bit
// 0) qualifies by its s16 +24 / s16 +0 (0: type 0-2; 1: never; else not
// 3, 5 or 9); 1 unless the definition's +64 tag has +12 set and the
// object is visible and not type 9; 4 for type 0 with +276 bit 2; 8 when
// visible and not type 9 (name unconfirmed).
H3_REPLACE_STORES(820E3730, object_get_render_description, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t header = objects::ObjectHeader(ctx, object);
    uint32_t data = objects::Load32(header + 12);
    uint32_t renderFlags = ((objects::Load32(data + 4) >> 9) & 1) ? RenderFlags(ctx, object) : 0;
    uint32_t definition = objects::RawTagAddress(objects::Load32(data));
    bool tagged = false;
    uint32_t reference = objects::Load32(definition + 64);
    if (reference != objects::kNone)
        tagged = objects::Load32(objects::RawTagAddress(reference) + 12) != objects::kNone;
    bool qualifies = false;
    if ((objects::Load16(data + 4) & 1) == 0 && (objects::Load16(definition + 2) & 1) == 0)
    {
        int32_t kind = objects::LoadS16(definition + 24), type = objects::LoadS16(definition);
        if (kind == 0)
            qualifies = type == 0 || type == 1 || type == 2;
        else if (kind != 1)
            qualifies = !(type == 5 || type == 3 || type == 9);
    }
    uint32_t flags = qualifies ? 0 : 2;
    uint8_t objectType = objects::Load8(data + 154);
    if (tagged)
    {
        auto hidden = HiddenWithParents(ctx, object);
        if (!hidden)
            return std::nullopt;
        flags = (!*hidden && objectType != 9) ? (flags & 0xFE) : (flags | 1);
    }
    else
        flags |= 1;
    if (int8_t(objectType) == 0 && ((objects::Load32(data + 276) >> 2) & 1))
        flags |= 4;
    else
        flags &= 251;
    auto hidden = HiddenWithParents(ctx, object);
    if (!hidden)
        return std::nullopt;
    flags = (!*hidden && int8_t(objectType) != 9) ? (flags | 8) : (flags & 247);
    WatchOut(stores, run, out, 20);
    stores.Store32(out + 16, objects::Load32(data + 60));
    stores.Store8(out, objectType);
    stores.Store16(out + 2, uint16_t(renderFlags));
    stores.Store8(out + 1, uint8_t(flags));
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(out + 4 + i, objects::Load32(data + 48 + i));
    return *hidden ? 1u : 0u;
})

// object_get_origin(r3 object, r4 out) -> r4: the object's position (data
// +84) as it is without a parent (data +16 NONE), else transformed by the
// parent's node matrix (node s8 data +20; 52-byte matrices at the
// parent's s16 +316) as matrix4x3_transform_point (820ADE58, inlined:
// out = position + rows x (point x scale)) (name unconfirmed).
H3_REPLACE_STORES(8209A080, object_get_origin, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t parent = objects::Load32(data + 16);
    WatchOut(stores, run, out, 12);
    h3::native::cseries::StoreOverlay memory(stores);
    uint32_t point = data + 84;
    if (parent == objects::kNone)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(out + i, memory.Load32(point + i));
        return out;
    }
    uint32_t parentData = objects::ObjectData(ctx, parent);
    uint32_t m = parentData + uint32_t(int32_t(objects::LoadS16(parentData + 316)) + int32_t(objects::LoadS8(data + 20)) * 52);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    double y = real(point + 4), z = real(point + 8), x = real(point + 0);
    double scale = real(m + 0);
    y = Single(y * scale);
    z = Single(z * scale);
    x = Single(x * scale);
    for (uint32_t o = 0; o < 12; o += 4)
    {
        double v = Single(real(m + 16 + o) * y);
        v = Single(real(m + 28 + o) * z + v);
        v = Single(real(m + 4 + o) * x + v);
        v = Single(v + real(m + 40 + o));
        memory.Store32(out + o, objects::SingleBits(v));
    }
    return out;
})

PPC_EXTERN_FUNC(sub_820A1CB8);  // object_get_root_mover (native: writes its r3 out only)
PPC_EXTERN_FUNC(sub_820A1D78);  // object_passenger_iterator_next (native: writes its iterator only)

namespace
{
    // A 2D direction normalized as the originals do it: length =
    // fsqrts(x * x + y * y) (single at each step), divided only when |length|
    // isn't below 0.0001 (NaN divides).
    void Normalize2(double& x, double& y)
    {
        double length = Single(std::sqrt(Single(y * y + Single(x * x))));
        if (std::fabs(length) < Real(kRealTenThousandth))
            return;
        double inverse = Single(Real(kRealOne) / length);
        x = Single(inverse * x);
        y = Single(y * inverse);
    }
}

namespace
{
    // object_get_relative_facing_vector's body (82367060), shared with its
    // tail-calling caller 82372970.
    uint32_t RelativeFacingVector(const PPCContext& ctx, GuestStores& stores, Run run, uint32_t object, uint32_t out)
    {
        uint32_t data = objects::ObjectData(ctx, object);
        double ax = Real(data + 400), ay = Real(data + 404);
        Normalize2(ax, ay);
        double fx = Real(data + 96), fy = Real(data + 100);
        Normalize2(fx, fy);
        double cxAx = Single(fx * ax);
        double fyAx = Single(fy * ax);
        double c = Single(fy * ay + cxAx);
        double s = Single(ay * fx - fyAx);
        double p0 = Real(data + 496), p1 = Real(data + 500);
        WatchOut(stores, run, out, 12);
        stores.Store32(out + 8, objects::FloatRegisterBits(objects::Load32(data + 504)));
        stores.Store32(out + 4, objects::SingleBits(p0 * s + Single(p1 * c)));
        stores.Store32(out + 0, objects::SingleBits(p0 * c - Single(p1 * s)));
        return object;
    }
}

// object_get_relative_facing_vector(r3 object, r4 out): normalizes the 2D
// +400 direction (a) and the 2D +96 forward (f), takes c = f.x a.x + f.y
// a.y and s = a.y f.x - f.y a.x (f rotated into a's frame), then out = (
// +496 c - +500 s, +496 s + +500 c, +504) (+504 copied through a float
// register) (name unconfirmed: +400 looks like the aiming direction).
H3_REPLACE_STORES(82367060, object_get_relative_facing_vector, {
    return RelativeFacingVector(ctx, stores, run, ctx.r3.u32, ctx.r4.u32);
})

// object_get_facing_vector_by_type(r3 object, r4 out) -> r3: the
// definition's +824 record with byte +40 == 4 -> out = the +496 .. +504
// words with +4 = 0.0 (stw +0, stw +4, stfs 0.0 at +4, stw +8); otherwise
// the tail call to object_get_relative_facing_vector (82367060, as its
// native). Frameless (name unconfirmed).
H3_REPLACE_STORES(82372970, object_get_facing_vector_by_type, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t definition = objects::RawTagAddress(objects::Load32(data + 0));
    if (objects::Load8(objects::Load32(definition + 824) + 40) != 4)
        return RelativeFacingVector(ctx, stores, run, object, out);
    WatchOut(stores, run, out, 12);
    h3::native::cseries::StoreOverlay memory(stores);
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    memory.Store32(out + 0, memory.Load32(data + 496));
    memory.Store32(out + 4, memory.Load32(data + 500));
    uint32_t z = memory.Load32(data + 504);
    memory.Store32(out + 4, zero);
    memory.Store32(out + 8, z);
    return object;
})

// ai_object_record_from_object(r3 object, r4 record) -> record + 20: the
// record's +20 point = the object's origin (object_get_origin 8209A080,
// into a GuestFrame and copied), +32 = NONE, bit 0 of its u16 +0 = the
// object has a parent (+16 not NONE) (name unconfirmed; it sits with the
// AI code). The original's 96-byte frame (and 8209A080's own, when the
// object has a parent) sit at other offsets than the GuestFrame.
H3_REPLACE_STORES(82526B00, ai_object_record_from_object, {
    uint32_t object = ctx.r3.u32, record = ctx.r4.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t point[3];
    {
        h3::native::GuestFrame frame(ctx, base, 16);
        h3::native::Call(ctx, base, sub_8209A080, object, frame.Address(0));
        for (uint32_t i = 0; i < 3; i++)
            point[i] = objects::Load32(frame.Address(i * 4));
    }
    WatchOut(stores, run, record, 36);
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(record + 20 + i * 4, point[i]);
    stores.Store32(record + 32, objects::kNone);
    uint16_t flags = objects::Load16(record);
    stores.Store16(record, objects::Load32(data + 16) != objects::kNone ? uint16_t(flags | 1) : uint16_t(flags & 0xFFFE));
    return record + 20;
})

// object_update_controller_value_376(r3 object): unless +276 bit 2 is
// set, +376 = the +312 of its player (+380, TLS 96, 880 bytes), else the
// s16 +32 of its actor (+364, TLS 92, 2700 bytes), else for a vehicle
// (type 1) the passengers' (object_get_root_mover 820A1CB8 +
// object_passenger_iterator_next 820A1D78 over a GuestFrame iterator)
// +376: the one in a seat without the seat flag bit 11 (parent's
// definition +676, 228-byte seats), unless one in a flagged seat
// disagrees (then NONE; NONE with no unflagged one). The iteration stops
// once both are seen. r3: the object, or the iterator's last result for
// a vehicle. The original's 160-byte frame holds the iterator at 80(r1);
// the GuestFrame's sits elsewhere (name unconfirmed: +376 looks like a
// team or controlling player value).
H3_REPLACE_STORES(82323D58, object_update_controller_value_376, {
    constexpr uint32_t kTlsPlayers = 96, kPlayerBytes = 880;
    constexpr uint32_t kTlsActors = 92, kActorBytes = 2700;
    uint32_t object = ctx.r3.u32;
    uint32_t data = objects::ObjectData(ctx, object);
    if ((objects::Load32(data + 276) >> 2) & 1)
        return object;
    uint32_t player = objects::Load32(data + 380);
    if (player != objects::kNone)
    {
        stores.Store32(data + 376, objects::Load32(objects::DataArrayElement(ctx, kTlsPlayers, player, kPlayerBytes) + 312));
        return object;
    }
    uint32_t actor = objects::Load32(data + 364);
    if (actor != objects::kNone)
    {
        uint32_t element = objects::DataArrayElement(ctx, kTlsActors, actor, kActorBytes);
        stores.Store32(data + 376, uint32_t(int32_t(objects::LoadS16(element + 32))));
        return object;
    }
    if (objects::Load8(data + 154) != 1)
        return object;
    uint32_t unflagged = objects::kNone, flagged = objects::kNone;
    uint32_t r3;
    {
        h3::native::GuestFrame frame(ctx, base, 24);
        uint32_t iterator = frame.Address(0);
        h3::native::Call(ctx, base, sub_820A1CB8, iterator, object);
        r3 = h3::native::Call(ctx, base, sub_820A1D78, iterator);
        while ((r3 & 0xFF) != 0)
        {
            if (unflagged != objects::kNone && flagged != objects::kNone)
                break;
            uint32_t unitData = objects::ObjectData(ctx, objects::Load32(iterator + 16));
            int32_t seat = objects::LoadS16(iterator + 20);
            uint32_t parent = objects::Load32(iterator + 12);
            if (seat != -1 && parent != objects::kNone)
            {
                uint32_t seats = objects::Load32(DefinitionTag(ctx, parent) + 676);
                if ((objects::Load32(seats + uint32_t(seat * 228)) >> 11) & 1)
                    flagged = objects::Load32(unitData + 376);
                else
                    unflagged = objects::Load32(unitData + 376);
            }
            r3 = h3::native::Call(ctx, base, sub_820A1D78, iterator);
        }
    }
    uint32_t value = unflagged;
    if (unflagged == objects::kNone || (unflagged != flagged && flagged != objects::kNone))
        value = objects::kNone;
    stores.Store32(data + 376, value);
    return r3;
})

#endif
