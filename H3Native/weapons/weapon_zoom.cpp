// How far a weapon's scope zooms, and which parts of an object are too far away to be drawn in full: that depends on the
// zoom, too.
//
// These functions read the game's own memory, as the original does.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8209A130);  // weapon_get_magnification_zoom
PPC_EXTERN_FUNC(sub_82099D70);  // unit_get_aiming_object
PPC_EXTERN_FUNC(sub_822FFCE0);  // object_get_variant_permutations

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kGlobalGameGlobals = 0x827CF604;  // the game's globals: values that count for the whole game

    uint32_t DefinitionTag(const PPCContext& ctx, uint32_t object)
    {
        return objects::RawTagAddress(objects::Load32(objects::ObjectData(ctx, object)));
    }

    // What sub_820A05D8 finds: whether one of the object's definition +1092 slots (all, or only slot match unless
    // match is -1) is active, and the half word sub_8234CF10 last wrote (0xFFFF when it never ran).
    struct SlotSearch
    {
        bool found;
        uint16_t half;
    };

    // The last thing that was done to an object, if it still goes on. It has a list of them, 24 bytes each
    SlotSearch ObjectFindActiveSlot(const PPCContext& ctx, uint32_t object, int32_t match)
    {
        uint32_t data = objects::ObjectData(ctx, object);
        int32_t count = int32_t(objects::Load32(DefinitionTag(ctx, object) + 1092));
        uint16_t half = 0xFFFF;
        for (int32_t i = 0; i < count; i++)
        {
            // Only one of them is asked for
            if (match != -1 && match != i)
                continue;
            uint32_t entry = data + uint32_t(int32_t(int16_t(i))) * 24;
            // States 1 to 6 count as active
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

    // The next step of a weapon's zoom: one more, or -1 after the last. While the weapon is just changing
    // something, it stays the same
    uint32_t WeaponNextZoomLevel(const PPCContext& ctx, uint32_t weapon, uint32_t level)
    {
        uint32_t tag = DefinitionTag(ctx, weapon);
        // The weapon does something else (reloading...): no change
        if (ObjectFindActiveSlot(ctx, weapon, -1).found)
            return level;
        int32_t current = int16_t(uint16_t(level));
        int32_t last = int32_t(objects::LoadS16(tag + 830)) - 1;
        // One more, up to the last one; after it comes -1, "not zoomed"
        if (current >= 0 && current < last)
            return uint32_t(int32_t(int16_t(current + 1)));
        return last - current == 0 ? 0xFFFFFFFFu : 0u;
    }

    // How much a unit's weapon magnifies at a step of its zoom. 1 without zoom, or when the weapon doesn't have
    // one; or else between the two values that the game's globals have
    double UnitZoom(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t level)
    {
        double one = double(objects::LoadFloat(kRealOne));
        uint32_t data = objects::ObjectData(ctx, unit);
        // Which weapon is in the right hand? +608 is where the four weapons are, that is 152 words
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
        // It can't zoom at all
        if (weapon != objects::kNone && (objects::Load16(DefinitionTag(ctx, weapon) + 428) & 1))
            return one;
        // No weapon: binoculars. The game's globals say how far they zoom
        uint32_t element = objects::Load32(objects::Load32(kGlobalGameGlobals) + 348);
        int32_t index = int16_t(uint16_t(level));
        if (index == -1)
            return one;
        int32_t levels = int32_t(objects::Load32(element + 132));
        // Spread the levels evenly between the least and the most
        double fraction = one;
        if (levels != 1)
            fraction = Single(double(float(double(int64_t(index)))) / double(float(double(int64_t(levels - 1)))));
        double low = double(objects::LoadFloat(element + 136));
        double range = Single(double(objects::LoadFloat(element + 140)) - low);
        return Single(range * fraction + low);
    }
}

// Whether one of a weapon's triggers does something now.
//   In:  r3 weapon; r4 which one, or -1 for any; r5 where to put a number that belongs to it (0xFFFF for none), or
//        0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(820A05D8, object_find_active_slot, {
    uint32_t out = ctx.r5.u32;
    // When we are being checked: compare this place, too
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 2);
    // Other functions of this file need the same, so it is a helper
    SlotSearch search = ObjectFindActiveSlot(ctx, ctx.r3.u32, int32_t(ctx.r4.u32));
    // Store the number, if the caller wants to know
    if (out != 0)
        stores.Store16(out, search.half);
    return search.found ? 1u : 0u;
})

