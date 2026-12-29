// Functions around drawing: the renderer's own pictures (surfaces), buffers of corners, textures, materials, decals and text; and a few
// calculations with places and directions.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82098C90, game_pow);  // pow: f1 to the power of f2
H3_GAME_FUNCTION(8209BB38, place_get_cluster);  // finds the part of the level that a place is in
H3_GAME_FUNCTION(8210FD50, quaternion_normalize);
H3_GAME_FUNCTION(82145ED8, rasterizer_wait_for_fence);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);  // gets a surface ready
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(8215C670, cluster_point_update);
H3_GAME_FUNCTION(82161398, texture_locate_image);
H3_GAME_FUNCTION(82164458, object_get_node_mask_first);
H3_GAME_FUNCTION(821644B8, render_object_part_add);
H3_GAME_FUNCTION(821655F0, sky_settings_add);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167A60, device_set_texture);
H3_GAME_FUNCTION(82167FB8, device_set_high_precision_blend_0);
H3_GAME_FUNCTION(82168060, device_set_high_precision_blend_1);  // .. 1
H3_GAME_FUNCTION(82168108, device_set_high_precision_blend_2);  // .. 2
H3_GAME_FUNCTION(821681B0, device_set_high_precision_blend_3);  // .. 3
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(82168E10, device_clear_part_or_all);
H3_GAME_FUNCTION(8216CE38, picture_form_can_mix);  // may the chip read this kind of points as a texture?
H3_GAME_FUNCTION(8216D528, stencil_choose_way);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(82170AA8, draw_group_pieces);
H3_GAME_FUNCTION(821710C8, device_begin_corners);
H3_GAME_FUNCTION(82172D18, command_memory_get);
H3_GAME_FUNCTION(821732D8, device_set_texture_from);
H3_GAME_FUNCTION(82174DD8, device_draw_listed_vertices);
H3_GAME_FUNCTION(82175898, matrix4x3_to_float4x3_transposed);
H3_GAME_FUNCTION(8217C170, object_place_flat_picture);
H3_GAME_FUNCTION(8217D318, visible_add_own_object);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(82185FF0, bitmap_reference_get_image_texture);
H3_GAME_FUNCTION(82189688, font_get);
H3_GAME_FUNCTION(82189A68, text_parse_all);
H3_GAME_FUNCTION(82189C10, text_draw_parsed);
H3_GAME_FUNCTION(82189CA0, text_drawing_initialize);
H3_GAME_FUNCTION(82189D60, text_read_next);
H3_GAME_FUNCTION(8218A3B0, text_measure);
H3_GAME_FUNCTION(8218FF60, screen_area_draw_color);
H3_GAME_FUNCTION(821929C8, device_begin_pieces);
H3_GAME_FUNCTION(821D5CF0, listeners_call_all);
H3_GAME_FUNCTION(821EBD10, big_memory_get);
H3_GAME_FUNCTION(82230668, decal_draw);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(82447C70, table2d_get_element);
H3_GAME_FUNCTION(824E43E8, hud_animation_position_get);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;


    // Gets one of the renderer's own pictures ready, and gives where its description is
    uint32_t SurfaceDescription(PPCContext& ctx, uint8_t* base, uint32_t which)
    {
        GuestFrame frame(ctx, base, 16);
        return Call(ctx, base, drawing_table_find_entry, kDrawTargets + which * 80, which);
    }

    // The resources (corners of models, pictures) that are loaded now, as this thread sees them: {.., +4 their names, .., +12 their
    // entries, .., +20 their numbers}
    uint32_t LoadedResources(const PPCContext& ctx)
    {
        return Load32(Load32(Load32(kResourceStore + 8) + 0x2B074) + TlsSlot(ctx, tls::kThreadIndex) * 4);
    }

    // The bit of one of the chip's textures among those that have changed
    Whole TextureBit(uint32_t sampler)
    {
        const uint32_t by = (sampler + 32) & 127;
        return Whole{ by > 63 ? 0 : uint64_t(1) << 63 >> by };
    }

    // Sets for all four pictures that are drawn into whether mixing colors is done with 16 bits
    uint32_t SetPrecision(PPCContext& ctx, uint8_t* base, uint32_t isHigh)
    {
        GuestFrame frame(ctx, base, 16);
        Call(ctx, base, device_set_high_precision_blend_0, Load32(kDevice), isHigh);
        Call(ctx, base, device_set_high_precision_blend_1, Load32(kDevice), isHigh);
        Call(ctx, base, device_set_high_precision_blend_2, Load32(kDevice), isHigh);
        return Call(ctx, base, device_set_high_precision_blend_3, Load32(kDevice), isHigh);
    }
}

// Looks whether an object has come nearer to another point where the light of the level was measured. Only when the last change is over.
//   In:  r3 its state {.., +12 how far the last change is, 0 to 1}; r4 the place
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8215C608, cluster_point_update_when_done, {
    constexpr uint32_t kStep = 0x82022DBC;  // 0.1
    const uint32_t state = ctx.r3.u32, place = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    if (Real(state + 12) < Real(kOne))
        return 0;
    GuestFrame frame(ctx, base, 48);
    const uint32_t cluster = Call(ctx, base, place_get_cluster, place);
    Store16(frame.Address(0), cluster);
    // The upper byte is the part of the level: 255 = outside
    if ((cluster >> 8 & 0xFF) != 255)
    {
        ctx.f1.f64 = Real(kStep);
        Call(ctx, base, cluster_point_update, state, cluster, place);
    }
    return 0;
})

