// The first pass of a view and what it prepares; the shadow of one object, drawn from its light; which of the game's own pictures a shader
// reads; copying what was drawn out of the graphics chip's memory; decals, beams and particles that are put on the lists for drawing

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "render/pile_of_views.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/graphics_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(821478D8, device_get_constant_room);
H3_GAME_FUNCTION(8214C1F0, device_set_thread_kind);
H3_GAME_FUNCTION(8214C310, device_set_shader_threads);
H3_GAME_FUNCTION(8214C5C8, device_set_draw_area);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214CE50, device_set_color_write_mask_1);
H3_GAME_FUNCTION(8214D5B0, device_set_pixel_shader);
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(8214FC08, device_write_changed_registers);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82153D28, render_state_push);
H3_GAME_FUNCTION(82161398, texture_locate_image);
H3_GAME_FUNCTION(82162958, see_through_parts_collect);
H3_GAME_FUNCTION(82163450, render_state_stack_pop);
H3_GAME_FUNCTION(821638F8, draw_list_add_collected_objects);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167CC8, texture_set_edge_mode);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82167F60, device_set_high_precision_blend_all);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168E10, device_clear_part_or_all);
H3_GAME_FUNCTION(82169B30, device_send_depth_settings);
H3_GAME_FUNCTION(8216CA48, shader_set_atmosphere);
H3_GAME_FUNCTION(8216CD78, device_get_activity);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216D528, stencil_choose_way);
H3_GAME_FUNCTION(8216DC58, device_set_low_precision_blend_all);
H3_GAME_FUNCTION(8216DCB0, renderer_rechoose_targets);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(8216E5F8, decal_queue_for_draw);
H3_GAME_FUNCTION(8216EB28, first_pass_begin_targets);
H3_GAME_FUNCTION(8216EC10, picture_clear);
H3_GAME_FUNCTION(8216EDB0, device_set_brightness);
H3_GAME_FUNCTION(8216F008, device_set_blend_color);
H3_GAME_FUNCTION(8216F0A8, device_set_blend_control);
H3_GAME_FUNCTION(8216F100, grass_draw);
H3_GAME_FUNCTION(8216FF90, device_choose_bitmap);
H3_GAME_FUNCTION(82170090, view_draw_first_person);
H3_GAME_FUNCTION(821702A8, first_person_models_add);
H3_GAME_FUNCTION(82170730, camera_prepare_drawing);
H3_GAME_FUNCTION(82170880, parts_draw_step);
H3_GAME_FUNCTION(82170A18, draw_groups_of_view);
H3_GAME_FUNCTION(821710C8, device_begin_corners);
H3_GAME_FUNCTION(82172C48, render_parts_do_marked);
H3_GAME_FUNCTION(82172E70, render_state_pop);
H3_GAME_FUNCTION(82172F50, render_object_stack_pop);
H3_GAME_FUNCTION(821752E8, parts_draw_unlit);
H3_GAME_FUNCTION(82175810, device_set_model_matrix);
H3_GAME_FUNCTION(82175FB0, view_draw_nested);
H3_GAME_FUNCTION(821764E0, scene_draw_shining);
H3_GAME_FUNCTION(82177218, glow_draw_part);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(821786B8, draw_way_is_special);
H3_GAME_FUNCTION(821787A8, first_pass_copy_results);
H3_GAME_FUNCTION(82178C38, lens_flares_draw_tests);
H3_GAME_FUNCTION(8217A320, texture_set_from_sky);
H3_GAME_FUNCTION(8217A4D8, texture_set_plain);
H3_GAME_FUNCTION(8217BF18, lighting_targets_begin);
H3_GAME_FUNCTION(8217C010, object_draw_own_shadow);
H3_GAME_FUNCTION(8217C0F8, visible_add_flat_object);
H3_GAME_FUNCTION(8217D478, visible_parts_select_object);
H3_GAME_FUNCTION(8217D6F8, shadow_draw);
H3_GAME_FUNCTION(8217E710, view_make_camera);
H3_GAME_FUNCTION(8217EAF8, shadow_map_begin);
H3_GAME_FUNCTION(8217EC20, shadow_map_draw_list);
H3_GAME_FUNCTION(8217EC80, device_begin_flat_drawing);
H3_GAME_FUNCTION(8217ED18, shapes_draw_now);
H3_GAME_FUNCTION(8217ED60, air_get_colors);
H3_GAME_FUNCTION(8217F118, textures_clear_all);
H3_GAME_FUNCTION(8217F180, view_draw_extra_objects);
H3_GAME_FUNCTION(8217F900, surface_is_used);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(821807B0, trail_submit);
H3_GAME_FUNCTION(82185FF0, bitmap_reference_get_image_texture);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(82196118, device_set_mixing);
H3_GAME_FUNCTION(8220ECA0, shader_set_constants);
H3_GAME_FUNCTION(822B5200, particle_emitters_submit);
H3_GAME_FUNCTION(822B6EC8, beam_effect_submit);
H3_GAME_FUNCTION(82448728, picture_copy_from_chip);
H3_GAME_FUNCTION(8244CC78, range_mask_mark);
H3_GAME_FUNCTION(8244F9D8, drawing_table_get_entry);
H3_GAME_FUNCTION(8245DB10, render_view_apply_window);
H3_GAME_FUNCTION(8245F0F0, texture_get_size);
H3_GAME_FUNCTION(82469638, drawing_parts_tell);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(825A3250, device_set_vertex_loops);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A5420, D3D_SetRenderState6bit);
H3_GAME_FUNCTION(825A8160, device_reset_drawing_modes_helper);
PPC_EXTERN_FUNC(sub_825AA4C8);
PPC_EXTERN_FUNC(sub_825AA5E0);
PPC_EXTERN_FUNC(sub_825AA870);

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
    using h3::native::render::PopView;
    using h3::native::render::PushView;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into

    float AsFloat(uint32_t bits) { return std::bit_cast<float>(bits); }
    double FromWhole(int64_t value) { return Single(double(value)); }
    uint32_t ShiftLeft(uint32_t value, uint32_t by) { return (by & 63) > 31 ? 0 : value << (by & 63); }

    // While this exists, numbers that are nearly 0 count as 0, as in the console's vector unit
    class TinyNumbersAreZero
    {
    public:
        explicit TinyNumbersAreZero(PPCContext& ctx) : m_ctx(ctx) { ctx.fpscr.enableFlushMode(); }
        ~TinyNumbersAreZero() { m_ctx.fpscr.disableFlushMode(); }
        TinyNumbersAreZero(const TinyNumbersAreZero&) = delete;
        TinyNumbersAreZero& operator=(const TinyNumbersAreZero&) = delete;

    private:
        PPCContext& m_ctx;
    };

    // 4 rows with 4 numbers each
    using Matrix = std::array<std::array<float, 4>, 4>;
    // Each number of the result: a row of the first times a column of the second. They are added one after the other, the last product first
    Matrix Multiply(const Matrix& a, const Matrix& b)
    {
        Matrix result;
        for (uint32_t i = 0; i < 4; ++i)
            for (uint32_t k = 0; k < 4; ++k)
                result[i][k] = (((0.0f + a[i][3] * b[3][k]) + a[i][2] * b[2][k]) + a[i][1] * b[1][k]) + a[i][0] * b[0][k];
        return result;
    }

    // Keeps how many parts of objects are on the list now, so that a view in between can add its own (see render_object_stack_pop)
    constexpr uint32_t kSavedCount = 0x3C00C, kSavedParts = 0x3C010, kSavedOthers = 0x3C028, kParts = 16384,
                       kOthers = 0x3C004;
    void SaveObjectParts(const PPCContext& ctx)
    {
        const uint32_t list = TlsSlot(ctx, tls::kRenderObject), last = Load32(list + kSavedCount) + 1;
        Store32(list + kSavedCount, last);
        Store32(list + kSavedParts + last * 4, Load32(list + kParts));
        Store32(list + kSavedOthers + last * 4, Load32(list + kOthers));
    }

    // Chooses how colors are mixed, if that is another way than now
    void SetMixing(PPCContext& ctx, uint8_t* base, uint32_t way)
    {
        if (Load32(kBlendWay) == way)
            return;
        const uint32_t device = Load32(kDevice);
        Store32(kBlendWay, way);
        Call(ctx, base, device_set_mixing, device, way);
    }
    // Chooses how a texture is smoothed, if that is another way than now
    void SetFilter(PPCContext& ctx, uint8_t* base, uint32_t place, uint32_t way)
    {
        if (Load32(kSamplerSettings + place * 4) == way)
            return;
        if (place < 26)
            Store32(kSamplerSettings + place * 4, way);
        Call(ctx, base, texture_set_filter_mode, Load32(kDevice), place, way, way);
    }
    // The same way of repeating a texture (or not) in all three directions
    void SetClamp(PPCContext& ctx, uint8_t* base, uint32_t place, uint32_t way)
    {
        Call(ctx, base, device_set_texture_clamp, place, way, way, way);
    }
    // Chooses the four pictures that are drawn into at once, and the one for the depth
    void ChooseTargets(PPCContext& ctx, uint8_t* base, uint32_t first, uint32_t second)
    {
        Call(ctx, base, depth_target_choose, surfaces::kDepthStencil);
        Call(ctx, base, render_target_choose, 0u, first);
        Call(ctx, base, render_target_choose, 1u, second);
        Call(ctx, base, render_target_choose, 2u, surfaces::kNone);
        Call(ctx, base, render_target_choose, 3u, surfaces::kNone);
    }
    // Draws into the whole window from now on
    void UseWindow(PPCContext& ctx, uint8_t* base)
    {
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(kOne);
        Call(ctx, base, render_set_view_part, kDrawnArea + 8);
        Call(ctx, base, device_set_rectangle, kDrawnArea);
    }
    // What the graphics chip does right now: bit 0 = it draws the picture in pieces
    bool DrawsInPieces(PPCContext& ctx, uint8_t* base)
    {
        return (Call(ctx, base, device_get_activity, Load32(kDevice)) & 1) != 0;
    }
    // Is this player's view one through the eyes of a character? (Nobody: no)
    bool LooksThroughOwnEyes(const PPCContext& ctx, uint32_t player)
    {
        return player != h3::native::objects::call_helpers::kNone && Load32(TlsSlot(ctx, tls::kDirectors) + player * 12 + 1412) == 0;
    }
}

