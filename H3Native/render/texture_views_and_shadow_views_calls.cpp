// Drawing the world from one camera: preparing the view, going through the lists of what is seen, and the steps for its depths, its light and
// its colors. Also the shadow of a light that objects throw, and the points of a contrail (a trail behind something that moves).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"

#include <algorithm>
#include <bit>
#include <cstdint>

H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(82148798, camera_init_from);
H3_GAME_FUNCTION(82148950, screen_scale_and_offset);
H3_GAME_FUNCTION(82148C88, camera_get_projection);
H3_GAME_FUNCTION(821493C0, visible_lists_clear);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214CAA8, device_set_render_target_entrance);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82153208, draw_list_make_current);
H3_GAME_FUNCTION(82153D28, render_state_push);
H3_GAME_FUNCTION(82153E00, view_find_cluster);
H3_GAME_FUNCTION(82153F38, light_find_visible);
H3_GAME_FUNCTION(82163258, shorts_sort);
H3_GAME_FUNCTION(821638F8, draw_list_add_collected_objects);
H3_GAME_FUNCTION(82167F60, device_set_high_precision_blend_all);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(8216C2A0, lights_choose_and_send);
H3_GAME_FUNCTION(8216DC58, device_set_low_precision_blend_all);
H3_GAME_FUNCTION(8216EC10, picture_clear);
H3_GAME_FUNCTION(8216EDB0, device_set_brightness);
H3_GAME_FUNCTION(82170880, parts_draw_step);
H3_GAME_FUNCTION(82170A18, draw_groups_of_view);
H3_GAME_FUNCTION(82172C48, render_parts_do_marked);
H3_GAME_FUNCTION(82172E70, render_state_pop);
H3_GAME_FUNCTION(821752E8, parts_draw_unlit);
H3_GAME_FUNCTION(821753B0, models_draw_step);
H3_GAME_FUNCTION(82175948, shader_set_known_value);
H3_GAME_FUNCTION(82175FB0, view_draw_nested);
H3_GAME_FUNCTION(82176110, parts_draw_transparent);
H3_GAME_FUNCTION(821764E0, scene_draw_shining);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(82178860, shader_set_first_switch);
H3_GAME_FUNCTION(82179480, device_set_bones);
H3_GAME_FUNCTION(821798D0, scene_draw_solid);
H3_GAME_FUNCTION(8217A778, parts_draw_lit);
H3_GAME_FUNCTION(8217BE18, view_draw_object_shadows);
H3_GAME_FUNCTION(8217D318, visible_add_own_object);
H3_GAME_FUNCTION(8217E710, view_make_camera);
H3_GAME_FUNCTION(8217EAF8, shadow_map_begin);
H3_GAME_FUNCTION(8217EC20, shadow_map_draw_list);
H3_GAME_FUNCTION(8217F118, textures_clear_all);
H3_GAME_FUNCTION(8217F810, see_through_things_draw);
H3_GAME_FUNCTION(8217FE30, draw_list_sort);
H3_GAME_FUNCTION(824499B0, shadow_parts_sort_and_draw);
H3_GAME_FUNCTION(824504F8, device_set_depth_target);
H3_GAME_FUNCTION(824505B0, rasterizer_resolve_texture);
H3_GAME_FUNCTION(8245A200, vertex_buffer_lock);
H3_GAME_FUNCTION(8245A268, vertex_buffer_unlock);
H3_GAME_FUNCTION(8245F0F0, texture_get_size);
H3_GAME_FUNCTION(8245F1A8, shader_table_choose_memory);
H3_GAME_FUNCTION(82461578, light_request_intensity);
H3_GAME_FUNCTION(82469638, drawing_parts_tell);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    namespace vars = h3::native::vars;  // this file has its own kSortedCount, kSortedParts, so the names that it needs are taken one by one
    using vars::kCameraNow, vars::kContrailBuffers, vars::kDrawingDepth, vars::kDrawingSteps, vars::kDrawnArea, vars::kDrawnViews,
        vars::kDrawnWindow, vars::kEffectLimits, vars::kObjectListDepth, vars::kOwnColorPicture, vars::kOwnDirectionPicture,
        vars::kShaderPieceLast, vars::kTransparentCount, vars::kTransparentCounts, vars::kTransparentThingCount;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;

    // Settings of drawing: which list is filled, and where in it. They can be saved on a stack, and so can the lists' lengths
    constexpr uint32_t kStateList = kDrawingSteps + 6276, kStatePart = kDrawingSteps + 30856, kStatesSaved = kDrawingSteps + 30860;
    constexpr uint32_t kSavedLists = kDrawingSteps + 30864, kSavedParts = kDrawingSteps + 30888;
    constexpr uint32_t kSortedCount = vars::kSortedParts + 1032, kSortedParts = vars::kSortedParts + 1036;

    // The parts of models that are drawn (this thread's own list): how many, and a stack of that number
    constexpr uint32_t kPartCount = 16384, kPartsMade = 0x3C004, kPartsSaved = 0x3C00C;
    constexpr uint32_t kSavedCounts = 61444 * 4, kSavedMade = 61450 * 4;

    // Views that are drawn now, one inside of the other: at most four
    constexpr uint32_t kMostViews = 3;
    constexpr uint32_t kShadowSize = 0x8273A258;

    // A view's own functions: +4 choose it, +12 collect what it shows, ..
    void ViewBegin(PPCContext& ctx, uint8_t* base, uint32_t view)
    {
        const int32_t used = int32_t(Load32(kDrawingDepth));
        if (used >= int32_t(kMostViews))
            return;
        Store32(kDrawingDepth, uint32_t(used + 1));
        Store32(kDrawnViews + uint32_t(used + 1) * 4, view);
        CallMethod(ctx, base, view, 4);
    }
    // Back to the view that was drawn before
    void ViewEnd(PPCContext& ctx, uint8_t* base, uint32_t left)
    {
        if (int32_t(left) >= 0)
            CallMethod(ctx, base, Load32(kDrawnViews + left * 4), 4);
    }

    void StateSave()
    {
        const uint32_t depth = Load32(kStatesSaved) + 1;
        Store32(kStatesSaved, depth);
        Store32(kSavedLists + depth * 4, Load32(kStateList));
        Store32(kSavedParts + depth * 4, Load32(kStatePart));
    }
    void StateRestore()
    {
        const uint32_t depth = Load32(kStatesSaved) - 1, list = Load32(kSavedLists + 4 + depth * 4);
        Store32(kStatesSaved, depth);
        Store32(kStateList, list);
        Store16(kSortedCount, list);
        Store32(kStatePart, Load32(kSavedParts + 4 + depth * 4));
    }
    void PartsSave(uint32_t parts)
    {
        const uint32_t depth = Load32(parts + kPartsSaved) + 1;
        Store32(parts + kPartsSaved, depth);
        Store32(parts + kSavedCounts + depth * 4, Load32(parts + kPartCount));
        Store32(parts + kSavedMade + depth * 4, Load32(parts + kPartsMade));
    }
    void PartsRestore(uint32_t parts)
    {
        const uint32_t depth = Load32(parts + kPartsSaved) - 1;
        Store32(parts + kPartsSaved, depth);
        Store32(parts + kPartCount, Load32(parts + kSavedCounts + 4 + depth * 4));
        Store32(parts + kPartsMade, Load32(parts + kSavedMade + 4 + depth * 4));
    }
    void GroupsRestore()
    {
        const uint32_t depth = Load32(kObjectListDepth), groups = Load16(kTransparentCounts + depth * 2);
        Store32(kObjectListDepth, depth - 1);
        Store16(kTransparentCount, groups);
        Store32(kTransparentThingCount, groups);
    }

    // Chooses a set of tables with numbers for the shaders, if it isn't chosen yet, and gives them to the graphics chip
    uint32_t ChooseTables(PPCContext& ctx, uint8_t* base, uint32_t chosen, uint32_t maker, uint32_t tables, uint32_t places, uint32_t count)
    {
        const uint32_t set = ctx.r3.u32;
        GuestFrame frame(ctx, base, 48);
        if (set == TlsSlot(ctx, chosen) || set == 0)
            return set;
        Store32(Load32(ctx.r13.u32) + chosen, set);
        Call(ctx, base, shader_table_choose_memory, maker, set);
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t table = Load32(Load32(tables) + i * 4);
            CallMethod(ctx, base, table, 4);
            Copy(places + i * 32, table + 16, 16);
        }
        return ctx.r3.u32;  // whatever the last function left
    }

    // A fraction in 16 bits, as the graphics chip reads it: 1 bit sign, 5 bits exponent, 10 bits value
    uint32_t ToHalf(float value)
    {
        const uint32_t bits = std::bit_cast<uint32_t>(value), size = bits & 0x7FFFFFFF, sign = bits >> 16 & 0x8000;
        const uint32_t exponent = size >> 23, digits = size >> 13 & 0x3FF;
        if (value != value || std::bit_cast<float>(size) > 65504.0f)
            return sign | 0x7FFF;
        if (exponent > 0x70)
            return sign | ((exponent - 0x70) << 10) + digits;
        const uint32_t tooSmall = 0x71 - exponent;
        return sign | (tooSmall > 31 ? 0 : (0x400 + digits) >> tooSmall);
    }
    // A part of a color, from 0 to 1, as a byte. The console adds it to 3.0, so that it stands in the lowest bits of the number
    uint32_t ToColorByte(float value)
    {
        const float black = 3.0f, white = std::bit_cast<float>(0x404000FFu);
        const float sum = value * (255.0f / 4194304.0f) + black;
        return std::bit_cast<uint32_t>(sum < black ? black : sum > white ? white : sum) & 0xFF;
    }
}