// Gives the graphics chip's buffer with the corners of a model.
//   In:  r3 the model's data {.., +124 its number among the loaded resources}; r4 which of its buffers
//   Out: r3 = the buffer
// (name unconfirmed)
H3_REPLACE_INT(8215EB80, geometry_get_vertex_buffer, {
    const uint32_t entry = Load32(Load32(LoadedResources(ctx) + 12) + (Load32(ctx.r3.u32 + 124) & 0xFFFF) * 4);
    return Load32(Load32(entry + 28) + ctx.r4.u32 * 12 + 4);
})

// The same for its buffers that say in which order the corners are connected.
//   In:  r3 the model's data; r4 which of its buffers
//   Out: r3 = the buffer
// (name unconfirmed)
H3_REPLACE_INT(8215EC70, geometry_get_index_buffer, {
    const uint32_t entry = Load32(Load32(LoadedResources(ctx) + 12) + (Load32(ctx.r3.u32 + 124) & 0xFFFF) * 4);
    return Load32(Load32(entry + 40) + ctx.r4.u32 * 12 + 4);
})

// Gives a loaded resource, if it is loaded now.
//   In:  r3 the address of its number, or of -1
//   Out: r3 = its entry, or 0
// (name unconfirmed)
H3_REPLACE_INT(8215FE58, resource_get_if_loaded, {
    const uint32_t number = Load32(ctx.r3.u32), resources = LoadedResources(ctx);
    if (number == kNone || Load32(Load32(resources + 20) + (number & 0xFFFF) * 4) == kNone)
        return 0;
    return Load32(Load32(resources + 12) + (number & 0xFFFF) * 4);
})

// Are all resources of a list still the ones that were meant? (Others may have taken their place in memory)
//   In:  r3 the list of their names, 64 bits each; r4 how many
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(821718E0, resources_are_all_loaded, {
    const uint32_t names = ctx.r3.u32, loaded = LoadedResources(ctx);
    for (int32_t i = 0; i < int32_t(ctx.r4.u32); ++i)
    {
        // A part of the name says at which place it must be
        const uint64_t name = Load64(names + uint32_t(i) * 8);
        if (Load64(Load32(loaded + 4) + uint32_t(name >> 15 & 0x7FFF) * 8) != name)
            return 0;
    }
    return 1;
})

// What kind of resource of the graphics chip is this?
//   In:  r3 its description {the lowest four bits: the kind, .., +24, +32, +48 settings}
//   Out: r3 = the kind; 16 and more for those that need a second look: 16 a surface of a flat texture, 17 a texture with depth, 18 a cube,
//        19 several flat ones, 20 a line
// (name unconfirmed)
H3_REPLACE_INT(82160D08, resource_get_kind, {
    constexpr uint32_t kTexture = 3, kSurface = 4;
    const uint32_t resource = ctx.r3.u32, word = Load32(resource), kind = word & 15;
    // Textures: how many directions they have is in another word
    if (kind == kTexture)
        switch (Load32(resource + 48) >> 9 & 3)
        {
        case 3:
            return 18;
        case 2:
            return 17;
        case 0:
            return 20;
        default:
            return (Load32(resource + 32) & 0x400) != 0 ? 19 : kind;
        }
    // A surface: does it belong to a texture?
    if (kind == kSurface && (word & 0x40000000) != 0 && (Load32(Load32(resource + 24) + 48) & 0x600) == 0x400)
        return 16;
    return kind;
})

// Gives where one image of a texture begins, counted from the start of the texture's memory.
//   In:  r3 the texture's description (52 bytes); r4 which image; r5 which of its smaller copies
//   Out: r3 = how many bytes from the start
// (name unconfirmed)
H3_REPLACE_INT(821612F8, texture_get_image_offset, {
    const uint32_t image = ctx.r4.u32, level = ctx.r5.u32, from = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144);
    // Take a copy whose memory begins at 0, so that the address is the wanted number. The other answers aren't needed
    const uint32_t texture = frame.Address(64), answer = frame.Address(32);
    Call(ctx, base, memory_copy, texture, from, 52u);
    Store32(texture + 32, Load32(texture + 32) & 0xFFF);
    Store32(texture + 48, Load32(texture + 48) & 0xFFF);
    Store32(frame.Address(20), answer);
    Store32(frame.Address(12), answer + 4);
    Store32(frame.Address(4), answer + 8);
    Call(ctx, base, texture_locate_image, texture, image, level, answer + 28, answer + 24, answer + 20, answer + 16, answer + 12);
    return Load32(answer);
})

// Adds the parts of an object that belong to its model's second list of pieces to what is drawn.
//   In:  r3 the object's draw record; r4 {.., +4 the model, .., +76 the object}; r5 bits for the parts
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821643B8, render_object_add_extra_parts, {
    const uint32_t record = ctx.r3.u32, drawn = ctx.r4.u32, bits = ctx.r5.u32;
    const uint32_t model = TagData(Load32(drawn + 4)), piece = Load32(model + 28);
    if (piece == kNone || int32_t(Load32(model + 32)) <= 0)
        return record;
    GuestFrame frame(ctx, base, 32);
    const uint32_t mask = frame.Address(0), hasMask = Call(ctx, base, object_get_node_mask_first, Load32(drawn + 76), mask);
    if (!True(hasMask))
        return hasMask;
    // Only the parts whose bones are shown
    return Call(ctx, base, render_object_part_add, record, drawn, Load32(mask), piece, kNone, kNone, kNone, bits | 8);
})