// Can shaders mix colors with a picture of this form while they draw into it?
//   In:  r3 the picture's form {bits 0-5: which one, .., 9-16 how its numbers count}
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8216CE38, picture_form_can_mix, {
    constexpr uint32_t kForms = 0x82001EE8;  // for each form: 16 bits
    enum { kCanMix = 0x1000, kDepth24 = 22, kDepth24Float = 23, k8888 = 6 };
    const uint32_t form = ctx.r3.u32 & 63;
    if ((Load16(kForms + form * 2) & kCanMix) == 0 || form == kDepth24 || form == kDepth24Float)
        return 0;
    // The usual form only if its numbers are plain
    if (form == k8888 && (ctx.r3.u32 & 0x1FE00) != 0)
        return 0;
    return 1;
})

// Puts all parts of a decal (a mark on a wall or on the floor) on the lists of what is drawn, if one of the rooms it lies in can be seen.
//   In:  r3 the decal {.., +8 its first part, .., +16 up to four rooms: part of the level, cluster}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216E508, decal_queue_if_visible, {
    constexpr uint32_t kVisible = kViewNotes + 0x30E70, kRooms = 48924 * 4;  // 256 bits for each part of the level: which rooms are seen
    constexpr uint32_t kPartSize = 196, kNext = 12;
    const uint32_t decal = ctx.r3.u32, seen = Load32(kVisible);
    bool isVisible = false;
    for (uint32_t i = 0; i < 4 && !isVisible; ++i)
    {
        const int32_t partOfLevel = Byte(decal + 16 + i * 2);
        const uint32_t cluster = Load8(decal + 17 + i * 2);
        if (partOfLevel != -1)
            isVisible = (Load32(seen + kRooms + (uint32_t(partOfLevel) * 8 + (cluster >> 5)) * 4) & 1u << (cluster & 31)) != 0;
    }
    if (!isVisible)
        return decal;
    GuestFrame frame(ctx, base, 96 - 80);
    // Its parts: each one knows the next
    for (uint32_t handle = Load32(decal + 8); handle != kNone;)
    {
        const uint32_t parts = TlsSlot(ctx, tls::kDecals), part = Element(parts, handle, kPartSize);
        Call(ctx, base, decal_queue_for_draw, part);
        handle = Load32(part + kNext);
    }
    return ctx.r3.u32;
})

// The first pass over a view: solid things with their colors and directions, but without light. Then copies the results to where the
// shaders of the next passes can read them.
//   In:  r3 the view {.., +52 where on the screen, .., +668 and +672 how bright, .., +3040 the lights, .., +10676, +10688 which player}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8216E730, view_draw_surfaces, {
    constexpr uint32_t kGray = 0x00707070, kGrassMixing = 11, kPlayerCamera = 352;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t view = ctx.r3.u32, lights = view + 3040, area = view + 52;
    const auto Player = [&]() { return Load32(view + 10688); };
    GuestFrame frame(ctx, base, 192 - 80);
    // Colors with few steps are enough here, as there is no light yet
    Call(ctx, base, device_set_low_precision_blend_all);
    Call(ctx, base, first_pass_begin_targets);

    // In a film whose camera flies freely the sky may be missing behind the level: make it gray
    if (True(Call(ctx, base, game_is_playback)) && Load32(TlsSlot(ctx, kGame) + 16) == 1)
    {
        const auto Camera = [&]() { return TlsSlot(ctx, tls::kDirectors) + Player() * kPlayerCamera; };
        const uint32_t camera = Camera();
        if (CallMethod(ctx, base, camera, 0) == 1)
        {
            const uint32_t control = Camera() + 4;
            if (CallMethod(ctx, base, control, 0) == 2)
            {
                ctx.f1.f64 = Real(kOne);
                ctx.r6.u64 = 0;
                Call(ctx, base, picture_clear, 1u, kGray);
            }
        }
    }

    // The chip's threads: as many as possible for the corners, as this pass has many of them
    const uint32_t device = Load32(kDevice);
    Store8(kInFirstPass, 1);
    Store64(device, ppc::Load64(device) & 0xF00000000000007Full);
    if (Load32(kShaderThreadMode) != 5)
    {
        const uint32_t chip = Load32(kDevice);
        Store32(kShaderThreads, 75);
        Store32(kShaderThreads + 4, 53);
        Call(ctx, base, device_set_shader_threads, chip, 0u, 75u, 53u);
        Store32(kShaderThreadMode, 5);
    }
    // How bright, and how the numbers of the picture are to be read
    ctx.f2.f64 = Real(view + 672);
    ctx.f1.f64 = Real(view + 668);
    ctx.f3.f64 = Real(kBrightnessExponents);
    ctx.r6.u64 = 0;
    Call(ctx, base, device_set_brightness);

    // The lights that count: how many, and then 80 numbers for each of up to 16
    const uint32_t numbers = frame.Address(0);
    Store32(numbers + 4, 0);
    Store32(numbers + 12, 0);
    Store32(numbers, Load32(lights + 4148));
    Store32(numbers + 8, 5);
    Call(ctx, base, device_set_vertex_loops, Load32(kDevice), 0u, numbers, 1u);
    if (int32_t(Load32(lights + 4148)) > 0)
    {
        const uint32_t room = Call(ctx, base, device_begin_corners, Load32(kDevice), 0u, 16u, 80u);
        Call(ctx, base, memory_copy, room, lights + 4232, 1280u);
    }

    // Grass, with its own way to mix colors
    if (Load8(kDrawsGrassNow) != 0)
    {
        if (Load32(kBlendWay) != kGrassMixing)
        {
            const uint32_t chip = Load32(kDevice);
            Store32(kBlendWay, kGrassMixing);
            Call(ctx, base, device_set_blend_color, chip, 0u);
            Call(ctx, base, device_set_blend_control, Load32(kDevice), 0u, 0x000E0001u);
        }
        Store8(kKeepsBlending, 1);
    }
    Call(ctx, base, grass_draw);
    if (Load8(kDrawsGrassNow) != 0)
    {
        Store8(kKeepsBlending, 0);
        SetMixing(ctx, base, 0);
    }
    // Now more threads for the points again
    Call(ctx, base, device_set_thread_kind, 1u);

    // The hands and the weapon of the player, before or after all others
    if ((Load32(kDrawListBits) & 1) == 0)
        Call(ctx, base, view_draw_first_person, view);
    // All other things: first the solid ones, then those with light of their own
    Call(ctx, base, parts_draw_step, 1u);
    Call(ctx, base, parts_draw_unlit);
    Call(ctx, base, view_draw_nested, 0u, Load32(view + 10676));
    Call(ctx, base, range_mask_mark, 16u, 212u);
    Store8(kInFirstPass, 0);
    Call(ctx, base, scene_draw_shining, 1u, 1u);
    if (!DrawsInPieces(ctx, base))
        Call(ctx, base, glow_draw_part, Load32(view + 10676), area);
    ChooseTargets(ctx, base, surfaces::kAlbedo, surfaces::kNormal);
    UseWindow(ctx, base);
    if ((Load32(kDrawListBits) & 1) != 0)
        Call(ctx, base, view_draw_first_person, view);

    // Copy the depth to where shaders can read it, and note that it is there
    if (DrawsInPieces(ctx, base))
    {
        Call(ctx, base, picture_copy_from_chip, surfaces::kDepthStencil, 4u, 0u, 1u);
        const uint32_t entry = Call(ctx, base, drawing_table_get_entry, kDrawTargets + surfaces::kDepthStencil * 80);
        const int32_t which = int32_t(Load32(entry + 132));
        const uint32_t word = kTargetsInUse + uint32_t(which >> 5) * 4;
        Store32(word, Load32(word) | 1u << (which & 31));
    }
    else
    {
        Call(ctx, base, surface_copy_to_memory, surfaces::kDepthStencil, 4u, area, uint32_t(Short(area + 2)), uint32_t(Short(area)));
    }
    Call(ctx, base, device_set_high_precision_blend_all);
    // And copy the colors and directions
    return True(Call(ctx, base, first_pass_copy_results, area)) ? 1u : 0u;
})

// Begins with the pictures for the first pass: colors, directions, depth. Empties them.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216EB28, first_pass_begin_targets, {
    constexpr uint32_t kNotDrawn = 0x8D1B3C8D, kStraightUp = 0x008080FF;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112 - 80);
    ChooseTargets(ctx, base, surfaces::kAlbedo, surfaces::kNormal);
    // The depth, too; and if the chip counts what can be seen, also the first picture
    const uint32_t what = Load8(kFrameState + 20) != 0 ? 17 : 16;
    Call(ctx, base, renderer_rechoose_targets);
    UseWindow(ctx, base);
    const auto Clear = [&](uint32_t which, uint32_t color) {
        ctx.r6.u64 = 0;
        ctx.f1.f64 = Real(kOne);
        Call(ctx, base, picture_clear, which, color);
    };
    // Then the picture with the directions: all of them straight up
    Clear(what, kNotDrawn);
    Clear(2, kStraightUp);
    return ctx.r3.u32;
})

