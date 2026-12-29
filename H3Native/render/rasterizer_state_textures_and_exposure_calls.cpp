// Setting up what the drawing keeps for each map: objects, water, the picture of a camera on a texture, sharpness, brightness and
// colors.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82141348, scenario_lightmap_get_bsp_data);
H3_GAME_FUNCTION(82145C50, graphics_resource_lock_all);
H3_GAME_FUNCTION(82145FA0, vertex_buffer_unlock_memory);
H3_GAME_FUNCTION(82148468, view_set_picture_size);
H3_GAME_FUNCTION(82148798, camera_init_from);
H3_GAME_FUNCTION(82148950, screen_scale_and_offset);
H3_GAME_FUNCTION(82148C88, camera_get_projection);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8215F880, scenario_structure_bsp_lightmap_valid);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(82168D98, view_clear_colors_and_depth);
H3_GAME_FUNCTION(8216A248, game_ldexp);  // ldexp
H3_GAME_FUNCTION(8216EF90, render_target_get_scale);
H3_GAME_FUNCTION(82189498, text_drawer_prepare);
H3_GAME_FUNCTION(82189688, font_get);
H3_GAME_FUNCTION(82189790, screen_get_all_areas);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(82191810, render_set_color);
H3_GAME_FUNCTION(82192118, render_object_list_constructor);
H3_GAME_FUNCTION(821D6B10, state_lists_dispose_one);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821D6D48, restricted_region_unlock);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(822902F8, color_argb_set_clamped);
H3_GAME_FUNCTION(822905E8, text_draw_utf8_rest);
H3_GAME_FUNCTION(822AF3D0, level_part_get_instances);
H3_GAME_FUNCTION(823213C8, shared_list_clear_2048);
H3_GAME_FUNCTION(82447B98, hue_saturation_memory_make);
H3_GAME_FUNCTION(824497A0, level_parts_take_lightmaps_of);
H3_GAME_FUNCTION(8244A2C0, screen_text_draw);
H3_GAME_FUNCTION(8244A900, depth_of_field_memory_make);
H3_GAME_FUNCTION(8244C8F0, water_ripples_memory_make);
H3_GAME_FUNCTION(8244D370, texture_camera_set_field_of_view);
H3_GAME_FUNCTION(8244D548, render_textures_memory_make);
H3_GAME_FUNCTION(8244DC90, scripted_exposure_memory_make);
H3_GAME_FUNCTION(8245A200, vertex_buffer_lock);
H3_GAME_FUNCTION(8245A268, vertex_buffer_unlock);
H3_GAME_FUNCTION(8245A2D0, corner_buffer_make);
H3_GAME_FUNCTION(8246EEC8, view_draw_menus_and_frames);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A7618, D3DResource_Release);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNoTime = 0x82032938;  // -1.0
    constexpr uint32_t kWhite = 0x8203AC94;  // the color white
    constexpr uint32_t kEmptyWideText = 0x8203B544;
    constexpr uint32_t kExponent = 0x820586E8;  // 0.454545 (a double): 1 / 2.2
    constexpr uint32_t kVisibleNumber = 0x827BBA00;
    constexpr uint32_t kVisibleCount = 0x8281F4EC;
    constexpr uint32_t kVisibleParts = 0x828254F0;
    constexpr uint32_t kVisibleView = 0x82825528;
    constexpr uint32_t kVisibleView2 = 0x8282552C;
    constexpr uint32_t kVisibleView3 = 0x82825530;
    constexpr uint32_t kRippleNext = 0x82825D48;
    constexpr uint32_t kRippleBuffers = 0x82825D50;  // two more
    constexpr uint32_t kRippleMemory = 0x82825D64;
}

// Makes the part of the memory that a saved game keeps for the colors of the whole picture.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82447B98, hue_saturation_memory_make, {
    constexpr uint32_t kGameStateSetHueSaturationControl = 0x824470C0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kHueSaturation, kGameStateSetHueSaturationControl);
})

// Makes the part of the memory that a saved game keeps for the colors of the whole picture, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(82447C38, hue_saturation_memory_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, hue_saturation_memory_make, part, kind, kPlace, size);
})

// Gives back the part of the memory that a saved game keeps for the colors of the whole picture.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(82447C50, hue_saturation_memory_clear, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t partNumber = Load32(part + 4);
    Store32(tls::kHueSaturation + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, partNumber);
})

// Packs a color into 16 bits: 5 for red, 6 for green, 5 for blue.
//   In:  r3 color: {red, green, blue}, 2 bytes each; what is over 255 counts as 255
//   Out: r3 = the 16 bits
// (name unconfirmed)
H3_REPLACE_INT(82447CD8, color_pack_16, {
    const uint32_t color = ctx.r3.u32;
    const auto Part = [&](uint32_t i) { return std::min<uint32_t>(Load16(color + i * 2), 255); };
    return Part(0) >> 3 << 11 | Part(1) >> 2 << 5 | Part(2) >> 3;
})