// How bright is the picture now, while a film of the game or a menu fades it in or out?
//   Out: f1 = 0 to 1; 1 when there is no such animation
// (name unconfirmed)
H3_REPLACE_FLOAT(82166568, screen_get_fade, {
    const uint32_t fade = TlsSlot(ctx, tls::kCortanaEffect), tag = Load32(fade);
    if (tag == kNone)
        return Real(kOne);
    const uint32_t data = TagData(tag);
    if (Load32(data + 80) == 0 || Load32(data + 84) == 0 || Load32(Load32(data + 84) + 48) == 0)
        return Real(kOne);
    GuestFrame frame(ctx, base, 32);
    // Where the animation is after this time
    const uint32_t value = frame.Address(0), ignored = frame.Address(8);
    Call(ctx, base, hud_animation_position_get, Load32(Load32(data + 84) + 52), Load32(fade + 8), value, ignored, ignored);
    return Real(value);
})

// From now on colors are mixed with 16 bits in all four pictures that are drawn into. Better for light, but slower.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82167F60, device_set_high_precision_blend_all, { return SetPrecision(ctx, base, 1); })

// Back to the usual, faster way.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216DC58, device_set_low_precision_blend_all, { return SetPrecision(ctx, base, 0); })

// Fills the picture that is drawn into with one color, and the depths with one number.
//   In:  r3 bits: what of it; r4 the color (four numbers); f1 the depth, 0 near to 1 far; r6 a third number
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82168D98, view_clear_colors_and_depth, {
    const uint32_t what = ctx.r3.u32, color = ctx.r4.u32, stencil = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t copy = frame.Address(0);
    if (Load8(kDepthIsReversed) != 0)
        ctx.f1.f64 = Single(Real(kOne) - ctx.f1.f64);
    Copy(copy, color, 16);
    return Call(ctx, base, device_clear_part_or_all, Load32(kDevice), what, 0u, copy, 0u, stencil);
})

// On the console this makes sure that the graphics chip sees what the processor has written into a piece of memory. Here both use the same
// memory, so there is nothing to do.
//   In:  r3 from; r4 to
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8216B9C8, memory_make_visible_to_chip, { return ctx.r3.u32; })

// How bright must the picture be made, as an eye that gets used to dark and bright rooms?
//   In:  r3 the view {.., +12 the usual step, .., +264 one more}
//   Out: f1 = the factor. Each step of 1 doubles it
// (name unconfirmed)
H3_REPLACE_FLOAT(8216BCE0, view_get_exposure, {
    constexpr uint32_t kFactor = 0x82737658, kLast = 0x82000C3C;
    const uint32_t view = ctx.r3.u32, script = TlsSlot(ctx, tls::kScriptedExposure);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // A script can choose how bright it is: the part (0 to 1) tells how much the script counts
    const double part = Real(script + 12);
    double steps = Single(Single(Real(kOne) - part) * Real(view + 12) + Single(Real(script + 16) * part));
    steps = Single(Single(steps + Real(script + 8)) + Real(view + 264));
    ctx.f1.f64 = 2.0;
    ctx.f2.f64 = Single(steps + Real(kExtraExposure));
    Call(ctx, base, game_pow);
    return Single(Single(Real(kFactor) * Single(ctx.f1.f64)) * Real(kLast));
})

// Adds up all settings for the sky and the air that the level has, each as strong as it counts now.
//   In:  r3 passed on; r4 the sum
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216C730, sky_settings_add_all, {
    constexpr uint32_t kSize = 164;  // slot: {.., +1 (byte) switched on}
    const uint32_t first = ctx.r3.u32, sum = ctx.r4.u32;
    uint32_t result = first;
    // Switched off, or the level has none
    if (Load8(TlsSlot(ctx, tls::kRasterizerGameStates) + 1) == 0)
        return result;
    const uint32_t tag = Load32(Load32(kScenario) + 1756);
    if (tag == kNone)
        return result;
    const uint32_t data = TagData(tag);
    if (data == 0)
        return result;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    for (int32_t i = 0; i < int32_t(Load32(data + 52)); ++i)
    {
        const uint32_t settings = Load32(data + 56) + uint32_t(i) * kSize;
        // How strong it is now
        ctx.f1.f64 = Real(settings + 156);
        result = Call(ctx, base, sky_settings_add, first, settings, sum);
    }
    return result;
})

// From now on the scene is drawn into the picture for bent light (heat, water, camouflage).
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216CD20, distortion_target_begin, {
    constexpr uint32_t kSceneDepth = 3, kDistortion = 13;  // surfaces
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, depth_target_choose, kSceneDepth);
    Call(ctx, base, render_target_choose, 0u, kDistortion);
    Call(ctx, base, render_target_choose, 1u, 0u);
    Call(ctx, base, render_target_choose, 2u, 0u);
    return Call(ctx, base, render_target_choose, 3u, 0u);
})