// Gives how far a weapon zooms after the button is pressed once more.
//   In:  r3 weapon; r4 its present level, -1 for not at all
//   Out: r3 = the next level, or -1
// (name unconfirmed)
H3_REPLACE_INT(8212BB80, weapon_get_next_zoom_level, {
    return WeaponNextZoomLevel(ctx, ctx.r3.u32, ctx.r4.u32);
})

// Gives how many times larger a unit sees things now.
//   In:  r3 unit; r4 level, -1 for not zoomed
//   Out: f1 = 1 for normal
// (name unconfirmed)
H3_REPLACE_FLOAT(8212BA38, unit_get_zoom_magnification, {
    return float(UnitZoom(ctx, base, ctx.r3.u32, ctx.r4.u32));
})

// Gives how wide a unit's view is when it zooms.
//   In:  r3 unit; r5 level; f1 the angle without zoom
//   Out: f1 = the angle
// (name unconfirmed)
H3_REPLACE_FLOAT(8212B9D0, unit_get_zoomed_field_of_view, {
    constexpr uint32_t kFieldOfViewMinimum = 0x820587D4;  // 0.03141593
    constexpr uint32_t kFieldOfViewMaximum = 0x820587D0;  // 3.110177
    double fov = ctx.f1.f64;
    h3::native::Call(ctx, base, sub_8212BA38, ctx.r3.u32, ctx.r5.u32);
    double zoom = ctx.f1.f64;
    // Not zoomed
    if (zoom == double(objects::LoadFloat(kRealOne)))
        return float(fov);
    double zoomed = Single(fov / zoom);
    // Almost no angle, or almost 180 degrees, can't be drawn: then leave it as it was
    if (zoomed > double(objects::LoadFloat(kFieldOfViewMinimum)) && zoomed < double(objects::LoadFloat(kFieldOfViewMaximum)))
        return float(zoomed);
    return float(fov);
})

