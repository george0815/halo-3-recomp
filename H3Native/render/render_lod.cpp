// How large something is on the screen, and how exactly it has to be drawn for that. "LOD" is short for "level of detail".
// And how bright the light of the whole level is.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"

#include <cmath>
#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::LoadFloat;
    using h3::native::objects::LoadS16;
    using h3::native::objects::RawTagAddress;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
    using h3::native::objects::TruncateToInt32;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::GuestFrame;

    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kMinimumDepth = 0x82022DBC;  // 0.1
    constexpr uint32_t kSplitScreenScale = 0x8205876C;  // 1.333
    constexpr uint32_t kMinimumLodScale = 0x8203AA78;  // 0.001
    constexpr uint32_t kLodScale = 0x828368E0;  // a setting: how soon details go away

    constexpr uint32_t kDefaultLodHigh = 0x82745D30;  // from which size on (in pixels) it is fully there
    constexpr uint32_t kDefaultLodLow = 0x82745D34;  // below which size (in pixels) it isn't there at all
}

H3_GAME_FUNCTION(821570A8, render_get_projected_size);
H3_GAME_FUNCTION(824470D0, video_mode_get);

// Gives how large a ball is on the screen.
//   In:  r3 view; r4 middle; f1 radius
//   Out: f1 = how many pixels
// (name unconfirmed)
H3_REPLACE_FLOAT(821570A8, render_get_projected_size, {
    const uint32_t view = ctx.r3.u32, middle = ctx.r4.u32;
    const double radius = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // How far is it in front of the camera? The view's matrix gives it (its third column). Never 0, because we divide by it
    double depth = Single(Real(view + 24) * Real(middle + 4));
    depth = Single(Real(view + 36) * Real(middle + 8) + depth);
    depth = Single(Real(view + 12) * Real(middle) + depth);
    depth = Single(depth + Real(view + 48));
    const double nearest = Real(kMinimumDepth), distance = std::fabs(depth) > nearest ? std::fabs(depth) : nearest;
    // How large something is that is 1 away; by the lens and the screen. With a split screen it's more, except in one kind of picture
    double scale = Real(view + 188);
    const uint32_t players = TlsSlot(ctx, tls::kCinematics);
    if (players != 0 && Load8(players + 5) != 0 && Load32(Call(ctx, base, video_mode_get) + 12) == 0)
        scale = Single(scale * Real(kSplitScreenScale));
    // Twice as far away is half as large. And the whole ball is twice its radius
    return float(Single(Single(Single(scale / distance) * radius) * Real(kRealTwo)));
})

// Gives how much something is to be seen by its size on the screen: small things far away fade out.
//   In:  r3 thing {+64 middle, +76 radius, +108 its own two sizes}; r4 part of the level (BSP)
//   Out: f1 = 0 not to be seen, to 1 fully
// (name unconfirmed)
H3_REPLACE_FLOAT(82156ED0, render_object_get_lod_fraction, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t object = ctx.r3.u32;
    const uint32_t scenario = Load32(kScenario);
    const uint32_t bsp = Load32(scenario + 24) + ctx.r4.u32 * 108;
    const float one = LoadFloat(kOne);
    const uint32_t view = Load32(kViewNow);
    // From which size on is it fully there, and below which not at all? The usual ones...
    int32_t high = int32_t(Load32(kDefaultLodHigh)), low = int32_t(Load32(kDefaultLodLow));
    int32_t a = LoadS16(bsp + 68);
    // ... those of this part of the level...
    if (a > 0)
    {
        int32_t b = LoadS16(bsp + 70);
        if (a > b)
            high = a, low = b;
    }
    // ... or its own
    a = LoadS16(object + 108);
    if (a > 0)
    {
        int32_t b = LoadS16(object + 110);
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
    const double range = double(float(double(int64_t(int32_t(uint32_t(high) - uint32_t(low))))));
    // How large is it?
    GuestFrame frame(ctx, base, 64);
    ctx.f1.f64 = Real(object + 76);
    Call(ctx, base, render_get_projected_size, view + 468, object + 64);
    int32_t pixels = TruncateToInt32(ctx.f1.f64);
    pixels = TruncateToInt32(Single(double(float(double(int64_t(pixels)))) * scale));
    const float zero = LoadFloat(kZero);
    if (high == low)
        return pixels >= high ? one : zero;
    // In between: evenly
    const double fraction = Single(double(float(double(int64_t(int32_t(uint32_t(pixels) - uint32_t(low)))))) / range);
    if (fraction > double(zero) && !(fraction < double(one)))
        return one;
    if (!(fraction > double(zero)))
        return zero;
    return float(fraction);
})

H3_GAME_FUNCTION(8216BCE0, view_get_exposure);  // (r3 exposure settings) -> f1

// Gives by how much the light of the whole level is made brighter or darker, so that it fits how bright the picture
// is.
//   In:  r3 which entry; r7 where to put it (-1 when there is none)
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(82149A20, global_lighting_get_scale, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kRealDefault = 0x82032938;  // -1.0
    const uint32_t index = ctx.r3.u32, out = ctx.r7.u32;
    StoreFloat(out, Real(kRealDefault));
    // The level's file can have a list for this
    const uint32_t datum = Load32(Load32(kScenario) + 1772);
    if (datum == 0xFFFFFFFF)
        return index;
    const uint32_t tag = RawTagAddress(datum);
    if (int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(tag)))
        return index;
    const double value = Real(Load32(tag + 4) + index * 4);
    if (!(value > Real(kZero)))
        return index;
    // How bright is the picture that is drawn now?
    const uint32_t viewIndex = Load32(Load32(kViewNotes + 0x30E70) + 0x2FC48);
    const uint32_t view = viewIndex * 10720 + kPlayerViews;
    if (view == 0)
        return index;
    const uint32_t user = TlsSlot(ctx, tls::kCinematics);  // output user players
    uint32_t r3 = index;
    double exposure;
    if (user != 0 && Load8(user + 5) != 0)
    {
        // With a split screen ask another function
        GuestFrame frame(ctx, base, 32);  // the original's r1 (entry - 112)
        r3 = Call(ctx, base, view_get_exposure, Load32(view + 664) + 228);
        exposure = ctx.f1.f64;
    }
    else
        exposure = Real(view + 668);
    StoreFloat(out, Single(std::sqrt(Single(value / exposure))));
    return r3;
})

#endif