// Chooses which set of tables with numbers the shaders of one kind of effect use, and gives them to the graphics chip.
//   In:  r3 the set, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82461070, contrail_tables_choose, { return ChooseTables(ctx, base, 668, 0x827BE978, 0x8313E330, 0x8313E360, 8); })

// The same for another kind of effect.
//   In:  r3 the set, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82463840, effect_tables_choose_a, { return ChooseTables(ctx, base, 672, 0x827BF2F4, 0x827BF330, 0x827BF340, 3); })

// The same for one more kind of effect.
//   In:  r3 the set, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82464600, effect_tables_choose_b, { return ChooseTables(ctx, base, 676, 0x827BF508, 0x827BF550, 0x827BF570, 4); })

// Adds a point of a contrail to the list that the graphics chip moves and draws by itself, if there is still room.
//   In:  r3 the contrail {.., +12 (2 bytes) how many points, +14 bits}, r4 (byte) which player's view, r5 the point {+16, +20 (8 bytes) ..,
//        +28 where, 12 bytes, +40, +44, +48, +52 how it moves, +56 how much it covers, +60 its color, +72 ..}, r6 (byte) 1: it still moves
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824616A0, contrail_point_send, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMostPoints = 128, kFirstBuffer = 720, kSecondBuffer = 780, kIsLocked = 56;
    const uint32_t contrail = ctx.r3.u32, player = ctx.r4.u32 & 0xFF, point = ctx.r5.u32, moves = ctx.r6.u32;
    GuestFrame frame(ctx, base, 144);
    // {.., +316, +356, .. lists {+0 {.., +40 the memory}, +20 how far from one point to the next, +24 the first}, +840 how many points}
    const uint32_t index = Load32(Load32(kContrailBuffers) + 840);
    if (index + 1 > Load32(Load32(Load32(Load32(kEffectLimits) + 4) + 532) + player * 16 + 12) || Load16(contrail + 12) >= kMostPoints)
        return contrail;
    const uint32_t number = Call(ctx, base, light_request_intensity, contrail, ctx.r4.u32, point);
    if (number == kNone)
        return number;
    Store16(contrail + 14, True(moves) ? Load16(contrail + 14) | 1 : Load16(contrail + 14) & ~1u);

    uint32_t place[4];
    float shape[4], size[2], color[4];
    for (uint32_t i = 0; i < 3; ++i)
    {
        place[i] = std::bit_cast<uint32_t>(LoadFloat(point + 28 + i * 4));
        shape[i] = LoadFloat(point + 40 + i * 4);
        color[i] = LoadFloat(point + 60 + i * 4);
    }
    place[3] = 0;
    shape[3] = LoadFloat(point + 72);
    color[3] = LoadFloat(point + 56);
    size[0] = LoadFloat(point + 52);
    size[1] = LoadFloat(point + 16);

    const uint32_t before = Load32(kContrailBuffers);
    for (const uint32_t buffer : { before + kFirstBuffer, before + kSecondBuffer })
        if (Load8(buffer + kIsLocked) == 0)
        {
            Store8(buffer + kIsLocked, 1);
            Call(ctx, base, vertex_buffer_lock, buffer);
        }
    const uint32_t points = Load32(kContrailBuffers);
    // Where this point stands in one of the lists
    const auto Place = [&](uint32_t list, uint32_t bytes) {
        return Load32(Load32(points + list) + 40) + (Load32(points + list + 20) * index + Load32(points + list + 24)) * bytes;
    };
    ctx.fpscr.enableFlushMode();  // as the console's vector unit does: numbers that are nearly 0 become 0
    const uint32_t packedColor = ToColorByte(color[3]) << 24 | ToColorByte(color[0]) << 16 | ToColorByte(color[1]) << 8 | ToColorByte(color[2]);
    ctx.fpscr.disableFlushMode();
    const uint32_t atPlace = Place(316, 16);
    for (uint32_t i = 0; i < 4; ++i)
        Store32(atPlace + i * 4, place[i]);
    const uint32_t atShape = Place(356, 8);
    for (uint32_t i = 0; i < 4; ++i)
        Store16(atShape + i * 2, ToHalf(shape[i]));
    Store64(Place(396, 8), Load64(point + 20));
    Store32(Place(516, 4), ToHalf(size[0]) << 16 | ToHalf(size[1]));
    Store32(Place(596, 4), packedColor);
    // Its number, in two parts: 16 of them share an entry
    Store32(Place(684, 4), (number & 15) << 16 | std::min(number >> 4, 0xFFFFu));
    Store32(points + 840, Load32(points + 840) + 1);

    for (const uint32_t buffer : { points + kFirstBuffer, points + kSecondBuffer })
    {
        ctx.r3.u64 = buffer;
        if (Load8(buffer + kIsLocked) != 0)
        {
            Store8(buffer + kIsLocked, 0);
            Call(ctx, base, vertex_buffer_unlock, buffer);
        }
    }
    return ctx.r3.u32;  // whatever the last function left
})

