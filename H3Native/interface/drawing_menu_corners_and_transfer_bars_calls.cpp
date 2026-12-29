// Two functions for menus: drawing rectangles by their corners, and the bars that show how far files are.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

// A number with a fraction as its four bytes in memory.
static uint32_t RealAsWord(double number) { return std::bit_cast<uint32_t>(float(number)); }

H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(821689E8, device_set_depth_test_enable);
H3_GAME_FUNCTION(82168A58, device_set_slope_scaled_depth_bias);
H3_GAME_FUNCTION(82168B00, device_set_depth_bias);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248B228, menu_part_set_settings);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    // Places in the game's memory
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0: the bias in the other direction
}

// Draws rectangles of a menu by their corners, in front of everything else.
//   In:  r3 the corners, 20 bytes each
//        r4 count: how many rectangles
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82192020, menu_corners_draw, {
    // a shape for the graphics chip; the way of testing the depth without a test
    constexpr uint32_t kRectangles = 13, kCornerSize = 20, kInFront = 2;
    const uint32_t corners = ctx.r3.u32, count = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const auto Device = [&] { return Load32(kGraphicsDevice); };
    Call(ctx, base, D3D_SetRenderState3bit, Device(), 0u);
    // Depths can be turned around (near is 1 then), and so is the way to the front
    const uint32_t isReversed = Load8(kDepthIsReversed);
    const uint32_t bias = RealAsWord(Single(Real(kDepthBias) * Real(isReversed != 0 ? kMinusOne : kOne)));
    // Only change something if the device has another setting
    if (Load32(kDepthWay) != kInFront || isReversed != Load8(kDepthWasReversed))
    {
        Store8(kDepthWasReversed, isReversed);
        Store32(kDepthWay, kInFront);
        Call(ctx, base, device_set_depth_test_enable, Device(), 0u);
        Call(ctx, base, device_set_slope_scaled_depth_bias, Device(), bias);
        Call(ctx, base, device_set_depth_bias, Device(), bias);
    }
    Call(ctx, base, device_change_block, Device(), 0u);
    Call(ctx, base, device_draw_corners_now, Device(), kRectangles, count * 4, corners, kCornerSize);
    const uint32_t device = Device();
    Call(ctx, base, D3D_SetRenderState3bit, device, 2u);
    return device;
})

// Shows in each line of a list how far the file has come: makes the bar as long as the part that is there, and hides it at 0.
//   In:  r3 the page
//        r4 the time
//   Out: r3 = 0
H3_REPLACE_INT(824B89C8, transfer_page_refresh_bars, {
    // Functions of a line and of a list of data; the settings of a part of a menu, and in them its width
    constexpr uint32_t kGetEntry = 20, kGetReal = 60, kSettings = 80, kSettingsSize = 112, kWidth = 60;
    const uint32_t page = ctx.r3.u32, time = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t partAt = frame.Address(0), settings = frame.Address(16);
    Call(ctx, base, widget_refresh_inside, page, time);
    const uint32_t list = Call(ctx, base, widget_find_child, page, widgets::kList, menu::kSidebar);
    const uint32_t data = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
    if (data == 0)
        return 0;
    for (uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine); line != 0; line = Call(ctx, base, widget_get_next_line,
        line, 1u))
    {
        // How much of this file is there, from 0 to 1?
        StoreFloat(partAt, Real(kZero));
        if (!True(CallMethod(ctx, base, data, kGetReal, CallMethod(ctx, base, line, kGetEntry), menu::kProgress, partAt)))
            continue;
        const uint32_t bar = Call(ctx, base, widget_find_child, line, widgets::kPicture, menu::kProgress);
        const uint32_t hasBegun = Real(partAt) > Real(kZero) ? 1 : 0;
        if (const uint32_t border = Call(ctx, base, widget_find_child, line, widgets::kPicture, menu::kProgressBorder); border != 0)
            Call(ctx, base, widget_set_visible, border, hasBegun);
        if (bar == 0)
            continue;
        // The bar gets a copy of its settings with another width
        Call(ctx, base, memory_copy, settings, bar + kSettings, kSettingsSize);
        StoreFloat(settings + kWidth, Single(Real(settings + kWidth) * Real(partAt)));
        Call(ctx, base, menu_part_set_settings, bar, settings, 0u);
        Call(ctx, base, widget_set_visible, bar, hasBegun);
    }
    return 0;
})
