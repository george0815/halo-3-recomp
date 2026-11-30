// Weapon zoom level queries (the zoom levels of the weapon a unit holds,
// and its zoom-blocking barrel / function slots) and the model distance
// check that scales by the viewing player's zoom, decompiled
// (docs/ROADMAP.md 6.3 milestone A; replace.h for the mechanism). Game
// state and tags are read in guest memory the way the originals read them
// (RawTagAddress, no checks). Names are guesses ("name unconfirmed").

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8209A130);  // weapon_get_magnification_zoom (native FLOAT)
PPC_EXTERN_FUNC(sub_82099D70);  // unit_get_seat_owner (recompiled, pure)
PPC_EXTERN_FUNC(sub_822FFCE0);  // object_get_variant_permutations (native STORES; writes r5 + 30..62)

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    // lis -32254 = 0x82020000 + 8700: the read-only real 1.
    constexpr uint32_t kRealOne = 0x820221FC;
    // lis -32131 = 0x827D0000 - 2556: the game globals ('matg') tag address.
    constexpr uint32_t kGlobalGameGlobals = 0x827CF604;

    uint32_t DefinitionTag(const PPCContext& ctx, uint32_t object)
    {
        return objects::RawTagAddress(objects::Load32(objects::ObjectData(ctx, object)));
    }

    // What sub_820A05D8 finds: whether one of the object's definition +1092
    // slots (all, or only slot match unless match is -1) is active, and the
    // half word sub_8234CF10 last wrote (0xFFFF when it never ran).
    struct SlotSearch
    {
        bool found;
        uint16_t half;
    };

    // sub_8234CF10 inlined: the object data's 24-byte entry at +564 (s16 +0
    // - 1 in 0..5 is active; in 0..2 its u16 +16, else NONE, is the half).
    SlotSearch ObjectFindActiveSlot(const PPCContext& ctx, uint32_t object, int32_t match)
    {
        uint32_t data = objects::ObjectData(ctx, object);
        int32_t count = int32_t(objects::Load32(DefinitionTag(ctx, object) + 1092));
        uint16_t half = 0xFFFF;
        for (int32_t i = 0; i < count; i++)
        {
            if (match != -1 && match != i)
                continue;
            uint32_t entry = data + uint32_t(int32_t(int16_t(i))) * 24;
            int32_t value = int32_t(objects::LoadS16(entry + 564)) - 1;
            half = 0xFFFF;
            if (uint32_t(value) <= 5)
            {
                if (value <= 2)
                    half = objects::Load16(entry + 580);
                return { true, half };
            }
        }
        return { false, half };
    }

    // sub_8212BB80: the zoom level after level (s16) on the weapon object:
    // level itself while a +1092 slot is active (the whole r4), else
    // level + 1 below the definition's s16 +830 levels - 1, else -1 at the
    // last level and 0 past it (wrapping).
    uint32_t WeaponNextZoomLevel(const PPCContext& ctx, uint32_t weapon, uint32_t level)
    {
        uint32_t tag = DefinitionTag(ctx, weapon);
        if (ObjectFindActiveSlot(ctx, weapon, -1).found)
            return level;
        int32_t current = int16_t(uint16_t(level));
        int32_t last = int32_t(objects::LoadS16(tag + 830)) - 1;
        if (current >= 0 && current < last)
            return uint32_t(int32_t(int16_t(current + 1)));
        return last - current == 0 ? 0xFFFFFFFFu : 0u;
    }

    // sub_8212BA38: the zoom of the unit's held weapon (data s8 +602 slot,
    // weapon object at +608) at level: weapon_get_magnification_zoom when
    // the weapon has a next level; 1 when its definition has u16 +428 bit
    // 0 set or level is -1; else interpolated across the game globals'
    // +348 element (+132 levels, +136 / +140 range).
    double UnitZoom(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t level)
    {
        double one = double(objects::LoadFloat(kRealOne));
        uint32_t data = objects::ObjectData(ctx, unit);
        int32_t slot = objects::LoadS8(data + 602);
        uint32_t weapon = objects::kNone;
        if (slot != -1)
        {
            weapon = objects::Load32(data + uint32_t(slot + 152) * 4);
            if (weapon != objects::kNone && int16_t(uint16_t(WeaponNextZoomLevel(ctx, weapon, 0xFFFFFFFFu))) != -1)
            {
                ctx.f1.f64 = one;
                h3::native::Call(ctx, base, sub_8209A130, weapon, level);
                return ctx.f1.f64;
            }
        }
        if (weapon != objects::kNone && (objects::Load16(DefinitionTag(ctx, weapon) + 428) & 1))
            return one;
        uint32_t element = objects::Load32(objects::Load32(kGlobalGameGlobals) + 348);
        int32_t index = int16_t(uint16_t(level));
        if (index == -1)
            return one;
        int32_t levels = int32_t(objects::Load32(element + 132));
        double fraction = one;
        if (levels != 1)
            fraction = Single(double(float(double(int64_t(index)))) / double(float(double(int64_t(levels - 1)))));
        double low = double(objects::LoadFloat(element + 136));
        double range = Single(double(objects::LoadFloat(element + 140)) - low);
        return Single(range * fraction + low);
    }
}