// What does the graphics chip do right now?
//   In:  r3 the device {.., +10940 (byte) bits, .., +13500 not 0: one more thing}
//   Out: r3 = four bits
// (name unconfirmed)
H3_REPLACE_INT(8216CD78, device_get_activity, {
    const uint32_t bits = Load8(ctx.r3.u32 + 10940);
    return (bits >> 5 & 1) | (bits >> 6 & 1) << 1 | (bits >> 1 & 1) << 2 | (Load32(ctx.r3.u32 + 13500) != 0 ? 8 : 0);
})

// Can the graphics chip draw with these three kinds of points together: the screen's, the picture's and the depth's?
//   In:  r4 which kind of chip (must be 1); r5 the screen's; r6 the picture's; r7 the depth's
//   Out: r3 = 0 if so, else Direct3D's number for the error
// (name unconfirmed)
H3_REPLACE_INT(8216CDC0, device_check_formats, {
    constexpr uint32_t kInvalidCall = 0x8876086C, kNotAvailable = 0x8876086B;
    constexpr uint32_t kDepth24 = 22, kDepth24Real = 23;  // whole numbers, or fractions
    const uint32_t screen = ctx.r5.u32, picture = ctx.r6.u32, depth = ctx.r7.u32 & 63;
    if (ctx.r4.u32 != 1)
        return kNotAvailable;
    GuestFrame frame(ctx, base, 16);
    if (Call(ctx, base, picture_form_can_mix, screen) == 0 || Call(ctx, base, picture_form_can_mix, picture) == 0)
        return kInvalidCall;
    return depth == kDepth24 || depth == kDepth24Real ? 0 : kInvalidCall;
})

// Is the picture drawn in several pieces now, because all of it doesn't fit into the chip's own memory?
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8216D1C0, renderer_draws_in_pieces, {
    constexpr uint32_t kPieces = 0x82025508;  // how many pieces, for each part and mode (152 bytes each)
    if (Load32(kTargetsShare) != 0)
        return 0;
    const int32_t least = Load8(kDrawsWhole) == 0 ? 1 : 0;
    return int32_t(Load32(kPieces + (Load32(kSmoothingKind) * 6 + Load32(kPieceLayout)) * 152)) > least ? 1 : 0;
})

// How wide is one of the renderer's own pictures?
//   In:  r3 which one (surfaces::)
//   Out: r3 = how many points
// (name unconfirmed)
H3_REPLACE_INT(8216D238, surface_get_size_at_68, { return Load32(SurfaceDescription(ctx, base, ctx.r3.u32) + 68); })

// And how high?
//   In:  r3 which one (surfaces::)
//   Out: r3 = how many points
// (name unconfirmed)
H3_REPLACE_INT(8216D278, surface_get_size_at_72, { return Load32(SurfaceDescription(ctx, base, ctx.r3.u32) + 72); })

// By how much are the colors smaller in the picture that is drawn into, so that bright light fits in?
//   In:  r3 which of the four pictures that are drawn into
//   Out: f1 = 1, 1/2, 1/4 ..
// (name unconfirmed)
H3_REPLACE_FLOAT(8216EF90, render_target_get_scale, {
    const uint32_t surface = SurfaceDescription(ctx, base, Load32(kColorTargets + ctx.r3.u32 * 4)), by = Load32(surface + 104);
    const int32_t factor = (by & 63) > 31 ? 0 : int32_t(1u << (by & 63));
    return Single(Real(kOne) / Single(double(factor)));
})

// Is one of the renderer's own pictures in use now?
//   In:  r3 which one (surfaces::)
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8217F900, surface_is_used, {
    const int32_t bit = int32_t(Load32(SurfaceDescription(ctx, base, ctx.r3.u32) + 132));
    return Load32(kTargetsInUse + uint32_t(bit >> 5) * 4) >> (bit & 31) & 1;
})

// Chooses an image of a bitmap as one of the textures that shaders read from.
//   In:  r3 which of the places; r4 the bitmap's tag; r5 which image
//   Out: r3 = 1, or 0 when it isn't loaded
// (name unconfirmed)
H3_REPLACE_INT(8216FF90, device_choose_bitmap, {
    const uint32_t place = ctx.r3.u32, bitmap = ctx.r4.u32, image = ctx.r5.u32;
    // (nothing to choose)
    if (bitmap == kNone || image == kNone)
        return 0;
    GuestFrame frame(ctx, base, 32);
    const uint32_t texture = frame.Address(0);
    // Is its picture in memory?
    Store32(texture, kNone);
    if (!True(Call(ctx, base, bitmap_get_image_texture, bitmap, image, texture, frame.Address(4), 0u)))
        return 0;
    Call(ctx, base, device_choose_texture, place, texture);
    return 1;
})

// Draws the pieces of all groups that were added since the last view began.
//   In:  r3 how to draw; r4 bits: which pieces
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82170A18, draw_groups_of_view, {
    const uint32_t how = ctx.r3.u32, which = ctx.r4.u32, groups = TlsSlot(ctx, tls::kRenderObject);
    uint32_t result = how;
    GuestFrame frame(ctx, base, 48);
    for (int32_t i = int32_t(Load32(groups + (Load32(groups + 0x3C00C) + 61444) * 4)); i < int32_t(Load32(groups + 16384)); ++i)
        result = Call(ctx, base, draw_group_pieces, uint32_t(i), how, which, 0u);
    return Load8(kKeepsStates) == 0 ? Call(ctx, base, stencil_choose_way, 0u) : result;
})