// Prepares a view that draws into a texture of its own, such as the picture on a screen in the world.
//   In:  r3 the view {.., +4 the camera, 136 bytes, +140 its matrices, 192 bytes, +332 and +468 copies of both, +10676 ..}, r4 what it
//        looks through {.., +104 and +108 how wide}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824664E8, texture_view_make, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kNearest = 0x82730E40, kLeastNear = 0x8203AA78, kWidth = 430, kHeight = 240;
    const uint32_t view = ctx.r3.u32, looker = ctx.r4.u32, camera = view + 4, matrices = view + 140;
    GuestFrame frame(ctx, base, 80);
    const uint32_t widthAt = frame.Address(0), heightAt = frame.Address(4), window = frame.Address(16);
    // Begin with nothing chosen
    Store32(view + 10760, kNone);
    for (uint32_t i = 0; i < 7; ++i)
        Store32(view + 10676 + i * 4, 0);
    Store32(widthAt, 0);
    Store32(heightAt, 0);
    Store32(view + 10680, 1);
    Call(ctx, base, texture_get_size, view + 10720, 0u, widthAt, heightAt);

    // Four rectangles {top, left, bottom, right}, 2 bytes each: all are as large as the texture
    for (const uint32_t rectangle : { 48u, 56u, 68u, 76u })
    {
        Store32(camera + rectangle, 0);
        Store16(camera + rectangle + 4, Load32(heightAt));
        Store16(camera + rectangle + 6, Load32(widthAt));
    }
    // The part of the screen that counts for texts
    Store16(camera + 84, 0);
    Store16(camera + 86, 0);
    Store16(camera + 88, kHeight);
    Store16(camera + 90, kWidth);
    // Take over the place and the directions, with an angle of its own
    Call(ctx, base, camera_init_from, camera, looker);
    Store8(camera + 36, 0);
    StoreFloat(camera + 44, LoadFloat(looker + 108));
    Store8(camera + 116, 0);
    StoreFloat(camera + 40, LoadFloat(looker + 104));
    const float nearest = LoadFloat(kNearest), least = LoadFloat(kLeastNear);
    // What is nearer than this isn't drawn
    StoreFloat(camera + 92, nearest > least ? nearest : least);
    Call(ctx, base, screen_scale_and_offset, camera, window);
    ctx.f1.f64 = LoadFloat(TlsSlot(ctx, tls::kTextureCamera) + 92);
    Call(ctx, base, camera_get_projection, camera, window, matrices);
    // The copies
    Call(ctx, base, memory_copy, view + 332, camera, 136u);
    return Call(ctx, base, memory_copy, view + 468, matrices, 192u);
})

