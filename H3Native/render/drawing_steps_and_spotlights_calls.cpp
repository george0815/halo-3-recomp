// Small steps of drawing the world: choosing what is drawn into, sorting the triangles that are partly see-through, darkening the picture,
// packing directions, and starting the light of flashlights and other spotlights.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"

#include <cstdint>

H3_GAME_FUNCTION(82140778, screen_get_split);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214CAA8, device_set_render_target_entrance);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(82153D28, render_state_push);
H3_GAME_FUNCTION(82162958, see_through_parts_collect);
H3_GAME_FUNCTION(82163258, shorts_sort);
H3_GAME_FUNCTION(821638F8, draw_list_add_collected_objects);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(8216D1C0, renderer_draws_in_pieces);
H3_GAME_FUNCTION(8216DC58, device_set_low_precision_blend_all);
H3_GAME_FUNCTION(8216DCB0, renderer_rechoose_targets);
H3_GAME_FUNCTION(82172E70, render_state_pop);
H3_GAME_FUNCTION(821753B0, models_draw_step);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(8217F118, textures_clear_all);
H3_GAME_FUNCTION(8217F810, see_through_things_draw);
H3_GAME_FUNCTION(82185D90, screen_step_draw);
H3_GAME_FUNCTION(82334470, light_is_visible_from_view);
H3_GAME_FUNCTION(824504F8, device_set_depth_target);
H3_GAME_FUNCTION(824557F8, draw_queue_add);
H3_GAME_FUNCTION(82456368, picture_blur);
H3_GAME_FUNCTION(8245AD00, lens_flare_draw);
H3_GAME_FUNCTION(8245C9B0, view_add_light);
H3_GAME_FUNCTION(8245CB08, spotlight_view_draw);
H3_GAME_FUNCTION(8245DB10, render_view_apply_window);
H3_GAME_FUNCTION(8245F1A8, shader_table_choose_memory);
H3_GAME_FUNCTION(82472440, chud_turbulence_draw);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    // Parts that must be drawn from the back to the front: a list of numbers of parts, and the parts (12 bytes each)
    constexpr uint32_t kListEnd = kSortedParts + 1032, kListParts = kSortedParts + 1036;
    constexpr uint32_t kPartSize = 12;

    // Sorts the parts that were added to the list since the settings were saved last
    void SortNewestParts(PPCContext& ctx, uint8_t* base)
    {
        constexpr uint32_t kCompare = 0x824498D0;
        const uint32_t first = Load32(kDrawingStep + 4 + Load32(kDrawingStep) * 4), count = Load16(kListEnd) - first;
        if (count >= 2)
            Call(ctx, base, shorts_sort, kSortedParts + first * 2, count, kCompare, Load32(kListParts));
    }
    // How the graphics chip compares depths, and that it changes all four colors
    void BeginSeeThrough(PPCContext& ctx, uint8_t* base)
    {
        constexpr uint32_t kBothSides = 2, kAllColors = 15;
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), kBothSides);
        Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), kAllColors);
    }
}

// Chooses the pictures that are drawn into: two for colors and one for depths.
//   In:  r3 and r4 the pictures for colors, r5 the one for depths
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82449000, device_set_three_targets, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, depths = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, device_set_depth_target, depths);
    Call(ctx, base, device_set_render_target_entrance, Load32(kDevice), 0u, first);
    Call(ctx, base, device_set_render_target_entrance, Load32(kDevice), 1u, second);
    Call(ctx, base, device_set_low_precision_blend_all);
    return Call(ctx, base, renderer_rechoose_targets);
})

// Another entrance to render_view_apply_window: tells the graphics chip where on the screen to draw, and from which camera.
//   In:  r3 the view
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82449278, render_view_apply_window_entrance, { return Call(ctx, base, render_view_apply_window, ctx.r3.u32); })

// Compares two entries of a list for sorting: are they in the wrong order?
//   In:  r3 and r4 (2 bytes) their numbers
//   Out: r3 = 1 if the second one's value is smaller
// (name unconfirmed)
H3_REPLACE_INT(82449890, draw_entries_compare, {
    constexpr uint32_t kEntries = kRenderObjects + 0x10000 + 25622;
    const uint32_t first = kEntries + (ctx.r3.u32 & 0xFFFF) * kPartSize, second = kEntries + (ctx.r4.u32 & 0xFFFF) * kPartSize;
    return Load16(second) < Load16(first) ? 1 : 0;
})

// The same for the parts that are partly see-through.
//   In:  r3 and r4 (2 bytes) their numbers, r5 the parts {+0 how near, 12 bytes each}
//   Out: r3 = 1 if the first one is later in the list
// (name unconfirmed)
H3_REPLACE_INT(824498D0, see_through_parts_compare, {
    // The original compares where the parts are and not what is in them (a "*" seems to be missing), so that they stay in their order
    const uint32_t first = ctx.r5.u32 + (ctx.r3.u32 & 0xFFFF) * kPartSize, second = ctx.r5.u32 + (ctx.r4.u32 & 0xFFFF) * kPartSize;
    return int32_t(first) > int32_t(second) ? 1 : 0;
})