// object_find_active_slot(r3 object, r4 slot or -1, r5 out u16 or null)
// -> whether one of the definition's +1092 slots is active (the object
// data's 24-byte +564 entries, sub_8234CF10); out = the half word of the
// last slot tried (its u16 +580 for states 1-3, else NONE) (name
// unconfirmed).
H3_REPLACE_STORES(820A05D8, object_find_active_slot, {
    uint32_t out = ctx.r5.u32;
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 2);
    SlotSearch search = ObjectFindActiveSlot(ctx, ctx.r3.u32, int32_t(ctx.r4.u32));
    if (out != 0)
        stores.Store16(out, search.half);
    return search.found ? 1u : 0u;
})

// weapon_get_next_zoom_level(r3 weapon object, r4 s16 level) -> see
// WeaponNextZoomLevel (name unconfirmed).
H3_REPLACE_INT(8212BB80, weapon_get_next_zoom_level, {
    return WeaponNextZoomLevel(ctx, ctx.r3.u32, ctx.r4.u32);
})

// unit_get_zoom_magnification(r3 unit, r4 s16 level) -> see UnitZoom
// (name unconfirmed).
H3_REPLACE_FLOAT(8212BA38, unit_get_zoom_magnification, {
    return float(UnitZoom(ctx, base, ctx.r3.u32, ctx.r4.u32));
})

// unit_get_zoomed_field_of_view(r3 unit, r5 s16 level, f1 field of view)
// -> f1 / unit_get_zoom_magnification(unit, level) when the zoom isn't 1
// and the quotient is strictly between the reals at 0x820587D4 (pi / 100)
// and 0x820587D0 (0.99 pi) (lis -32250 = 0x82060000 - 30764 / - 30768),
// else f1 (name unconfirmed).
H3_REPLACE_FLOAT(8212B9D0, unit_get_zoomed_field_of_view, {
    constexpr uint32_t kFieldOfViewMinimum = 0x820587D4;
    constexpr uint32_t kFieldOfViewMaximum = 0x820587D0;
    double fov = ctx.f1.f64;
    h3::native::Call(ctx, base, sub_8212BA38, ctx.r3.u32, ctx.r5.u32);
    double zoom = ctx.f1.f64;
    if (zoom == double(objects::LoadFloat(kRealOne)))
        return float(fov);
    double zoomed = Single(fov / zoom);
    if (zoomed > double(objects::LoadFloat(kFieldOfViewMinimum)) && zoomed < double(objects::LoadFloat(kFieldOfViewMaximum)))
        return float(zoomed);
    return float(fov);
})

