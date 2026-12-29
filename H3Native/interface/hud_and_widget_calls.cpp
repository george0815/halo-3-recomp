// HUD and menu widgets (docs/ROADMAP.md 6.4).
//
// Widget text, the HUD ring's quads and the screen fade.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_drawing.h"

#include <climits>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82189688, font_get);
H3_GAME_FUNCTION(821896F8, video_size_is_expected);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(8218A3B0, text_measure);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(82244198, wide_string_copy_48);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(82482AD8, triple_agrees);
H3_GAME_FUNCTION(82487390, text_draw_with_fonts);
H3_GAME_FUNCTION(82488AB0, interface_get_scale);
H3_GAME_FUNCTION(82488C80, screen_update_safe_scale);
H3_GAME_FUNCTION(82489200, player_list_build_same);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(8248B228, menu_part_set_settings);
H3_GAME_FUNCTION(8248E050, triple_reset);
H3_GAME_FUNCTION(82493258, wide_text_has_symbols);
H3_GAME_FUNCTION(824E3350, menu_get_text_rectangle);
H3_GAME_FUNCTION(8257F558, sets_get_agreed);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;

    // Sets a widget's text (r3 widget, r4 the text or 0 to clear it, r5 whether it contains placeholders to fill
    // in first, r6 passed along for that). `text` is where the widget keeps it, `length` how many characters fit.
    // The widget's flags (+4) then say: 8 = it didn't fit, 16 = it contains button symbols, 32 = redraw it.
    uint32_t SetWidgetText(PPCContext& ctx, uint8_t* base, uint32_t length, uint32_t text, GuestFunction copy, uint32_t frameSize)
    {
        uint32_t widget = ctx.r3.u32, source = ctx.r4.u32, translate = ctx.r5.u32, extra = ctx.r6.u32;
        // Turn off "didn't fit" and "has symbols"
        uint32_t flags = Load32(widget + 4) & ~0x18u;
        Store32(widget + 4, flags);
        // No text: make both copies empty, and there is nothing to redraw
        if (source == 0 || Load16(source) == 0)
        {
            Store16(widget + text, 0);
            Store16(widget + 92, 0);
            Store32(widget + 4, flags & ~0x20u);
            return widget;
        }
        GuestFrame frame(ctx, base, frameSize);
        uint32_t result;
        // The text has places to fill in, or needs the fonts: build it on the stack first, then copy it
        if ((translate & 0xFF) != 0)
        {
            uint32_t full = frame.Address(0), buffer = frame.Address(16);
            Call(ctx, base, text_draw_with_fonts, source, buffer, length, full, extra);
            Call(ctx, base, copy, widget + text, buffer);
            // Note whether it was too long
            uint32_t value = Load32(widget + 4);
            Store32(widget + 4, Load8(full) != 0 ? (value | 8) : (value & ~8u));
            // And whether it has button symbols, which are drawn in another way
            result = Call(ctx, base, wide_text_has_symbols, buffer);
            value = Load32(widget + 4);
            value = True(result) ? (value | 16) : (value & ~16u);
            Store32(widget + 4, value);
            Store32(widget + 4, value | 32);
            return result;
        }
        // A simple text: copy it, and count its characters to see whether it fitted
        result = Call(ctx, base, copy, widget + text, source);
        uint32_t count = 0;
        while (count < length && Load16(source + count * 2) != 0)
            ++count;
        if (count == length)
            Store32(widget + 4, Load32(widget + 4) | 8);
        Store32(widget + 4, Load32(widget + 4) | 32);
        return result;
    }

    // How far `now` is between two times, 0 to 1, eased so it starts and ends slowly: t * t * (3 - 2t).
    double Smooth(int32_t now, int32_t from, int32_t until)
    {
        // Never divide by 0
        int32_t span = until - from;
        if (!(span > 1))
            span = 1;
        // How far along we are, 0 to 1
        double t = Single(Single(double(now - from)) / Single(double(span)));
        double eased = ppc::LoadDouble(0x82000C68) - t * ppc::LoadDouble(0x82001258);  // 3.0, 2.0
        return Single(eased * t * t);
    }

    // The s16 at an address, sign-extended.
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
}

// Sets the text of a menu widget that holds up to 256 characters. See SetWidgetText above.
// (name unconfirmed)
H3_REPLACE_INT(8248D7B8, widget_set_text_256, { return SetWidgetText(ctx, base, 256, 604, wide_string_copy_256, 560); })