// Sorts the parts that are partly see-through, and draws them.
//   In:  r3 how to draw them
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82449910, see_through_parts_sort_and_draw, {
    const uint32_t how = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    BeginSeeThrough(ctx, base);
    SortNewestParts(ctx, base);
    return Call(ctx, base, models_draw_step, how, 1u);
})

// Sorts the parts of things that throw a shadow, and draws them into the map of the shadow.
//   In:  r3 how depths are compared and moved
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824499B0, shadow_parts_sort_and_draw, {
    constexpr uint32_t kIntoShadowMap = 10, kWhich = 2;
    const uint32_t depths = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, rasterizer_set_depth_mode, depths);
    BeginSeeThrough(ctx, base);
    SortNewestParts(ctx, base);
    return Call(ctx, base, models_draw_step, kIntoShadowMap, kWhich);
})

// Draws what is see-through, and after it one more layer, if that is switched on.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244CD20, view_draw_see_through, {
    constexpr uint32_t kTable = 0x82833AC8, kLayer = 52;
    GuestFrame frame(ctx, base, 48);
    const uint32_t split = frame.Address(0);
    Call(ctx, base, screen_get_split, split);
    // The picture must be prepared first if one player has the whole screen, and it is drawn in one piece
    const bool inPieces = True(Call(ctx, base, renderer_draws_in_pieces));
    Call(ctx, base, see_through_things_draw, !inPieces && Load32(split) == 1 ? 1u : 0u);
    const uint32_t second = Load32(Call(ctx, base, drawing_table_find_entry, kTable, kLayer) + 72);
    const uint32_t entry = Call(ctx, base, drawing_table_find_entry, kTable, kLayer);
    return Load8(kDisplayHasNoise) != 0 ? Call(ctx, base, chud_turbulence_draw, Load32(entry + 68), second) : entry;
})

// Finds the entry of a table that fits to how the picture is drawn now: smoothing of edges, how the screen is shared, which layer.
//   In:  r3 the table {+0 bits: what the entries depend on, .., +76 the first entry, 172 bytes each}
//   Out: r3 = the entry
// (name unconfirmed)
H3_REPLACE_INT(8244F9D8, drawing_table_get_entry, {
    enum : uint32_t { kBySmoothing = 1, kBySplit = 2, kByFour = 8, kByLayer = 32 };
    constexpr uint32_t kEntrySize = 172;
    const uint32_t table = ctx.r3.u32, bits = Load32(table);
    // The table's bits say what it depends on. Each of these makes the number of entries larger
    uint32_t index = (bits & kBySmoothing) != 0 ? Load32(kSmoothingKind) : 0;
    if ((bits & kBySplit) != 0)
        index *= 6;
    if ((bits & kByFour) != 0)
        index *= 4;
    if ((bits & kByLayer) != 0)
        index = Load32(kTargetsShare) + index * 4;
    return Load32(table + 76) + index * kEntrySize;
})

// Adds something to a queue of things that are drawn together, but never makes it less see-through at its end than at its beginning.
//   In:  as draw_queue_add; r7 and r8 two colors, with how much they cover in the upper 8 bits
//   Out: r3 = as there
// (name unconfirmed)
H3_REPLACE_INT(824557B8, draw_queue_add_fading, {
    constexpr uint32_t kCover = 0xFF000000;
    const uint32_t begin = ctx.r7.u32, wanted = ctx.r8.u32;
    const uint32_t end = (wanted & kCover) > (begin & kCover) ? (begin & kCover) | (wanted & ~kCover) : wanted;
    GuestFrame frame(ctx, base, 48);
    // The numbers f1 to f6 are passed on as they are
    return Call(ctx, base, draw_queue_add, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, begin, end, ctx.r9.u32);
})

// Makes a smaller, blurred copy of the picture for an effect of the whole screen.
//   In:  f1 and f2 how much it is blurred, to the side and upwards
//   Out: r3 = the number of the picture (51)
// (name unconfirmed)
H3_REPLACE_INT(82456670, screen_make_blurred_copy, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPicture = 20, kSmall = 51, kCopyShader = 39;
    const double sideways = ctx.f1.f64, upwards = ctx.f2.f64;
    GuestFrame frame(ctx, base, 48);
    // (only when the picture is drawn into one target)
    if (Load32(kColorTargets) != 1)
        return kSmall;
    // The view may have a picture of its own
    uint32_t from = kPicture;
    if (const uint32_t camera = Load32(kViewNow); camera != 0 && Load32(camera + 10700) != 0)
        from = Load32(camera + 10700);
    Call(ctx, base, surface_copy_to_memory, from, 0u, 0u, 0u, 0u);
    // Draw it into the small one
    Store32(frame.Address(12), 0);  // all of the picture
    ctx.f1.f64 = ctx.f2.f64 = ctx.f3.f64 = ctx.f4.f64 = LoadFloat(kOne);
    Call(ctx, base, screen_step_draw, kCopyShader, from, kSmall, 2u, 1u);
    Call(ctx, base, surface_copy_to_memory, kSmall, 0u, 0u, 0u, 0u);
    // And blur that
    ctx.f1.f64 = sideways;
    ctx.f2.f64 = upwards;
    Call(ctx, base, picture_blur, kSmall, kSmall);
    Call(ctx, base, surface_copy_to_memory, kSmall, 0u, 0u, 0u, 0u);
    return kSmall;
})