// Translates a brightness of 10 bits, 3 for the size and 7 for the rest, into a fraction, and bends it for the screen.
//   In:  r3 bits
// (name unconfirmed)
H3_REPLACE_DOUBLE(82447F50, fraction_10_bits_to_linear, {
    const uint32_t bits = ctx.r3.u32;
    constexpr uint32_t kRestUnit = 0x82000934;  // 1/128
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // 3 bits for the power of two, 7 bits behind the point. In front of the point is a 1, only the smallest numbers have a 0 there
    const uint32_t power = bits >> 7 & 7, rest = bits & 0x7F;
    ctx.f1.f64 = Single(ToReal(rest) * Real(kRestUnit) + (power != 0 ? 1.0 : 0.0));
    Call(ctx, base, game_ldexp, bits, (power != 0 ? power : 1) - 8);
    // To the power of 1.7273
    ctx.f1.f64 = Single(ctx.f1.f64);
    ctx.f2.f64 = std::bit_cast<double>(Load64(kExponent));
    Call(ctx, base, game_pow);
    return Single(ctx.f1.f64);
})

// Fills in the description of a buffer of corners for the graphics chip: where it is, how long, and how it is used.
//   In:  r3 description: filled in here, 16 bytes
//        r4 buffer
//        r5 length
//        r6 fourth: five settings, packed together
//        r7 fifth
//        r8 sixth
//        r9 seventh
// (name unconfirmed)
H3_REPLACE_INT(824491C8, vertex_buffer_describe, {
    const uint32_t description = ctx.r3.u32, buffer = ctx.r4.u32, length = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    const uint32_t seventh = ctx.r9.u32;
    GuestFrame frame(ctx, base, 64);
    // Where the corners lie in the memory
    const uint32_t memory = Call(ctx, base, vertex_buffer_lock, buffer);
    // The settings go into one word
    const uint32_t before = Load32(description + 8);
    Store32(description + 12, (length & 0x7FFFFF) | 0x4B000000);
    Store32(description + 4, 0x4B000000);
    Store32(description + 8, ((((((0x4B00 | ((fourth << 3) & 8)) | (fifth & 7)) << 8) | (sixth & 0x3F)) << 8) | (before & 0xC0F8))
        | (seventh & 7));
    // The chip counts the address in words, and sees the memory of the game at another place
    Store32(description, 0x40000000 | ((((((memory >> 20) + 512) & 0x1000) + (memory & 0x1FFFFFFC)) >> 2) & 0x3FFFFFFF));
    return Call(ctx, base, vertex_buffer_unlock, buffer);
})

// Sets up a view as large as the whole picture, for messages.
//   In:  r3 view: +4 the camera, +140 how it shows the world, +332 and +468 copies of both
// (name unconfirmed)
H3_REPLACE_INT(824493E8, window_view_set_up, {
    const uint32_t view = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t camera = view + 4;
    Call(ctx, base, memory_fill, camera, 0u, 136u);
    // As large as the picture
    Call(ctx, base, view_set_picture_size, camera);
    Call(ctx, base, camera_init_from, camera, 0u);
    Call(ctx, base, screen_scale_and_offset, camera, frame.Address(0));
    ctx.f1.f64 = Real(kZero);
    const uint32_t projection = view + 140;
    // How it shows the world
    Call(ctx, base, camera_get_projection, camera, frame.Address(0), projection);
    Call(ctx, base, memory_copy, view + 332, camera, 136u);
    return Call(ctx, base, memory_copy, view + 468, projection, 192u);
})

// Fills the whole picture with one color.
//   In:  r3 color: red, green and blue
// (name unconfirmed)
H3_REPLACE_INT(82449470, window_clear, {
    const uint32_t color = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Draw into the picture itself, without depth
    Call(ctx, base, render_target_choose, 0u, 1u);
    Call(ctx, base, depth_target_choose, 0u);
    Call(ctx, base, render_target_get_scale, 0u);
    // How bright a color of 1 is in this picture
    const double brightnessScale = ctx.f1.f64;
    const double red = Real(color);
    const double green = Real(color + 4);
    const double blue = Real(color + 8);
    const double wholeOne = Real(kOne);
    StoreFloat(frame.Address(12), wholeOne);
    const double perScale = Single(wholeOne / brightnessScale);
    // In the scale of the picture
    StoreFloat(frame.Address(0), Single(red * perScale));
    StoreFloat(frame.Address(4), Single(green * perScale));
    StoreFloat(frame.Address(8), Single(blue * perScale));
    ctx.f1.f64 = wholeOne;
    // All four channels
    return Call(ctx, base, view_clear_colors_and_depth, 15u, frame.Address(0), 0u, 1u);
})

// Draws the menus over the whole screen.
// (name unconfirmed)
H3_REPLACE_INT(82449500, window_draw_menus, {
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_get_all_areas, frame.Address(16), frame.Address(8), frame.Address(0), 0u);
    return Call(ctx, base, view_draw_menus_and_frames, kNone, kNone, 4u, frame.Address(0), 1u, 0u);
})