// Makes sure that there is room for more commands to the graphics chip.
//   In:  r3 the device {.., +48 where the next command goes, +52 the end}; r4 how many words
//   Out: r3 = where they go, or 0
// (name unconfirmed)
H3_REPLACE_INT(82171168, device_make_room, {
    const uint32_t device = ctx.r3.u32, words = ctx.r4.u32;
    const auto Fits = [&] { return Load32(device + 48) + words * 4 <= Load32(device + 52); };
    if (!Fits())
    {
        // Send what is there. If that isn't enough, get more memory
        GuestFrame frame(ctx, base, 32);
        Call(ctx, base, device_begin_command_part, device);
        if (!Fits() && Call(ctx, base, command_memory_get, device, words) == 0)
            return 0;
    }
    return Load32(device + 48);
})

// Gives an image of a bitmap to the graphics chip as a texture; none when it isn't loaded.
//   In:  r3 the device; r4 where to put its entry in the table of loaded things, or 0; r5 which of the chip's 26 places; r6 the bitmap's
//        tag; r7 which image
//   Out: r3 = 1 when it is loaded, else 0
// (name unconfirmed)
H3_REPLACE_INT(82173228, device_set_bitmap, {
    const uint32_t device = ctx.r3.u32, entryTo = ctx.r4.u32, place = ctx.r5.u32, bitmap = ctx.r6.u32, image = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    if (bitmap != kNone && image != kNone)
    {
        const uint32_t texture = frame.Address(0);
        Store32(texture, kNone);
        if (True(Call(ctx, base, bitmap_get_image_texture, bitmap, image, texture, frame.Address(4), entryTo)))
        {
            Call(ctx, base, device_set_texture_from, device, place, texture);
            return 1;
        }
    }
    // Nothing to choose: this place stays empty
    Call(ctx, base, device_set_texture, device, place, 0u, TextureBit(place));
    return 0;
})

// Sets a texture whose address is somewhere in memory.
//   In:  r3 the device; r4 which of the chip's 26 places; r5 where its address is; 0 and -1 there mean none
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821732D8, device_set_texture_from, {
    const uint32_t texture = Load32(ctx.r5.u32);
    return Call(ctx, base, device_set_texture, ctx.r3.u32, ctx.r4.u32, texture == kNone ? 0 : texture, TextureBit(ctx.r4.u32));
})

// Gives the small program that moves the corners of a material, for one kind of corners and one way to draw.
//   In:  r3 the material {.., +12 its shader's tag, .., +44 its own tag}; r4 which kind of corners; r5 which way to draw
//   Out: r3 = the program (80 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(82174A28, material_get_vertex_program, {
    const uint32_t material = ctx.r3.u32, corners = ctx.r4.u32, way = ctx.r5.u32;
    // {.., +4 for each kind of corners a list with 16 bytes for each way, .., +20 the programs}
    const uint32_t programs = TagData(Load32(TagData(Load32(material + 12)) + 80));
    const uint32_t entry = Load32(Load32(programs + 4) + corners * 12 + 4) + way * 16, own = Load32(entry + 12);
    if (own != kNone)
        return Load32(programs + 20) + own * 80;
    // The shader has none of its own: take the one that all materials share
    const uint32_t definition = TagData(Load32(Load32(material + 44) + 12));
    return Call(ctx, base, table2d_get_element, TagData(Load32(definition + 12)), corners, way);
})

// Draws corners in the order of a list.
//   In:  r3 the list {(byte) which shape they form, .., +4 the chip's buffer}; r4 is added to each number; r6 where in the list to begin;
//        r7 how many
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82174D38, draw_listed_corners, {
    constexpr uint32_t kChipShapes = 0x827372D8, kCorners = 0x82001D00;  // see draw_shapes
    constexpr uint32_t kStrip = 5;  // each corner makes a triangle with the two before
    const uint32_t list = ctx.r3.u32, toAdd = ctx.r4.u32, first = ctx.r6.u32;
    const int32_t count = int32_t(ctx.r7.u32), triangles = Load8(list) == kStrip ? count - 2 : count / 3;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, device_change_block, Load32(kDevice), Load32(list + 4));
    const uint32_t shape = Load32(kChipShapes + Load8(list) * 4), corners = kCorners + shape * 8;
    return Call(ctx, base, device_draw_listed_vertices, Load32(kDevice), shape, toAdd, first,
                Load32(corners) * uint32_t(triangles) + Load32(corners + 4));
})

// Tells the shaders where the next model is, and how it is turned.
//   In:  r3 its matrix
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82175810, device_set_model_matrix, {
    constexpr uint32_t kRow = 16, kRows = 3;
    const uint32_t matrix = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t rows = frame.Address(0);
    Call(ctx, base, matrix4x3_to_float4x3_transposed, rows, matrix);
    if (Load8(kInFirstPass) == 0)
        return Call(ctx, base, device_set_constants, Load32(kDevice), kRow, rows, kRows, Whole{ uint64_t(1) << 59 });
    // In the first pass there are so many models that it goes right into the chip's commands
    const uint32_t to = Call(ctx, base, device_begin_corners, Load32(kDevice), 0u, kRow, 4u);
    return Call(ctx, base, memory_copy, to, rows, 48u);
})

