// How large something is on the screen, and how exactly it has to be drawn for that. "LOD" is short for "level of detail".
// And how bright the light of the whole level is.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <cmath>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using objects::Single;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kMinimumDepth = 0x82022DBC;  // 0.1
    constexpr uint32_t kSignTable = 0x820585D0;  // {-1, 1}: the sign, by whether a number is below 0
    constexpr uint32_t kSplitScreenScale = 0x8205876C;  // 1.333
    constexpr uint32_t kMinimumLodScale = 0x8203AA78;  // 0.001
    constexpr uint32_t kLodScale = 0x828368E0;  // a setting: how soon details go away

    constexpr uint32_t kCurrentView = 0x828C46DC;  // what is drawn now: the camera (+332 where, +344 forward, +356 up), and for whom
    constexpr uint32_t kDefaultLodHigh = 0x82745D30;  // from which size on (in pixels) it is fully there
    constexpr uint32_t kDefaultLodLow = 0x82745D34;  // below which size (in pixels) it isn't there at all
    constexpr uint32_t kLazyInitPending = 0x827C6108;  // whether something still has to be set up
    constexpr uint32_t kLazyStructure = 0x8319A56C;  // made when it is needed for the first time
    constexpr uint32_t kGlobalScenario = 0x827CFF08;  // the level's definition (the "scenario")

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // How large something looks from the camera: its radius divided by how far in front of the camera it is,
    // times the camera's own factor. With a split screen it's less. No value when something still has to be set
    // up: then the original function handles it
    std::optional<double> ProjectedSize(const PPCContext& ctx, uint32_t view, uint32_t point, double radius)
    {
        // How far is it in front of the camera?
        double depth = Single(Real(view + 24) * Real(point + 4));
        depth = Single(Real(view + 36) * Real(point + 8) + depth);
        depth = Single(Real(view + 12) * Real(point) + depth);
        depth = Single(depth + Real(view + 48));
        // Without the sign, and not 0: we divide by it
        bool negative = depth < Real(kRealZero);
        double select = Real(kSignTable + (negative ? 0 : 4));
        double distance = select >= 0.0 ? depth : -depth;
        double minimum = Real(kMinimumDepth);
        if (!(distance > minimum))
            distance = minimum;
        // How large something is that is 1 away; by the lens and the screen
        double scale = Real(view + 188);
        // With a split screen it's less
        uint32_t user = objects::TlsSlot(ctx, 184);  // output user players
        if (user != 0 && objects::Load8(user + 5) != 0)
        {
            if (objects::Load8(kLazyInitPending) != 0)
                return std::nullopt;
            if (objects::Load32(kLazyStructure + 12) == 0)
                scale = Single(scale * Real(kSplitScreenScale));
        }
        // Twice as far away is half as large
        double size = Single(scale / distance);
        size = Single(size * radius);
        return Single(size * Real(kRealTwo));
    }
}

// Gives how large a ball is on the screen.
//   In:  r3 view; r4 middle; f1 radius
//   Out: f1 = how many pixels
// (name unconfirmed)
H3_REPLACE_FLOAT(821570A8, render_get_projected_size, {
    std::optional<double> size = ProjectedSize(ctx, ctx.r3.u32, ctx.r4.u32, ctx.f1.f64);
    if (!size)
        return std::nullopt;
    return float(*size);
})