// Notes the lightmaps of the parts of the map that are loaded.
H3_REPLACE_INT(82449748, level_parts_take_lightmaps, {
    return Call(ctx, base, level_parts_take_lightmaps_of, Load32(kActiveParts));
})

// Forgets the lightmaps of all parts of the map.
H3_REPLACE_INT(82449758, level_parts_forget_lightmaps, {
    return Call(ctx, base, level_parts_take_lightmaps_of, 0u);
})

// Forgets which parts of the map are visible.
H3_REPLACE_INT(82449760, visible_parts_clear, {
    // No visible part, and none that is being drawn
    Store32(kVisibleCount, 0);
    Store32(kVisibleParts, 0);
    Store32(kDrawingStep, kNone);
    Store16(kVisibleNumber, 0);
    // They belong to no view
    Store32(kVisibleView, kNone);
    Store32(kVisibleView2, kNone);
    Store32(kVisibleView3, kNone);
    return ctx.r3.u32;
})

// Notes for some parts of the map where their lightmaps are, and where the things that belong to them.
//   In:  r3 parts: which ones, one bit for each
// (name unconfirmed)
H3_REPLACE_INT(824497A0, level_parts_take_lightmaps_of, {
    const uint32_t parts = ctx.r3.u32;
    constexpr uint32_t kParts = 16;
    GuestFrame frame(ctx, base, 64);
    Store8(kDrawingSteps, 1);
    Call(ctx, base, memory_fill, kPartLights, 0u, kParts * 4);
    Call(ctx, base, memory_fill, kPartModels, 0u, kParts * 4);
    const uint32_t map = Load32(kScenario);
    if (map == 0)
    {
        Store8(kDrawingSteps, 0);
        return kPartModels;
    }
    const uint32_t mapTag = Load32(kScenarioTagNumber);
    uint32_t last = kPartModels;
    for (uint32_t part = 0; part < kParts; ++part)
    {
        if ((parts & ShiftBit(part)) == 0)
            continue;
        // The light. If one part has none, the drawing knows that it isn't all there
        bool isThere = True(Call(ctx, base, scenario_structure_bsp_lightmap_valid, mapTag, part));
        if (isThere)
        {
            const uint32_t light = Call(ctx, base, scenario_lightmap_get_bsp_data, Load32(map + 1788), part);
            Store32(kPartLights + part * 4, light);
            isThere = light != 0 && Load8(kDrawingSteps) != 0;
        }
        Store8(kDrawingSteps, isThere ? 1 : 0);
        // The things that belong to the part
        last = Call(ctx, base, level_part_get_instances, mapTag, part);
        Store32(kPartModels + part * 4, last);
    }
    return last;
})

// Sets up the drawing of objects for a new map.
H3_REPLACE_INT(82449BE8, render_objects_initialize_for_new_map, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreFloat(kEffectTime, Real(kZero));
    Store8(TlsSlot(ctx, tls::kObjectRenderStates) + 41, 1);
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kObjectRenderStates));
})

// Forgets what the drawing of objects knew about the last map.
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82449C10, render_objects_dispose_from_old_map, {
    GuestFrame frame(ctx, base, 16);
    // Nothing was asked for by other threads
    Call(ctx, base, shared_list_clear_2048, TlsSlot(ctx, tls::kObjectMessages));
    // No object has anything stored for drawing {.., +41 (byte) 1 = the table is in use}
    if (const uint32_t states = TlsSlot(ctx, tls::kObjectRenderStates); states != 0 && Load8(states + 41) != 0)
    {
        Store8(states + 41, 0);
        const uint32_t entries = Load32(kDrawDataCount), data = TlsSlot(ctx, tls::kObjectRenderData);
        for (uint32_t i = 0; int32_t(i) < int32_t(entries); ++i)
            Store32(data + i * 4, kNone);
    }
    // Nothing transparent, no object that is being drawn
    Store16(kTransparentCount, 0);
    const uint32_t drawn = TlsSlot(ctx, tls::kRenderObject);
    Store32(drawn + 16384, 0);
    Store32(drawn + 245764, 0);
    Store8(drawn + 245768, 0);
    Store32(drawn + 245772, kNone);
    Store32(kObjectListDepth, kNone);
    Store32(kTransparentThingCount, 0);
    // And no visible part of the map
    Store32(kVisibleCount, 0);
    Store32(kVisibleParts, 0);
    Store32(kDrawingStep, kNone);
    Store16(kVisibleNumber, 0);
    for (uint32_t view : { kVisibleView, kVisibleView2, kVisibleView3 })
        Store32(view, kNone);
    return TlsSlot(ctx, tls::kObjectMessages);
})