// Draws all decals (bullet holes, blood, burnt spots) that a view sees.
//   In:  r3 which view
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82176F98, decals_draw_all, {
    // Two lists for each view: 448 and 256 decals
    constexpr uint32_t kDecals = 0x828C29D8, kMoreDecals = 0x828C37E0;
    const uint32_t view = ctx.r3.u32;
    uint32_t result = view;
    GuestFrame frame(ctx, base, 48);
    const auto DrawList = [&](uint32_t count, uint32_t decals) {
        for (int32_t i = 0; i < int32_t(Load32(count)); ++i)
            result = Call(ctx, base, decal_draw, Load32(decals + uint32_t(i) * 4));
    };
    DrawList(kDecalViewCounts + view * 4, kDecals + view * 448 * 4);
    DrawList(kDecalViewCountsSecond + view * 4, kMoreDecals + view * 256 * 4);
    return result;
})

// Is this one of the ways to draw that need the corners of the first pass?
//   In:  r3 which way
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(821786B8, draw_way_is_special, {
    // (the numbers are the game's own for the ways of drawing)
    switch (ctx.r3.u32)
    {
    case 30:
    case 31:
    case 32:
    case 36:
    case 37:
    case 38:
    case 57:
    case 63:
        return 1;
    default:
        return 0;
    }
})

// Puts an object into the list of what is drawn that always turns towards the camera.
//   In:  r3 {.., +664 where it goes}; r4 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217C0F8, visible_add_flat_object, {
    const uint32_t object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t isSeen = Call(ctx, base, object_place_flat_picture, object, ctx.r3.u32 + 664, frame.Address(0));
    if (!True(isSeen))
        return isSeen;
    return Call(ctx, base, visible_add_own_object, object, Load32(Load32(kViewNotesPlace) + 0x2FC48), 0u, 1u);
})

// Draws one flat piece with four corners, seen from both sides.
//   In:  r3 the corners, 32 bytes each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82183FA0, draw_flat_piece, {
    constexpr uint32_t kStrip = 5, kBothSides = 0, kFrontOnly = 2;
    const uint32_t corners = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), kBothSides);
    Call(ctx, base, device_change_block, Load32(kDevice), 0u);
    Call(ctx, base, device_draw_corners_now, Load32(kDevice), kStrip, 4u, corners, 32u);
    return Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), kFrontOnly);
})

// Chooses one of the renderer's own pictures as a texture, or a plain one from the game's tags.
//   In:  r3 which of the places for textures; r4 the picture (surfaces::), or 0 for the plain one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82185928, texture_choose_surface_or_plain, {
    constexpr uint32_t kPlain = 5;
    const uint32_t place = ctx.r3.u32, surface = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (surface != 0)
        return Call(ctx, base, texture_choose_surface, place, surface);
    // The plain ones are in a bitmap that the settings of the game name
    const uint32_t tag = Load32(Load32(kGameGlobalsTag) + 1272);
    const uint32_t texture = Call(ctx, base, bitmap_reference_get_image_texture, frame.Address(0), tag == kNone ? 0 : TagData(tag), kPlain);
    return Call(ctx, base, device_choose_texture, place, texture);
})

// Does one of a view's four light flares still shine? (See light_flares_draw)
//   In:  r3 the flares (112 bytes each: .., +56 when it ends); r4 which view
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82185AC8, light_flares_any_active, {
      if (Load32(TlsSlot(ctx, tls::kDirectors) + ctx.r4.u32 * 12 + 1412) != 0)
        return 0;
    const int32_t now = int32_t(Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    for (uint32_t i = 0; i < 4; ++i)
        if (int32_t(Load32(ctx.r3.u32 + i * 112 + 56)) > now)
            return 1;
    return 0;
})

// Gives one of the game's fonts.
//   In:  r3 which one, 0 to 15
//   Out: r3 = its data, or 0
// (name unconfirmed)
H3_REPLACE_INT(82189688, font_get, {
    // {.., +4 how many are loaded, +8 where each is (12 bytes each), .., +200 for each number which of them}
    const uint32_t fonts = Load32(kFontHeader), which = ctx.r3.u32;
    if (fonts == 0 || which >= 16)
        return 0;
    const int32_t loaded = int32_t(Load32(fonts + 200 + which * 4));
    if (loaded < 0 || loaded >= int32_t(Load32(fonts + 4)))
        return 0;
    return fonts + Load32(fonts + 8 + uint32_t(loaded) * 12);
})

// Does the picture have the size now that the display was made for?
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(821896F8, video_size_is_expected, {
    constexpr uint32_t kExpected = 0x827C5F4C;
    GuestFrame frame(ctx, base, 16);
    const bool isWide = Load32(Call(ctx, base, video_mode_get) + 12) != 0;
    const int32_t width = isWide ? Short(kScreenWidth + 2) : 640, height = isWide ? Short(kScreenWidth + 6) : 480;
    return width == Short(kExpected + 4) && height == Short(kExpected + 6) ? 1 : 0;
})

// Writes a text on the screen.
//   In:  r3 the writer; r4 passed on; r5 the text; r6 passed on
//   Out: r3 = 1 if all went well
// (name unconfirmed)
H3_REPLACE_INT(82189A10, text_draw, {
    constexpr uint32_t kWays = 0x820330B8, kMost = 2048;
    const uint32_t writer = ctx.r3.u32, a = ctx.r4.u32, text = ctx.r5.u32, b = ctx.r6.u32;
    GuestFrame frame(ctx, base, 8224);
    const uint32_t parsed = frame.Address(0);
    Call(ctx, base, text_parse_all, text, kWays, parsed, kMost, 0u);
    return Call(ctx, base, text_draw_parsed, writer, a, parsed, b);
})