// Clears one or more parts of the picture with a color.
//   In:  r3 device; r4 how many parts, r5 the parts {left, top, right, bottom}, or 0: all of it once; r6 what to clear; r7 the color, a
//        byte each {how opaque, red, green, blue}; f1 the depth; r9 the stencil
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216ECD0, device_clear_parts, {
    constexpr uint32_t kScale = 0x82000EB0, kShift = 0x82000EC0;
    const uint32_t device = ctx.r3.u32, parts = ctx.r5.u32, what = ctx.r6.u32, packed = ctx.r7.u32, stencil = ctx.r9.u32;
    const uint32_t count = ctx.r4.u32;
    const double depth = ctx.f1.f64;
    GuestFrame frame(ctx, base, 160 - 80);
    const uint32_t color = frame.Address(0);
    {
        TinyNumbersAreZero tinyNumbersAreZero(ctx);
        // The console's way from a byte to 0..1: it becomes the lowest bits of a number just above 1; that is then stretched
        constexpr uint32_t kFrom[4] = {16, 8, 0, 24};
        for (uint32_t i = 0; i < 4; ++i)
        {
            const float above = AsFloat(0x3F800000 | (packed >> kFrom[i] & 0xFF));
            Store32(color + i * 4, std::bit_cast<uint32_t>(AsFloat(Load32(kScale + i * 4)) * above + AsFloat(Load32(kShift + i * 4))));
        }
    }
    // Clear one part, or everything if there are none
    const auto Clear = [&](uint32_t part) {
        ctx.f1.f64 = depth;
        Call(ctx, base, device_clear_part_or_all, device, what, part, color, 0u, stencil);
    };
    if (parts == 0)
        Clear(0);
    else
        for (uint32_t i = 0; i < count; ++i)
            Clear(parts + i * 16);
    return ctx.r3.u32;
})

// Draws what players see of themselves: the hands and the weapons in them. They are always in front of the level. Not for a player who looks
// through a scope or similar.
//   In:  r3 the view {+4 camera, .., +332 a second camera, .., +1704 a view for the hands, +1708 and +2036 its copies of the cameras, +2364
//        which camera it belongs to, .., +10688 which player}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82170090, view_draw_first_person, {
    constexpr uint32_t kDrawsFirstPerson = 0x828C46EA, kStateSize = 108, kCameraSize = 136;
    const uint32_t view = ctx.r3.u32, hands = view + 1704, state = Load32(view + 10688);
    if (state != kNone && Short(TlsSlot(ctx, tls::kPlayerControlGlobals) + state * kStateSize + 1002) != -1)
        return view;
    GuestFrame frame(ctx, base, 160 - 80);
    // Keep the lists of what is drawn: the hands get their own
    Store8(kDrawsFirstPerson, 1);
    Call(ctx, base, render_state_push);
    SaveObjectParts(ctx);
    Store32(view + 2364, view + 4);
    Call(ctx, base, memory_copy, view + 2036, view + 332, kCameraSize);
    Call(ctx, base, memory_copy, view + 1708, view + 4, kCameraSize);

    // Collect the models. They get the light of the player's own character
    const uint32_t player = Load32(view + 10688);
    if (LooksThroughOwnEyes(ctx, player))
    {
        const uint32_t character = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (player + 50) * 4);
        if (character != kNone)
            Call(ctx, base, first_person_models_add, player, character);
    }
    Call(ctx, base, draw_list_add_collected_objects, 8u);

    // First with their own limits for how near and far one sees, then with the usual ones
    PushView(ctx, base, hands);
    Call(ctx, base, camera_prepare_drawing, hands, 1u);
    Call(ctx, base, parts_draw_step, 1280u);
    Call(ctx, base, camera_prepare_drawing, hands, 0u);
    Call(ctx, base, parts_draw_step, 1536u);
    PopView(ctx, base);

    // Back to the lists as they were
    const uint32_t leftover = Call(ctx, base, render_state_pop);
    const uint32_t list = TlsSlot(ctx, tls::kRenderObject);
    Store8(kDrawsFirstPerson, 0);
    const uint32_t last = Load32(list + kSavedCount);
    Store32(list + kSavedCount, last - 1);
    Store32(list + kParts, Load32(list + kSavedParts + last * 4));
    Store32(list + kOthers, Load32(list + kSavedOthers + last * 4));
    return leftover;
})
// Lets shaders read one of the pictures that the game itself makes or that belong to the level, such as the scene so far, the shadow map or
// the light on the walls. Also says how the picture is smoothed and what is at its edges.
//   In:  r5 which picture; r6 which of the chip's 26 places
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82173558, texture_set_known_picture, {
    enum {
        kSceneLight = 1, kSceneDirections = 2, kSceneDepth = 3, kShadow = 4, kSmoothEdges = 8, kLightOnWalls = 11, kMainLight = 12,
        kSkyFirst = 22, kSkySecond = 23, kPlainFirst = 24, kPlainLast = 26, kMirror = 38, kNoise = 44, kLight = 45, kBrightLight = 46
    };
    constexpr uint32_t kSkyPlaces = 0x827BBAA8;
    constexpr uint32_t kPictureSize = 6240, kDepthNumbers = 9232, kLightNumbers = 9376;  // numbers for shaders, in the device
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t which = ctx.r5.u32, place = ctx.r6.u32;
    GuestFrame frame(ctx, base, 240 - 80);
    // Notes that some rows of the shaders' numbers have changed
    const auto Changed = [&](uint32_t device, uint64_t rows) { Store64(device + 8, ppc::Load64(device + 8) | rows); };
    // Tells the shaders how large the picture is. The last two numbers are whatever is on the stack; no shader uses them
    const auto SendSize = [&](uint32_t size) {
        const uint32_t device = Load32(kDevice);
        for (uint32_t i = 0; i < 4; ++i)
            StoreFloat(device + kPictureSize + i * 4, Real(size + i * 4));
        Changed(device, uint64_t(1) << 60);
    };
    // The size of one of the renderer's own pictures
    const auto NoteSize = [&](uint32_t surface, uint32_t layer, uint32_t size) {
        const uint32_t table = kDrawTargets + surface * 80;
        StoreFloat(size, FromWhole(int32_t(Load32(Call(ctx, base, drawing_table_find_entry, table, layer) + 68))));
        StoreFloat(size + 4, FromWhole(int32_t(Load32(Call(ctx, base, drawing_table_find_entry, table, layer) + 72))));
    };
    // The game always has some light on the walls, in case that nothing better is loaded
    const auto UseUsual = [&](uint32_t reference) {
        const uint32_t tag = Load32(Load32(kGameGlobalsTag) + 1272), bitmaps = tag == kNone ? 0 : TagData(tag);
        const uint32_t texture = Call(ctx, base, bitmap_reference_get_image_texture, reference, bitmaps, 0u);
        return Call(ctx, base, device_choose_texture, place, texture);
    };
    const uint32_t size = frame.Address(48);
    switch (which)
    {
    case kSceneLight:
    case kSceneDirections:
    {
        SetClamp(ctx, base, place, 1);
        SetFilter(ctx, base, place, 1);
        // Another picture may stand in for it
        const uint32_t ownAt = which == kSceneLight ? kOwnColorPicture : kOwnDirectionPicture, surface = which == kSceneLight ? 17 : 19;
        const uint32_t own = Load32(ownAt);
        if (own != 0 && own != kNone)
        {
            const uint32_t reference = frame.Address(which == kSceneLight ? 4 : 16), widthAt = frame.Address(8);
            const uint32_t heightAt = frame.Address(which == kSceneLight ? 16 : 4);
            Store32(reference, own);
            Call(ctx, base, device_choose_texture, place, reference);
            Store32(reference, Load32(ownAt));
            Call(ctx, base, texture_get_size, reference, 0u, widthAt, heightAt);
            const int32_t width = int32_t(Load32(widthAt)), height = int32_t(Load32(heightAt));
            StoreFloat(size, FromWhole(width));
            StoreFloat(size + 4, FromWhole(height));
        }
        else
        {
            Call(ctx, base, texture_choose_surface, place, surface);
            NoteSize(surface, surface, size);
        }
        SendSize(size);
        return ctx.r3.u32;
    }
    case kSceneDepth:
    {
        SetClamp(ctx, base, place, 1);
        SetFilter(ctx, base, place, 1);
        Call(ctx, base, texture_choose_surface, place, surfaces::kDepthStencil);
        // Which camera? The one on top of the pile, or the usual one
        const int32_t depth = int32_t(Load32(kDrawingDepth));
        uint32_t view = depth < 0 ? 0 : Load32(kDrawnViews + uint32_t(depth) * 4);
        if (view == 0)
            view = Load32(kViewNow);
        // What a shader needs to turn a depth back into a distance: 1 / near, and -(far - near) / (near * far)
        const double nearest = Real(view + 4 + 92), farthest = Real(view + 4 + 96);
        const double first = Single(Real(kOne) / nearest);
        const double second = ppc::Neg(Single(Single(farthest - nearest) / Single(nearest * farthest)));
        const uint32_t device = Load32(kDevice);
        StoreFloat(device + kDepthNumbers, first);
        StoreFloat(device + kDepthNumbers + 4, second);
        StoreFloat(device + kDepthNumbers + 8, Real(kZero));
        StoreFloat(device + kDepthNumbers + 12, Real(kZero));
        Changed(device, 8192);
        return ctx.r3.u32;
    }
    case kShadow:
        SetClamp(ctx, base, place, 1);
        SetFilter(ctx, base, place, 2);
        if (True(Call(ctx, base, surface_is_used, surfaces::kShadow1)))
            return Call(ctx, base, texture_choose_surface, place, surfaces::kShadow1);
        return UseUsual(frame.Address(24));
    case kSmoothEdges:
        // Only how it is read; the picture stays
        SetClamp(ctx, base, place, 1);
        SetFilter(ctx, base, place, 1);
        return ctx.r3.u32;
    case kMirror:
    {
        // What a mirror shows, if one is near
        const uint32_t bitmap = Load32(kLightKindNow);
        if (bitmap != kNone && True(Call(ctx, base, device_choose_bitmap, place, bitmap, 0u)))
        {
            SetClamp(ctx, base, place, 0);
            SetFilter(ctx, base, place, 0);
            return ctx.r3.u32;
        }
        return UseUsual(frame.Address(28));
    }
    case kSkyFirst:
    case kSkySecond:
    {
        // Two pictures of the level's sky
        const uint32_t from = kSkyPlaces + (which - kSkyFirst) * 4;
        return Call(ctx, base, texture_set_from_sky, place, Load32(kReflectionPictures + (which - kSkyFirst) * 4), uint32_t(Byte(from)));
    }
    case kLightOnWalls:
    case kMainLight:
    {
        // The light that was worked out for this part of the level when it was made
        const uint32_t part = Load32(kShaderPieceNow), light = part == kNone ? 0 : Load32(kPartLights + part * 4);
        if (light == 0)
            return ctx.r3.u32;
        const uint32_t tag = Load32(light + (which == kLightOnWalls ? 236 : 252));
        if (tag == kNone)
            return ctx.r3.u32;
        const uint32_t bitmap = TagData(tag);
        if (int32_t(Load32(bitmap + 96)) <= 0 || !True(Call(ctx, base, device_choose_bitmap, place, tag, 0u)))
            return ctx.r3.u32;
        SetClamp(ctx, base, place, which == kLightOnWalls ? 1 : 0);
        SetFilter(ctx, base, place, 7);
        if (which == kMainLight)
            return ctx.r3.u32;
        // Some of these pictures hold how strong the light is as well. Then the shaders need the scale for each of three colors
        const uint32_t hasScale = frame.Address(0);
        if (Load8(Load32(bitmap + 100) + 8) == 8)
        {
            Store32(hasScale, 1);
            for (uint32_t row = 0; row < 3; ++row)
            {
                const uint32_t from = light + 8 + row * 72, device = Load32(kDevice), to = device + kLightNumbers + row * 16;
                for (uint32_t i = 0; i < 3; ++i)
                    StoreFloat(to + i * 4, Real(from + i * 24));
                StoreFloat(to + 12, Real(kZero));
                Changed(device, row < 2 ? 2048 : 1024);
            }
        }
        else
            Store32(hasScale, 0);
        return Call(ctx, base, device_set_bool_constants, Load32(kDevice), 10u, hasScale, 1u);
    }
    case kPlainFirst:
    case kPlainFirst + 1:
    case kPlainLast:
        // One of the plain pictures (all black, all white, ..)
        ctx.r6.u64 = place;
        return Call(ctx, base, texture_set_plain);
    case kNoise:
    {
        const uint32_t tag = Load32(Load32(kGameGlobalsTag) + 1272), bitmaps = tag == kNone ? 0 : TagData(tag);
        return Call(ctx, base, device_choose_bitmap, place, Load32(bitmaps + 100), 0u);
    }
    case kLight:
    case kBrightLight:
    {
        // The light so far: what is usual, or what is brighter than that
        const uint32_t surface = which == kLight ? surfaces::kAccumLDR : surfaces::kAccumHDR;
        const uint32_t itsSize = frame.Address(which == kLight ? 80 : 96);
        Call(ctx, base, texture_choose_surface, place, surface);
        SetClamp(ctx, base, place, 1);
        SetFilter(ctx, base, place, 2);
        NoteSize(surface, surface, itsSize);
        SendSize(itsSize);
        return ctx.r3.u32;
    }
    default:
        return ctx.r3.u32;
    }
})