// Gives the memory for the drawing of objects back.
H3_REPLACE_INT(82449D28, render_objects_dispose, {
    GuestFrame frame(ctx, base, 16);
    // The thread doesn't know it any more
    Store32(tls::kObjectRenderStates + Load32(ctx.r13.u32), 0);
    Call(ctx, base, restricted_region_unlock, 4u);
    const uint32_t isFreed = Call(ctx, base, state_lists_dispose_one, 4u);
    // The big piece of memory was given out by another part, which also takes it back
    if (Load32(kRenderMemory) == 0)
        return isFreed;
    Store32(kRenderMemory, 0);
    return isFreed;
})

// Draws a text with its color, and with the color of its shadow.
//   In:  r3 text: +0 the letters, +4 the color or 0, +8 the color of the shadow or 0, +12 the scale
//        r4 drawer
//        r5 only handed on
// (name unconfirmed)
H3_REPLACE_INT(8244A2C0, screen_text_draw, {
    const uint32_t text = ctx.r3.u32, drawer = ctx.r4.u32, third = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // {opaqueness, red, green, blue}. Without a color it is white
    const uint32_t color = Load32(text + 4);
    const uint32_t colorOrWhite = color == 0 ? kWhite : color;
    const uint32_t shadowColor = Load32(text + 8);
    const double wholeOne = Real(kOne);
    const uint32_t red = Load32(colorOrWhite);
    StoreFloat(frame.Address(16), wholeOne);
    Store32(frame.Address(20), red);
    const uint32_t blue = Load32(colorOrWhite + 8);
    Store32(frame.Address(24), Load32(colorOrWhite + 4));
    Store32(frame.Address(28), blue);
    // The shadow
    if (shadowColor != 0)
    {
        const uint32_t shadowRed = Load32(shadowColor);
        StoreFloat(frame.Address(0), wholeOne);
        Store32(frame.Address(4), shadowRed);
        Store32(frame.Address(8), Load32(shadowColor + 4));
        Store32(frame.Address(12), Load32(shadowColor + 8));
        Call(ctx, base, render_set_color, drawer, frame.Address(0));
    }
    Call(ctx, base, color_argb_set_clamped, drawer, frame.Address(16), 1u);
    const uint32_t functions = Load32(drawer);
    StoreFloat(drawer + 60, Real(text + 12));
    // Begins the text
    const uint32_t begun = CallIndirect(ctx, base, Load32(functions + 12), drawer, third, kEmptyWideText);
    if (Load32(text) == 0)
        return begun;
    Call(ctx, base, text_draw_utf8_rest, drawer, third, kEmptyWideText);
    return Call(ctx, base, text_draw_utf8_rest, drawer, third, Load32(text));
})

// Draws a text on the screen, or only works out how large it is.
//   In:  r3 text
//        r4 isOnlyMeasured
// (name unconfirmed)
H3_REPLACE_INT(8244A3B8, screen_text_draw_or_measure, {
    constexpr uint32_t kLockHolderMethods = 0x820010B0, kMeasuringDrawerMethods = 0x82001148;
    const uint32_t text = ctx.r3.u32, isOnlyMeasured = ctx.r4.u32;
    GuestFrame frame(ctx, base, 2656);
    // Only the size: a drawer that doesn't draw
    if (True(isOnlyMeasured))
    {
        Call(ctx, base, text_drawer_prepare, frame.Address(16));
        Store32(frame.Address(16), kMeasuringDrawerMethods);
        Store32(frame.Address(272), 0);
        Store32(frame.Address(276), 0);
        Store32(frame.Address(280), 0);
        Store32(frame.Address(284), 0);
        // Begin with everything 0
        Call(ctx, base, memory_fill, frame.Address(288), 0u, 256u);
        return Call(ctx, base, screen_text_draw, text, frame.Address(16), 0u);
    }
    // A drawer for the screen
    Call(ctx, base, render_object_list_constructor, frame.Address(544));
    Call(ctx, base, font_lock_holder_create, frame.Address(0));
    Store32(frame.Address(552), 0);
    const uint32_t font = Call(ctx, base, font_get, 0u);
    Store32(frame.Address(556), font);
    Call(ctx, base, screen_text_draw, text, frame.Address(544), frame.Address(0));
    Store32(frame.Address(0), kLockHolderMethods);
    return Call(ctx, base, font_lock_release, frame.Address(4));
})