// Writes a text that was taken apart already, one letter after the other.
//   In:  r3 the writer (its function 16 draws a letter); r4 passed on; r5 the list of letters and commands; r6 passed on
//   Out: r3 = 1 if all went well
// (name unconfirmed)
H3_REPLACE_INT(82189C10, text_draw_parsed, {
    constexpr uint32_t kEnd = 0, kLetter = 7, kDrawLetter = 16;
    const uint32_t writer = ctx.r3.u32, a = ctx.r4.u32, list = ctx.r5.u32, b = ctx.r6.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t state = frame.Address(0);  // {where it is in the list, +4 the list, +8 what was found, .., +16 the letter, ..}
    uint32_t isGood = Call(ctx, base, text_drawing_initialize, writer, b, list, state);
    if (!True(isGood))
        return isGood;
    // To the end of the list: a letter that couldn't be drawn doesn't stop the ones behind it
    for (;;)
    {
        Call(ctx, base, text_read_next, writer, state);
        const uint32_t found = Load32(state + 8);
        if (found == kEnd)
            return isGood;
        if (found == kLetter)
            isGood = isGood & CallMethod(ctx, base, writer, kDrawLetter, a, b, Load32(state + 16)) & 0xFF;
    }
})

// Works out how much room a text needs, without drawing it.
//   In:  r3 the writer; r4 passed on; r5 the text; r6, r7 where to put the rectangles, or 0
//   Out: r3 = 1 if all went well
// (name unconfirmed)
H3_REPLACE_INT(8218A350, text_get_size, {
    constexpr uint32_t kWays = 0x820330B8, kMost = 2048;
    const uint32_t writer = ctx.r3.u32, a = ctx.r4.u32, text = ctx.r5.u32, rectangle = ctx.r6.u32, behind = ctx.r7.u32;
    GuestFrame frame(ctx, base, 8240);
    const uint32_t parsed = frame.Address(0);
    Call(ctx, base, text_parse_all, text, kWays, parsed, kMost, 0u);
    return Call(ctx, base, text_measure, writer, a, parsed, rectangle, behind);
})

// Fills a rectangle of the screen with a color.
//   In:  r3 the rectangle, four shorts {top, left, bottom, right}; r4 the color, 8 bits each for how solid it is, red, green, blue
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218FEF0, draw_rectangle, {
    const uint32_t rectangle = ctx.r3.u32, color = ctx.r4.u32;
    if ((color & 0xFF000000) == 0)
        return rectangle;
    GuestFrame frame(ctx, base, 32);
    const uint32_t corners = frame.Address(0);  // four, each {x, y}
    const uint32_t top = Load16(rectangle), left = Load16(rectangle + 2), bottom = Load16(rectangle + 4), right = Load16(rectangle + 6);
    uint32_t to = corners;
    for (uint32_t number : { left, top, right, top, right, bottom, left, bottom })
    {
        Store16(to, number);
        to += 2;
    }
    return Call(ctx, base, screen_area_draw_color, corners, color);
})

// How high is a line of text?
//   In:  r3 the text's style {.., +8 which font, .., +60 how large, +64 how far the lines are from each other}
//   Out: r3 = how many points
// (name unconfirmed)
H3_REPLACE_INT(82191788, text_get_line_height, {
    constexpr int32_t kWithoutFont = 10;
    const uint32_t style = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t font = Call(ctx, base, font_get, Load32(style + 8));
    // Above the line, below it, and the gap
    const int32_t height = font == 0 ? kWithoutFont : Short(font + 36) + Short(font + 38) + Short(font + 40);
    const double scale = Single(Real(style + 64) * Real(style + 60));
    return ToWhole(Single(scale * Single(double(height)))) & 0xFFFF;
})

// Lets the graphics chip begin a picture that is drawn in several pieces, after the last one is finished.
//   In:  r3 the chip's state
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821929C0, device_begin_pieces_after_last, { return Call(ctx, base, device_begin_pieces, ctx.r3.u32, 0u); })

// Waits until the graphics chip has finished a group of commands.
//   In:  r3 the number of the group
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821950C8, device_wait_for, {
    constexpr uint32_t kDevicePlace = 0x820006B8;
    return Call(ctx, base, rasterizer_wait_for_fence, Load32(Load32(kDevicePlace)), ctx.r3.u32, 6u, 0u);
})

// Finds one of the level's named objects by its name.
//   In:  r4 the name
//   Out: r3 = which one, or -1
// (name unconfirmed)
H3_REPLACE_INT(82198EF8, scenario_object_name_find, {
    constexpr uint32_t kNameSize = 36;
    const uint32_t scenario = Load32(kScenario), name = ctx.r4.u32;
    // The level has a list of all names, 36 bytes each
    const int32_t count = int32_t(Load32(scenario + 176));
    for (int32_t i = 0; i < count; i = int16_t(i + 1))
    {
        const uint32_t other = Load32(scenario + 180) + uint32_t(i) * kNameSize;
        uint32_t at = 0;
        while (Load8(other + at) == Load8(name + at) && Load8(other + at) != 0)
            ++at;
        if (Load8(other + at) == Load8(name + at))
            return uint32_t(i);
    }
    return kNone;
})