// Copies the colors and the directions of the first pass to where shaders can read them.
//   In:  r3 which part of the screen {top, left, bottom, right}, 2 bytes each
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821787A8, first_pass_copy_results, {
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96 - 80);
    // With smoothed edges the picture is drawn in several pieces, so the chip's own way of copying is used
    if (DrawsInPieces(ctx, base))
    {
        Call(ctx, base, picture_copy_from_chip, surfaces::kAlbedo, 0u, 0u, 0u);
        Call(ctx, base, picture_copy_from_chip, surfaces::kNormal, 1u, 0u, Load32(kTargetLayers) != 0 ? 1u : 0u);
    }
    else
    {
        // Otherwise only this player's part of the screen
        Call(ctx, base, surface_copy_to_memory, surfaces::kAlbedo, 0u, part, uint32_t(Short(part + 2)), uint32_t(Short(part)));
        Call(ctx, base, surface_copy_to_memory, surfaces::kNormal, 1u, part, uint32_t(Short(part + 2)), uint32_t(Short(part)));
    }
    return 1;
})

// Draws the small shapes by which the graphics chip finds out how much of each light can be seen (see lens_flares_draw_tests), in an
// otherwise empty step. Not while the chip counts something else.
//   In:  r3 the view {.., +10688 which player}; r4 (byte) 1: the first kind; r5 (byte) 1: the second kind
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82178B68, view_draw_light_tests, {
    const uint32_t view = ctx.r3.u32;
    const bool first = True(ctx.r4.u32), second = True(ctx.r5.u32);
    if (Load8(kFrameState + 20) != 0)
        return view;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128 - 80);
    Call(ctx, base, rasterizer_set_depth_mode, 1u);
    // Only the depth counts: no colors are drawn
    ChooseTargets(ctx, base, surfaces::kNone, surfaces::kNone);
    UseWindow(ctx, base);
    // The lights that are flares, and those that glow
    if (first)
        Call(ctx, base, lens_flares_draw_tests, Load32(view + 10688), 0u);
    if (second)
        Call(ctx, base, lens_flares_draw_tests, Load32(view + 10688), 1u);
    return ctx.r3.u32;
})

// Puts the particles of all effects on the list of see-through things: those that this player can see.
//   In:  r3 which player, or -1; r4 which step of drawing; only step 1 has any
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821795A8, particles_submit_all, {
    constexpr uint32_t kEmitterSize = 96;
    enum { kHasParticles = 8, kOnlyThroughOwnEyes = 1, kNotThroughOwnEyes = 2 };
    if (ctx.r4.u32 != 1)
        return ctx.r3.u32;
    // Through whose eyes is this? Nobody's if the camera is behind the player
    const uint32_t player = ctx.r3.u32, eyes = LooksThroughOwnEyes(ctx, player) ? player : kNone;
    GuestFrame frame(ctx, base, 144 - 80);
    const uint32_t iterator = frame.Address(4);  // {the list, which one now, ..}
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, TlsSlot(ctx, tls::kContrailSystems));
    // Go through all entries of the table that are in use
    for (uint32_t effect = Call(ctx, base, data_iterator_next, iterator); effect != 0; effect = Call(ctx, base, data_iterator_next,
        iterator))
    {
        if ((Load16(effect + 28) & kHasParticles) == 0)
            continue;
        // Some are only for the player whose own hands or weapon they belong to, others for everybody else
        const bool isOwn = (uint32_t(Byte(effect + 31)) & ShiftLeft(1, eyes)) != 0;
        const uint32_t forWhom = Load8(effect + 30);
        if ((forWhom == kOnlyThroughOwnEyes && !isOwn) || (forWhom == kNotThroughOwnEyes && isOwn))
            continue;
        for (uint32_t handle = Load32(effect + 24); handle != kNone;)
        {
            const uint32_t emitter = TlsElement(ctx, tls::kContrails, handle, kEmitterSize);
            Call(ctx, base, particle_emitters_submit, emitter);
            handle = Load32(emitter + 4);
        }
    }
    return 0;
})

// Puts all trails (stripes behind things that fly) on the list of see-through things.
//   In:  r3 which player, or -1; r4 which step of drawing; only step 1 has any
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82179708, trails_submit_all, {
    enum { kIsReady = 4 };
    if (ctx.r4.u32 != 1)
        return ctx.r3.u32;
    const uint32_t player = ctx.r3.u32, eyes = LooksThroughOwnEyes(ctx, player) ? player : kNone;
    GuestFrame frame(ctx, base, 112 - 80);
    const uint32_t iterator = frame.Address(4);  // {the list, which one now, ..}
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, TlsSlot(ctx, tls::kLightVolumeSystems));
    // Go through all entries of the table that are in use
    for (uint32_t trail = Call(ctx, base, data_iterator_next, iterator); trail != 0; trail = Call(ctx, base, data_iterator_next, iterator))
        if ((Load16(trail + 24) & kIsReady) != 0)
            Call(ctx, base, trail_submit, trail, eyes);
    return 0;
})

// Puts all beams (such as those of lasers) on the lists of what is drawn.
//   In:  r3 which player, or -1; r4 which step of drawing: 1 or 3, all others have none
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821797E0, beams_submit_all, {
    enum { kIsReady = 4 };
    const uint32_t step = ctx.r4.u32;
    if (step != 1 && step != 3)
        return ctx.r3.u32;
    const uint32_t player = ctx.r3.u32, eyes = LooksThroughOwnEyes(ctx, player) ? player : kNone;
    GuestFrame frame(ctx, base, 128 - 80);
    const uint32_t iterator = frame.Address(4);  // {the list, which one now, ..}
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, TlsSlot(ctx, tls::kBeamSystems));
    // Go through all entries of the table that are in use
    for (uint32_t beam = Call(ctx, base, data_iterator_next, iterator); beam != 0; beam = Call(ctx, base, data_iterator_next, iterator))
        if ((Load16(beam + 24) & kIsReady) != 0)
            Call(ctx, base, beam_effect_submit, beam, eyes, step);
    return 0;
})