// Sets the text of a menu widget that holds up to 48 characters. See SetWidgetText above.
// (name unconfirmed)
H3_REPLACE_INT(8248DA38, widget_set_text_48, { return SetWidgetText(ctx, base, 48, 188, wide_string_copy_48, 144); })

// Turns a line of 32 points into two strips of quads, one on each side of it.
// Each point has a width, so the strip can get wider and narrower.
//   In:  r3 points, 20 bytes each {+0 position, +8 which way is sideways, +16 width}
//   Out: r4 the vertices, 64 bytes a quad from +88, and how many quads at +84 (62)
// (name unconfirmed: "ring" is a guess)
H3_REPLACE_INT(82487E10, hud_build_ring_quads, {
    uint32_t points = ctx.r3.u32, list = ctx.r4.u32;
    Store32(list + 84, 0);
    ppc::FlushModeOff flushModeOff(ctx);
    // Constants: `flip` turns a width to the other side, `step` is the length of one piece as a part of the whole
    double one = Real(kOne), flip = Real(0x82032938), step = Real(0x82000B9C), zero = Real(kZero);  // -1.0; 0.03225806
    uint32_t point = points + 12;
    // 31 pieces between 32 points
    for (int32_t i = 0; i < 31; ++i, point += 20)
    {
        // Where the piece starts and ends, as a part of the whole; this places the texture
        double u = Single(Single(double(i)) * step), next = Single(Single(double(i + 1)) * step);
        // Two quads for each: one on one side of the line, one on the other
        for (int quad = 0; quad < 2; ++quad)
        {
            // Add one quad (four corners of 16 bytes: x, y, and two texture coordinates)
            uint32_t count = Load32(list + 84);
            uint32_t at = (count << 6) + list + 88;
            Store32(list + 84, count + 1);
            // The first corner is on the line
            Store32(at, Load32(point - 12));
            Store32(at + 4, Load32(point - 8));
            if (quad == 0)
            {
                StoreFloat(at + 12, one);
                StoreFloat(at + 8, u);
            }
            else
            {
                StoreFloat(at + 8, u);
                StoreFloat(at + 12, one);
            }
            // The second is beside it: sideways (+8) times the width
            double width = quad == 0 ? Single(Real(point + 4) * flip) : Real(point + 4);
            StoreFloat(at + 16, Single(Real(point - 4) * width + Real(point - 12)));
            StoreFloat(at + 20, Single(Real(point) * width + Real(point - 8)));
            StoreFloat(at + 24, u);
            StoreFloat(at + 28, zero);
            // The third is beside the next point
            double outer = quad == 0 ? Single(Real(point + 24) * flip) : Real(point + 24);
            StoreFloat(at + 32, Single(Real(point + 16) * outer + Real(point + 8)));
            StoreFloat(at + 36, Single(Real(point + 20) * outer + Real(point + 12)));
            StoreFloat(at + 40, next);
            StoreFloat(at + 44, zero);
            // And the fourth is on the line again, at the next point
            Store32(at + 48, Load32(point + 8));
            Store32(at + 52, Load32(point + 12));
            StoreFloat(at + 56, next);
            StoreFloat(at + 60, one);
        }
    }
    return points;
})