// Sets up the sharpness of the picture: at which distance it is sharp, and how unsharp the rest gets.
H3_REPLACE_INT(8244A4A0, depth_of_field_initialize, {
    constexpr uint32_t kMinus5 = 0x820009A0, k0_95 = 0x8202215C, k0_7 = 0x820226CC, k2 = 0x820242D8, k8 = 0x82026480,
        kTextDOFGlobals = 0x82049FA4, k10_124 = 0x82058618, kDepthOfFieldMethods = 0x827BBA3C;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // 64 bytes for the settings, with a name for the case that it is asked for in a message
    const uint32_t settings = Call(ctx, base, depth_of_field_memory_make, kDepthOfFieldMethods, kTextDOFGlobals, 0u, 64u);
    const double farAway = Real(k10_124);
    // Everything is sharp so far
    StoreFloat(settings + 20, farAway);
    StoreFloat(settings + 24, farAway);
    Store8(settings, 0);
    // How unsharp things get before and behind the sharp distance, and how fast
    const double two = Real(k2);
    Store32(settings + 28, 0);
    const double zero = Real(kZero);
    // This thread finds them there
    Store32(tls::kDepthOfField + Load32(ctx.r13.u32), settings);
    const double belowZero = Real(kMinus5);
    Store32(settings + 32, 0);
    const double most = Real(k0_95);
    Store8(settings + 1, 0);
    const double sharpPart = Real(k0_7);
    Store32(settings + 36, 0);
    const double eight = Real(k8);
    Store32(settings + 40, 0);
    StoreFloat(settings + 4, most);
    StoreFloat(settings + 8, two);
    StoreFloat(settings + 12, two);
    StoreFloat(settings + 16, sharpPart);
    StoreFloat(settings + 44, zero);
    StoreFloat(settings + 48, zero);
    StoreFloat(settings + 52, belowZero);
    StoreFloat(settings + 56, belowZero);
    StoreFloat(settings + 60, eight);
    return settings;
})

// Switches the special sharpness off for a new map.
H3_REPLACE_INT(8244A560, depth_of_field_initialize_for_new_map, {
    Store8(TlsSlot(ctx, tls::kDepthOfField), 0);
    return ctx.r3.u32;
})

// Makes the part of the memory that a saved game keeps for the sharpness of the picture.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8244A900, depth_of_field_memory_make, {
    constexpr uint32_t kGameStateSetDofGlobals = 0x8244A490;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kDepthOfField, kGameStateSetDofGlobals);
})

// Makes the part of the memory that a saved game keeps for the sharpness of the picture, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(8244A9A0, depth_of_field_memory_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, depth_of_field_memory_make, part, kind, kPlace, size);
})

// Gives back the part of the memory that a saved game keeps for the sharpness of the picture.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(8244A9B8, depth_of_field_memory_clear, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t partNumber = Load32(part + 4);
    Store32(tls::kDepthOfField + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, partNumber);
})

// Sets up the small waves on water: the list of the 128 places, and the buffers of the graphics chip, all still empty.
H3_REPLACE_INT(8244A9E8, water_ripples_initialize, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kTextInteractionRipples = 0x82049FB8, kRipplesMethods = 0x827BBA58;
    constexpr uint32_t kPlaces = 128, kPlaceSize = 40, kMostWaves = 2048, kMostNewWaves = 128, kWaveSize = 128, kCornerKind = 28;
    const uint32_t ripples = Call(ctx, base, water_ripples_memory_make, kRipplesMethods, kTextInteractionRipples, 0u, kPlaces * kPlaceSize);
    Store32(Load32(ctx.r13.u32) + tls::kRipples, ripples);
    // No place has a wave
    for (uint32_t i = 0; i < kPlaces && ripples != 0; ++i)
        Store32(ripples + i * kPlaceSize + 36, kNone);
    // A buffer for all waves, and two for the new ones
    uint32_t areMade = Call(ctx, base, corner_buffer_make, kRippleCorners, kCornerKind, kMostWaves);
    for (uint32_t i = 0; i < 2; ++i)
        areMade &= Call(ctx, base, corner_buffer_make, kRippleBuffers + i * 8, kCornerKind, kMostNewWaves);
    if (!True(areMade))
        return ctx.r3.u32;

    // All waves in the buffers are over: they have no time left. A buffer: {.., +1 (byte) how large an entry is, +2 (2 bytes) how many there
    // are, +4 its memory}
    const double noTime = Real(kNoTime);
    const auto EndAllWaves = [&](uint32_t buffer, uint32_t waves) {
        const auto IsThere = [&] { return Load32(kGraphicsDevice) != 0 && Load16(buffer + 2) != 0; };
        // While a picture is drawn, the memory must be locked first
        const auto MustLock = [&] { return TlsSlot(ctx, tls::kDrawState) != 0; };
        uint32_t memory = 0;
        if (IsThere())
            memory = MustLock() ? Call(ctx, base, graphics_resource_lock_all, Load32(buffer + 4), 0u,
                uint32_t(Load8(buffer + 1)) * Load16(buffer + 2), 0u)
                                : Load32(Load32(buffer + 4) + 24) & ~3u;
        for (uint32_t i = 0; i < waves; ++i)
            StoreFloat(memory + i * kWaveSize + 16, noTime);
        if (IsThere() && MustLock())
            Call(ctx, base, vertex_buffer_unlock_memory, Load32(buffer + 4));
    };
    EndAllWaves(kRippleCorners, kMostWaves);
    Store32(kLineCount, 0);
    for (uint32_t i = 0; i < 2; ++i)
    {
        EndAllWaves(kRippleBuffers + i * 8, kMostNewWaves);
        Store32(kRippleNext + i * 4, 0);  // the next new wave goes to the front
    }
    return ctx.r3.u32;
})