// Notes numbers for the shaders that color the points; the chip gets them with the next drawing. (device_set_constants does the same for
// the shaders that place the corners.)
//   In:  r3 device {.., +8 bits: which rows have changed, .., +6016 the rows}; r4 first row; r5 the numbers; r6 how many rows; r7 the bits
//        (8 bytes) to add
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8217A188, device_set_pixel_constants, {
    const uint32_t device = ctx.r3.u32, to = device + (ctx.r4.u32 + 376) * 16, from = ctx.r5.u32, rows = ctx.r6.u32;
    // Four rows at a time are read before any of them is written, in case both places overlap
    for (uint32_t done = 0; done < rows;)
    {
        const uint32_t now = rows - done > 3 ? 4 : 1;
        std::array<uint32_t, 16> numbers;
        for (uint32_t i = 0; i < now * 4; ++i)
            numbers[i] = Load32(from + done * 16 + i * 4);
        for (uint32_t i = 0; i < now * 4; ++i)
            Store32((to & ~15u) + done * 16 + i * 4, numbers[i]);
        done += now;
    }
    // Tell the device which rows have changed
    Store64(device + 8, ctx.r7.u64 | ppc::Load64(device + 8));
    return device;
})

// Draws the shadows of the objects that have one of their own: first that of the player's own character, then the others.
//   In:  r3 the view {.., +8560 the shadows' view, .., +10676 which user, +10688 which player}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217BE18, view_draw_object_shadows, {
    constexpr uint32_t kShadows = 0x8272CE7A;
    const uint32_t view = ctx.r3.u32, shadows = view + 8560;
    GuestFrame frame(ctx, base, 112 - 80);
    // The shadow is drawn into the pictures that hold the light
    Call(ctx, base, lighting_targets_begin, Load8(kRenderSettings) != 0 || Load8(kFrameState + 20) != 0 ? 1u : 0u, 1u);
    if (Load8(kShadows) != 0)
    {
        const uint32_t player = Load32(view + 10688);
        uint32_t character = kNone;
        // If the player looks through the eyes of the character, its body isn't drawn, but it has a shadow
        if (Load32(TlsSlot(ctx, tls::kDirectors) + player * 12 + 1412) == 0 && player != kNone)
        {
            character = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (player + 50) * 4);
            if (character != kNone)
                Call(ctx, base, object_draw_own_shadow, shadows, character);
        }
        // All others
        Call(ctx, base, view_draw_extra_objects, shadows, character);
    }
    return Call(ctx, base, device_reset_drawing_modes_helper, Load32(kDevice), 0u);
})

// Draws the shadow of one object, weaker if the object is hard to see (camouflage).
//   In:  r3 the shadows' view; r4 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217C010, object_draw_own_shadow, {
    constexpr uint32_t kCamouflage = 856;
    enum { kNoShadows = 4 };
    const uint32_t shadows = ctx.r3.u32, object = ctx.r4.u32;
    if ((Load32(kGraphicsChoices) & kNoShadows) != 0)
        return shadows;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128 - 80);
    // 1 = the whole shadow
    const double one = Real(kOne), hidden = Real(Data(ctx, object) + kCamouflage);
    const double strength = hidden < Real(kZero) || hidden > one ? one : Single(one - hidden);
    // A list with only this object
    Call(ctx, base, render_state_push);
    Call(ctx, base, visible_add_flat_object, shadows, object);
    if (object != kNone)
        Call(ctx, base, visible_parts_select_object, object, 0u);
    ctx.f2.f64 = one;
    ctx.f1.f64 = strength;
    Call(ctx, base, shadow_draw, shadows);
    Call(ctx, base, textures_clear_all);
    return Call(ctx, base, render_state_pop);
})

// Collects what is drawn in the step of see-through things: parts of the level, and objects.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217C680, see_through_things_collect, {
    GuestFrame frame(ctx, base, 96 - 80);
    Call(ctx, base, see_through_parts_collect, 0u);
    return Call(ctx, base, draw_list_add_collected_objects, 6u);
})

// Draws all that is on the list into the map of a shadow: only depths.
//   In:  r3 which way to look at the front and back of surfaces
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217EC20, shadow_map_draw_list, {
    enum { kIntoShadow = 10 };
    GuestFrame frame(ctx, base, 96 - 80);
    Call(ctx, base, rasterizer_set_depth_mode, ctx.r3.u32);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 2u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 0u);
    // The models, the level, and the other parts of the drawing
    Call(ctx, base, draw_groups_of_view, uint32_t(kIntoShadow), 2u);
    Call(ctx, base, render_parts_do_marked, uint32_t(kIntoShadow));
    return Call(ctx, base, drawing_parts_tell, uint32_t(kIntoShadow));
})