// Moves a full-screen fade on and gives its colour for this tick. Changes run smoothly: slow at the start and the
// end. While fading out (+1) the colour moves toward the fade's colour (+8); otherwise it is mixed with it by a fixed
// amount (+4).
//   In:  r3 fade {+0 on, +1 fading out, +4 amount, +8 colour, +20 / +24 strength from and to, +28 / +32 start and
//        end, +36 / +40 the same for fading out}
//   Out: +48 strength, +52 colour; r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(8244A578, screen_fade_update, {
    uint32_t fade = ctx.r3.u32;
    // No fade
    if (Load8(fade) == 0)
        return fade;
    int32_t now = int32_t(Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    // The clock has gone back (a film was rewound, for example): act as if the change were over
    if (now < int32_t(Load32(fade + 28)))
    {
        Store32(fade + 48, Load32(fade + 24));
        Store32(fade + 32, uint32_t(now - 1));
        Store32(fade + 28, uint32_t(now - 1));
    }
    ppc::FlushModeOff flushModeOff(ctx);
    double one = Real(kOne), zero = Real(kZero);
    // The change is still going on: a mix of the old strength and the new one
    if (now < int32_t(Load32(fade + 32)))
    {
        double eased = Smooth(now, int32_t(Load32(fade + 28)), int32_t(Load32(fade + 32)));
        double target = Real(fade + 24), start = Real(fade + 20);
        double rest = Single(one - eased);
        StoreFloat(fade + 48, Single(rest * start + Single(target * eased)));
    }
    else
        Store32(fade + 48, Load32(fade + 24));
    // How much of the old colour stays
    double blend = zero;
    // Fading out
    if (Load8(fade + 1) == 0)
    {
        // Not fading out: a fixed amount between 0 and 1
        double level = Real(fade + 4);
        if (level > zero && level >= one)
            blend = one;
        else if (level > zero)
            blend = level;
    }
    else
    {
        // The clock has gone back: act as if it were over
        if (now < int32_t(Load32(fade + 36)))
        {
            StoreFloat(fade + 44, zero);
            Store8(fade + 1, 0);
            Store8(fade, 0);
            Store32(fade + 40, uint32_t(now - 1));
            Store32(fade + 36, uint32_t(now - 1));
        }
        if (now < int32_t(Load32(fade + 40)))
        {
            // The colour only has to go the part of the way that it hasn't gone yet
            double eased = Smooth(now, int32_t(Load32(fade + 36)), int32_t(Load32(fade + 40)));
            double before = Real(fade + 44);
            if (eased < one && before < one)
                blend = Single(Single(one - eased) / Single(one - before));
            StoreFloat(fade + 44, eased);
        }
        else
            Store8(fade + 1, 0);
    }
    // Mix red, green and blue
    double keep = Single(one - blend);
    double r = Real(fade + 52), g = Real(fade + 56), b = Real(fade + 60);
    StoreFloat(fade + 52, Single(Real(fade + 8) * keep + Single(blend * r)));
    StoreFloat(fade + 56, Single(Real(fade + 12) * keep + Single(g * blend)));
    StoreFloat(fade + 60, Single(Real(fade + 16) * keep + Single(b * blend)));
    return fade;
})

// Gives a player list in the menus its source and builds it (sub_82489200).
//   In:  r3 list; r4 source; r5 passed along
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824891D0, widget_set_owner, {
    uint32_t widget = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(widget + 4, ctx.r4.u32);
    Call(ctx, base, player_list_build_same, widget, ctx.r5.u32);
    return 1;
})

// Chooses the font for the text that is written next, one of eleven.
//   In:  r3 the writer {+8 which font, +12 the font's measures in the file of fonts}; r4 which font, brought within 0 to 10
//   Out: r3 = the font's measures, or 0 if there is no such font
// (name unconfirmed)
H3_REPLACE_INT(821899C0, text_set_font, {
    uint32_t writer = ctx.r3.u32;
    int32_t font = int32_t(ctx.r4.u32);
    GuestFrame frame(ctx, base, 16);
    // Keep it between 0 and 10
    uint32_t clamped = font <= 0 ? 0u : (font >= 10 ? 10u : uint32_t(font));
    Store32(writer + 8, clamped);
    uint32_t result = Call(ctx, base, font_get, clamped);
    Store32(writer + 12, result);
    return result;
})

// Measures a widget with two texts, and places them again.
//   In:  r3 widget {+200 flags: 4 = shown, +288 and +292 the texts}
// A widget that isn't shown only has its texts switched off.
// (name unconfirmed)
H3_REPLACE_INT(824E34A0, widget_update_text_bounds, {
    uint32_t widget = ctx.r3.u32;
    GuestFrame frame(ctx, base, 176);
    // `at(96)` is the place that is at +96 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    // It has no texts
    if (Load32(widget + 292) == 0 && Load32(widget + 288) == 0)
        return widget;
    // Not shown: switch both off
    if (((Load32(widget + 200) >> 4) & 1) == 0)
    {
        uint32_t result = 0;
        for (uint32_t offset : { 288u, 292u })
        {
            uint32_t item = Load32(widget + offset);
            result = item;
            if (item != 0)
                result = Call(ctx, base, widget_set_visible, item, 1u);
        }
        return result;
    }
    // Measure: the answers are a rectangle (four 16-bit numbers) and whether it worked
    Store16(at(88), 0);
    Store16(at(90), 0);
    Store16(at(92), 0);
    Store16(at(94), 0);
    Store8(at(80), 0);
    Call(ctx, base, font_lock_holder_create, at(96));
    Call(ctx, base, menu_get_text_rectangle, widget, at(96), at(88), at(80));
    // The first text goes to the place that was measured
    uint32_t item = Load32(widget + 288), measured = Load8(at(80));
    if (item != 0)
    {
        Call(ctx, base, memory_copy, at(112), item + 80, 112u);
        Call(ctx, base, menu_part_set_settings, item, at(112), 0u);
        Call(ctx, base, widget_set_visible, Load32(widget + 288), measured);
    }
    item = Load32(widget + 292);
    if (item != 0)
    {
        Call(ctx, base, memory_copy, at(112), item + 80, 112u);
        // The second one goes below it: move it down by the height of the first
        int64_t height = int64_t(Short(at(94)) - Short(at(90)));
        double top = Real(at(160));
        Store64(at(88), uint64_t(height));
        {
            ppc::FlushModeOff flushModeOff(ctx);
            StoreFloat(at(160), Single(Single(double(height)) + top));
        }
        Call(ctx, base, menu_part_set_settings, item, at(112), 0u);
        Call(ctx, base, widget_set_visible, Load32(widget + 292), measured);
    }
    // Take apart the object that did the measuring
    Store32(at(96), 0x820010B0);
    return Call(ctx, base, font_lock_release, at(100));
})