// Packs a direction into 32 bits: 10 bits for the first number, 11 for each of the others.
//   In:  r3 {x, y, z}, from -1 to 1
//   Out: r3 = the packed direction
// (name unconfirmed)
H3_REPLACE_INT(8245A6E8, vector3d_pack, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr float kLargestX = 511.0f, kLargestYZ = 1023.0f;
    const uint32_t from = ctx.r3.u32;
    // Something that isn't a number becomes 1
    const auto Limit = [](double value) {
        const double atLeast = Single(value - -1.0) < 0.0 ? -1.0 : value;
        return float(Single(atLeast - 1.0) < 0.0 ? atLeast : 1.0);
    };
    const float x = Limit(LoadFloat(from)), y = Limit(LoadFloat(from + 4)), z = Limit(LoadFloat(from + 8));
    ctx.fpscr.enableFlushMode();  // as the console's vector unit does: numbers that are nearly 0 become 0
    // The nearest whole number; the even one if two are as near
    const auto Pack = [](float value, float largest) { return uint32_t(int32_t(std::nearbyintf(value * largest))); };
    return (Pack(x, kLargestX) & 0x3FF) | (Pack(y, kLargestYZ) & 0x7FF) << 10 | Pack(z, kLargestYZ) << 21;
})

// Draws a lens flare that belongs to no view, at full strength.
//   In:  r3 which flare, r4 as in lens_flare_draw
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8245ACE0, lens_flare_draw_anywhere, {
    ppc::FlushModeOff flushModeOff(ctx);
    ctx.f1.f64 = LoadFloat(kOne);
    return Call(ctx, base, lens_flare_draw, kNone, ctx.r3.u32, 0u, kNone, 0u);
})

// Collects what is seen: the see-through parts of the level, and the objects.
//   In:  f1 is passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8245C490, view_collect_parts, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, see_through_parts_collect, 0u);
    return Call(ctx, base, draw_list_add_collected_objects, 0u);
})

// Draws the light of a spotlight, such as a flashlight, onto what a view shows, if any of it can be seen.
//   In:  r3 the light, r6 the view, f1 how strong it is
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8245D248, view_draw_spotlight, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t light = ctx.r3.u32, view = ctx.r6.u32;
    const double strength = ctx.f1.f64;
    GuestFrame frame(ctx, base, 160);
    const uint32_t visible = frame.Address(0);
    const uint32_t isVisible = Call(ctx, base, light_is_visible_from_view, light, visible);
    if (!True(isVisible))
        return isVisible;
    // Keep the settings of drawing, draw, and bring them back
    Call(ctx, base, render_state_push);
    Call(ctx, base, view_add_light, view, light, visible);
    ctx.f1.f64 = strength;
    Call(ctx, base, spotlight_view_draw, view, light, 0u, visible);
    Call(ctx, base, textures_clear_all);
    return Call(ctx, base, render_state_pop);
})

// Chooses which set of tables with random numbers the shaders use, and gives them to the graphics chip.
//   In:  r3 the set, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8245F2E0, shader_tables_choose, {
    constexpr uint32_t kChosen = 664, kPlaces = kParticleTables + 48, kCount = 11, kPlaceSize = 32;
    const uint32_t set = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // It is chosen already
    if (set == TlsSlot(ctx, tls::kParticleEmitterStorage) || set == 0)
        return set;
    // Remember it for this thread
    Store32(Load32(ctx.r13.u32) + kChosen, set);
    Call(ctx, base, shader_table_choose_memory, kParticleCorners, set);
    // Each table brings itself up to date; then its place in the chip's memory is copied
    for (uint32_t i = 0; i < kCount; ++i)
    {
        const uint32_t table = Load32(Load32(kParticleTables) + i * 4);
        CallMethod(ctx, base, table, 4);
        Copy(kPlaces + i * kPlaceSize, table + 16, 16);
    }
    return ctx.r3.u32;  // whatever the last function left
})

// A number that belongs to one kind of thing: always 3.
//   In:  nothing
//   Out: r3 = 3
// (name unconfirmed)
H3_REPLACE_INT(8245FC28, kind_get_number_3, { return 3; })

// The same for another kind: always 10.
//   In:  nothing
//   Out: r3 = 10
// (name unconfirmed)
H3_REPLACE_INT(8245FC50, kind_get_number_10, { return 10; })
