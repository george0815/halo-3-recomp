// Render reals: a sphere's projected size, an object's LOD fraction and a
// global lighting scale, decompiled in place (docs/ROADMAP.md 6.3 milestone A;
// replace.h for the mechanism). The view and the render object stay in
// guest memory; float ops follow the recompiled code (Single for each
// single-precision op). Names are guesses.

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

    // Constants in the image (lis + offset, recomputed with python):
    // 0x82020000 + 9500 = 0x8202251C (0), - 800 = 0x820221FC (1),
    // 0x82020000 + 17112 = 0x820242D8 (2), 0x820242D8 - 5404 =
    // 0x82022DBC, 0x82060000 - 31280 = 0x820585D0 (two reals picked by
    // the sign), 0x82060000 - 30868 = 0x8205876C, 0x82040000 - 21896 =
    // 0x8203AA78, 0x82830000 + 26832 + 16 = 0x828368E0.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kMinimumDepth = 0x82022DBC;
    constexpr uint32_t kSignTable = 0x820585D0;
    constexpr uint32_t kSplitScreenScale = 0x8205876C;
    constexpr uint32_t kMinimumLodScale = 0x8203AA78;
    constexpr uint32_t kLodScale = 0x828368E0;

    // Guest globals: the current view (lis -32116 = 0x828C0000 + 18140),
    // the default LOD pixel range (lis -32140 = 0x82740000 + 23856, + 4),
    // and a lazily initialized structure (sub_824470D0: its flag at lis
    // -32132 = 0x827C0000 + 24840, the structure at lis -31974 =
    // 0x831A0000 - 23188).
    constexpr uint32_t kCurrentView = 0x828C46DC;
    constexpr uint32_t kDefaultLodHigh = 0x82745D30;
    constexpr uint32_t kDefaultLodLow = 0x82745D34;
    constexpr uint32_t kLazyInitPending = 0x827C6108;
    constexpr uint32_t kLazyStructure = 0x8319A56C;
    constexpr uint32_t kGlobalScenario = 0x827CFF08;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // sub_821570A8(r3 view, r4 point, f1 radius): the radius over the
    // point's depth along the view's +12/+24/+36 axis (+48 offset; its
    // absolute value through the sign table and fsel, at least
    // 0x82022DBC) times the view's +188 scale (times 0x8205876C with the
    // output user's +5 byte set and the lazy structure's +12 word 0) and 2.
    // nullopt while the lazy structure isn't initialized (the original
    // would initialize it).
    std::optional<double> ProjectedSize(const PPCContext& ctx, uint32_t view, uint32_t point, double radius)
    {
        double depth = Single(Real(view + 24) * Real(point + 4));
        depth = Single(Real(view + 36) * Real(point + 8) + depth);
        depth = Single(Real(view + 12) * Real(point) + depth);
        depth = Single(depth + Real(view + 48));
        bool negative = depth < Real(kRealZero);
        double select = Real(kSignTable + (negative ? 0 : 4));
        double distance = select >= 0.0 ? depth : -depth;
        double minimum = Real(kMinimumDepth);
        if (!(distance > minimum))
            distance = minimum;
        double scale = Real(view + 188);
        uint32_t user = objects::TlsSlot(ctx, 184);  // output user players
        if (user != 0 && objects::Load8(user + 5) != 0)
        {
            if (objects::Load8(kLazyInitPending) != 0)
                return std::nullopt;
            if (objects::Load32(kLazyStructure + 12) == 0)
                scale = Single(scale * Real(kSplitScreenScale));
        }
        double size = Single(scale / distance);
        size = Single(size * radius);
        return Single(size * Real(kRealTwo));
    }
}

// render_get_projected_size(r3 view, r4 point, f1 radius) -> the sphere's
// size on screen (sub_821570A8, above; name unconfirmed).
H3_REPLACE_FLOAT(821570A8, render_get_projected_size, {
    std::optional<double> size = ProjectedSize(ctx, ctx.r3.u32, ctx.r4.u32, ctx.f1.f64);
    if (!size)
        return std::nullopt;
    return float(*size);
})