// Fits a text into a widget's bounds, in whole pixels.
//   In:  r3 widget {+104 bounds}; r7 whether to centre it; r8 whether to put it on the right; r4 and r5 passed along
//   Out: r6 the rectangle, four floats
// (name unconfirmed)
H3_REPLACE_INT(822906B0, widget_get_text_rect, {
    uint32_t widget = ctx.r3.u32, out = ctx.r6.u32;
    bool centered = (ctx.r7.u32 & 0xFF) != 0, right = (ctx.r8.u32 & 0xFF) != 0;
    GuestFrame frame(ctx, base, 80);
    uint32_t rect = frame.Address(0);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // The bounds in whole numbers
        int32_t a = ppc::Fctiwz(Real(widget + 112)), b = ppc::Fctiwz(Real(widget + 108));
        int32_t c = ppc::Fctiwz(Real(widget + 116)), d = ppc::Fctiwz(Real(widget + 104));
        Store16(rect + 2, uint32_t(d));
        Store16(rect, uint32_t(a));
        Store16(rect + 6, uint32_t(b));
        Store16(rect + 4, uint32_t(c));
    }
    // Fit the text into it. r4 and r5 are still what we were given
    ctx.r6.u64 = rect;
    ctx.r7.u64 = 0;
    Call(ctx, base, text_measure);
    uint32_t result = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Then back to floats
    int32_t left = Short(rect), top = Short(rect + 2), rightEdge = Short(rect + 4), bottom = Short(rect + 6);
    double width = Single(double(rightEdge - left));
    StoreFloat(out, Single(double(top)));
    StoreFloat(out + 4, Single(double(bottom)));
    StoreFloat(out + 8, Single(double(left)));
    StoreFloat(out + 12, Single(double(rightEdge)));
    // Put it so that its middle is in the middle of the widget
    if (centered)
    {
        double from = Real(widget + 112), half = Real(0x82022DC0);  // 0.5
        double span = Single(Real(widget + 116) - from);
        double start = Single(span * half + from);
        start = Single(-(width * half - start));
        StoreFloat(out + 8, start);
        StoreFloat(out + 12, Single(start + width));
    }
    else if (right)
    {
        // Put it so that it ends where the widget ends
        double end = Real(widget + 116);
        StoreFloat(out + 12, end);
        StoreFloat(out + 8, Single(end - width));
    }
    return result;
})

// Makes a rectangle on the screen larger or smaller around a point.
//   In:  r3 four corners, changed in place; r4 the point, as a part of the widget; r5 scale {x, y}
// (name unconfirmed)
H3_REPLACE_INT(824E4878, widget_quad_scale, {
    uint32_t quad = ctx.r3.u32, anchor = ctx.r4.u32, factors = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // `at(88)` is the place that is at +88 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    double one = Real(0x820221FC);  // 1.0
    // A scale of 1 changes nothing
    if (!(Real(factors) != one) && Real(factors + 4) == one)
        return quad;
    // The three functions take what the one before left in the registers, as in the original
    Call(ctx, base, screen_update_safe_scale);
    // How large the interface is on this screen
    Store64(at(88), uint64_t(Load32(kSafeAreaScale)) << 32 | Load32(0x82730438));
    Call(ctx, base, video_size_is_expected);
    Call(ctx, base, interface_get_scale);
    Store64(at(80), ctx.r3.u64);
    ppc::FlushModeOff flushModeOff(ctx);
    // Where is the point on the screen?
    double cx = Single((Single(Real(anchor) * Real(at(80)))) * Real(at(88)) + Real(quad));
    double cy = Single((Single(Real(anchor + 4) * Real(at(84)))) * Real(at(92)) + Real(quad + 4));
    double d[8];
    for (uint32_t i = 0; i < 8; ++i)
        // How far is each corner from it? (Even numbers are x, odd ones y)
        d[i] = Single(Real(quad + i * 4) - ((i & 1) ? cy : cx));
    for (uint32_t i = 0; i < 8; i += 2)
    {
        // Make that distance larger or smaller
        StoreFloat(quad + i * 4, Single(Single(d[i] * Real(factors)) + cx));
        StoreFloat(quad + i * 4 + 4, Single(Single(d[i + 1] * Real(factors + 4)) + cy));
    }
    return quad;
})