// Finds what a view sees: all that is visible from its cluster (room), or in one state of the game just a single object.
//   In:  r3 the view, r4 which list to put it in
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82466760, texture_view_find_visible, {
    constexpr uint32_t kShowsOneObject = 1, kEveryKind = kNone;
    const uint32_t view = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (const uint32_t state = TlsSlot(ctx, tls::kTextureCamera); Load32(state + 4) == kShowsOneObject)
    {
        // (it isn't ready yet)
        if (Load32(state + 12) != 0)
            return view;
        const uint32_t object = Load32(state + 52), data = Call(ctx, base, object_try_and_get_and_verify_type, object, kEveryKind);
        return data != 0 && object != kNone ? Call(ctx, base, visible_add_own_object, object, list, 1u, 1u) : data;
    }
    const uint32_t cluster = frame.Address(0);
    // In which room is the camera? From there everything that can be seen follows
    Store16(cluster, 0xFFFF);
    Call(ctx, base, view_find_cluster, view, cluster);
    return Call(ctx, base, light_find_visible, view + 332, Load16(cluster), view + 468, Load32(view + 10760), list,
        Load32(view + 10756) >> 10 & 1);
})

// Draws all that a view shows: depths first, then light, then colors, then what is see-through; and puts the finished picture into
// its texture.
//   In:  r3 the view {.., +3040 the part for lights, +10676 how, +10688 list, +10720 to +10728 textures, +10736 to +10748 what is drawn
//        into, +10756 which steps (bits), +10764 a function to call at the end, and +10768 what it gets}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82466870, texture_view_draw, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t  // steps
    {
        kFillsStencil = 0x1, kFills = 0x2, kLevel = 0x4, kModels = 0x8, kColors = 0x20, kOnlyDepths = 0x40, kSeeThrough = 0x80, kSpecial = 0x100,
        kLights = 0x200, kCallsBack = 0x800
    };
    constexpr uint32_t kIsActive = 0x828C484B;
    constexpr uint32_t kGray = 0x80808080;
    constexpr uint32_t kAddLight = 0x8245D5B8, kDrawSpotlight = 0x8245D248, kLightsNear = 0x828368F8, kLightsHere = 0x828368F0;
    constexpr uint32_t kDark = 0x82730E44, kFactor = 0x82730E48, kExponent = 0x820397E8;
    const uint32_t view = ctx.r3.u32, lights = view + 3040, texture = view + 10728;
    GuestFrame frame(ctx, base, 160);
    const uint32_t textureAt = frame.Address(0);
    // Is this step wanted?
    const auto Does = [&](uint32_t step) { return (Load32(view + 10756) & step) != 0; };
    const auto DrawInto = [&](uint32_t which, uint32_t picture) {
        Call(ctx, base, device_set_render_target_entrance, Load32(kDevice), which, Load32(view + picture));
    };
    const auto Clear = [&](uint32_t what, uint32_t color) {
        ctx.f1.f64 = LoadFloat(kOne);
        Call(ctx, base, picture_clear, what, color);
    };
    const auto PutIntoTexture = [&](uint32_t address, uint32_t which) {
        Store32(textureAt, Load32(address));
        Call(ctx, base, rasterizer_resolve_texture, textureAt, which);
    };

    Store8(kIsActive, 1);
    ViewBegin(ctx, base, view);
    Store32(kShaderPieceLast, kNone);
    Call(ctx, base, render_target_choose, 2u, 0u);
    Call(ctx, base, render_target_choose, 3u, 0u);
    if (Does(kColors))
    {
        // Which lights shine here
        Store32(lights + 4148, 0);
        Call(ctx, base, memory_fill, lights + 4232, 0u, 1280u);
        Store32(lights + 4144, 0);
        // (without lights the list stays empty)
        const bool hasLights = Does(kLights);
        StoreFloat(view + 8552, LoadFloat(TlsSlot(ctx, tls::kScriptedExposure) + 4));
        if (hasLights)
        {
            ctx.f1.f64 = LoadFloat(lights + 5512);
            Call(ctx, base, lights_choose_and_send, lights, Load32(lights + 4144), 0u, Load32(kLightsNear), 0u, 1u, 0u, kAddLight);
        }

        // Depths, and what the lights need to know about the surfaces
        Call(ctx, base, device_set_low_precision_blend_all);
        DrawInto(0, 10740);
        DrawInto(1, 10744);
        Call(ctx, base, device_set_depth_target, Load32(view + 10748));
        // Clear the depths, and draw everything once without colors
        Clear(Does(kFillsStencil) ? 0x1F : 0x10, kGray);
        if (Does(kModels))
            Call(ctx, base, parts_draw_step, 1u);
        if (Does(kLevel))
            Call(ctx, base, parts_draw_unlit);
        if (Does(kModels))
            Call(ctx, base, view_draw_nested, 0u, Load32(view + 10676));
        Call(ctx, base, scene_draw_shining, Does(kModels) ? 1u : 0u, 0u);
        DrawInto(0, 10740);
        DrawInto(1, 10744);
        ctx.f1.f64 = LoadFloat(kZero);
        ctx.f2.f64 = LoadFloat(kOne);
        Call(ctx, base, render_set_view_part, kDrawnWindow);
        Call(ctx, base, device_set_rectangle, kDrawnArea);
        Call(ctx, base, device_set_high_precision_blend_all);
        PutIntoTexture(texture - 4, 0);
        PutIntoTexture(texture, 1);

        // Colors
        DrawInto(0, 10736);
        const uint32_t second = Load32(texture), first = Load32(texture - 4);
        Store32(kOwnDirectionPicture, second);
        Store32(kOwnColorPicture, first);
        Call(ctx, base, shader_set_known_value, 1u);
        Call(ctx, base, shader_set_known_value, 2u);
        Call(ctx, base, render_target_choose, 1u, 0u);
        if (Load32(TlsSlot(ctx, tls::kTextureCamera) + 4) == 1 || Does(kFills))
            Clear(15, 0);
        // How the brightness is stored in this picture
        ctx.f1.f64 = LoadFloat(kDark);
        ctx.f2.f64 = LoadFloat(kFactor);
        ctx.f3.f64 = LoadFloat(kExponent);
        Call(ctx, base, device_set_brightness, 0u, 0u, 0u, 0u);
        Call(ctx, base, device_set_low_precision_blend_all);
        Call(ctx, base, device_set_bones, lights + 4232, Load32(lights + 4148));
        Call(ctx, base, shader_set_first_switch, 1u);
        if (Does(kModels))
            Call(ctx, base, scene_draw_solid, 1u);
        if (Does(kLevel))
            Call(ctx, base, parts_draw_lit);
        if (Does(kModels))
            Call(ctx, base, view_draw_nested, 1u, Load32(view + 10676));
        Call(ctx, base, device_set_high_precision_blend_all);
    }
    else if (Does(kOnlyDepths))
    {
        DrawInto(0, 10736);
        Call(ctx, base, device_set_depth_target, Load32(view + 10748));
        Clear(31, kNone);
        if (Does(kLevel))
            Call(ctx, base, shadow_parts_sort_and_draw, 3u);
        if (Does(kModels))
            Call(ctx, base, shadow_map_draw_list, 3u);
    }

    // Spotlights such as flashlights, with their shadows
    if (Does(kLights))
    {
        const uint32_t list = Load32(view + 10688);
        Store32(lights + 668, 0);
        Store32(lights + 4144, list);
        Store32(lights + 672, Load32(view + 10748));
        Store32(lights + 664, Load32(view + 10736));
        ctx.f1.f64 = LoadFloat(lights + 5512);
        Call(ctx, base, lights_choose_and_send, lights, list, Load32(view + 10676), Load32(kLightsHere), 1u, 0u, 0u, kDrawSpotlight);
    }
    // Shadows of objects
    if (Does(kSpecial))
        Call(ctx, base, view_draw_object_shadows, view);

    if (Does(kColors) && Does(kSeeThrough))
    {
        // What is see-through is added to the lists, drawn, and then taken away from them again
        Call(ctx, base, device_set_bones, lights + 4232, Load32(lights + 4148));
        Call(ctx, base, shader_set_first_switch, 0u);
        const uint32_t how = Load32(view + 10676), groups = Load32(kTransparentThingCount), depth = Load32(kObjectListDepth) + 1;
        Store32(kObjectListDepth, depth);
        PartsSave(TlsSlot(ctx, tls::kRenderObject));
        Store16(kTransparentCounts + depth * 2, groups);
        Store16(kTransparentCount, groups);
        Call(ctx, base, render_state_push);
        Call(ctx, base, parts_draw_transparent, how);
        Call(ctx, base, draw_list_add_collected_objects, 1u);
        Call(ctx, base, draw_list_sort);
        Call(ctx, base, see_through_things_draw, 1u);
        Call(ctx, base, render_state_pop);
        GroupsRestore();
        PartsRestore(TlsSlot(ctx, tls::kRenderObject));
        Call(ctx, base, draw_list_sort);
        Call(ctx, base, see_through_things_draw, 1u);
        Call(ctx, base, shader_set_first_switch, 1u);
    }
    // Who asked for the picture may add something of their own
    if (Does(kCallsBack) && Load32(view + 10764) != 0)
        CallIndirect(ctx, base, Load32(view + 10764), Load32(view + 10768));
    // The finished picture
    PutIntoTexture(view + 10720, 0);

    // Nothing of this view may be used by the next one
    const uint32_t left = Load32(kDrawingDepth) - 1;
    Store32(kOwnColorPicture, kNone);
    Store32(kOwnDirectionPicture, kNone);
    Store32(kDrawingDepth, left);
    Store32(kShaderPieceLast, kNone);
    ViewEnd(ctx, base, left);
    Store8(kIsActive, 0);
    return ctx.r3.u32;  // whatever the last function left
})