// render_object_get_lod_fraction(r3 render object, r4 bsp index) -> 0..1:
// the pixel range (high, low) is the defaults, the bsp's (scenario +24,
// 108 bytes: s16 +68 / +70, when high > 0 and above low) or the
// object's (s16 +108 / +110, when high > 0 and not below low); 1 without
// a range (high <= 0 or below low) or a view; else the object's
// projected size (sub_821570A8 on the view's +468, the object's +64
// point and +76 radius), truncated, times the LOD scale (0x828368E0
// clamped to 0x8203AA78..1), truncated, mapped from low..high to 0..1
// (high == low: 1 at or above it, else 0) (name unconfirmed).
H3_REPLACE_FLOAT(82156ED0, render_object_get_lod_fraction, {
    uint32_t object = ctx.r3.u32;
    uint32_t scenario = objects::Load32(kGlobalScenario);
    uint32_t bsp = objects::Load32(scenario + 24) + ctx.r4.u32 * 108;
    float one = objects::LoadFloat(kRealOne);
    uint32_t view = objects::Load32(kCurrentView);
    int32_t high = int32_t(objects::Load32(kDefaultLodHigh)), low = int32_t(objects::Load32(kDefaultLodLow));
    int32_t a = objects::LoadS16(bsp + 68);
    if (a > 0)
    {
        int32_t b = objects::LoadS16(bsp + 70);
        if (a > b)
            high = a, low = b;
    }
    a = objects::LoadS16(object + 108);
    if (a > 0)
    {
        int32_t b = objects::LoadS16(object + 110);
        if (!(a < b))
            high = a, low = b;
    }
    if (high <= 0 || high < low)
        return one;
    double scale = Real(kMinimumLodScale), lodScale = Real(kLodScale);
    if (lodScale > scale)
        scale = lodScale < double(one) ? lodScale : double(one);
    if (view == 0)
        return one;
    double range = double(float(double(int64_t(int32_t(uint32_t(high) - uint32_t(low))))));
    std::optional<double> size = ProjectedSize(ctx, view + 468, object + 64, Real(object + 76));
    if (!size)
        return std::nullopt;
    int32_t pixels = objects::TruncateToInt32(*size);
    pixels = objects::TruncateToInt32(Single(double(float(double(int64_t(pixels)))) * scale));
    float zero = objects::LoadFloat(kRealZero);
    if (high == low)
        return pixels >= high ? one : zero;
    double fraction = Single(double(float(double(int64_t(int32_t(uint32_t(pixels) - uint32_t(low)))))) / range);
    if (fraction > double(zero) && !(fraction < double(one)))
        return one;
    if (!(fraction > double(zero)))
        return zero;
    return float(fraction);
})

PPC_EXTERN_FUNC(sub_8216BCE0);  // (r3 exposure settings) -> f1 (recompiled; pure but for pow's errno)

// global_lighting_get_scale(r3 index, r7 out real) -> r3: out = 0x82032938
// (lis -32253 = 0x82030000 + 10552), then for the scenario's Global
// Lighting tag (datum at +1772; +0 count, +4 reals) entry above 0 and a
// current view (10720 bytes from 0x830EB500 (lis -31985 = 0x830F0000 -
// 19200) by the index at 0x829E7EA0 + 0x30E70 -> +0x2FC48): out =
// sqrt(entry / the view's exposure: sub_8216BCE0 on its +664 pointer +
// 228 with the output user's +5 byte set, else its +668 real); r3 = what
// sub_8216BCE0 left on that path (name unconfirmed).
H3_REPLACE_STORES(82149A20, global_lighting_get_scale, {
    constexpr uint32_t kRealDefault = 0x82032938;
    constexpr uint32_t kViewIndexGlobals = 0x829E7EA0;  // lis -32098 = 0x829E0000 + 32416
    constexpr uint32_t kViews = 0x830EB500;
    uint32_t index = ctx.r3.u32, out = ctx.r7.u32;
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 4);
    stores.Store32(out, objects::FloatRegisterBits(objects::Load32(kRealDefault)));
    uint32_t datum = objects::Load32(objects::Load32(kGlobalScenario) + 1772);
    if (datum == 0xFFFFFFFF)
        return index;
    uint32_t tag = objects::RawTagAddress(datum);
    if (int32_t(index) < 0 || int32_t(index) >= int32_t(objects::Load32(tag)))
        return index;
    double value = Real(objects::Load32(tag + 4) + index * 4);
    if (!(value > Real(kRealZero)))
        return index;
    uint32_t viewIndex = objects::Load32(objects::Load32(kViewIndexGlobals + 0x30E70) + 0x2FC48);
    uint32_t view = viewIndex * 10720 + kViews;
    if (view == 0)
        return index;
    uint32_t user = objects::TlsSlot(ctx, 184);  // output user players
    uint32_t r3 = index;
    double exposure;
    if (user != 0 && objects::Load8(user + 5) != 0)
    {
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