// Runs what was put off until the end of this step, for each of the game's five threads that has something.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8219BB40, delayed_work_run_all, {
    constexpr uint32_t kSize = 3208, kCount = 5;
    uint32_t result = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < kCount; ++i)
        if (const uint32_t thread = kHeldStates + i * kSize, data = Load32(thread + 88); Load32(data + 20) != kNone)
            result = Call(ctx, base, listeners_call_all, thread, Load32(data + 12));
    return result;
})

// Gets 4 MB of memory for something that needs them only sometimes, if it doesn't have them yet.
//   In:  r3 {(byte) it has them, (byte) in use, .., +12 the memory, +16 how large}
//   Out: r3 = 1 when it got them now
// (name unconfirmed)
H3_REPLACE_INT(8219C388, big_buffer_get, {
    constexpr uint32_t kSize = 4 << 20;
    const uint32_t buffer = ctx.r3.u32;
    if (Load8(buffer) != 0)
        return 0;
    GuestFrame frame(ctx, base, 16);
    const uint32_t memory = Call(ctx, base, big_memory_get, 5u, 2u, kSize, kGameStateMemory);
    Store32(buffer + 12, memory);
    if (memory == 0)
        return 0;
    Store32(buffer + 16, kSize);
    // It has them now, and doesn't use them yet
    Store8(buffer, 1);
    Store8(buffer + 1, 0);
    return 1;
})

// Goes a part of the way from one rotation to another.
//   In:  r3 the first; r4 the second (quaternions); f1 how far, 0 to 1; r6 where to put the result
//   Out: r3 = r6
// (name unconfirmed)
H3_REPLACE_INT(8219CDE0, quaternion_mix, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, to = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    double part = ctx.f1.f64;
    const double rest = Single(Real(kOne) - part);
    // How much are they alike? Below 0: one is written with the opposite signs
    double likeness = Single(Real(second + 4) * Real(first + 4));
    likeness = Single(Real(second) * Real(first) + likeness);
    likeness = Single(Real(second + 8) * Real(first + 8) + likeness);
    likeness = Single(Real(second + 12) * Real(first + 12) + likeness);
    // The same rotation can be written in two ways, with opposite signs
    if (likeness > Real(kZero))
        part = -part;
    double mixed[4];
    // Mix the four numbers; that shortens them, so make the length 1 again
    for (uint32_t i = 0; i < 4; ++i)
        mixed[i] = Single(Real(first + i * 4) * rest + Single(Real(second + i * 4) * part));
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat(to + i * 4, mixed[i]);
    return Call(ctx, base, quaternion_normalize, to);
})

// Is a place near to a line, seen from above?
//   In:  r3 the place; r4 where the line begins; r5 its direction and length; f1 how near
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8219D448, point2d_is_near_line, {
    const uint32_t place = ctx.r3.u32, start = ctx.r4.u32, way = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double wayX = Real(way), wayY = Real(way + 4), square = Single(wayX * wayX + Single(wayY * wayY));
    // From the beginning of the line to the place
    double x = Single(Real(place) - Real(start)), y = Single(Real(place + 4) - Real(start + 4));
    if (square > Real(kAlmostNothing))
    {
        // How far along the line is the nearest point of it? 0 to 1
        double along = Single(Single(wayY * y + Single(wayX * x)) / square);
        if (along > Real(kZero))
        {
            if (!(along < Real(kOne)))
                along = Real(kOne);
        }
        else
            along = Real(kZero);
        x = Single(wayX * -along + x);
        y = Single(wayY * -along + y);
    }
    // Now x and y go from the nearest point of the line to the place; this is the distance times itself
    const double distance = Single(x * x + Single(y * y));
    return distance > Single(ctx.f1.f64 * ctx.f1.f64) ? 0 : 1;
})

// Finds the place on a plane that lies over a place on a map. The map can be seen from above, or from one of the sides.
//   In:  r3 the place on the map (two numbers); r4 the plane (four numbers); r5 (short) along which direction one looks: 0 x, 1 y, 2 z;
//        r6 (byte) 1 from the other side; r7 where to put the place
//   Out: r3 = r7
// (name unconfirmed)
H3_REPLACE_INT(8219E818, plane_get_point_over_map, {
    constexpr uint32_t kDirections = 0x8203AB30;  // for each side three shorts: which numbers the map's two are, and the third
    const uint32_t map = ctx.r3.u32, plane = ctx.r4.u32, to = ctx.r7.u32;
    const int32_t look = int16_t(ctx.r5.u32);
    const uint32_t side = kDirections + uint32_t(look * 2 + int32_t(ctx.r6.u32 & 0xFF)) * 6;
    const uint32_t first = uint32_t(Short(side)) * 4, second = uint32_t(Short(side + 2)) * 4, third = uint32_t(look) * 4;
    ppc::FlushModeOff flushModeOff(ctx);
    StoreFloat(to + first, Real(map));
    StoreFloat(to + second, Real(map + 4));
    const double steep = Real(plane + third);
    if (std::fabs(steep) < Real(kAlmostNothing))
        StoreFloat(to + third, Real(kZero));  // one looks along the plane
    else
    {
        double rest = Single(-(Real(plane + first) * Real(map) - Real(plane + 12)));
        rest = Single(-(Real(plane + second) * Real(map + 4) - rest));
        StoreFloat(to + third, Single(rest / steep));
    }
    return to;
})