// Draws a view from the beginning: empties all lists, finds what is seen, and draws it.
//   In:  r3 the view {+0 its functions, .., +10688 how the list is used}, r4 which list
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82466E58, texture_view_render, {
    constexpr uint32_t kPartsFlag = 0x3C008, kLast = kDrawingSteps + 30912;
    const uint32_t view = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    Call(ctx, base, draw_list_make_current, list, Load32(view + 10688));
    Call(ctx, base, visible_lists_clear);
    const uint32_t parts = TlsSlot(ctx, tls::kRenderObject);
    Store32(kTransparentThingCount, 0);
    Store32(parts + kPartCount, 0);
    Store32(parts + kPartsMade, 0);
    Store32(parts + kPartsSaved, kNone);
    Store8(parts + kPartsFlag, 0);
    Store32(kStateList, 0);
    Store32(kStatePart, 0);
    Store32(kStatesSaved, kNone);
    Store16(kSortedCount, 0);
    for (uint32_t i = 0; i < 3; ++i)
        Store32(kLast + i * 4, kNone);
    Store16(kTransparentCount, 0);
    Call(ctx, base, render_state_push);
    Store32(kObjectListDepth, 0);
    PartsSave(parts);
    Store16(kTransparentCount, 0);
    Store16(kTransparentCounts, 0);
    StateSave();

    CallMethod(ctx, base, view, 16, list);  // find what is seen
    CallMethod(ctx, base, view, 12);        // collect it
    CallMethod(ctx, base, view, 0);         // draw it

    StateRestore();
    GroupsRestore();
    PartsRestore(TlsSlot(ctx, tls::kRenderObject));
    return Call(ctx, base, render_state_pop);
})