// Gives how much something is to be seen by its size on the screen: small things far away fade out.
//   In:  r3 thing {+64 middle, +76 radius, +108 its own two sizes}; r4 part of the level (BSP)
//   Out: f1 = 0 not to be seen, to 1 fully
// (name unconfirmed)
H3_REPLACE_FLOAT(82156ED0, render_object_get_lod_fraction, {
    uint32_t object = ctx.r3.u32;
    uint32_t scenario = objects::Load32(kGlobalScenario);
    uint32_t bsp = objects::Load32(scenario + 24) + ctx.r4.u32 * 108;
    float one = objects::LoadFloat(kRealOne);
    uint32_t view = objects::Load32(kCurrentView);
    // From which size on is it fully there, and below which not at all? The usual ones...
    int32_t high = int32_t(objects::Load32(kDefaultLodHigh)), low = int32_t(objects::Load32(kDefaultLodLow));
    int32_t a = objects::LoadS16(bsp + 68);
    // ... those of this part of the level...
    if (a > 0)
    {
        int32_t b = objects::LoadS16(bsp + 70);
        if (a > b)
            high = a, low = b;
    }
    // ... or its own
    a = objects::LoadS16(object + 108);
    if (a > 0)
    {
        int32_t b = objects::LoadS16(object + 110);
        if (!(a < b))
            high = a, low = b;
    }
    // There is no such range
    if (high <= 0 || high < low)
        return one;
    // A setting for all
    double scale = Real(kMinimumLodScale), lodScale = Real(kLodScale);
    if (lodScale > scale)
        scale = lodScale < double(one) ? lodScale : double(one);
    if (view == 0)
        return one;
    double range = double(float(double(int64_t(int32_t(uint32_t(high) - uint32_t(low))))));
    std::optional<double> size = ProjectedSize(ctx, view + 468, object + 64, Real(object + 76));
    if (!size)
        return std::nullopt;
    // How large is it?
    int32_t pixels = objects::TruncateToInt32(*size);
    pixels = objects::TruncateToInt32(Single(double(float(double(int64_t(pixels)))) * scale));
    float zero = objects::LoadFloat(kRealZero);
    if (high == low)
        return pixels >= high ? one : zero;
    // In between: evenly
    double fraction = Single(double(float(double(int64_t(int32_t(uint32_t(pixels) - uint32_t(low)))))) / range);
    if (fraction > double(zero) && !(fraction < double(one)))
        return one;
    if (!(fraction > double(zero)))
        return zero;
    return float(fraction);
})

PPC_EXTERN_FUNC(sub_8216BCE0);  // (r3 exposure settings) -> f1

// Gives by how much the light of the whole level is made brighter or darker, so that it fits how bright the picture
// is.
//   In:  r3 which entry; r7 where to put it (-1 when there is none)
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82149A20, global_lighting_get_scale, {
    constexpr uint32_t kRealDefault = 0x82032938;  // -1.0
    constexpr uint32_t kViewIndexGlobals = 0x829E7EA0;  // which picture is drawn now
    constexpr uint32_t kViews = 0x830EB500;  // the pictures that are drawn, 10720 bytes each
    uint32_t index = ctx.r3.u32, out = ctx.r7.u32;
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    stores.Store32(out, objects::FloatRegisterBits(objects::Load32(kRealDefault)));
    // The level's file can have a list for this
    uint32_t datum = objects::Load32(objects::Load32(kGlobalScenario) + 1772);
    if (datum == 0xFFFFFFFF)
        return index;
    uint32_t tag = objects::RawTagAddress(datum);
    if (int32_t(index) < 0 || int32_t(index) >= int32_t(objects::Load32(tag)))
        return index;
    double value = Real(objects::Load32(tag + 4) + index * 4);
    if (!(value > Real(kRealZero)))
        return index;
    // How bright is the picture that is drawn now?
    uint32_t viewIndex = objects::Load32(objects::Load32(kViewIndexGlobals + 0x30E70) + 0x2FC48);
    uint32_t view = viewIndex * 10720 + kViews;
    if (view == 0)
        return index;
    uint32_t user = objects::TlsSlot(ctx, 184);  // output user players
    uint32_t r3 = index;
    double exposure;
    if (user != 0 && objects::Load8(user + 5) != 0)
    {
        // With a split screen ask another function
        h3::native::GuestFrame frame(ctx, base, 32);  // the original's r1 (entry - 112)
        r3 = h3::native::Call(ctx, base, sub_8216BCE0, objects::Load32(view + 664) + 228);
        exposure = ctx.f1.f64;
    }
    else
        exposure = Real(view + 668);
    stores.Store32(out, objects::SingleBits(Single(std::sqrt(Single(value / exposure)))));
    return r3;
})

#endif