// Draws some shapes whose corners are given directly.
//   In:  r3 which kind of shapes; r4 how many of them; r5 the corners; r6 how many bytes each corner has
//   Out: r3 where the corners were put, or 0
// (name unconfirmed)
H3_REPLACE_INT(8217ED18, shapes_draw_now, {
    constexpr uint32_t kKinds = 0x827372D8;    // the chip's number for each kind
    constexpr uint32_t kCorners = 0x82001D00;  // for each of these: {how many corners each shape adds, how many the first needs more}
    const uint32_t kind = Load32(kKinds + ctx.r3.u32 * 4), corners = Load32(kCorners + kind * 8) * ctx.r4.u32 + Load32(kCorners + 4 + kind * 8);
    return Call(ctx, base, device_draw_corners_now, Load32(kDevice), kind, corners, ctx.r5.u32, ctx.r6.u32);
})
// Draws the shadow of what is on the list now (one object). First the object is drawn as the light sees it, into the map of a shadow: how
// far from the light each point is. Then a box around the shadow is drawn into the scene; for each point in it the shader looks into the
// map whether something is nearer to the light. The stencil (a number for each point) makes sure that only points inside the box count.
//   In:  r3 the shadow's view {.., +4 the light's camera, +140 its matrices, .., +664 a matrix for the box, +716, +720, +724 its size}; f1
//        how strong; f2 how large the object is on the screen: the size of the map depends on it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217D6F8, shadow_draw, {
    constexpr uint32_t kSmall = 0x82035D3C, kEighth = 0x82029C6C, kEight = 0x82026480, kLeast = 16, kMost = 512;
    constexpr uint32_t kTestColor = 0x828C483A, kOtherWay = 0x828C483B, kBackColor = 0x8273A160;
    constexpr uint32_t kBox = 0x82024D28, kShaders = 0x8204B7F8;
    constexpr uint32_t kHalfReal = 0x82022DC0, kMinusHalf = 0x820254E4, kTwo = 0x820242D8, kMinusTwo = 0x82000ABC, kMinusOne = 0x82032938;
    constexpr uint32_t kFifth = 0x8203385C, kTenth = 0x82022DBC, kThreeTenths = 0x82022518, kTwoExactly = 0x82001258;
    enum { kSmallMap = 0, kMiddleMap = 1, kLargeMap = 2, kBest = 3 };
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t view = ctx.r3.u32, matrices = view + 140;
    const double strength = ctx.f1.f64, size = ctx.f2.f64, zero = Real(kZero), one = Real(kOne), half = Real(kHalfReal);
    GuestFrame frame(ctx, base, 768 - 80);

    // How smooth will its edge be? Best in cutscenes, otherwise it depends on how large the object is
    const uint32_t cutscene = TlsSlot(ctx, tls::kCinematics);
    uint32_t quality = kLargeMap;
    if ((cutscene != 0 && Load8(cutscene + 5) != 0) || Load8(kFrameState + 20) != 0)
        quality = kBest;
    else if (size < one)
        quality = size > Real(kSmall) ? kMiddleMap : kSmallMap;
    // How many points has the map? 16 to 512; and how many of them are used, as a multiple of 8
    const auto Limit = [&](int32_t value) { return std::min(std::max(value, int32_t(kLeast)), int32_t(kMost)); };
    const int32_t width = Limit(ppc::Fctiwz(Single(FromWhole(int32_t(Load32(kScreenWidth + 16))) * size)));
    ctx.f1.f64 = Single(FromWhole(width + 1) * Real(kEighth));
    Call(ctx, base, game_ceil);
    const int32_t used = Limit(ppc::Fctiwz(Single(Single(ctx.f1.f64) * Real(kEight))));

    // The object as the light sees it
    Call(ctx, base, view_make_camera, view, uint32_t(width), uint32_t(width));
    Call(ctx, base, render_view_apply_window, view);
    // Keep two settings and the list of parts, as this step makes its own
    const uint32_t saved = Load32(kDrawingSteps + 30860) + 1;
    Store32(kDrawingSteps + 30860, saved);
    Store32(kDrawingSteps + 30864 + saved * 4, Load32(kDrawingSteps + 6276));
    Store32(kDrawingSteps + 30888 + saved * 4, Load32(kDrawingSteps + 30856));
    SaveObjectParts(ctx);
    CallMethod(ctx, base, view, 12);
    Call(ctx, base, device_reset_drawing_modes_helper, Load32(kDevice), 1u);
    PushView(ctx, base, view);
    Call(ctx, base, shadow_map_begin, 1u, uint32_t(used), uint32_t(used));
    Call(ctx, base, shadow_map_draw_list, 3u);
    // Copy the map to where shaders can read it
    const uint32_t part = frame.Address(0);  // {top, left, bottom, right}
    Store16(part, 0);
    Store16(part + 2, 0);
    Store16(part + 4, uint32_t(used));
    Store16(part + 6, uint32_t(used));
    Call(ctx, base, surface_copy_to_memory, surfaces::kShadow1, 4u, part, 0u, 0u);
    Call(ctx, base, device_begin_flat_drawing);
    PopView(ctx, base);

    // Back to the scene. Only the colors may be changed, not how opaque they are
    const auto SetColorMasks = [&](uint32_t mask) {
        Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), mask);
        Call(ctx, base, device_set_color_write_mask_1, Load32(kDevice), mask);
    };
    const auto DrawBox = [&]() { Call(ctx, base, shapes_draw_now, 6u, 14u, kBox, 8u); };
    const auto SetTest = [&](uint32_t test) { Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), test); };
    Call(ctx, base, lighting_targets_begin, 1u, 1u);
    SetColorMasks(7);
    if (True(Call(ctx, base, device_choose_own_shader, 52u, 16u, 0u, 0u)))
    {
        // Mark the points that lie inside of the box, by its sides that face the camera and those that don't
        constexpr uint32_t kFirstRow = 12;
        Call(ctx, base, device_set_model_matrix, view + 664);
        const uint32_t rows = frame.Address(240);  // the size of the box, and a second row with nothing
        StoreFloat(rows, Real(view + 716));
        StoreFloat(rows + 12, one);
        for (uint32_t i = 16; i < 32; i += 4)
            StoreFloat(rows + i, zero);
        StoreFloat(rows + 8, Real(view + 724));
        StoreFloat(rows + 4, Real(view + 720));
        Call(ctx, base, device_set_constants, Load32(kDevice), kFirstRow, rows, 2u, Whole{uint64_t(1) << 60});
        // For the game's makers: show the box in two colors
        const bool showsBox = Load8(kTestColor) != 0;
        const auto SetTestColor = [&](uint32_t color, uint32_t red, uint32_t green, uint32_t blue) {
            StoreFloat(color, Real(red));
            StoreFloat(color + 4, Real(green));
            StoreFloat(color + 8, Real(blue));
            StoreFloat(color + 12, one);
            Call(ctx, base, shader_set_constants, 1u, 1u, color);
        };
        if (showsBox)
        {
            SetMixing(ctx, base, 1);
            SetTestColor(frame.Address(224), kThreeTenths, kThreeTenths, kTenth);
        }
        else
        {
            const uint32_t device = Load32(kDevice);
            Copy(kLastMaterial, kBackColor, 16);
            Call(ctx, base, device_set_pixel_shader, device, 0u);
            if (Load32(kBlendWay) != 0)
            {
                const uint32_t chip = Load32(kDevice);
                Store32(kBlendWay, 0);
                Call(ctx, base, device_set_blend_enable, chip, 0u);
            }
        }
        Call(ctx, base, rasterizer_set_depth_mode, 1u);
        SetTest(6);
        Call(ctx, base, stencil_choose_way, 2u);
        DrawBox();
        Call(ctx, base, device_reset_drawing_modes_helper, Load32(kDevice), 0u);
        if (Load8(kTestColor) != 0)
        {
            SetMixing(ctx, base, 1);
            SetTestColor(frame.Address(176), kTenth, kFifth, kTenth);
        }
        SetTest(2);
        Call(ctx, base, stencil_choose_way, 3u);
        DrawBox();
    }
    Call(ctx, base, stencil_choose_way, Load8(kOtherWay) == 0 ? 6u : 5u);
    Call(ctx, base, device_reset_drawing_modes_helper, Load32(kDevice), 1u);
    const uint32_t color = frame.Address(192);
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(color + i, strength);
    Call(ctx, base, shader_set_constants, 11u, 1u, color);

    // Now the shadow itself, with the shader for this quality
    if (True(Call(ctx, base, device_choose_own_shader, Load32(kShaders + quality * 4), 16u, 0u, 0u)))
    {
        Call(ctx, base, rasterizer_set_depth_mode, 2u);
        SetTest(6);
        SetMixing(ctx, base, 10);
        if (Load32(kAirNow) != uint32_t(-2))
        {
            Store32(kAirNow, uint32_t(-2));
            Call(ctx, base, shader_set_atmosphere, kAirSettings, 1u, 1u);
        }

        // From a point on the screen to a place in the map. Four matrices for that, one after the other
        const uint32_t camera = Load32(kViewNow), cameraMatrices = camera + 140, cameraPlace = camera + 232;
        const auto Number = [&](uint32_t address) { return AsFloat(Load32(address)); };
        const double minusOne = Real(kMinusOne), mapSize = FromWhole(width);
        // 1. From the screen to directions as the camera sees them
        const double wide = Single(minusOne / Real(cameraMatrices + 120)), high = Single(minusOne / Real(cameraMatrices + 140));
        const auto Times = [&](uint32_t offset, double factor) { return float(Single(Real(cameraMatrices + offset) * factor)); };
        const Matrix fromScreen = {{{float(wide), float(zero), Times(152, wide), Times(168, wide)},
                                    {float(zero), float(high), Times(156, high), Times(172, high)},
                                    {0, 0, 1, 0},
                                    {0, 0, 0, 1}}};
        // 2. From the camera to the world, and 3. from the world to the light's view: both are kept as {scale, 3 directions, place}
        const auto FromParts = [&](uint32_t parts) {
            Matrix matrix;
            for (uint32_t i = 0; i < 3; ++i)
                for (uint32_t k = 0; k < 4; ++k)
                    matrix[i][k] = Number(parts + i * 4 + k * 12);
            matrix[3] = {0, 0, 0, 1};
            return matrix;
        };
        const Matrix toWorld = FromParts(cameraMatrices + 56), toLight = FromParts(matrices + 4);
        // 4. How the light's camera makes it flat. It is turned around, and the first two rows have no share of the place
        Matrix toMap;
        for (uint32_t i = 0; i < 4; ++i)
        {
            for (uint32_t k = 0; k < 4; ++k)
                toMap[i][k] = Number(matrices + 120 + k * 16 + i * 4);
        }
        toMap[0][3] = float(zero);
        toMap[1][3] = float(zero);
        // 5. From -1..1 to 0..1, for the part of the map that is used
        const double share = Single(mapSize / FromWhole(int32_t(Load32(kScreenWidth + 16)))), middle = Single(share * half);
        const Matrix toPicture = {{{float(middle), 0, 0, float(middle)},
                                   {0, float(Single(share * Real(kMinusHalf))), 0, float(middle)},
                                   {0, 0, 1, 0},
                                   {0, 0, 0, 1}}};
        const uint32_t rows = frame.Address(368);
        {
            TinyNumbersAreZero tinyNumbersAreZero(ctx);
            const Matrix all = Multiply(toPicture, Multiply(toMap, Multiply(toLight, Multiply(toWorld, fromScreen))));
            for (uint32_t i = 0; i < 16; ++i)
                Store32(rows + i * 4, std::bit_cast<uint32_t>(all[i / 4][i % 4]));
        }
        Call(ctx, base, shader_set_constants, 1u, 3u, rows);

        // From where the light comes
        const uint32_t direction = frame.Address(128);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(direction + i, ppc::Neg(Real(matrices + 80 + i)));
        StoreFloat(direction + 12, zero);
        Call(ctx, base, shader_set_constants, 10u, 1u, direction);

        // From a point of the window to the pictures of the first pass (0 to 1), and to the screen (-1 to 1)
        const auto Edge = [&](uint32_t which) { return Short(kDrawnArea + 8 + which * 2); };  // top, left, bottom, right
        const uint32_t toTexture = frame.Address(208);
        double across = Single(one / FromWhole(Edge(3) - Edge(1))), down = Single(one / FromWhole(Edge(2) - Edge(0)));
        StoreFloat(toTexture, across);
        StoreFloat(toTexture + 4, down);
        StoreFloat(toTexture + 8, Single(across * half));
        StoreFloat(toTexture + 12, Single(down * half));
        Call(ctx, base, shader_set_constants, 7u, 1u, toTexture);
        const uint32_t toScreen = frame.Address(160);
        const double two = Real(kTwo), minusTwo = Real(kMinusTwo);
        across = FromWhole(Edge(3) - Edge(1));
        down = FromWhole(Edge(2) - Edge(0));
        const double left = Single(Single(FromWhole(Edge(1)) * minusTwo) / across), top = Single(Single(FromWhole(Edge(0)) * two) / down);
        StoreFloat(toScreen, Single(two / across));
        StoreFloat(toScreen + 4, Single(minusTwo / down));
        StoreFloat(toScreen + 8, Single(left - one));
        StoreFloat(toScreen + 12, Single(top + one));
        Call(ctx, base, shader_set_constants, 8u, 1u, toScreen);

        // The air between the camera and the shadow: what light it adds, for the near end of the box and for the far one
        const double depth = Real(view + 724);
        const uint32_t middleOfBox = frame.Address(96), lost = frame.Address(0), nearShine = frame.Address(112), farShine = frame.Address(80);
        const double pointSize = Single(Single(two / Real(cameraMatrices + 140)) / FromWhole(int32_t(Load32(kScreenWidth + 4))));
        std::array<double, 3> away;
        for (uint32_t i = 0; i < 3; ++i)
        {
            const double place = Single(Real(matrices + 80 + i * 4) * depth + Real(matrices + 92 + i * 4));
            StoreFloat(middleOfBox + i * 4, place);
            away[i] = Single(Real(cameraPlace + i * 4) - place);
        }
        const auto LengthOf = [&](double x, double y, double z) {
            return Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y)))));
        };
        const double radius = LengthOf(Real(view + 716), Real(view + 720), depth);
        const double distance = LengthOf(away[2], away[1], away[0]);
        const auto GetAir = [&](double more, uint32_t shine) {
            ctx.f1.f64 = more;
            Call(ctx, base, air_get_colors, kAirSettings, cameraPlace, middleOfBox, 0u, lost, shine);
        };
        GetAir(ppc::Neg(radius), nearShine);
        GetAir(radius, farShine);
        // Between both ends it grows evenly: {how much more for each unit of distance}, {how much at the camera}
        const double before = Single(distance - radius), nearest = before > zero ? before : zero;
        double span = Single(Single(distance + radius) - nearest);
        if (!(span > Real(kAlmostNothing)))
            span = Real(kAlmostNothing);
        const double perUnit = Single(one / span), back = ppc::Neg(nearest);
        const uint32_t shine = frame.Address(272);
        for (uint32_t i = 0; i < 3; ++i)
        {
            const double slope = Single(Single(Real(farShine + i * 4) - Real(nearShine + i * 4)) * perUnit);
            StoreFloat(shine + i * 4, slope);
            StoreFloat(shine + 16 + i * 4, Single(slope * back + Real(nearShine + i * 4)));
        }
        Call(ctx, base, shader_set_constants, 4u, 2u, shine);

        // How to turn a depth into a distance, and how large a point of the map and of the screen is
        const uint32_t sizes = frame.Address(144);
        const double toDistance = Single(minusOne / Real(cameraMatrices + 176));
        StoreFloat(sizes, toDistance);
        StoreFloat(sizes + 4, Single(Real(cameraMatrices + 160) * toDistance));
        StoreFloat(sizes + 8, Single(Single(std::sqrt(ppc::LoadDouble(kTwoExactly))) / mapSize));
        StoreFloat(sizes + 12, ppc::Neg(pointSize));
        Call(ctx, base, shader_set_constants, 9u, 1u, sizes);

        // The map, the depths of the scene and the directions of its surfaces
        const auto UseSurface = [&](uint32_t place, uint32_t surface) {
            Call(ctx, base, texture_choose_surface, place, surface);
            SetClamp(ctx, base, place, 1);
            Call(ctx, base, texture_set_edge_mode, place, 1u);
        };
        UseSurface(1, surfaces::kShadow1);
        UseSurface(0, surfaces::kDepthStencil);
        UseSurface(2, surfaces::kNormal);
        DrawBox();
    }

    // Everything as it was
    Call(ctx, base, D3D_SetRenderState6bit, Load32(kDevice), 0u);
    Call(ctx, base, stencil_choose_way, 0u);
    Call(ctx, base, rasterizer_set_depth_mode, 1u);
    SetMixing(ctx, base, 0);
    SetColorMasks(15);
    Call(ctx, base, render_state_stack_pop);
    return Call(ctx, base, render_object_stack_pop);
})
// Copies what was drawn from the graphics chip's own small memory into a texture in the usual memory, where shaders can read it. The chip
// does that as if it drew: a rectangle with three corners, in a special mode. Can also clear the chip's memory at the same time.
//   In:  r3 device; r4 what {bits 0-2 which color, 4 = the depth; bits 4-6 which of several samples; 0x100 clear the color, 0x200 clear the
//        depth; bits 26-31 change the exponent, ..}; r5 which part {left, top, right, bottom}, or 0 for all; r6 the texture; r7 to which
//        place, or 0; r8 which smaller copy, r9 which image of the texture; r10 the color for clearing, or 0; f1 the depth for clearing; on
//        the stack two more values for clearing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82177870, device_copy_to_texture, {
    constexpr uint32_t kNext = 48, kEnd = 56, kDepth = 4;
    constexpr uint32_t kForms = 0x82001EE8, kNoOffset = 0x820191BC, kCorners = 0x82005800, kAHalf = 0x82001918;
    constexpr uint32_t kDraw = 0xC0003600, kEvent = 0xC0004600, kForPieces = 0xC0006000, kForPiecesToo = 0xC0006100;
    enum { kClearsColor = 0x100, kClearsDepth = 0x200 };
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t device = ctx.r3.u32, texture = ctx.r6.u32, copy = ctx.r8.u32, image = ctx.r9.u32;
    const uint32_t place = ctx.r7.u32 != 0 ? ctx.r7.u32 : kNoOffset;
    const uint32_t passedOn = Load32(ctx.r1.u32 + 92), stencil = Load32(ctx.r1.u32 + 100);
    uint32_t flags = ctx.r4.u32, part = ctx.r5.u32, clearColor = ctx.r10.u32;
    const double clearDepth = ctx.f1.f64;
    const uint32_t which = flags & 7;
    GuestFrame frame(ctx, base, 384 - 80);

    // Commands for the chip: where the next one goes. The list is sent when there is no more room
    uint32_t next = 0;
    const auto MakeRoom = [&]() {
        if (next > Load32(device + kEnd))
            next = Call(ctx, base, device_begin_command_part, device);
    };
    const auto BeginCommands = [&]() {
        next = Load32(device + kNext);
        MakeRoom();
    };
    const auto Add = [&](std::initializer_list<uint32_t> commands) {
        for (const uint32_t command : commands)
            Store32(next += 4, command);
    };
    const auto EndCommands = [&]() { Store32(device + kNext, next); };
    const auto Load = [&](uint32_t offset) { return ppc::Load64(device + offset); };
    const auto Mark = [&](uint32_t offset, uint64_t bits) { Store64(device + offset, Load(offset) | bits); };

    // Which samples? If nobody says so: all that the picture has
    if ((flags & 0x70) == 0)
    {
        const uint32_t surface = Load32(which == kDepth ? device + 12448 : device + (which + 3108) * 4), samples = Load16(surface + 24) & 3;
        flags |= samples == 0 ? 16 : samples == 1 ? 80 : 112;
    }
    const double zero = Real(0x82000AF8);
    if (clearColor == 0)
    {
        clearColor = frame.Address(112);
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(clearColor + i, zero);
    }

    // The texture: how large, how many bytes for each point, and where in the memory
    const uint32_t heightAt = frame.Address(32), widthAt = frame.Address(36), addressAt = frame.Address(40);
    const uint32_t rowAt = frame.Address(48), shape = Load32(texture + 36), border = (Load32(texture + 40) >> 31) * 2 + 1;
    const bool isSolid = (Load32(texture + 48) & 0x600) == 0x400;  // a texture with depth: a stack of pictures
    uint32_t width = (isSolid ? shape & 0x7FF : shape & 0x1FFF) + border;
    uint32_t height = (isSolid ? shape >> 11 & 0x7FF : shape >> 13 & 0x1FFF) + border;
    const uint32_t layers = isSolid ? 8 : 1, bytes = Load16(kForms + (Load32(texture + 32) & 63) * 2) >> 3 & 31;
    uint32_t pointsInRow = Load32(texture + 28) >> 17 & 0x3FE0, address = Load32(texture + 32) & 0xFFFFF000;
    if (copy != 0 || image != 0)
    {
        // A smaller copy, or another image than the first one: find out where that is
        Store32(widthAt, width);
        Store32(heightAt, height);
        Store32(rowAt, pointsInRow);
        Store32(addressAt, address);
        Store32(frame.Address(4), heightAt);
        Store32(frame.Address(12), frame.Address(76));
        Store32(frame.Address(20), addressAt);
        Call(ctx, base, texture_locate_image, texture, image & ~(layers - 1), copy, rowAt, frame.Address(80), frame.Address(44),
            frame.Address(72), widthAt);
        height = Load32(heightAt);
        width = Load32(widthAt);
        pointsInRow = bytes == 0 ? 0 : Load32(rowAt) / bytes;
        address = Load32(addressAt);
    }
    if (part == 0)
    {
        part = frame.Address(96);
        Store32(part, 0);
        Store32(part + 4, 0);
        Store32(part + 8, width);
        Store32(part + 12, height);
    }
    // The chip counts from the picture's corner, so the texture's beginning is moved by the difference of both places
    const uint32_t rowsLeft = height - Load32(place + 4);
    const uint32_t acrossBy = Load32(place) - Load32(part), downBy = Load32(place + 4) - Load32(part + 4);
    const uint32_t begin = (downBy * pointsInRow + acrossBy * 32) * bytes + (((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF);

    // The form that the copy gets. Some are written as a relative that the chip can write
    uint32_t form = Load32(texture + 32) & 63;
    switch (form)
    {
    case 54: form = 7; break;
    case 55: form = 16; break;
    case 56: form = 17; break;
    case 27: form = 30; break;
    case 28: form = 31; break;
    case 29: form = 32; break;
    case 22:
    case 23: form = 6; break;
    default: break;
    }
    // How its numbers count (with or without a sign, whole or not)
    const uint32_t kind = Load32(texture + 28) >> 2 & 3, kindIsOne = kind == 1 ? 1 : 0, order = Load32(texture + 40) & 15;
    uint32_t numbers = (order & 1) != 0 ? kindIsOne + 2 : kindIsOne;
    if (Call(ctx, base, draw_way_is_special, form) != 0)
        numbers = 7;
    const uint32_t exponent = (flags >> 26 & 0x3F) | ((order & 14) != 0 ? 0x100 : 0);
    const uint32_t size = (rowsLeft << 16 & 0x3FFF0000) | (pointsInRow & 0x3FFF);
    uint32_t settings = ((((exponent & 0x13F) << 3 | (numbers & 7)) << 6 | (form & 63)) << 7) | (Load32(texture + 32) >> 6 & 3);
    if (isSolid)
    {
        Store32(device + 10820, pointsInRow * height);
        Mark(32, 4);
        settings |= ((layers - 1) & image) << 4 & 0x70;
        settings |= 8;
    }
    const uint32_t mode = (flags & 0x2000) != 0 ? 3 : which == kDepth ? 0 : 1;
    const uint32_t control = mode << 20 | ((flags & 0x377) - 16);
    Store32(device + 10788, settings);
    Store32(device + 10780, begin);
    Store32(device + 10784, size);
    Store32(device + 10776, control);
    Mark(32, 15360);

    // Clearing goes along with it
    const bool clearsDepth = (flags & kClearsDepth) != 0;
    if (clearsDepth)
    {
        ctx.f1.f64 = clearDepth;
        Call(ctx, base, sub_825AA4C8, device, stencil, 0u, passedOn);
    }
    if ((flags & kClearsColor) != 0)
    {
        for (uint32_t i = 0; i < 4; ++i)
            ctx.v1.u32[3 - i] = Load32((clearColor & ~15u) + i * 4);
        Call(ctx, base, sub_825AA5E0, device, stencil, control & 7);
    }

    // The part, up to the next multiple of 8. Is that more than what may be drawn into now?
    const int32_t left = int32_t(Load32(part)), top = int32_t(Load32(part + 4));
    const int32_t right = int32_t((Load32(part + 8) + 7) & ~7u), bottom = int32_t((Load32(part + 12) + 7) & ~7u);
    // Two numbers with 15 bits and a sign in one word
    const auto Lower = [&](uint32_t offset) { return int32_t(Load32(device + offset) << 17) >> 17; };
    const auto Upper = [&](uint32_t offset) { return int32_t(Load32(device + offset) << 1) >> 17; };
    const bool changesArea = left < Lower(10436) || top < Upper(10436) || right > Lower(10440) || bottom > Upper(10440);
    if (changesArea)
        Call(ctx, base, device_set_draw_area, device, uint32_t(left), uint32_t(top), uint32_t(right), uint32_t(bottom));

    // First everything that has changed since the last drawing. Each group of registers has some bits that say which ones
    const auto Write = [&](uint32_t offset, uint32_t firstBit, uint32_t count, uint32_t firstRegister, uint32_t values) {
        const uint64_t bits = Load(offset), mask = ((uint64_t(1) << count) - 1) << firstBit;
        if ((bits & mask) == 0)
            return;
        // They go to the upper end, the first one on top
        Call(ctx, base, device_write_changed_registers, device, Whole{(bits & mask) << (64 - firstBit - count)}, firstRegister,
            device + values);
        Store64(device + offset, Load(offset) & ~mask);
    };
    if (const uint64_t changed = Load(16); changed != 0)
    {
        if ((Load(40) & changed) != 0)
        {
            Call(ctx, base, device_send_depth_settings, device, Whole{changed}, Load32(device + 10560));
            Store64(device + 16, ctx.r3.u64);
        }
        Write(16, 0, 12, 8704, 10548);
        Write(16, 12, 5, 8576, 10528);
        Write(16, 42, 16, 8192, 10368);
        Write(16, 21, 21, 8448, 10444);
    }
    Write(24, 34, 21, 8832, 10596);
    Write(32, 0, 38, 8960, 10680);

    // Is the picture drawn in pieces? Then each piece goes to its own place in the texture
    const uint32_t pieces = Load8(device + 10940);
    bool inPieces = (pieces & 0x10) != 0;
    if (!inPieces && (pieces & 0x20) != 0)
    {
        inPieces = true;
        for (uint32_t i = 0; i < 5 && inPieces; ++i)
        {
            const uint32_t wanted = Load32(device + 12432 + i * 4);
            inPieces = Load32(device + 12720 + i * 4) == wanted || wanted == 0;
        }
    }
    if (inPieces)
    {
        BeginCommands();
        Add({kForPiecesToo, 0});
        for (uint32_t i = 0; i < Load32(device + 12740); ++i)
        {
            const uint32_t piece = device + 12984 + i * 8;  // where it begins
            const uint32_t itsBegin = (Load32(piece + 4) * pointsInRow + Load32(piece) * 32) * bytes + begin;
            Add({kForPieces, ShiftLeft(3, i * 2), 0xC0012D01, 0x00040319, itsBegin});
            EndCommands();
            MakeRoom();
        }
        Add({kForPieces, Load32(device + 12700), kForPiecesToo, Load32(device + 12704)});
        EndCommands();
    }

    // Wait until everything is drawn, then the settings for copying
    BeginCommands();
    if ((Load8(device + 10942) & 8) != 0)
    {
        Add({kEvent, 6, kEvent, 6, kEvent, 6});
        Store8(device + 10942, Load8(device + 10942) & 0xF7);
    }
    Add({0xC0003B00, 256, 0xC0102B00, 0, 15});
    Call(ctx, base, memory_copy, next + 4, kCorners, 60u);  // the small program for the corners
    next += 60;
    Add({0x12180, 0x10002, 0, 8712, 6, 8704, 0});
    uint32_t depthSettings = 0;
    if (clearsDepth)
    {
        const uint32_t bits = Load8(device + 10942);
        Store8(device + 10941, Load8(device + 10941) | 4);
        depthSettings = Load32(device + 10560) & ~15u;
        Mark(16, 0x20000);
        depthSettings |= (((bits & ~8u) | (bits >> 2 & 8)) >> 3 & 7) & ~2u;
    }
    Add({1480, 0x20000});
    EndCommands();
    Call(ctx, base, device_send_depth_settings, device, Whole{256}, depthSettings);
    BeginCommands();
    Add({0x22100, 0xFFFF, 0, 0, 8851, 0, 0x22204, 0x10000, 0x10000, 768, 8978, 0xFFFF, 8205, 0});
    // All of these were changed: the next drawing has to send them again
    Mark(16, uint64_t(7) << 39);
    Mark(24, uint64_t(1) << 35);
    Mark(16, 128 | 64 | 32);
    Mark(32, 0x80000);
    Mark(16, uint64_t(1) << 44);
    EndCommands();
    if (kind == 3 && which != kDepth)
    {
        // The texture stores dark colors more finely: then the picture's own form must not do that as well
        const uint32_t target = which == 0 ? 0 : which + 1, surface = Load32(device + (target + 2593) * 4);
        if ((surface & 0xF0000) == 0x10000)
        {
            MakeRoom();
            Add({target + 8193, surface & 0x03F00FFF});
            Mark(16, (uint64_t(1) << 63) >> (target + 7));
            EndCommands();
        }
    }

    // The three corners of the rectangle
    MakeRoom();
    const uint32_t corners = Call(ctx, base, device_get_constant_room, device, 6u, 4u);
    if (corners == 0)
    {
        EndCommands();
        return 0;
    }
    const uint32_t cornersForChip = (((corners >> 20) + 512) & 0x1000) + (corners & 0x1FFFFFFF);
    const double shift = (Load32(device + 10688) & 1) != 0 ? zero : Real(kAHalf);  // the middle of a point, or its corner
    const double firstX = Single(FromWhole(left) - shift), firstY = Single(FromWhole(top) - shift);
    const double lastX = Single(FromWhole(right - left) + firstX), lastY = Single(FromWhole(bottom - top) + firstY);
    StoreFloat(corners, firstX);
    StoreFloat(corners + 4, firstY);
    StoreFloat(corners + 8, lastX);
    StoreFloat(corners + 12, firstY);
    StoreFloat(corners + 16, lastX);
    StoreFloat(corners + 20, lastY);
    Add({0x54800, cornersForChip | 3, 0x1000001A, 0, 0, 0, 0, 0x25000, 0, 0, 0});
    Add({Load32(device + 12708) | kDraw, 0x30088});
    EndCommands();
    MakeRoom();
    Add({kEvent, 6, 8199, Load32(device + 10396)});
    EndCommands();
    if (changesArea)
        Call(ctx, base, device_set_draw_area, device, uint32_t(Lower(10436)), uint32_t(Upper(10436)), uint32_t(Lower(10440)),
            uint32_t(Upper(10440)));

    // The processor must not see old numbers of the texture: tell the chip which memory was changed
    Store32(texture + 8, Load32(device + 10908));
    const uint32_t changedBytes = rowsLeft * pointsInRow * bytes * layers;
    Mark(16, 0x80000 | 8);
    Mark(24, 0x80000000);
    Mark(16, 0x10000 | 0x8000 | 2048 | 256);
    BeginCommands();
    Add({2609, 0x03000100, 0x00010A2F, (changedBytes + 8191) & 0xFFFFF000, begin & 0xFFFFF000, 0xC0043C00, 3, 2609, 0, 0x80000000, 8});
    Store32(device + 10776, 0);
    Store32(device + 10788, 0);
    Add({8984, 0, 8987, 0});
    const uint32_t group = Load32(device + 10908);
    EndCommands();
    if (group != 0)
    {
        // When this group of commands is done, the texture is ready
        Store32(texture + 8, group);
        Store32(texture + 12, group);
        return 0;
    }
    // While a list of commands is only recorded, nobody knows its group yet: note the texture for later
    if ((Load32(device + 10912) & Load32(texture)) == 0)
        return 0;
    uint32_t note = Load32(device + 13508);
    if (note >= Load32(device + 13512))
        note = Call(ctx, base, sub_825AA870, device);
    Store32(note, (left < 0 ? 0xC0000000 : 0) | (texture >> 2 & 0x3FFFFFFF) | 0x40000000);
    Store32(note + 4, kNone);
    Store32(device + 13508, note + 8);
    return note;
})