namespace
{
    // Reals in the image (lis -32254 = 0x82020000 + 11712 = 0x82022DC0;
    // + 6988, - 3012, - 2212; lis -32125 = 0x82830000 + 26832 + 24; lis
    // -32116 = 0x828C0000 + 18140; lis -32256 = 0x82000000 + 8616).
    constexpr uint32_t kRealHalf = 0x82022DC0;           // 0.5
    constexpr uint32_t kRealTenThousandth = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kViewDistanceScale = 0x828368E8;  // a render global real (field of view scale, probably)
    constexpr uint32_t kCurrentView = 0x828C46DC;        // +10688: the view's output user
    constexpr uint32_t kLodScale8616 = 0x820021A8;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // sub_822FFFC8 (r5 lod entry, f1 distance, r7 s8 bias): 1 unless the
    // entry has a +32 reference and the distance (divided by the view scale
    // when it's above 0.0001, unless the TLS 184 struct's +5 or the players
    // globals' +216 byte is set; +- 0.5 for bias 0 / 1) is beyond the
    // entry's +12 real times the viewing unit's zoom (sub_8212BA38 for the
    // seat owner of the view's player's unit at its player control +1002
    // level, else 1); also 1 when that product is 0.
    uint32_t LodDistanceVisible(PPCContext& ctx, uint8_t* base, uint32_t lod, double distance, int32_t bias)
    {
        uint32_t paused = objects::TlsSlot(ctx, 184);
        bool frozen = paused != 0 && objects::Load8(paused + 5) != 0;
        double scaled = distance;
        if (!frozen && objects::Load8(objects::TlsSlot(ctx, 124) + 216) == 0)
        {
            double scale = Real(kViewDistanceScale);
            if (scale > Real(kRealTenThousandth))
                scaled = Single(distance / scale);
        }
        double zoom = double(objects::LoadFloat(kRealOne));
        int32_t user = int32_t(objects::Load32(objects::Load32(kCurrentView) + 10688));
        if (user != -1)
        {
            uint32_t player = objects::Load32(objects::TlsSlot(ctx, 216) + uint32_t(user + 46) * 4);
            if (player != objects::kNone)
            {
                uint32_t address = objects::Load32(objects::TlsSlot(ctx, 96) + objects::kDataArrayElements) +
                    (player & 0xFFFF) * 880;
                if (address != 0)
                {
                    uint32_t unit = objects::Load32(address + 40);
                    if (unit != objects::kNone)
                    {
                        uint32_t owner = h3::native::Call(ctx, base, sub_82099D70, unit);
                        if (owner != objects::kNone)
                        {
                            uint32_t level = objects::Load16(objects::TlsSlot(ctx, 120) + uint32_t(user) * 108 + 1002);
                            zoom = UnitZoom(ctx, base, owner, level);
                        }
                    }
                }
            }
        }
        double limit = Single(Real(lod + 12) * zoom);
        if (objects::Load32(lod + 32) == objects::kNone || frozen)
            return 1;
        if (limit == Real(kRealZero))
            return 1;
        double value = scaled;
        if (bias == 0)
            value = Single(scaled + Real(kRealHalf));
        else if (bias == 1)
            value = Single(scaled - Real(kRealHalf));
        return value > limit ? 0u : 1u;
    }

    // sub_820C7F60 inlined: whether the object or one of its parents has
    // header flag bit 4 or data +4 bit 0 set (nullopt past kMaxParents).
    std::optional<bool> ObjectOrParentHidden(const PPCContext& ctx, uint32_t object)
    {
        constexpr int kMaxParents = 65536;
        for (int i = 0; i < kMaxParents; i++)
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
}

// lod_distance_visible(r5 lod entry, f1 distance, r7 s8 bias) -> see
// LodDistanceVisible (name unconfirmed).
H3_REPLACE_INT(822FFFC8, lod_distance_visible, {
    return LodDistanceVisible(ctx, base, ctx.r5.u32, ctx.f1.f64, int8_t(uint8_t(ctx.r7.u32)));
})

// object_get_lod_permutations(r3 object, r5, r6 out permutations, r7 s8
// bias, r8 out byte, f1 distance) -> 1 when it ran the distance check: 0
// for an object hidden with its parents (sub_820C7F60) or without a model
// (definition +64); with data +4 bit 19 set no check (0, out byte
// untouched); else out byte = lod_distance_visible for the model's +64
// entry (f1 scaled by 0x820021A8 with data +276 bit 2). Then
// object_get_variant_permutations(object, model, r6) (name unconfirmed).
H3_REPLACE_STORES(822FFBB8, object_get_lod_permutations, {
    uint32_t object = ctx.r3.u32, outPermutations = ctx.r6.u32, outByte = ctx.r8.u32;
    std::optional<bool> hidden = ObjectOrParentHidden(ctx, object);
    if (!hidden)
        return std::nullopt;
    if (*hidden)
        return 0u;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t model = objects::Load32(objects::RawTagAddress(objects::Load32(data)) + 64);
    if (model == objects::kNone)
        return 0u;
    // object_get_variant_permutations writes guest memory itself, after
    // the out byte: they must not overlap.
    if (outByte - outPermutations < 64)
        return std::nullopt;
    uint32_t result = 0;
    if (((objects::Load32(data + 4) >> 19) & 1) == 0)
    {
        double distance = ctx.f1.f64;
        if ((objects::Load32(data + 276) >> 2) & 1)
            distance = Single(distance * Real(kLodScale8616));
        uint32_t visible = LodDistanceVisible(ctx, base, objects::RawTagAddress(model) + 64, distance,
            int8_t(uint8_t(ctx.r7.u32)));
        if (run == Run::Check && outByte >= 0x10000)
            stores.Watch(outByte, 1);
        stores.Store8(outByte, uint8_t(visible));
        stores.Store8(outByte, visible > 0 ? 1 : 0);
        result = 1;
    }
    h3::native::Call(ctx, base, sub_822FFCE0, object, model, outPermutations);
    return result;
})

#endif