// Gives the small waves on water and their buffers back.
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8244AC48, water_ripples_dispose, {
    constexpr uint32_t kRippleBytes = 40, kRipples = 128, kFirstNewBufferMemory = 0x82825D54;
    GuestFrame frame(ctx, base, 32);
    // No place has a wave any more
    if (const uint32_t ripples = TlsSlot(ctx, tls::kRipples); ripples != 0)
        for (uint32_t i = 0; i < kRipples; ++i)
            Store32(ripples + 36 + i * kRippleBytes, kNone);
    // The buffer for all waves, and the two for the new ones {.., the memory}
    const auto GiveBack = [&](uint32_t bufferAt) {
        const uint32_t buffer = Load32(bufferAt);
        return buffer != 0 ? Call(ctx, base, D3DResource_Release, buffer) : 0;
    };
    GiveBack(kRippleMemory);
    GiveBack(kFirstNewBufferMemory);
    return GiveBack(kFirstNewBufferMemory + 8);
})

// Forgets all small waves on water of the last map.
//   Out: r3 as it came
H3_REPLACE_INT(8244AD40, water_ripples_dispose_from_old_map, {
    constexpr uint32_t kRippleBytes = 40, kRipples = 128;
    if (const uint32_t ripples = TlsSlot(ctx, tls::kRipples); ripples != 0)
        for (uint32_t i = 0; i < kRipples; ++i)
            Store32(ripples + 36 + i * kRippleBytes, kNone);
    return ctx.r3.u32;
})

// Makes the part of the memory that a saved game keeps for the small waves on water.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8244C8F0, water_ripples_memory_make, {
    constexpr uint32_t kGameStateSetInteractionRipples = 0x8244A9D8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kRipples, kGameStateSetInteractionRipples);
})

// Makes the part of the memory that a saved game keeps for the small waves on water, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(8244C990, water_ripples_memory_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, water_ripples_memory_make, part, kind, kPlace, size);
})

// Gives back the part of the memory that a saved game keeps for the small waves on water.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(8244C9A8, water_ripples_memory_clear, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t partNumber = Load32(part + 4);
    Store32(tls::kRipples + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, partNumber);
})

// Sets up the camera whose picture is shown on a texture in the world.
H3_REPLACE_INT(8244D200, render_textures_initialize, {
    constexpr uint32_t kTextRenderTextureGlobals = 0x82049FD4, kPlace = 0x827BBA74;
    GuestFrame frame(ctx, base, 16);
    const uint32_t settings = Call(ctx, base, render_textures_memory_make, kPlace, kTextRenderTextureGlobals, 0u, 104u);
    Store32(tls::kTextureCamera + Load32(ctx.r13.u32), settings);
    return settings;
})

// Sets the camera whose picture is shown on a texture back to the usual values: off, 384 by 384 dots.
H3_REPLACE_INT(8244D248, render_textures_initialize_for_new_map, {
    constexpr uint32_t k1_7777778 = 0x8202588C;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // Everything 0 first
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kTextureCamera), 0u, 104u);
    const double zero = Real(kZero);
    Store8(TlsSlot(ctx, tls::kTextureCamera), 0);
    const double wholeOne = Real(kOne);
    Store8(TlsSlot(ctx, tls::kTextureCamera) + 1, 0);
    Store8(TlsSlot(ctx, tls::kTextureCamera) + 2, 0);
    // Not fixed to an object, no place on it
    Store32(TlsSlot(ctx, tls::kTextureCamera) + 4, 0);
    Store32(TlsSlot(ctx, tls::kTextureCamera) + 8, 1);
    Store32(TlsSlot(ctx, tls::kTextureCamera) + 12, 1);
    Store32(TlsSlot(ctx, tls::kTextureCamera) + 16, 0);
    Store32(TlsSlot(ctx, tls::kTextureCamera) + 20, 0);
    Store32(TlsSlot(ctx, tls::kTextureCamera) + 24, 1);
    // Where it is and where it looks: along x, and z is up
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 28, zero);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 32, zero);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 36, zero);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 40, zero);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 44, zero);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 48, zero);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 52, wholeOne);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 56, zero);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 60, zero);
    // How much it sees, and the size of its picture
    const double wide = Real(k1_7777778);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 88, wholeOne);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 92, wide);
    Store32(TlsSlot(ctx, tls::kTextureCamera) + 96, 384);
    Store32(TlsSlot(ctx, tls::kTextureCamera) + 100, 384);
    return TlsSlot(ctx, tls::kTextureCamera);
})