// Turns a rectangle on the screen around a point.
//   In:  r3 four corners, changed in place; r4 the point, as a part of the widget; f1 sine and f2 cosine
// (name unconfirmed)
H3_REPLACE_INT(824E4700, widget_quad_rotate, {
    uint32_t quad = ctx.r3.u32, anchor = ctx.r4.u32;
    double sine = ctx.f1.f64, cosine = ctx.f2.f64;
    GuestFrame frame(ctx, base, 64);
    // `at(88)` is the place that is at +88 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    // No turn
    if (sine == Real(0x8202251C))  // 0.0
        return quad;
    // The three functions take what the one before left in the registers, as in the original
    Call(ctx, base, screen_update_safe_scale);
    // How large the interface is on this screen
    Store64(at(88), uint64_t(Load32(kSafeAreaScale)) << 32 | Load32(0x82730438));
    Call(ctx, base, video_size_is_expected);
    Call(ctx, base, interface_get_scale);
    Store64(at(80), ctx.r3.u64);
    ppc::FlushModeOff flushModeOff(ctx);
    // Where is the point on the screen?
    double cy = Single((Single(Real(anchor + 4) * Real(at(84)))) * Real(at(92)) + Real(quad + 4));
    double cx = Single((Single(Real(anchor) * Real(at(80)))) * Real(at(88)) + Real(quad));
    double x[4], y[4];
    for (uint32_t i = 0; i < 4; ++i)
    {
        // Turn each corner around it: x' = x * cos - y * sin, y' = x * sin + y * cos
        double dx = Single(Real(quad + i * 8) - cx), dy = Single(Real(quad + i * 8 + 4) - cy);
        x[i] = Single(Single(dx * cosine - Single(dy * sine)) + cx);
        y[i] = Single(Single(dx * sine + Single(dy * cosine)) + cy);
    }
    // Only store them when all four are done. The order is the original's
    for (uint32_t i = 0; i < 3; ++i)
    {
        StoreFloat(quad + i * 8, x[i]);
        StoreFloat(quad + i * 8 + 4, y[i]);
    }
    StoreFloat(quad + 28, y[3]);
    StoreFloat(quad + 24, x[3]);
    return quad;
})

// Works out how much larger the picture is than the screen's real size, when either changes.
//   In:  nothing
//   Out: the two scales at 0x8273042C (1 when a size isn't known)
// (name unconfirmed)
H3_REPLACE_INT(82488B10, screen_update_aspect_scale, {
    GuestFrame frame(ctx, base, 64);
    uint32_t result = Call(ctx, base, video_mode_get);
    // Nothing to do in this mode
    if (Load32(result + 12) != 0)
        return result;
    constexpr uint32_t kKept = 0x8319A540;
    // The size of the picture
    int32_t viewWidth = int16_t(Load32(kScreenWidth)), viewHeight = int16_t(Load32(kScreenWidth + 4));
    result = Call(ctx, base, video_mode_get);
    // The size of the screen: 640 x 480 unless it is known
    int32_t width = 640, height = 480;
    if (Load32(result + 12) != 0)
    {
        width = int16_t(Load32(kScreenWidth));
        height = int16_t(Load32(kScreenWidth + 4));
    }
    // Nothing has changed since the last time
    if (width == int32_t(Load32(kKept)) && height == int32_t(Load32(kKept + 4)) && viewWidth == int32_t(Load32(kKept + 8)) &&
        viewHeight == int32_t(Load32(kKept + 12)))
        return result;
    // Remember the sizes
    Store32(kKept, uint32_t(width));
    Store32(kKept + 4, uint32_t(height));
    Store32(kKept + 8, uint32_t(viewWidth));
    Store32(kKept + 12, uint32_t(viewHeight));
    // Not known: use 1
    if (width == 0 || height == 0)
    {
        uint32_t one = Load32(0x820221FC);  // 1.0
        Store32(kPictureScale, one);
        Store32(kPictureScale + 4, one);
        return result;
    }
    ppc::FlushModeOff flushModeOff(ctx);
    // How many times larger the picture is, in both directions
    StoreFloat(kPictureScale, Single(Single(double(viewWidth)) / Single(double(width))));
    StoreFloat(kPictureScale + 4, Single(Single(double(viewHeight)) / Single(double(height))));
    return result;
})