namespace
{
    constexpr uint32_t kRealHalf = 0x82022DC0;           // 0.5
    constexpr uint32_t kRealTenThousandth = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kViewDistanceScale = 0x828368E8;  // a render global real (field of view scale, probably)
    constexpr uint32_t kCurrentView = 0x828C46DC;  // what is drawn now: the camera (+332 where, +344 forward, +356 up), and for whom
    constexpr uint32_t kLodScale8616 = 0x820021A8;  // 1.7

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // Whether something is near enough to be drawn in this form. Who looks through a scope sees it as if it were
    // nearer; with a split screen it is less
    uint32_t LodDistanceVisible(PPCContext& ctx, uint8_t* base, uint32_t lod, double distance, int32_t bias)
    {
        uint32_t paused = objects::TlsSlot(ctx, 184);
        // In a cutscene everything is drawn in full
        bool frozen = paused != 0 && objects::Load8(paused + 5) != 0;
        // Seen through a scope, or with a narrow picture, things look nearer
        double scaled = distance;
        if (!frozen && objects::Load8(objects::TlsSlot(ctx, 124) + 216) == 0)
        {
            double scale = Real(kViewDistanceScale);
            if (scale > Real(kRealTenThousandth))
                scaled = Single(distance / scale);
        }
        double zoom = double(objects::LoadFloat(kRealOne));
        // Whose view is drawn now?
        int32_t user = int32_t(objects::Load32(objects::Load32(kCurrentView) + 10688));
        if (user != -1)
        {
            // Find that player's unit, and how far it zooms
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
                        // Whose zoom counts for this unit? The original function answers that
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
        // The farther it zooms, the farther away things are still drawn in full
        double limit = Single(Real(lod + 12) * zoom);
        if (objects::Load32(lod + 32) == objects::kNone || frozen)
            return 1;
        // 0: no limit
        if (limit == Real(kRealZero))
            return 1;
        double value = scaled;
        // Between the two limits nothing changes: otherwise something could flicker back and forth
        if (bias == 0)
            value = Single(scaled + Real(kRealHalf));
        else if (bias == 1)
            value = Single(scaled - Real(kRealHalf));
        return value > limit ? 0u : 1u;
    }

    // Whether an object is hidden, or one that it is on. No value for a list that is too long
    std::optional<bool> ObjectOrParentHidden(const PPCContext& ctx, uint32_t object)
    {
        constexpr int kMaxParents = 65536;
        for (int i = 0; i < kMaxParents; i++)
        {
            uint32_t header = objects::ObjectHeader(ctx, object);
            uint32_t data = objects::Load32(header + 12);
            // This one is hidden
            if ((objects::Load8(header + 2) & 0x10) || (objects::Load32(data + 4) & 1))
                return true;
            // Go on with what it is attached to
            object = objects::Load32(data + 16);
            if (object == objects::kNone)
                return false;
        }
        return std::nullopt;
    }
}

// Whether something is near enough to be drawn in full (LOD: "level of detail").
//   In:  r5 {+12 up to which distance, +32 what is drawn instead, or NONE}; r7 1 when it is drawn in full now, 0 when
//        not; f1 how far away it is
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822FFFC8, lod_distance_visible, {
    return LodDistanceVisible(ctx, base, ctx.r5.u32, ctx.f1.f64, int8_t(uint8_t(ctx.r7.u32)));
})

// Works out how an object is drawn: in full or simpler, and which version of each part.
//   In:  r3 object; r6 where to put the versions; r7 1 when it is drawn in full now, 0 when not; r8 where to put
//        whether it is; f1 how far away it is
//   Out: r3 = 1 when that was worked out, else 0
// (name unconfirmed)
H3_REPLACE_STORES(822FFBB8, object_get_lod_permutations, {
    uint32_t object = ctx.r3.u32, outPermutations = ctx.r6.u32, outByte = ctx.r8.u32;
    std::optional<bool> hidden = ObjectOrParentHidden(ctx, object);
    if (!hidden)
        return std::nullopt;
    // It, or what it is attached to, is hidden
    if (*hidden)
        return 0u;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t model = objects::Load32(objects::RawTagAddress(objects::Load32(data)) + 64);
    if (model == objects::kNone)
        return 0u;
    // object_get_variant_permutations writes guest memory itself, after the out byte: they must not overlap.
    if (outByte - outPermutations < 64)
        return std::nullopt;
    uint32_t result = 0;
    // Flag 0x80000: always in full
    if (((objects::Load32(data + 4) >> 19) & 1) == 0)
    {
        double distance = ctx.f1.f64;
        // Dead: it counts as farther away
        if ((objects::Load32(data + 276) >> 2) & 1)
            distance = Single(distance * Real(kLodScale8616));
        // Which version of the model is good enough at this distance?
        uint32_t visible = LodDistanceVisible(ctx, base, objects::RawTagAddress(model) + 64, distance,
            int8_t(uint8_t(ctx.r7.u32)));
        if (run == Run::Check && outByte >= 0x10000)
            stores.Watch(outByte, 1);
        // (The original writes it two times)
        stores.Store8(outByte, uint8_t(visible));
        stores.Store8(outByte, visible > 0 ? 1 : 0);
        result = 1;
    }
    h3::native::Call(ctx, base, sub_822FFCE0, object, model, outPermutations);
    return result;
})

#endif