// Fixes the camera whose picture is shown on a texture to a place on an object; switches it off if there is no such place.
//   In:  r3 object
//        r4 marker: the name of the place
H3_REPLACE_INT(8244D3C8, texture_camera_set_object_marker, {
    const double fieldOfView = ctx.f1.f64;
    const uint32_t object = ctx.r3.u32, marker = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    uint32_t last = object;
    if (object != kNone)
    {
        const uint32_t objectEntry = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
        last = objectEntry;
        if (objectEntry != 0)
        {
            const uint32_t markerCount = Call(ctx, base, object_markers_get, object, marker, frame.Address(0), 1u, 0u);
            // The object has such a place: on
            if (int16_t(markerCount) != 0)
            {
                const double zero = Real(kZero);
                Store8(TlsSlot(ctx, tls::kTextureCamera), 1);
                Store32(TlsSlot(ctx, tls::kTextureCamera) + 8, 0);
                Store32(TlsSlot(ctx, tls::kTextureCamera) + 12, 1);
                Store32(TlsSlot(ctx, tls::kTextureCamera) + 16, 1);
                Store32(TlsSlot(ctx, tls::kTextureCamera) + 20, 0);
                // The object, the place on it, and no distance from there
                Store32(TlsSlot(ctx, tls::kTextureCamera) + 28, object);
                Store32(TlsSlot(ctx, tls::kTextureCamera) + 32, marker);
                StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 40, zero);
                StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 44, zero);
                StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 48, zero);
                ctx.f1.f64 = fieldOfView;
                Call(ctx, base, texture_camera_set_field_of_view);
                return markerCount;
            }
            last = markerCount;
        }
    }
    // No such object or place: off
    Store8(TlsSlot(ctx, tls::kTextureCamera), 0);
    Store8(TlsSlot(ctx, tls::kTextureCamera) + 1, 0);
    return last;
})

// Makes the part of the memory that a saved game keeps for the camera whose picture is shown on a texture.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8244D548, render_textures_memory_make, {
    constexpr uint32_t kGameStateSetRenderTextureGlobals = 0x8244D1F0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kTextureCamera, kGameStateSetRenderTextureGlobals);
})

// Makes the part of the memory that a saved game keeps for the camera whose picture is shown on a texture, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(8244D5E8, render_textures_memory_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, render_textures_memory_make, part, kind, kPlace, size);
})

// Gives back the part of the memory that a saved game keeps for the camera whose picture is shown on a texture.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(8244D600, render_textures_memory_clear, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t partNumber = Load32(part + 4);
    Store32(tls::kTextureCamera + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, partNumber);
})

// Sets up the brightness that scripts can give to the picture.
H3_REPLACE_INT(8244D630, scripted_exposure_initialize, {
    constexpr uint32_t kTextScriptedExposureGlobals = 0x8204A018, kPlace = 0x827BBA80;
    GuestFrame frame(ctx, base, 16);
    const uint32_t settings = Call(ctx, base, scripted_exposure_memory_make, kPlace, kTextScriptedExposureGlobals, 0u, 52u);
    Store32(tls::kScriptedExposure + Load32(ctx.r13.u32), settings);
    return settings;
})

// Sets the brightness that scripts can give to the picture back to the usual values.
H3_REPLACE_INT(8244D678, scripted_exposure_initialize_for_new_map, {
    ppc::FlushModeOff flushModeOff(ctx);
    // Nothing is changed at the beginning
    const double zero = Real(kZero);
    const double wholeOne = Real(kOne);
    Store32(TlsSlot(ctx, tls::kScriptedExposure), 0);
    // As bright as usual
    StoreFloat(TlsSlot(ctx, tls::kScriptedExposure) + 4, wholeOne);
    StoreFloat(TlsSlot(ctx, tls::kScriptedExposure) + 8, zero);
    StoreFloat(TlsSlot(ctx, tls::kScriptedExposure) + 12, zero);
    StoreFloat(TlsSlot(ctx, tls::kScriptedExposure) + 16, zero);
    StoreFloat(TlsSlot(ctx, tls::kScriptedExposure) + 20, zero);
    StoreFloat(TlsSlot(ctx, tls::kScriptedExposure) + 24, zero);
    StoreFloat(TlsSlot(ctx, tls::kScriptedExposure) + 28, zero);
    StoreFloat(TlsSlot(ctx, tls::kScriptedExposure) + 32, zero);
    // No change is on its way
    Store32(TlsSlot(ctx, tls::kScriptedExposure) + 36, 0);
    Store32(TlsSlot(ctx, tls::kScriptedExposure) + 40, 0);
    Store32(TlsSlot(ctx, tls::kScriptedExposure) + 44, 0);
    Store32(TlsSlot(ctx, tls::kScriptedExposure) + 48, 0);
    return ctx.r3.u32;
})