// Works out how much to scale the interface so it fits the screen, when the screen's size changes.
//   In:  nothing
//   Out: 0x82730434 = the smaller of the two ratios, for both directions
// (name unconfirmed)
H3_REPLACE_INT(82488C80, screen_update_safe_scale, {
    GuestFrame frame(ctx, base, 48);
    // `at(80)` is the place that is at +80 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    uint32_t result = Call(ctx, base, video_mode_get);
    // Nothing to do in this mode
    if (Load32(result + 12) != 0)
        return result;
    result = Call(ctx, base, video_mode_get);
    constexpr uint32_t kKept = 0x8319A550;
    // The size of the screen: 640 x 480 unless it is known
    int32_t width = 640, height = 480;
    if (Load32(result + 12) != 0)
    {
        width = int16_t(Load32(kScreenWidth));
        height = int16_t(Load32(kScreenWidth + 4));
    }
    // Nothing has changed since the last time
    if (width == int32_t(Load32(kKept)) && height == int32_t(Load32(kKept + 4)))
        return result;
    Store32(kKept, uint32_t(width));
    Store32(kKept + 4, uint32_t(height));
    // Not known: use 1
    if (width == 0 || height == 0)
    {
        uint32_t one = Load32(0x820221FC);  // 1.0
        Store32(kSafeAreaScale, one);
        Store32(kSafeAreaScale + 4, one);
        return result;
    }
    result = Call(ctx, base, video_size_is_expected);
    // The size that the interface was made for depends on the shape of the screen; a table has them
    int32_t keptWidth = int32_t(Load32(kKept)), keptHeight = int32_t(Load32(kKept + 4));
    Store32(at(80), Load32(0x827C5F4C + result * 4));
    int32_t aspectWidth = Short(at(80)), aspectHeight = Short(at(82));
    Store64(at(88), uint64_t(int64_t(aspectHeight)));
    Store64(at(96), uint64_t(int64_t(aspectWidth)));
    ppc::FlushModeOff flushModeOff(ctx);
    // Use the smaller of the two ratios, so that it fits in both directions
    double byHeight = Single(Single(double(keptHeight)) / Single(double(aspectHeight)));
    double byWidth = Single(Single(double(keptWidth)) / Single(double(aspectWidth)));
    double scale = byWidth > byHeight ? byHeight : byWidth;
    StoreFloat(kSafeAreaScale, scale);
    StoreFloat(kSafeAreaScale + 4, scale);
    return result;
})

// Sets a protected value to 0. The value is kept three times, so a change to one copy can be noticed.
//   In:  r3 the three copies; r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(8248D4C0, triple_value_reset, {
    uint32_t rect = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Write all three copies, and again until the check says that they are good
    do
    {
        Store32(rect, 0);
        Store32(rect + 4, 0);
        Store32(rect + 8, 0);
    } while (!((Call(ctx, base, triple_agrees, rect) & 0xFF) != 0));
    Call(ctx, base, triple_reset, rect, 0u);
    return rect;
})

// Reads a protected value, repairing it first when its three copies don't agree.
//   In:  r3 the three copies
//   Out: r3 = the value; sub_8257F558 decides which copy is right
// (name unconfirmed)
H3_REPLACE_INT(82482A48, triple_value_get, {
    uint32_t rect = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The copies aren't the same
    if (!(Load32(rect) == Load32(rect + 4) && Load32(rect) == Load32(rect + 8)))
    {
        // Find the right one, and write it to all three until the check says that they are good
        uint32_t agreed = Call(ctx, base, sets_get_agreed, rect);
        do
        {
            Store32(rect, agreed);
            Store32(rect + 4, agreed);
            Store32(rect + 8, agreed);
        } while ((Call(ctx, base, triple_agrees, rect) & 0xFF) == 0);
    }
    return Load32(rect);
})