// Draws the pieces of objects and effects once more, for a light that shines on them.
//   In:  r3 how to draw them
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824695D0, lit_pieces_draw, {
    const uint32_t how = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 2u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    Call(ctx, base, draw_groups_of_view, how, 1u);
    Call(ctx, base, render_parts_do_marked, how);
    return Call(ctx, base, drawing_parts_tell, how);
})

// Draws the map of a light's shadow: how far away from the light everything is.
//   In:  r3 the view {+0 its functions, .., +664 where it looks, 64 bytes}, r4 the light
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8246A390, shadow_view_render, {
    constexpr uint32_t kCompare = 0x824498D0;
    const uint32_t view = ctx.r3.u32, light = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    Call(ctx, base, render_state_push);
    // Remember the camera, and let the view choose how the light sees the world
    Call(ctx, base, memory_copy, view + 664, kCameraNow, 64u);
    CallMethod(ctx, base, view, 20, light);
    const uint32_t size = Load32(kShadowSize);
    Call(ctx, base, view_make_camera, view, size, size);
    CallMethod(ctx, base, view, 4);
    // Keep the lists of the main view, and collect what this view sees
    StateSave();
    PartsSave(TlsSlot(ctx, tls::kRenderObject));
    CallMethod(ctx, base, view, 12);

    ViewBegin(ctx, base, view);
    const uint32_t mapSize = Load32(kShadowSize);
    Call(ctx, base, shadow_map_begin, 1u, mapSize, mapSize);
    Call(ctx, base, rasterizer_set_depth_mode, 0u);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    // Sort what this view has added to the list
    const uint32_t first = Load32(kSavedLists + Load32(kStatesSaved) * 4), count = Load16(kSortedCount) - first;
    if (count >= 2)
        Call(ctx, base, shorts_sort, vars::kSortedParts + first * 2, count, kCompare, Load32(kSortedParts));
    // Draw only the depths, and copy them into the texture of the shadow
    Call(ctx, base, models_draw_step, 10u, 2u);
    Call(ctx, base, surface_copy_to_memory, 2u, 4u, 0u, 0u, 0u);
    // Bring everything back as it was
    const uint32_t left = Load32(kDrawingDepth) - 1;
    Store32(kDrawingDepth, left);
    ViewEnd(ctx, base, left);

    Call(ctx, base, textures_clear_all);
    PartsRestore(TlsSlot(ctx, tls::kRenderObject));
    StateRestore();
    return Call(ctx, base, render_state_pop);
})