// Fills in the usual settings for how the camera sees the world: exposure, bloom (glow), bling (rays around lights) and self-shining things.
//   In:  r3 settings: filled in here, 228 bytes
H3_REPLACE_INT(8244D958, camera_effects_set_usual, {
    constexpr uint32_t k0_05 = 0x82022838, k10 = 0x82022850, k0_1 = 0x82022DBC, k2 = 0x820242D8, k1_5 = 0x82026484,
        k0_06 = 0x820265D0, k0_15 = 0x8202B10C, k0_01 = 0x820334A8, k0_2 = 0x8203385C, k0_25 = 0x82033BC0,
        k6 = 0x820397E4, k45 = 0x820586DC, k250 = 0x820586E0, kMinus6 = 0x820586E4;
    const uint32_t settings = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The same layout as the data of the kind "camera effects" (camera_fx_settings_block in tags/generated/tag_layouts.h): each setting
    // begins with 16 bits of switches (1 = use the value), then come the value, how much it may change at once, and how fast it changes
    // Exposure: how long the picture is lit, with its lowest and highest value, and the brightness that is aimed at
    Store16(settings, 7);
    const double twentieth = Real(k0_05);
    StoreFloat(settings + 16, Real(kMinus6));
    StoreFloat(settings + 8, twentieth);
    StoreFloat(settings + 12, twentieth);
    const double zero = Real(kZero);
    StoreFloat(settings + 4, zero);
    const double fifteenHundredths = Real(k0_15);
    const double oneAndHalf = Real(k1_5);
    StoreFloat(settings + 20, Real(k6));
    StoreFloat(settings + 28, Real(kHalf));
    // How much the exposure follows the brightness of the picture, and how far the glow is taken out of that
    Store16(settings + 32, 1);
    StoreFloat(settings + 36, zero);
    Store16(settings + 40, 1);
    const double wholeOne = Real(kOne);
    StoreFloat(settings + 44, wholeOne);
    Store16(settings + 48, 1);
    // Bloom, the glow around bright things: from which brightness on it begins
    StoreFloat(settings + 52, oneAndHalf);
    StoreFloat(settings + 60, fifteenHundredths);
    const double tenth = Real(k0_1);
    StoreFloat(settings + 56, tenth);
    // The bloom that everything has, bright or not
    Store16(settings + 64, 1);
    StoreFloat(settings + 76, fifteenHundredths);
    const double twoHundredFifty = Real(k250);
    const double hundredth = Real(k0_01);
    StoreFloat(settings + 68, Real(k0_06));
    StoreFloat(settings + 72, hundredth);
    Store16(settings + 80, 1);
    const double quarter = Real(k0_25);
    // How strong the bloom is
    StoreFloat(settings + 84, wholeOne);
    StoreFloat(settings + 88, twentieth);
    StoreFloat(settings + 92, quarter);
    Store16(settings + 96, 1);
    const double fortyFive = Real(k45);
    // The color of the wide glow ..
    StoreFloat(settings + 100, wholeOne);
    StoreFloat(settings + 104, wholeOne);
    StoreFloat(settings + 108, wholeOne);
    Store16(settings + 112, 1);
    // .. of the middle one and of the narrow one: all white
    StoreFloat(settings + 116, wholeOne);
    StoreFloat(settings + 120, wholeOne);
    StoreFloat(settings + 124, wholeOne);
    Store16(settings + 128, 1);
    StoreFloat(settings + 132, wholeOne);
    StoreFloat(settings + 136, wholeOne);
    StoreFloat(settings + 140, wholeOne);
    Store16(settings + 144, 1);
    // Bling, the rays that go out from very bright points: how strong they are
    StoreFloat(settings + 148, wholeOne);
    StoreFloat(settings + 152, twentieth);
    StoreFloat(settings + 156, quarter);
    Store16(settings + 160, 1);
    const double two = Real(k2);
    // How long they are
    StoreFloat(settings + 164, twoHundredFifty);
    StoreFloat(settings + 168, two);
    StoreFloat(settings + 172, quarter);
    Store16(settings + 176, 1);
    const double ten = Real(k10);
    // By which angle they are turned: 45 degrees
    StoreFloat(settings + 180, fortyFive);
    StoreFloat(settings + 184, ten);
    StoreFloat(settings + 188, tenth);
    // How many of them: 3
    Store16(settings + 194, 3);
    Store16(settings + 192, 1);
    const double fifth = Real(k0_2);
    // Things that shine by themselves: how bright they shall be in the picture, and a factor for that
    StoreFloat(settings + 200, zero);
    Store16(settings + 196, 1);
    StoreFloat(settings + 204, twentieth);
    StoreFloat(settings + 208, fifth);
    Store16(settings + 212, 1);
    StoreFloat(settings + 216, wholeOne);
    StoreFloat(settings + 220, twentieth);
    StoreFloat(settings + 224, tenth);
    return ctx.r3.u32;
})

// Makes the part of the memory that a saved game keeps for the brightness that scripts give to the picture.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8244DC90, scripted_exposure_memory_make, {
    constexpr uint32_t kGameStateSetScriptedExposureGlobals = 0x8244D620;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kScriptedExposure, kGameStateSetScriptedExposureGlobals);
})

// Makes the part of the memory that a saved game keeps for the brightness that scripts give to the picture, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(8244DD30, scripted_exposure_memory_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, scripted_exposure_memory_make, part, kind, kPlace, size);
})
