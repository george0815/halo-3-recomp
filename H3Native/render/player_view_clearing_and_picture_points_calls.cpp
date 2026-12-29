// How a player's view is drawn from start to end; which lights count in it; clearing what is drawn into; reading single points out of pictures
// in all their formats; corners of shapes for the graphics chip; and a few pieces of mathematics (matrices, powers of two)

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820ADFB8, scenario_point_get_cluster);
H3_GAME_FUNCTION(820C43E8, game_frexp);  // frexp
H3_GAME_FUNCTION(820C44E8, frexp_mantissa_scale);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(8210FDD0, sound_source_update_place);
H3_GAME_FUNCTION(82145CA0, graphics_resource_lock);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(82148950, screen_scale_and_offset);
H3_GAME_FUNCTION(82148C88, camera_get_projection);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214D8D0, buffer_unlock);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82151F10, device_set_view_area_inside);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82152328, device_set_camera);
H3_GAME_FUNCTION(82152520, matrix4x4_multiply_matrix4x3);
H3_GAME_FUNCTION(82153E00, view_find_cluster);
H3_GAME_FUNCTION(8215EDA8, model_corner_copy_to_list);
H3_GAME_FUNCTION(82160D00, texture_describe_copy);
H3_GAME_FUNCTION(821612F8, texture_get_image_offset);
H3_GAME_FUNCTION(82161858, texture_format_get_element_sizes);
H3_GAME_FUNCTION(821618B8, texture_get_first_packed_copy);
H3_GAME_FUNCTION(82161910, texture_get_place_in_pattern);
H3_GAME_FUNCTION(821619C0, picture_block_read_point);
H3_GAME_FUNCTION(82161C58, dxt1_block_get_color);
H3_GAME_FUNCTION(82161EF8, console_curve_to_light);
H3_GAME_FUNCTION(82164F90, area_shares_update);
H3_GAME_FUNCTION(82165CA8, water_prepare_camera);
H3_GAME_FUNCTION(821660F8, parts_sort_step);
H3_GAME_FUNCTION(82166220, chud_draw_turbulence);
H3_GAME_FUNCTION(82166490, controller_get_fade);
H3_GAME_FUNCTION(82166568, screen_get_fade);
H3_GAME_FUNCTION(821665F8, screen_layer_prepare);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(82169B30, device_send_depth_settings);
H3_GAME_FUNCTION(82169EC8, color_pack_for_target);
H3_GAME_FUNCTION(8216A248, game_ldexp);  // ldexp
H3_GAME_FUNCTION(8216A428, device_clear_rectangle);
H3_GAME_FUNCTION(8216AA78, screen_effects_sum);
H3_GAME_FUNCTION(8216AD08, view_update_brightness);
H3_GAME_FUNCTION(8216BD70, clip_planes_update);
H3_GAME_FUNCTION(8216C2A0, lights_choose_and_send);
H3_GAME_FUNCTION(8216C730, sky_settings_add_all);
H3_GAME_FUNCTION(8216CA48, shader_set_atmosphere);
H3_GAME_FUNCTION(8216CD20, distortion_target_begin);
H3_GAME_FUNCTION(8216CD78, device_get_activity);
H3_GAME_FUNCTION(8216CEC0, renderer_begin_pieces);
H3_GAME_FUNCTION(8216D1C0, renderer_draws_in_pieces);
H3_GAME_FUNCTION(8216D2B8, depth_stencil_fill_draw);
H3_GAME_FUNCTION(8216E508, decal_queue_if_visible);
H3_GAME_FUNCTION(8216E730, view_draw_surfaces);
H3_GAME_FUNCTION(8216EDB0, device_set_brightness);
H3_GAME_FUNCTION(82175948, shader_set_known_value);
H3_GAME_FUNCTION(82177218, glow_draw_part);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(82178860, shader_set_first_switch);
H3_GAME_FUNCTION(821788B0, view_draw_on_top);
H3_GAME_FUNCTION(82178B68, view_draw_light_tests);
H3_GAME_FUNCTION(82178D90, view_draw_first_pass);
H3_GAME_FUNCTION(82179140, light_targets_begin);
H3_GAME_FUNCTION(8217BE18, view_draw_object_shadows);
H3_GAME_FUNCTION(8217BF18, lighting_targets_begin);
H3_GAME_FUNCTION(8217F490, view_draw_see_through_things);
H3_GAME_FUNCTION(8217F900, surface_is_used);
H3_GAME_FUNCTION(8217F970, view_submit_drifting_fog);
H3_GAME_FUNCTION(8217FA98, view_draw_lit);
H3_GAME_FUNCTION(82182A38, view_draw_light_shafts);
H3_GAME_FUNCTION(82183068, visibility_questions_update);
H3_GAME_FUNCTION(821835E0, lens_flares_draw);
H3_GAME_FUNCTION(82184010, renderer_begin_targets);
H3_GAME_FUNCTION(821841A0, view_prepare_drifting_fog);
H3_GAME_FUNCTION(82184298, picture_finish_colors_and_glow);
H3_GAME_FUNCTION(82186930, hud_draw_view);
H3_GAME_FUNCTION(8218DE28, player_marks_draw);
H3_GAME_FUNCTION(8218E730, screen_get_areas);
H3_GAME_FUNCTION(8218EAB8, hud_draw_back_list);
H3_GAME_FUNCTION(8218EE00, screen_draw_player_fade);
H3_GAME_FUNCTION(821950C8, device_wait_for);
H3_GAME_FUNCTION(8229A740, player_view_draw_fade);
H3_GAME_FUNCTION(822A6CB0, half_to_float);
H3_GAME_FUNCTION(822B7BA8, corner_copy_to_list);
H3_GAME_FUNCTION(822FEAC8, dxt5_alpha_get);
H3_GAME_FUNCTION(8244B7C0, water_ripples_apply);
H3_GAME_FUNCTION(8244BA60, water_ripples_make_slopes);
H3_GAME_FUNCTION(8244BC20, water_tessellate);
H3_GAME_FUNCTION(8244BD40, underwater_fog_draw);
H3_GAME_FUNCTION(8244BF08, water_draw);
H3_GAME_FUNCTION(8244C9C8, matrix4x4_inverse);
H3_GAME_FUNCTION(8244CBD0, matrix4x4_determinant);
H3_GAME_FUNCTION(8244CE98, render_begin_light_pass);
H3_GAME_FUNCTION(8244D0B8, render_objects_add_new);
H3_GAME_FUNCTION(8245D440, best_sixteen_insert);
H3_GAME_FUNCTION(8246EEC8, view_draw_menus_and_frames);
H3_GAME_FUNCTION(82472128, player_sees_through_helmet);
H3_GAME_FUNCTION(824722F8, player_view_draw_light_flares);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82593B00, game_ctrlfp);
H3_GAME_FUNCTION(82593C48, game_sptype);
H3_GAME_FUNCTION(82593CD0, game_copysign);
H3_GAME_FUNCTION(82596D68, game_handle_qnan2);
H3_GAME_FUNCTION(82596EC0, game_except2);
H3_GAME_FUNCTION(825A9EF8, D3DDevice_EndTiling);
PPC_EXTERN_FUNC(sub_825AA3B8);
PPC_EXTERN_FUNC(sub_825F0E78);
PPC_EXTERN_FUNC(sub_825F1290);
PPC_EXTERN_FUNC(sub_825F1730);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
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
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    using h3::native::CallIndirect;

    // Divides whole numbers as the original does: by 0 gives 0 here
    uint32_t Divide(uint32_t value, uint32_t by) { return by == 0 ? 0 : value / by; }
    // Shifts to the left as the console does: by 32 or more, nothing is left
    uint32_t ShiftLeft(uint32_t value, uint32_t by) { return (by & 63) > 31 ? 0 : value << (by & 63); }

    // A number that the console has in a register for whole numbers, as one with a point
    double FromWhole(int64_t value) { return Single(double(value)); }

    // The address by which the processor reads a piece of the graphics chip's memory
    uint32_t ChipAddress(uint32_t address)
    {
        return (((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF) - 0x40000000;
    }

    float AsFloat(uint32_t bits) { return std::bit_cast<float>(bits); }

    // The console's vector unit works out c - a * b as -(a * b - c), which can give another 0 (-0)
    // The number with the other sign. The compiler must not combine this with the calculation around it: if something isn't a number (NaN),
    // its sign would be another one than in the original
    float Negative(float value)
    {
        uint32_t bits = std::bit_cast<uint32_t>(value) ^ 0x80000000;
        asm("" : "+r"(bits));
        return std::bit_cast<float>(bits);
    }
    float Difference(float c, float a, float b) { return Negative(a * b - c); }
    // The sum of four products, one after the other; the last one is added first
    float Sum(const float* a, const float* b)
    {
        return (((0.0f + a[3] * b[3]) + a[2] * b[2]) + a[1] * b[1]) + a[0] * b[0];
    }
    // The sum of three products, in the same order
    float SumOfThree(const float* a, const float* b)
    {
        return a[2] * b[2] + (a[1] * b[1] + a[0] * b[0]);
    }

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

    // A fraction in 16 bits, as the graphics chip reads it: 1 bit sign, 5 bits exponent, 10 bits value
    uint32_t ToHalf(uint32_t bits)
    {
        const uint32_t size = bits & 0x7FFFFFFF, sign = bits >> 16 & 0x8000, exponent = size >> 23, digits = size >> 13 & 0x3FF;
        const float value = AsFloat(size);
        if (value != value || value > 65504.0f)
            return sign | 0x7FFF;
        if (exponent > 0x70)
            return sign | (((exponent - 0x70) << 10) + digits);
        const uint32_t tooSmall = 0x71 - exponent;
        return sign | (tooSmall > 31 ? 0 : (0x400 + digits) >> tooSmall);
    }

    // Whether light goes into two pictures: what is bright goes into the second one
    uint32_t TwoLightTargets()
    {
        return Load8(kRenderSettings) != 0 || Load8(kFrameState + 20) != 0 ? 1 : 0;
    }
}

// Lets the processor write to a buffer that the graphics chip also uses.
//   In:  r3 the buffer {.., +24 its two memories}; r4 and r5 unused; r6 bits: how
//   Out: r3 = the address by which to write there
// (name unconfirmed)
H3_REPLACE_INT(8215ECD8, buffer_lock, {
    constexpr uint32_t kAlways = 2;  // a bit that belongs to every lock of this kind
    const uint32_t buffer = ctx.r3.u32, bits = ctx.r6.u32 | kAlways, memory = Load32(buffer + 24), size = Load32(buffer + 28);
    GuestFrame frame(ctx, base, 96 - 80);
    // The ninth value goes over the stack
    Store32(frame.Address(4), 0);
    return Call(ctx, base, graphics_resource_lock, buffer, 12u, 0u, memory, 0u, memory, size, bits);
})

// Copies the three corners of a triangle of a model to where the graphics chip reads them.
//   In:  r3 the corners, 24 bytes each; r4 the box they lie in, or 0; r5 which corner in the list ends the triangle; r6 the list of
//        corners: 16 bits each; r8 where to put them
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8215ED20, triangle_copy_model_corners, {
    const uint32_t corners = ctx.r3.u32, box = ctx.r4.u32, last = ctx.r6.u32 + ctx.r5.u32 * 2, out = ctx.r8.u32;
    GuestFrame frame(ctx, base, 144 - 80);
    // Read all three before anything is written
    const uint32_t third = Load16(last), second = Load16(last - 2), first = Load16(last - 4);
    Call(ctx, base, model_corner_copy_to_list, corners, box, first, 0u, out);
    Call(ctx, base, model_corner_copy_to_list, corners, box, second, 1u, out);
    Call(ctx, base, model_corner_copy_to_list, corners, box, third, 2u, out);
    // Others may read them only when all of it is there
    h3::native::cseries::atomics::Barrier();
    return ctx.r3.u32;
})

// Copies one corner of a model to where the graphics chip reads it, sorted by kinds of numbers. A model keeps its corners packed: each
// number has 16 bits and says how far from one side of the model's box to the other it is.
//   In:  r3 the corners, 24 bytes each {x, y, z, unused, where on the picture: two, +12 the direction, packed into 32 bits}; r4 the box
//        {.., +4 for each number: smallest, largest}, or 0: leave them between 0 and 1; r5 which corner; r6 where in the list: its how
//        manieth; r7 the list {places, +36 where on the picture, +60 directions, +96 numbers of the corners}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8215EDA8, model_corner_copy_to_list, {
    constexpr uint32_t kUnpack = 0x82000F50;  // 1/511, 1/1023 and 1/1023
    const uint32_t corner = ctx.r5.u32, from = ctx.r3.u32 + corner * 24, box = ctx.r4.u32, which = ctx.r6.u32, list = ctx.r7.u32;
    const uint32_t place = list + which * 12, picture = list + which * 8 + 36, direction = list + 60 + which * 12;
    ppc::FlushModeOff flushModeOff(ctx);
    // The five numbers from 0 to 1: three for the place, two for the picture
    double numbers[5];
    constexpr uint32_t kOffsets[5] = {0, 2, 4, 8, 10};
    for (uint32_t i = 0; i < 5; ++i)
        numbers[i] = Single(FromWhole(Load16(from + kOffsets[i])) * Real(kRandomToUnit));
    uint32_t leftover = Load16(from + 8);
    if (box == 0)
    {
        for (uint32_t i = 0; i < 5; ++i)
            StoreFloat(i < 3 ? place + i * 4 : picture + (i - 3) * 4, numbers[i]);
        leftover = list + which * 8;
    }
    else
    {
        // From one side of the box to the other
        for (uint32_t i = 0; i < 5; ++i)
        {
            const double smallest = Real(box + 4 + i * 8), size = Single(Real(box + 8 + i * 8) - smallest);
            StoreFloat(i < 3 ? place + i * 4 : picture + (i - 3) * 4, Single(size * numbers[i] + smallest));
        }
    }
    Store32(list + (which + 24) * 4, corner);
    // The direction: three numbers with a sign, of 10, 11 and 11 bits
    const uint32_t packed = Load32(from + 12);
    const int32_t parts[3] = {int32_t(packed << 22) >> 22, int32_t(packed << 11) >> 21, int32_t(packed) >> 21};
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(direction + i * 4, float(parts[i]) * float(Real(kUnpack + i * 4)));
    // Others may read it only when all of it is there
    h3::native::cseries::atomics::Barrier();
    return leftover;
})

// Tells that the processor has finished writing to a buffer, if this thread may draw at all.
//   In:  r3 what the buffer belongs to {.., +4 the buffer}
//   Out: r3 = 1, or 0 when there is no graphics chip (then nothing happens)
// (name unconfirmed)
H3_REPLACE_INT(8215F828, thread_buffer_unlock, {
    const uint32_t owner = ctx.r3.u32;
    // A thread that doesn't draw has nothing to unlock
    if (TlsSlot(ctx, tls::kDrawState) == 0)
        return 1;
    if (Load32(kDevice) == 0)
        return 0;
    GuestFrame frame(ctx, base, 96 - 80);
    Call(ctx, base, buffer_unlock, Load32(owner + 4));
    return 1;
})

// Copies the three corners of a triangle of a particle to where the graphics chip reads them.
//   In:  r3 the corners, 32 bytes each; r4 which corner in the list ends the triangle; r5 the list of corners: 16 bits each; r7 where to
//        put them
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8215F930, triangle_copy_particle_corners, {
    const uint32_t corners = ctx.r3.u32, last = ctx.r5.u32 + ctx.r4.u32 * 2, out = ctx.r7.u32;
    GuestFrame frame(ctx, base, 144 - 80);
    // Read all three before anything is written
    const uint32_t third = Load16(last), second = Load16(last - 2), first = Load16(last - 4);
    Call(ctx, base, corner_copy_to_list, corners, first, 0u, out);
    Call(ctx, base, corner_copy_to_list, corners, second, 1u, out);
    Call(ctx, base, corner_copy_to_list, corners, third, 2u, out);
    // Others may read them only when all of it is there
    h3::native::cseries::atomics::Barrier();
    return ctx.r3.u32;
})
// Reads one point of a picture, in any of the formats that pictures can have. The picture lies in the graphics chip's memory as the chip
// likes it: its small copies far away or packed together, its points in blocks or in a pattern of 32 x 32.
//   In:  r3 where the color goes {how opaque, red, green, blue}; r4 the picture's head {.., +4 width, +6 height, +8 (byte) depth, +9 bits,
//        +10 kind, +12 format, .., +21 (byte) how light and dark are stored}; r5 the chip's description of the picture {.., +32 where it
//        is, .., +40, +44, +48 where its small copies are}; r6 which point: two numbers from 0 to 1; r7 which of several images (such as
//        the sides of a cube); r8 which small copy; r9 (byte) 1: a place outside counts as the edge, 0: the picture goes on there
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8215FEB8, picture_read_point, {
    enum { kFlat = 0, kSpace = 1, kCube = 2, kList = 3 };
    enum {
        kAlpha = 0, kGray = 1, kAlphaIsGray = 2, kAlphaAndGray = 3, k565 = 6, k1555 = 8, k4444 = 9, kNoAlpha888 = 10, k8888 = 11,
        kDxt1 = 14, kDxt3 = 15, kDxt5 = 16, kThreeFloats = 20, kSigned88 = 22, k88 = 23, kFourFloats = 24, kFourHalves = 25,
        kSigned8888 = 26, kBlockGray = 31, kBlockAlpha = 37, kBlockWhite = 38, kBlockGrayAndAlpha = 39, kLastFormat = 39
    };
    enum { kInPattern = 8, kPackedTogether = 0x800 };
    enum { kConsoleCurve = 1, kSquare = 2, kPower = 5 };
    constexpr uint32_t kByte = 0x82039294, kFiveBits = 0x82000B9C, kSixBits = 0x82058768, kFourBits = 0x8203AA44;  // 1/255, 1/31, ..
    constexpr uint32_t kSignedByte = 0x82000D68, kExponent = 0x82058870;                                            // 1/127; 2.2
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t out = ctx.r3.u32, picture = ctx.r4.u32, texture = ctx.r5.u32, point = ctx.r6.u32, image = ctx.r7.u32;
    const bool stopsAtEdge = True(ctx.r9.u32);
    int32_t copy = int32_t(ctx.r8.u32);
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t alpha = out, red = out + 4, green = out + 8, blue = out + 12;
    // Black, if nothing can be read
    StoreFloat(alpha, one);
    for (const uint32_t color : {red, green, blue})
        StoreFloat(color, zero);
    // Is there such an image?
    const int32_t kind = Short(picture + 10), which = int32_t(image);
    if (kind == kSpace || (kind == kFlat && which != 0) || (kind == kCube && (which < 0 || which >= 6)) ||
        (kind == kList && (which < 0 || which >= Byte(picture + 8))))
        return out;
    const uint32_t largest = Load32(texture + 32) & 0xFFFFF000;
    if (largest == 0 && (Load32(texture + 48) & 0xFFFFF000) == 0)
        return out;

    // Only the small copies that there are
    const int32_t first = int32_t(Load32(texture + 44) >> 2 & 15), last = int32_t(Load32(texture + 44) >> 6 & 15);
    copy = std::min(std::max(copy, first), last);
    const int32_t width = std::max(Short(picture + 4) >> copy, 1), height = std::max(Short(picture + 6) >> copy, 1);

    GuestFrame frame(ctx, base, 368 - 80);
    // Rounds down, by the game's own function
    const auto Floor = [&](double value) {
        ctx.f1.f64 = value;
        Call(ctx, base, game_floor);
        return Single(ctx.f1.f64);
    };
    // Which point is that? Outside of the picture it is the one at the edge, or the picture begins again
    const auto Inside = [&](int32_t place, int32_t size) {
        if (stopsAtEdge)
            return std::min(std::max(place, 0), size - 1);
        const double sizeAsFloat = FromWhole(size);
        return place - ppc::Fctiwz(Single(Floor(Single(FromWhole(place) / sizeAsFloat)) * sizeAsFloat));
    };
    const int32_t unboundX = int32_t(ToWhole(Floor(Single(Real(point) * FromWhole(width)))));
    const int32_t unboundY = int32_t(ToWhole(Floor(Single(Real(point + 4) * FromWhole(height)))));
    const uint32_t x = uint32_t(Inside(unboundX, width)), y = uint32_t(Inside(unboundY, height));

    // How this small copy lies in the memory
    const uint32_t shape = frame.Address(48), packed = frame.Address(112), blockWidthAt = frame.Address(36), blockHeightAt = frame.Address(32);
    const uint32_t level = uint32_t(copy);
    Call(ctx, base, texture_describe_copy, texture, level, shape);
    const uint32_t imageOffset = Call(ctx, base, texture_get_image_offset, texture, image, level);
    uint32_t address = Load32(texture + 48) & 0xFFFFF000;
    if (copy == 0 || address == 0)
        address = Load32(texture + 32) & 0xFFFFF000;
    const uint32_t chipFormat = Load32(shape + 16) & 0x3F;
    address = ChipAddress(address + imageOffset);
    Call(ctx, base, texture_format_get_element_sizes, chipFormat, blockWidthAt, blockHeightAt);
    const uint32_t row = Load32(shape + 20), bytes = Load32(shape + 44);  // bytes in a row of blocks, and in a block
    const uint32_t blockX = Divide(x, Load32(blockWidthAt)), blockY = Divide(y, Load32(blockHeightAt));

    // The smallest copies stand together in one block of the memory; from which one on?
    uint32_t firstPacked = kNone;
    if ((Load32(texture + 48) & kPackedTogether) != 0)
    {
        firstPacked = Call(ctx, base, texture_get_first_packed_copy, uint32_t(Short(picture + 4)), uint32_t(Short(picture + 6)),
            Load32(texture + 40) >> 31);
    }
    const bool isPacked = firstPacked <= level;
    uint32_t packedX = 0, packedY = 0;
    if (isPacked)
    {
        Call(ctx, base, sub_825F1290, texture, packed);
        const uint32_t within = Call(ctx, base, sub_825F1730, uint32_t(Short(picture + 4)), uint32_t(Short(picture + 6)),
                                     uint32_t(Byte(picture + 8)), level, chipFormat, 1u, Load32(texture + 40) >> 31);
        // Its place in that block is given as bytes: make it a column and a row
        address -= within;
        const uint32_t blocks = Divide(within, Load32(packed + 44)), inRow = Load32(packed + 32);
        packedY = Divide(blocks, inRow);
        packedX = blocks - packedY * inRow;
    }
    if ((Load8(picture + 9) & kInPattern) == 0)
        address += (packedY + blockY) * row + (packedX + blockX) * bytes;
    else
    {
        // The chip's pattern: points that are close together in the picture are so in the memory too
        const uint32_t inRow = isPacked ? Divide(Load32(packed + 20), Load32(packed + 44)) : Divide(row, bytes);
        address += Call(ctx, base, texture_get_place_in_pattern, packedX + blockX, packedY + blockY, inRow, bytes) * bytes;
    }

    // Now read it. Whole numbers become 0 to 1 (or -1 to 1)
    const auto Set = [&](uint32_t to, uint32_t value, uint32_t scale) { StoreFloat(to, Single(FromWhole(int32_t(value)) * Real(scale))); };
    const auto SetAll = [&](uint32_t opaque, uint32_t r, uint32_t g, uint32_t b) {
        Set(green, g, kByte);
        Set(red, r, kByte);
        Set(blue, b, kByte);
        Set(alpha, opaque, kByte);
    };
    const auto SignedByte = [&](uint32_t to, uint32_t at) { StoreFloat(to, Single(FromWhole(Byte(at)) * Real(kSignedByte))); };
    // One number of a block of 4 x 4
    const auto InBlock = [&](uint32_t block) { return Call(ctx, base, dxt5_alpha_get, block, x & 3, y & 3) & 0xFF; };
    const auto Half = [&](uint32_t to, uint32_t at) {
        Call(ctx, base, half_to_float, uint32_t(Load16(at)));
        StoreFloat(to, Single(ctx.f1.f64));
    };
    const uint32_t color = frame.Address(0);  // {blue, green, red, how opaque}, a byte each
    switch (uint32_t(Short(picture + 12)))
    {
    case kAlpha:
        Set(alpha, Load8(address), kByte);
        for (const uint32_t to : {green, blue, red})
            StoreFloat(to, zero);
        break;
    case kGray:
        StoreFloat(alpha, one);
        for (const uint32_t to : {red, green, blue})
            Set(to, Load8(address), kByte);
        break;
    case kAlphaIsGray:
        for (const uint32_t to : {red, green, blue, alpha})
            Set(to, Load8(address), kByte);
        break;
    case kAlphaAndGray:
    {
        const uint32_t both = Load16(address);
        for (const uint32_t to : {red, green, blue})
            Set(to, both & 0xFF, kByte);
        Set(alpha, both >> 8, kByte);
        break;
    }
    case k565:
    {
        const uint32_t all = Load16(address);
        StoreFloat(alpha, one);
        Set(red, all >> 11, kFiveBits);
        Set(blue, all & 31, kFiveBits);
        Set(green, all >> 5 & 63, kSixBits);
        break;
    }
    case k1555:
    {
        const uint32_t all = Load16(address);
        StoreFloat(alpha, FromWhole(all >> 15));
        Set(green, all >> 5 & 31, kFiveBits);
        Set(red, all >> 10 & 31, kFiveBits);
        Set(blue, all & 31, kFiveBits);
        break;
    }
    case k4444:
    {
        const uint32_t all = Load16(address);
        Set(alpha, all >> 12, kFourBits);
        Set(red, all >> 8 & 15, kFourBits);
        Set(green, all >> 4 & 15, kFourBits);
        Set(blue, all & 15, kFourBits);
        break;
    }
    case kNoAlpha888:
    case k8888:
    {
        const uint32_t all = Load32(address);
        SetAll(all >> 24, all >> 16 & 0xFF, all >> 8 & 0xFF, all & 0xFF);
        if (Short(picture + 12) == kNoAlpha888)
            StoreFloat(alpha, one);
        break;
    }
    case k88:
    {
        const uint32_t both = Load16(address);
        StoreFloat(alpha, one);
        Set(blue, both & 0xFF, kByte);
        Set(green, both >> 8, kByte);
        StoreFloat(red, zero);
        break;
    }
    case kSigned8888:
        SignedByte(blue, address + 1);
        SignedByte(alpha, address);
        SignedByte(green, address + 2);
        SignedByte(red, address + 3);
        break;
    case kSigned88:
        SignedByte(green, address + 1);
        SignedByte(red, address);
        break;
    case kThreeFloats:
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(red + i * 4, Real(address + i * 4));
        break;
    case kFourFloats:
        StoreFloat(alpha, Real(address));
        StoreFloat(blue, Real(address + 4));
        StoreFloat(green, Real(address + 8));
        StoreFloat(red, Real(address + 12));
        break;
    case kFourHalves:
        Half(alpha, address);
        Half(blue, address + 2);
        Half(green, address + 4);
        Half(red, address + 6);
        break;
    case kDxt1:
        Call(ctx, base, dxt1_block_get_color, address, color, x & 3, y & 3, 1u);
        SetAll(Load8(color + 3), Load8(color + 2), Load8(color + 1), Load8(color));
        break;
    case kDxt3:
    {
        Call(ctx, base, dxt1_block_get_color, address + 8, color, x & 3, y & 3, 0u);
        // How opaque each point is comes first in the block: 4 bits each, 2 bytes for a row
        const uint32_t opaque = Load16(address + (y & 3) * 2) >> ((x & 3) * 4) & 15;
        SetAll(opaque << 4 | opaque, Load8(color + 2), Load8(color + 1), Load8(color));
        break;
    }
    case kDxt5:
        Call(ctx, base, picture_block_read_point, address, color, x & 3, y & 3);
        SetAll(Load8(color + 3), Load8(color + 2), Load8(color + 1), Load8(color));
        break;
    case kBlockGray:
    {
        const uint32_t value = InBlock(address);
        SetAll(value, value, value, value);
        break;
    }
    case kBlockWhite:
    {
        const uint32_t value = InBlock(address);
        SetAll(255, value, value, value);
        break;
    }
    case kBlockAlpha:
        SetAll(InBlock(address), 0, 0, 0);
        break;
    case kBlockGrayAndAlpha:
    {
        const uint32_t value = InBlock(address);
        SetAll(InBlock(address + 8), value, value, value);
        break;
    }
    default:
        // Nobody can read these: all 0
        for (const uint32_t to : {alpha, green, blue, red})
            StoreFloat(to, zero);
        break;
    }

    // Most pictures store dark colors more finely than bright ones: back to how much light it is
    switch (Load8(picture + 21))
    {
    case kConsoleCurve:
        for (const uint32_t to : {red, green, blue})
        {
            ctx.f1.f64 = Real(to);
            Call(ctx, base, console_curve_to_light);
            StoreFloat(to, Single(ctx.f1.f64));
        }
        break;
    case kSquare:
        for (const uint32_t to : {red, green, blue})
            StoreFloat(to, Single(std::fabs(Real(to)) * Real(to)));
        break;
    case kPower:
        for (const uint32_t to : {red, green, blue})
        {
            ctx.f1.f64 = Real(to);
            ctx.f2.f64 = ppc::LoadDouble(kExponent);
            Call(ctx, base, game_pow);
            StoreFloat(to, Single(ctx.f1.f64));
        }
        break;
    default:
        break;
    }
    return out;
})

// Describes one of a texture's small copies: how large it is and how it lies in the memory.
//   In:  r3 the texture's description; r4 which small copy; r5 where to put the answer
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82160D00, texture_describe_copy, { return Call(ctx, base, sub_825F0E78, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32); })

// From which small copy on do a texture's copies stand together in one block of the memory? It is the first one that is at most 16
// points wide or high.
//   In:  r3 width, r4 height; r5 not 0: there is an edge of one point around it
//   Out: r3 = which small copy
// (name unconfirmed)
H3_REPLACE_INT(821618B8, texture_get_first_packed_copy, {
    const uint32_t edge = ctx.r5.u32 != 0 ? 1 : 0;
    // How many bits does the size need, without the edge?
    const auto Bits = [&](uint32_t size) { return int32_t(edge + 32) - int32_t(std::countl_zero(size - edge * 2 - 1)); };
    return uint32_t(std::max(std::min(Bits(ctx.r3.u32), Bits(ctx.r4.u32)) - 4, 0));
})

// Tells where a point (or a block of them) is in a texture that the graphics chip keeps in its pattern: squares of 32 x 32, in which
// points that are close together are so in the memory too.
//   In:  r3 column, r4 row; r5 how many in a row; r6 how many bytes each
//   Out: r3 = its how manieth it is
// (name unconfirmed)
H3_REPLACE_INT(82161910, texture_get_place_in_pattern, {
    const uint32_t x = ctx.r3.u32, y = ctx.r4.u32, bytesEach = ctx.r6.u32;
    const uint32_t shift = 31 - uint32_t(std::countl_zero(bytesEach));  // 2^shift bytes each
    // Which square of 32 x 32
    const uint32_t square = ((ctx.r5.u32 + 31) >> 5) * (y >> 5) + (x >> 5);
    // Within a square, by the lowest bits of both numbers
    const uint32_t small = ShiftLeft((x & 7) + ((y & 6) << 2), shift);
    const uint32_t offset = (((y & 1) << 3) + (small & ~15u)) * 2 + ShiftLeft(square, shift + 7) + ShiftLeft(y & 8, shift + 3) + (small & 15);
    // The memory has several parts that work at the same time: some bits say which one
    const uint32_t all = (((offset & ~0x1FFu) + ((y & 16) << 4)) * 2 + (offset & 0x1C0)) * 4 + (((x + (y << 1 & ~15u)) << 3) & 0xC0) + (offset & 63);
    return ShiftRight(all, shift);
})

// Turns a color as the console stores it back into how much light it is. The console's curve for that consists of four straight lines.
//   In:  f1 0 to 1
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(82161EF8, console_curve_to_light, {
    ppc::FlushModeOff flushModeOff(ctx);
    const double value = ctx.f1.f64;
    // The lines: where each begins, and how steep it is. Each is above the ones before it from its beginning on
    constexpr uint32_t kSteepness1 = 0x82000BEC, kBegin2 = 0x82000BE0, kSteepness2 = 0x82000BE8;
    constexpr uint32_t kBegin3 = 0x82000BAC, kSteepness3 = 0x82000BB0, kBegin4 = 0x82000BA0, kSteepness4 = 0x82000BC4;
    // The first line begins at 0. The largest of the four is the curve
    double most = Single(value * Real(kSteepness1));
    const auto Larger = [&](uint32_t begin, uint32_t steepness) {
        const double line = Single(Single(value - Real(begin)) * Real(steepness));
        if (!(most > line))
            most = line;
    };
    Larger(kBegin2, kSteepness2);
    Larger(kBegin3, kSteepness3);
    Larger(kBegin4, kSteepness4);
    return float(most);
})

// How much light comes from a direction, by nine numbers that describe the light all around a place (spherical harmonics).
//   In:  r3 the direction; r4 the nine numbers
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(821623C0, light_from_direction, {
    // How much each kind of number counts
    constexpr uint32_t kConstant = 0x82000BA4, kStraight = 0x82000BB4, kMixed = 0x82000BB8, kUp = 0x82000BA8, kSideways = 0x82000BC8;
    constexpr uint32_t kThree = 0x820242D4;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t direction = ctx.r3.u32, numbers = ctx.r4.u32;
    const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
    const auto Light = [&](uint32_t which) { return Real(numbers + which * 4); };
    const double xx = Single(x * x - Single(y * y)), zz = Single(Single(z * z) * Real(kThree) - Real(kOne));
    // The light that comes straight from one side
    const double straight = Single(Light(2) * z - Single(Light(1) * y + Single(Light(3) * x)));
    // The light that lies between two sides
    const double sides = Single(Single(y * x) * Light(4) - Single(Single(z * y) * Light(5)));
    const double mixed = Negative(float(Single(z * x) * Light(7) - sides));
    // All together, in the original's order
    double sum = Single(straight * Real(kStraight));
    sum = Single(mixed * Real(kMixed) + sum);
    sum = Single(Single(xx * Light(8)) * Real(kSideways) + sum);
    sum = Single(Single(zz * Light(6)) * Real(kUp) + sum);
    return float(Single(Light(0) * Real(kConstant) + sum));
})
// Draws everything that one player sees: the lights, the scene in several steps, water, what one can look through, the glow, the display
// and the menus.
//   In:  r3 the player's view {+4 the camera, .., +52 where on the screen, .., +140 how the world is turned, .., +664 settings, +668 and
//        +672 how bright, +676, .., +3040 the lights, .., +10676 which user, +10680, +10688 which player, +10692, +10696, +10700 which
//        picture it ends in, +10704 (byte)}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82164540, player_view_draw, {
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    constexpr uint32_t kSendLight = 0x8245D5B8, kDrawLight = 0x8245D248;  // functions that get each light
    constexpr uint32_t kAirSize = 124, kLightsSize = 1280;
    constexpr uint32_t kDecalSize = 0x82745CD8;
    constexpr uint32_t kSpares = 0x8272CD37;
    constexpr uint32_t kViewSize = 10368, kFiveSeconds = 300;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t view = ctx.r3.u32, camera = view + 4, area = view + 52, lights = view + 3040;
    const double zero = Real(kZero), one = Real(kOne);
    GuestFrame frame(ctx, base, 512 - 80);
    const uint32_t screenEffects = frame.Address(64);
    const auto Player = [&]() { return Load32(view + 10688); };

    // In which room is the camera? Sounds and lights depend on it
    Store32(kTargetsShare, Load32(view + 10696));
    Store32(kShaderPieceLast, kNone);
    Call(ctx, base, view_find_cluster, view, frame.Address(0));
    const uint32_t cluster = Load16(frame.Address(0));
    Call(ctx, base, area_shares_update, cluster, camera);
    Call(ctx, base, render_objects_add_new, view);

    // Under water, or while the water has moved within the last five seconds: work out its ripples
    const bool isUnderWater = True(Call(ctx, base, water_prepare_camera));
    if (isUnderWater && Load8(kWaterHasRipples) != 0)
    {
        const uint32_t since = Load32(kWaterMovedSince);
        if (since != kNone && int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - since) < int32_t(kFiveSeconds))
        {
            Call(ctx, base, water_ripples_apply);
            Call(ctx, base, water_ripples_make_slopes);
        }
    }

    // What bends and darkens the picture, and how bright it is
    Call(ctx, base, chud_draw_turbulence, Player());
    Call(ctx, base, screen_effects_sum, camera, view + 16, screenEffects, Player());
    ctx.f1.f64 = Real(screenEffects);
    Call(ctx, base, view_update_brightness, view);
    Call(ctx, base, clip_planes_update);

    // Which lights count here? First only those that nothing has to be drawn for
    const uint32_t player = Player();
    Store32(lights + 4148, 0);
    Call(ctx, base, memory_fill, lights + 4232, 0u, kLightsSize);
    Store32(lights + 4144, player);
    ctx.f1.f64 = Real(lights + 5512);
    Call(ctx, base, lights_choose_and_send, lights, player, Load32(view + 10676), Load32(kGraphicsChoices + 40), 0u, 1u, 0u, kSendLight);

    // The air of the level, for the shaders
    const uint32_t air = frame.Address(128);
    Store8(air, 0);
    Store32(kAirNow, kNone);
    Call(ctx, base, memory_fill, air + 4, 0u, kAirSize - 4);
    Call(ctx, base, sky_settings_add_all, cluster, air);
    Call(ctx, base, memory_copy, kAirSettings, air, kAirSize);
    Store32(kAirNow, uint32_t(-2));
    Call(ctx, base, shader_set_atmosphere, kAirSettings, 1u, 1u);
    if (Load32(kAirNow) != uint32_t(-2))
    {
        Store32(kAirNow, uint32_t(-2));
        Call(ctx, base, shader_set_atmosphere, kAirSettings, 1u, 1u);
    }

    // The pictures for bent light and for the depth
    Call(ctx, base, distortion_target_begin);
    Call(ctx, base, renderer_begin_pieces);
    Call(ctx, base, depth_stencil_fill_draw);

    // All decals (marks on walls and floors) that came since the last time
    const double decalSize = Real(kGraphicsChoices + 28);
    Store32(kDecalViewCounts, 0);
    Store32(kDecalViewCountsSecond, 0);
    Store32(kDecalViewCounts + 4, 0);
    Store32(kDecalViewCountsSecond + 4, 0);
    if (decalSize != zero)
    {
        const uint32_t iterator = frame.Address(20);
        Store32(iterator + 8, kNone);
        Store32(iterator + 4, kNone);
        StoreFloat(kDecalSize, Single(one / decalSize));
        Store32(iterator, TlsSlot(ctx, tls::kDecalSystems));
        for (uint32_t decal = Call(ctx, base, data_iterator_next, iterator); decal != 0; decal = Call(ctx, base, data_iterator_next,
            iterator)) Call(ctx, base, decal_queue_if_visible, decal);
    }

    // Draws what belongs on top, and notes whether the picture behind it is still needed afterwards
    const auto DrawOnTop = [&]() {
        Call(ctx, base, view_draw_on_top, view);
        return Load8(kDrawnOnTop) != 0 || isUnderWater || Load32(kIsUnderwater) != 0 ? 1u : 0u;
    };
    const auto InPieces = [&]() { return True(Call(ctx, base, renderer_draws_in_pieces)); };
    // Begins with the pictures in which the light is added up
    const auto BeginLight = [&](uint32_t twoTargets) {
        ctx.f2.f64 = Real(view + 672);
        ctx.f1.f64 = Real(view + 668);
        ctx.f3.f64 = Real(kBrightnessExponents);
        ctx.r5.u64 = twoTargets;
        ctx.r7.u64 = 0;
        Call(ctx, base, light_targets_begin);
    };
    const bool drawsScene = True(Call(ctx, base, view_draw_surfaces, view));
    if (drawsScene)
    {
        // The first pass: solid things, without light
        Call(ctx, base, shader_set_first_switch, 1u);
        if (!InPieces())
            Store8(kIsWholeSize, DrawOnTop());
        Call(ctx, base, view_draw_light_tests, view, 0u, 1u);
        if (Load8(view + 10704) != 0)
        {
            // Wait for the graphics chip first, if it still works on the last picture
            if (Load8(kSpares) != 0 && (Call(ctx, base, device_get_activity, Load32(kDevice)) & 1) == 0 && Load8(kFrameHasFence) != 0)
                Call(ctx, base, device_wait_for, Load32(kFrameFence));
            Store8(view + 10704, 0);
        }
        Call(ctx, base, view_draw_first_pass, view);
        Call(ctx, base, view_draw_object_shadows, view);

        // Then all lights again, this time those that are drawn one by one. They need three of the pictures
        const auto Target = [&](uint32_t which, uint32_t layer) {
            return Load32(Call(ctx, base, drawing_table_find_entry, kDrawTargets + which * 80, layer));
        };
        Store8(kTargetsAreSplit, 1);
        const uint32_t firstTarget = Target(surfaces::kAccumLDR, 13);
        Store8(kTargetsAreSplit, 1);
        const uint32_t secondTarget = Target(surfaces::kAccumLDR, 13);
        const uint32_t thirdTarget = Target(surfaces::kDepthStencil, 3);
        Store32(lights + 664, firstTarget);
        Store32(lights + 668, secondTarget);
        Store32(lights + 4144, Player());
        Store32(lights + 672, thirdTarget);
        ctx.f1.f64 = Real(lights + 5512);
        Call(ctx, base, lights_choose_and_send, lights, Player(), Load32(view + 10676), Load32(kGraphicsChoices + 32), 1u, 0u, 0u,
            kDrawLight);
        BeginLight(TwoLightTargets());
        if (Load32(kDepthRender) == 0)
            Call(ctx, base, view_draw_see_through_things, view, 0u);
    }

    // The next part of the picture begins (if it is drawn in pieces)
    if (InPieces())
        Call(ctx, base, renderer_begin_targets, area);
    if (InPieces())
    {
        // Clear the depth, and tell the chip that four of its numbers have changed
        constexpr uint64_t kFourNumbers = uint64_t(1) << 36;
        constexpr uint32_t kChanged = 8, kNumbers = 7744;
        uint32_t device = Load32(kDevice);
        const uint64_t changed = ppc::Load64(device + kChanged) | kFourNumbers;
        Store64(device + kChanged, changed);
        ctx.f1.f64 = one;
        Call(ctx, base, D3DDevice_EndTiling, device, 0u, 0u, 0u, 0u, Whole{changed}, 0u, 0u);
        device = Load32(kDevice);
        for (uint32_t i = 0; i < 4; ++i)
            StoreFloat(device + kNumbers + i * 4, zero);
        Store64(device + kChanged, ppc::Load64(device + kChanged) | kFourNumbers);
    }
    if (InPieces())
    {
        Store8(kIsWholeSize, DrawOnTop());
        Call(ctx, base, render_begin_light_pass, view);
    }

    if (drawsScene)
    {
        // The second pass: everything with its light
        if (InPieces())
            Call(ctx, base, glow_draw_part, Load32(view + 10676), area);
        const uint32_t twoTargets = TwoLightTargets();
        BeginLight(twoTargets);
        if (isUnderWater || Load32(kIsUnderwater) != 0)
        {
            // Water reads the picture so far: copy it. Then the fog under it, and its surface
            Store8(kTargetsAreSplit, 0);
            Call(ctx, base, surface_copy_to_memory, surfaces::kAccumLDR, 0u, 0u, 0u, 0u);
            Call(ctx, base, shader_set_known_value, 45u);
            Call(ctx, base, shader_set_known_value, 3u);
            Call(ctx, base, underwater_fog_draw);
            Call(ctx, base, water_tessellate, uint32_t(Load8(kFrameState + 20)));
            Call(ctx, base, water_draw);
        }
        if (Load8(TlsSlot(ctx, tls::kRasterizerGameStates) + 2) != 0)
            Call(ctx, base, view_submit_drifting_fog, view);
        Call(ctx, base, view_draw_lit, view);

        // What the kind of multiplayer game wants to draw in the scene (such as the edges of a hill)
        const uint32_t whose = Player();
        if (whose != kNone)
        {
            if (EngineOfMatch(ctx) != 0)
            {
                const uint32_t handle = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (whose + 46) * 4), engine = Call(ctx, base,
                    multiplayer_engine_get);
                CallMethod(ctx, base, engine, 80, handle);
            }
        }
        Call(ctx, base, view_draw_light_shafts, view);

        // What one can look through
        if (Load32(kDepthRender) == 0)
        {
            Call(ctx, base, lighting_targets_begin, TwoLightTargets(), 1u);
            Call(ctx, base, view_draw_see_through_things, view, 1u);
        }
        Call(ctx, base, lighting_targets_begin, twoTargets, 0u);

        // Lens flares, without smooth edges. The shaders are told so by one yes or no
        const auto SetSmooth = [&](uint32_t at, uint32_t isSmooth, uint32_t isOff) {
            Store8(kDrawsDepthFirst, isSmooth);
            Store32(at, isOff);
            Call(ctx, base, device_set_bool_constants, Load32(kDevice), 0u, at, 1u);
        };
        SetSmooth(frame.Address(36), 0, 1);
        Call(ctx, base, visibility_questions_update, Load32(view + 10676));
        Call(ctx, base, lens_flares_draw, Player());
        const uint32_t hasColors = Call(ctx, base, surface_is_used, surfaces::kAlbedo);
        SetSmooth(frame.Address(32), hasColors, True(hasColors) ? 0 : 1);
        Call(ctx, base, view_draw_light_tests, view, 1u, 0u);

        // The marks on things that a player's visor shows, as strongly as the picture itself can be seen
        const uint32_t marked = Player();
        if (True(Call(ctx, base, player_view_draw_light_flares, marked)))
        {
            Call(ctx, base, lighting_targets_begin, 0u, 1u);
            ctx.f1.f64 = one;
            ctx.f2.f64 = one;
            ctx.f3.f64 = one;
            ctx.r6.u64 = 1;
            Call(ctx, base, device_set_brightness);
            Call(ctx, base, render_target_choose, 1u, 0u);
            if (True(Call(ctx, base, player_sees_through_helmet, marked)) && Load32(kDisplaySettings) != 0 && marked <= 3)
            {
                const double strength = Real(TlsSlot(ctx, tls::kChudUserData) + marked * kViewSize + 568);
                Call(ctx, base, controller_get_fade, marked);
                const double ownFade = ctx.f1.f64;
                Call(ctx, base, screen_get_fade);
                ctx.f1.f64 = Single(Single(ownFade * ctx.f1.f64) * strength);
                if (True(Call(ctx, base, screen_layer_prepare, marked, 0u, 1u, 0u)))
                    Call(ctx, base, player_marks_draw, TlsSlot(ctx, tls::kChudUserData) + marked * kViewSize + 120, marked);
            }
        }

        // The last steps of the picture: glow and brightness
        Call(ctx, base, device_set_camera, camera, view + 140);
        BeginLight(1);
        Call(ctx, base, renderer_begin_targets, area);
        Call(ctx, base, shader_set_known_value, 45u);
        Call(ctx, base, view_prepare_drifting_fog, view);
        if (Load8(kFrameState + 20) == 0 || Load8(kFrameState) != 0)
            Call(ctx, base, picture_finish_colors_and_glow, Load32(view + 664) + 228, camera, screenEffects, Load32(view + 10696),
                view + 676, Player());
    }

    // Sets up drawing into the whole window
    const auto UseWindow = [&]() {
        ctx.f1.f64 = zero;
        ctx.f2.f64 = one;
        Call(ctx, base, render_set_view_part, kDrawnArea + 8);
    };
    if (Load8(kFrameState + 20) == 0 || Load8(kFrameState) != 0)
    {
        // The player's display, the menus, and a color over everything
        const uint32_t whose = Player();
        UseWindow();
        Call(ctx, base, device_set_rectangle, kDrawnArea);
        ctx.f1.f64 = one;
        ctx.f2.f64 = one;
        ctx.f3.f64 = one;
        ctx.r6.u64 = 1;
        Call(ctx, base, device_set_brightness);
        Call(ctx, base, hud_draw_view, whose);
        Call(ctx, base, player_view_draw_fade, whose);
        const uint32_t whole = frame.Address(16);
        Call(ctx, base, screen_get_areas, 0u, 0u, whole);
        Call(ctx, base, view_draw_menus_and_frames, Load32(view + 10692), whose, Load32(view + 10676), whole, 1u, 0u);
        Call(ctx, base, hud_draw_back_list, whose);
        Call(ctx, base, screen_draw_player_fade, whose);
    }

    // What the kind of multiplayer game wants to draw on top
    const uint32_t whose = Player(), game = TlsSlot(ctx, kGame);
    if (game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0 && whose != kNone)
    {
        const uint32_t engine = Call(ctx, base, multiplayer_engine_get);
        if (engine != 0)
            CallMethod(ctx, base, engine, 84, Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (whose + 46) * 4));
    }
    UseWindow();
    Call(ctx, base, depth_target_choose, surfaces::kDepthStencilPost);
    if (int32_t(Load32(view + 10680)) > 1)
    {
        // Several players share the screen: this one's part goes to its place
        const uint32_t part = frame.Address(16);
        Copy(part, area, 8);
        Call(ctx, base, surface_copy_to_memory, Load32(view + 10700), 0u, part, uint32_t(Short(part + 2)), uint32_t(Short(part)));
        Call(ctx, base, render_target_choose, 0u, Load32(view + 10700));
    }
    return ctx.r3.u32;
})

// Prepares the drawing of water for the camera: which water can be seen, and how the camera sees it. Also notes whether the camera
// itself is under water, and which color the fog has there.
//   Out: r3 (byte) = 1 when any water is seen
// (name unconfirmed)
H3_REPLACE_INT(82165CA8, water_prepare_camera, {
    constexpr uint32_t kSwitches = 0x8272CD4A;  // two bytes
    constexpr uint32_t kCameraPlace = 0x8282553C;
    constexpr uint32_t kWorldToScreen = 0x830F5CA0, kScreenToWorld = 0x830F5CE0, kCone = 0x82825D68;  // {direction, cosine.., ..}
    constexpr uint32_t kPoint = 0x820254E4, kEnough = 0x8202215C, kHowDense = 0x82022510, kUsualFog = 0x8202547C;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448 - 80);
    const uint32_t first = Load8(kSwitches) != 0 ? 1 : 0, second = Load8(kSwitches + 1) != 0 ? 1 : 0;
    Store8(kWaterIsFine + 1, first);
    Store8(kWaterIsFine, second);
    Call(ctx, base, parts_sort_step);
    const uint32_t isSeen = int32_t(Load32(kWaterCount)) > 0 ? 1 : 0;
    const uint32_t camera = Load32(kViewNow) + 4;
    Copy(kCameraPlace, camera, 12);
    const double zero = Real(kZero), one = Real(kOne);
    if (isSeen != 0)
    {
        // How places in the world become places on the screen, and the way back
        const uint32_t scale = frame.Address(16), numbers = frame.Address(112), lastRow = frame.Address(0), back = frame.Address(48);
        Call(ctx, base, screen_scale_and_offset, camera, scale);
        ctx.f1.f64 = zero;
        Call(ctx, base, camera_get_projection, camera, scale, numbers);
        Call(ctx, base, matrix4x4_multiply_matrix4x3, numbers, numbers + 120, kWorldToScreen);
        const auto Eight = [&](uint32_t which) { return Whole{ppc::Load64(kWorldToScreen + which * 8)}; };
        Call(ctx, base, matrix4x4_determinant, Eight(0), Eight(1), Eight(2), Eight(3), Eight(4), Eight(5), Eight(6), Eight(7));
        for (uint32_t i = 0; i < 4; ++i)
            Store32(scale + i * 4, ctx.v1.u32[3 - i]);
        Call(ctx, base, memory_copy, lastRow, kWorldToScreen + 48, 16u);
        const uint32_t inverse = Call(ctx, base, matrix4x4_inverse, back, scale, Eight(0), Eight(1), Eight(2), Eight(3), Eight(4),
            Eight(5));
        Copy(kScreenToWorld, inverse, 64);

        // Where in the world is the point in the upper right corner of the screen?
        float point[4];
        const float corner[4] = {float(one), float(one), float(Real(kPoint)), float(one)};
        float toPoint[4];
        float forward[4];
        float cosine;
        {
            TinyNumbersAreZero tinyNumbersAreZero(ctx);
            for (uint32_t i = 0; i < 4; ++i)
            {
                float row[4];
                for (uint32_t k = 0; k < 4; ++k)
                    row[k] = AsFloat(Load32(kScreenToWorld + i * 16 + k * 4));
                point[i] = Sum(corner, row);
            }
        }
        const float share = float(Single(one / double(point[3])));
        {
            TinyNumbersAreZero tinyNumbersAreZero(ctx);
            for (float& number : point)
                number = number * share;
        }
        // The direction from the camera to it, with a length of 1
        for (uint32_t i = 0; i < 3; ++i)
        {
            toPoint[i] = float(Single(double(point[i]) - Real(camera + i * 4)));
            forward[i] = AsFloat(Load32(camera + 12 + i * 4));
        }
        toPoint[3] = point[3];
        forward[3] = float(zero);
        {
            TinyNumbersAreZero tinyNumbersAreZero(ctx);
            const float square = SumOfThree(toPoint, toPoint);
            const float estimate = 1.0f / std::sqrt(square);
            // One step to a better value, as the original does
            const float better = estimate * Difference(0.5f, square * 0.5f, estimate * estimate) + estimate;
            for (float& number : toPoint)
                number = square == 0.0f ? square : number * better;
            cosine = SumOfThree(toPoint, forward);
        }
        // So all that the camera sees lies in a cone around its forward direction. The cone is kept turned around, and a little narrower
        StoreFloat(kCone + 16, cosine);
        const double sine = Single(std::sqrt(Single(ppc::Fnmsub(cosine, cosine, one))));
        StoreFloat(kCone + 12, sine);
        const double part = Single(one / sine);
        StoreFloat(kCone, Single(part * ppc::Neg(Real(camera + 12))));
        StoreFloat(kCone + 4, Single(part * ppc::Neg(Real(camera + 16))));
        StoreFloat(kCone + 8, Single(part * zero));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, kCone);
        const double most = Real(kEnough);
        double length = Single(ctx.f1.f64 * most);
        if (!(length < most))
            length = most;
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(kCone + i * 4, Single(length * Real(kCone + i * 4)));
    }

    // Is the camera under water? Then the level may say which color and how dense the fog of this kind of water is
    const uint32_t material = frame.Address(32);
    const uint32_t isUnder = Call(ctx, base, scenario_point_get_cluster, camera, 0u, material) & 0xFF;
    Store32(kIsUnderwater, isUnder);
    if (isUnder == 0)
        return isSeen;
    StoreFloat(kUnderwaterFog + 12, Real(kHowDense));
    Copy(kUnderwaterFog, kUsualFog, 12);
    const uint32_t tag = Load32(Load32(kScenario) + 1756), settings = tag == kNone ? 0 : TagData(tag);
    if (settings == 0)
        return isSeen;
    const uint32_t kinds = Load32(settings + 68), wanted = Load32(material);
    for (int32_t i = 0; i < int32_t(Load32(settings + 64)); ++i)
    {
        const uint32_t kind = kinds + uint32_t(i) * 20;  // {which material, how dense, color}
        if (kind == 0 || Load32(kind) != wanted)
            continue;
        StoreFloat(kUnderwaterFog + 12, Real(kind + 4));
        Copy(kUnderwaterFog, kind + 8, 12);
        break;
    }
    return isSeen;
})

// Tells the graphics chip which part of the picture to draw into, from a record with whole numbers.
//   In:  r3 device; r4 {left, top, width, height, and as floats: the smallest and the largest depth}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82168598, device_set_view_area_from_numbers, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t area = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128 - 80);
    // The called function wants all of them with a point
    ctx.f1.f64 = FromWhole(Load32(area));
    ctx.f2.f64 = FromWhole(Load32(area + 4));
    ctx.f3.f64 = FromWhole(Load32(area + 8));
    ctx.f4.f64 = FromWhole(Load32(area + 12));
    ctx.f5.f64 = Real(area + 16);
    ctx.f6.f64 = Real(area + 20);
    return Call(ctx, base, device_set_view_area_inside, ctx.r3.u32);
})
// Clears the picture that is drawn into: one of its up to four colors, or its depth and stencil (a number for each point, for the shaders'
// use), in a rectangle.
//   In:  r3 the device; r4 what: 16 the depth, 32 the stencil; r5 which color, or -1; r6 left, r7 top, r8 right, r9 bottom; r10 the color,
//        four floats; f1 the depth; the tenth value (on the stack) the stencil
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821695C8, device_clear, {
    enum { kDepth = 16, kStencil = 32 };
    constexpr uint32_t kNext = 48, kEnd = 56, kChanged = 16;  // where the next command goes, and where the room for them ends
    constexpr uint32_t kColorOnly = 4, kDepthToo = 5, kMakesRoom = 0xC0006000;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t device = ctx.r3.u32, what = ctx.r4.u32, target = ctx.r5.u32, color = ctx.r10.u32, stencil = Load32(ctx.r1.u32 + 92);
    const int32_t left = int32_t(ctx.r6.u32), top = int32_t(ctx.r7.u32), right = int32_t(ctx.r8.u32), bottom = int32_t(ctx.r9.u32);
    double depth = ctx.f1.f64;
    GuestFrame frame(ctx, base, 320 - 80);
    // Adds commands to the chip's list
    const auto Send = [&](std::initializer_list<uint32_t> commands) {
        uint32_t next = Load32(device + kNext);
        if (next > Load32(device + kEnd))
            next = Call(ctx, base, device_begin_command_part, device);
        for (const uint32_t command : commands)
            Store32(next += 4, command);
        Store32(device + kNext, next);
    };
    const auto Change = [&](uint64_t bits) { Store64(device + kChanged, ppc::Load64(device + kChanged) | bits); };

    // Where the color is and in which form; the way of 10 bits each is cleared like its plain relative
    const uint32_t layout = Load32(device + 10368);
    uint32_t mode = kDepthToo, surface = 0;
    if (target != kNone)
    {
        mode = kColorOnly;
        surface = Load32(Load32(device + (target + 3108) * 4) + 28);
        const uint32_t form = surface & 0xF0000;
        if (form == 0xA0000)
            surface = (surface & ~0xF0000u) | 0x20000;
        else if (form == 0xC0000)
            surface = (surface & ~0xF0000u) | 0x30000;
    }
    // What to do with the depth and the stencil
    uint32_t depthSettings = Load32(device + 10560) & ~15u, change = 0;
    if ((what & kDepth) != 0)
    {
        change = 118;
        depthSettings |= 1;
    }
    if ((what & kStencil) != 0)
    {
        change |= 0x8701;
        depthSettings |= 4;
        Send({8461, 0x00FF0000 | (stencil & 0xFF)});
        Change(0x10000000);
    }
    Call(ctx, base, device_send_depth_settings, device, Whole{256}, depthSettings);
    // From here on in one go: the room is made for all of them
    uint32_t next = Load32(device + kNext);
    if (next > Load32(device + kEnd))
        next = Call(ctx, base, device_begin_command_part, device);
    const auto Add = [&](std::initializer_list<uint32_t> commands) {
        for (const uint32_t command : commands)
            Store32(next += 4, command);
    };
    Add({0x22080, 0, 0, 0x20002000});

    // A color alone can be cleared as if it were a depth: that is twice as fast. It must be large enough, and have such a form
    const uint32_t noDepth = (what & (kDepth | kStencil)) == 0 ? 1 : 0;
    uint32_t edgeMode = mode, edgeChange = change;
    if (noDepth != 0)
    {
        const uint32_t form = surface >> 16 & 15, samples = layout >> 16 & 3;
        ctx.r3.u64 = form;
        if (form != 5 && form != 7 && form != 15)
        {
            const int32_t least = samples <= 1 ? 80 : 40, leastHeight = samples == 0 ? 16 : 8;
            if (right - left >= least && bottom - top >= leastHeight)
            {
                for (uint32_t i = 0; i < 4; ++i)
                    ctx.v1.u32[3 - i] = Load32((color & ~15u) + i * 4);
                const uint32_t packedAt = frame.Address(52);
                Call(ctx, base, color_pack_for_target, form, surface >> 20 & 63, packedAt, frame.Address(56));
                // The color's bits, taken as 24 bits depth and 8 bits stencil
                const uint32_t packed = Load32(packedAt);
                constexpr uint32_t kALittle = 0x82000CC0, kSmallest = 0x820019F8;  // 1/16; about 1 / 2^24
                depth = Single((double(int64_t(packed >> 8)) - ppc::LoadDouble(kALittle)) * ppc::LoadDouble(kSmallest));
                Add({8707, 0, 8194, surface & 0xFFF, 8461, 0x00FF0000 | (packed & 0xFF)});
                edgeMode = kDepthToo;
                edgeChange = 0x8777;
                Change(uint64_t(1) << 55 | 0x10000100);
            }
        }
    }
    Store32(device + kNext, next);

    // Clears one rectangle: its edges in one way and its middle in another
    const auto Clear = [&](int32_t x, int32_t y, int32_t x2, int32_t y2, uint32_t shape, uint32_t middle, uint32_t middleMode, uint32_t edge,
                           uint32_t modeOfEdge) {
        Store32(frame.Address(4), surface);
        Store32(frame.Address(12), edge);
        Store32(frame.Address(20), middle);
        Store32(frame.Address(28), middleMode);
        Store32(frame.Address(36), modeOfEdge);
        ctx.f1.f64 = depth;
        Call(ctx, base, device_clear_rectangle, device, uint32_t(x), uint32_t(y), uint32_t(x2), uint32_t(y2), color, 0u, shape);
    };
    // Is the picture drawn in one go? Also if it is to be drawn in several pieces that all lie at the same place
    const uint32_t pieces = Load8(device + 10940);
    bool inOneGo = true;
    if ((pieces & 0x10) == 0)
    {
        if ((pieces & 0x20) != 0)
        {
            inOneGo = false;
            for (uint32_t i = 0; i < 5; ++i)
            {
                const uint32_t wanted = Load32(device + 12432 + i * 4);
                if (Load32(device + 12720 + i * 4) != wanted && wanted != 0)
                {
                    inOneGo = true;
                    break;
                }
            }
        }
    }
    else
        inOneGo = false;
    if (inOneGo)
    {
        Clear(left, top, right, bottom, layout, edgeChange, mode, change, edgeMode);
        return ctx.r3.u32;
    }

    // One piece after the other: a command tells the chip which pieces the next commands are for (two bits each)
    uint32_t whichPieces = Load32(device + 12700);
    if ((Load8(device + 10943) & 0x20) != 0 && (pieces & 0x40) != 0 && (whichPieces & 0x15555555) != 0)
    {
        // The first bit of each: the depth is drawn before everything else, in a picture of its own size
        if (noDepth == 0)
        {
            Send({kMakesRoom, whichPieces & 0x15555555});
            const int32_t x = int32_t(Load32(device + 12984)), y = int32_t(Load32(device + 12988));
            const uint32_t shape = ((Load32(device + 13164) << 18 | (layout & 0x3FFFF)) & 0xFFFFC000) | (Load32(device + 13168) & 0x3FFF);
            Clear(left - x, top - y, right - x, bottom - y, shape, change, kDepthToo, change, kDepthToo);
        }
        whichPieces &= 0xEAAAAAAA;
    }
    for (uint32_t i = 0; i < Load32(device + 12740); ++i)
    {
        // The part of the rectangle that is in this piece
        const uint32_t piece = device + 12744 + i * 16;
        const int32_t x = std::max(left, int32_t(Load32(piece))), y = std::max(top, int32_t(Load32(piece + 4)));
        const int32_t x2 = std::min(right, int32_t(Load32(piece + 8))), y2 = std::min(bottom, int32_t(Load32(piece + 12)));
        const uint32_t bits = ShiftLeft(3, i * 2) & whichPieces;
        if (x >= x2 || y >= y2 || bits == 0)
            continue;
        Send({kMakesRoom, bits});
        const int32_t fromX = int32_t(Load32(device + 12984 + i * 8)), fromY = int32_t(Load32(device + 12988 + i * 8));
        Clear(x - fromX, y - fromY, x2 - fromX, y2 - fromY, layout, edgeChange, mode, change, edgeMode);
    }
    return ctx.r3.u32;
})

// Turns a color into the bits that it has in a picture that is drawn into.
//   In:  v1 the color {red, green, blue, how opaque}; r3 the picture's form; r5 where the first 32 bits go; r6 where the other 32 go, or
//        the same again
//   Out: r3 = how many bits a point has: 32 or 64
// (name unconfirmed)
H3_REPLACE_INT(82169EC8, color_pack_for_target, {
    enum {
        k8888 = 0, k8888Curved = 1, k1010102 = 2, kSmallFloats = 3, k1616 = 4, k16161616 = 5, kTwoHalves = 6, kFourHalves = 7, k1010102Too = 10,
        kSmallFloatsToo = 12, kOneFloat = 14, kTwoFloats = 15
    };
    const uint32_t form = ctx.r3.u32, firstAt = ctx.r5.u32, secondAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 176 - 80);
    const auto Store = [&](uint32_t one, uint32_t two, uint32_t bits) {
        Store32(firstAt, one);
        Store32(secondAt, two);
        return bits;
    };
    // The color's four numbers in the order they are meant
    std::array<uint32_t, 4> color;
    const auto Take = [&]() {
        for (uint32_t i = 0; i < 4; ++i)
            color[i] = ctx.v1.u32[3 - i];
    };
    // Rounds as the vector unit does; what isn't a number becomes 0
    const auto Round = [](float value) { return value != value ? 0 : int32_t(std::nearbyint(value)); };
    Take();
    switch (form)
    {
    case k8888Curved:
        // Dark colors are stored more finely
        Call(ctx, base, sub_825AA3B8);
        Take();
        [[fallthrough]];
    case k8888:
    case k1010102:
    case k1010102Too:
    {
        TinyNumbersAreZero tinyNumbersAreZero(ctx);
        // Whole numbers with 8 or 10 bits; how opaque has 8 or 2
        const uint32_t bits = form == k1010102 || form == k1010102Too ? 10 : 8, opaqueBits = bits == 10 ? 2 : 8;
        uint32_t all = 0;
        for (uint32_t i = 0; i < 4; ++i)
        {
            const float most = float((1 << (i == 3 ? opaqueBits : bits)) - 1), value = AsFloat(color[i]) * most;
            const float atLeast = 0.0f > value ? 0.0f : value;
            all |= uint32_t(Round(most < atLeast ? most : atLeast)) << (i * bits);
        }
        return Store(all, all, 32);
    }
    case kSmallFloats:
    case kSmallFloatsToo:
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // Three numbers with 7 bits and an exponent of 3 bits: the graphics chip's own kind
        constexpr uint32_t kThree = 0x82000C0C, kAHalf = 0x82001918;
        const double zero = Real(0x82000AF8);
        uint32_t all = 0;
        for (uint32_t i = 0; i < 3; ++i)
        {
            // Make the exponent begin where the small one does, and round
            ctx.f1.f64 = double(AsFloat(color[i]));
            Call(ctx, base, game_ldexp, 0u, uint32_t(-124));
            const uint32_t number = std::bit_cast<uint32_t>(float(ctx.f1.f64)) + 0x8000;
            // Too large, or below 0
            uint32_t small = number >> 16 & 0x3FF;
            if ((number & 0x7C000000) != 0)
                small = double(AsFloat(number)) < zero ? 1023 : 511;
            all |= small << (i * 10);
        }
        // How opaque: 0 to 3
        const double three = Real(kThree), opaque = Single(double(AsFloat(color[3])) * three);
        const double inside = !(opaque > zero) ? zero : opaque >= three ? three : opaque;
        all |= uint32_t(ppc::Fctidz(Single(inside + Real(kAHalf)))) << 30;
        return Store(all, all, 32);
    }
    case k1616:
    case k16161616:
    {
        TinyNumbersAreZero tinyNumbersAreZero(ctx);
        // From -32 to 32, with 16 bits each
        const auto Part = [&](uint32_t which) {
            const float value = AsFloat(color[which]) * 0.03125f, atLeast = -1.0f > value ? -1.0f : value;
            const float inside = 1.0f < atLeast ? 1.0f : atLeast;
            return uint32_t(Round(inside * 32767.0f + 32768.0f)) ^ 0x8000;
        };
        const uint32_t one = Part(1) << 16 | Part(0);
        if (form == k1616)
            return Store(one, one, 32);
        return Store(Part(3) << 16 | Part(2), one, 64);
    }
    case kTwoHalves:
    {
        const uint32_t one = ToHalf(color[1]) << 16 | ToHalf(color[0]);
        return Store(one, one, 32);
    }
    case kFourHalves:
        return Store(ToHalf(color[3]) << 16 | ToHalf(color[2]), ToHalf(color[1]) << 16 | ToHalf(color[0]), 64);
    case kOneFloat:
        return Store(color[0], color[0], 32);
    case kTwoFloats:
        return Store(color[1], color[0], 64);
    default:
        // No other form can be drawn into. The original stores what happens to be on its stack
        return Store(Load32(frame.Address(16)), 0, 32);
    }
})

// Multiplies a number by a power of two.
//   In:  f1 number; r4 the exponent
//   Out: f1 = number * 2^exponent
// (name of the C function)
H3_REPLACE_DOUBLE(8216A248, ldexp, {
    enum { kIsInfinite = 2, kIsQuietNoNumber = 3, kTooLarge = 17, kTooSmall = 18, kNoNumberError = 8, kThisFunction = 25 };
    constexpr uint32_t kOneExactly = 0x82000C88, kZeroExactly = 0x82000CA0, kInfinity = 0x82721238;
    constexpr uint32_t kSettings = 248, kUsualSettings = 0xC007FEFF;
    constexpr int32_t kLargestExponent = 1024, kSmallestExponent = -1021, kFarTooLarge = 2560, kFarTooSmall = -2557, kDistance = 1536;
    ppc::FlushModeOff flushModeOff(ctx);
    double value = ctx.f1.f64;
    const int32_t exponent = int32_t(ctx.r4.u32);
    const double exponentAsDouble = double(exponent);
    GuestFrame frame(ctx, base, 144 - 80);
    // How the processor rounds: as usual while this works
    const uint32_t before = Call(ctx, base, game_ctrlfp, kSettings, kUsualSettings);
    // The C library's way to tell about a mistake; it decides what the result is
    const auto Fail = [&](uint32_t mistake, double result) {
        ctx.f3.f64 = result;
        ctx.f1.f64 = value;
        ctx.f2.f64 = exponentAsDouble;
        Call(ctx, base, game_except2, mistake, uint32_t(kThisFunction), 0u, 0u, 0u, before);
        return ctx.f1.f64;
    };
    const auto Scale = [&](double digits, int32_t to) {
        ctx.f1.f64 = digits;
        Call(ctx, base, frexp_mantissa_scale, 0u, uint32_t(to));
        return ctx.f1.f64;
    };

    if ((ppc::Bits(value) >> 48 & 0x7FF0) == 0x7FF0)
    {
        // Infinite, or not a number at all
        ctx.f1.f64 = value;
        const int32_t kind = int32_t(Call(ctx, base, game_sptype));
        if (kind == kIsQuietNoNumber)
        {
            ctx.f1.f64 = value;
            ctx.f2.f64 = exponentAsDouble;
            Call(ctx, base, game_handle_qnan2, uint32_t(kThisFunction), 0u, 0u, before);
            return ctx.f1.f64;
        }
        if (kind <= 0 || kind > kIsInfinite)
            return Fail(kNoNumberError, value + ppc::LoadDouble(kOneExactly));
    }
    else if (value != ppc::LoadDouble(kZeroExactly))
    {
        // Take it apart: 0.5 to 1, and an exponent
        const uint32_t ownAt = frame.Address(0);
        ctx.f1.f64 = value;
        Call(ctx, base, game_frexp, 0u, ownAt);
        const double digits = ctx.f1.f64;
        const int64_t together = int64_t(int32_t(Load32(ownAt))) + exponent;
        if (together > kFarTooLarge)
        {
            // Far too large: infinite, with the number's sign
            ctx.f2.f64 = digits;
            ctx.f1.f64 = ppc::LoadDouble(kInfinity);
            Call(ctx, base, game_copysign);
            return Fail(kTooLarge, ctx.f1.f64);
        }
        if (together < kFarTooSmall)
            return Fail(kTooSmall, digits * ppc::LoadDouble(kZeroExactly));
        // A little too large or small: whoever gets the mistake also gets the digits, with an exponent that fits
        if (together > kLargestExponent)
            return Fail(kTooLarge, Scale(digits, int32_t(together) - kDistance));
        if (together < kSmallestExponent)
            return Fail(kTooSmall, Scale(digits, int32_t(together) + kDistance));
        value = Scale(digits, int32_t(together));
    }
    Call(ctx, base, game_ctrlfp, before, kUsualSettings);
    return value;
})

// Turns a matrix with 4 rows and 4 columns around: rows become columns.
//   In:  r3 where to put it, r4 the matrix (may be the same)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8216BEE8, matrix4x4_transpose, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    // Read all of it before anything is written
    std::array<uint32_t, 16> numbers;
    for (uint32_t i = 0; i < 16; ++i)
        numbers[i] = Load32(from + i * 4);
    for (uint32_t row = 0; row < 4; ++row)
        for (uint32_t column = 0; column < 4; ++column)
            Store32(to + (row * 4 + column) * 4, numbers[column * 4 + row]);
    return to;
})

// Finds the matrix that undoes what another one does.
//   In:  r3 where to put it; r4 where to put the determinant, or 0; r5 the matrix: 4 rows and 4 columns
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8216BFE0, matrix4x4_invert, {
    using Row = std::array<float, 4>;
    const uint32_t to = ctx.r3.u32, determinantAt = ctx.r4.u32, from = ctx.r5.u32;
    std::array<Row, 4> m;
    for (uint32_t i = 0; i < 16; ++i)
        m[i / 4][i % 4] = AsFloat(Load32(from + i * 4));
    {
        TinyNumbersAreZero tinyNumbersAreZero(ctx);
        // The determinant of a 2 x 2 piece: two rows, and either the first two columns or the last two
        const auto Two = [&](uint32_t firstColumn, uint32_t a, uint32_t b) {
            return Difference(m[a][firstColumn] * m[b][firstColumn + 1], m[b][firstColumn], m[a][firstColumn + 1]);
        };
        enum { a = 0, b = 1, c = 2, d = 3 };
        // One row of the answer: 3 x 3 pieces, from one column and the 2 x 2 pieces of the other half. The signs alternate, and
        // begin with + or -
        const auto WithPlus = [&](uint32_t column, uint32_t half) {
            const auto M = [&](uint32_t row) { return m[row][column]; };
            const auto T = [&](uint32_t one, uint32_t two) { return Two(half, one, two); };
            return Row{M(d) * T(b, c) + Difference(M(b) * T(c, d), M(c), T(b, d)),
                       Negative(M(a)) * T(c, d) + Difference(M(c) * T(a, d), M(d), T(a, c)),
                       M(d) * T(a, b) + Difference(M(a) * T(b, d), M(b), T(a, d)),
                       Negative(M(a)) * T(b, c) + Difference(M(b) * T(a, c), M(c), T(a, b))};
        };
        const auto WithMinus = [&](uint32_t column, uint32_t half) {
            const auto M = [&](uint32_t row) { return m[row][column]; };
            const auto T = [&](uint32_t one, uint32_t two) { return Two(half, one, two); };
            return Row{Negative(M(b)) * T(c, d) + Difference(M(c) * T(b, d), M(d), T(b, c)),
                       M(d) * T(a, c) + Difference(M(a) * T(c, d), M(c), T(a, d)),
                       Negative(M(a)) * T(b, d) + Difference(M(b) * T(a, d), M(d), T(a, b)),
                       M(c) * T(a, b) + Difference(M(a) * T(b, c), M(b), T(a, c))};
        };
        const std::array<Row, 4> rows = {WithPlus(1, 2), WithMinus(0, 2), WithPlus(3, 0), WithMinus(2, 0)};
        const Row firstColumn = {m[a][0], m[b][0], m[c][0], m[d][0]};
        const float determinant = Sum(rows[0].data(), firstColumn.data());
        // 1 / determinant, made better in two steps as the original does. Without an inverse (0) that isn't a number: then the first one
        const float estimate = 1.0f / determinant;
        const float better = estimate * Difference(1.0f, determinant, estimate) + estimate;
        const float best = better * Difference(1.0f, determinant, better) + better;
        const float factor = better == better ? best : estimate;
        for (uint32_t i = 0; i < 16; ++i)
            Store32(to + i * 4, std::bit_cast<uint32_t>(rows[i / 4][i % 4] * factor));
        if (determinantAt != 0)
            Store32(determinantAt, std::bit_cast<uint32_t>(determinant));
    }
    return to;
})

// Goes through the lights that came in the last step of the frame and lets those count that can be seen. Small ones have to share: only the
// 16 brightest are looked at, and only some of these count at once. A light that begins to count or stops does so little by little.
//   In:  r3 passed on; f1 passed on, times how strong the light is; r4 unused; r5 which of the views; r6 how many may count; r7 (byte) 1:
//        lights of the special kind, r8 (byte) 1: the others; r10 the function that gets each light
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216C2A0, lights_choose_and_send, {
    constexpr uint32_t kALittle = 0x820334A8, kFalls = 0x820242D8, kFrom = 0x82058A3C;  // 0.01; 2; 36
    enum { kIsSpecial = 1, kAlwaysCounts = 0x100 };
    constexpr uint32_t kMostAtOnce = 16, kWait = 60, kFull = 100;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t passedOn = ctx.r3.u32, which = ctx.r5.u32, function = ctx.r10.u32;
    const double strength = ctx.f1.f64;
    const bool wantsSpecial = True(ctx.r7.u32), wantsOthers = True(ctx.r8.u32);
    int32_t mayCount = int32_t(ctx.r6.u32);
    GuestFrame frame(ctx, base, 416 - 80);
    // The best 16: how many there are, how good each is, and which lights they are
    const uint32_t countAt = frame.Address(0), scores = frame.Address(16), chosen = frame.Address(80);
    Store32(countAt, 0);
    for (uint32_t i = 0; i < kMostAtOnce; i += 2)
        Store64(scores + i * 4, 0);
    // What is known of how well a light is seen {.., +8 how good, +12 how strong, +16 for each view: how much of it is there now (0 to
    // 100), and how long it waits}
    const auto HowSeen = [&](uint32_t light) { return TlsSlot(ctx, tls::kLightData) + (light & 0xFFFF) * 24; };
    const auto Send = [&](uint32_t light, double howStrong) {
        ctx.f1.f64 = howStrong;
        CallIndirect(ctx, base, function, light, which, 0u, passedOn);
    };

    // The lights that came in this step
    const int32_t begin = Load16(kRenderListBegins + 10 + Load32(kRenderListLevel) * 18), end = Load16(kRenderObjects + 0x1F1D6);
    for (int32_t i = begin; i < end; ++i)
    {
        const uint32_t light = Load32(kRenderObjects + 0x1F1D8 + uint32_t(i) * 4), data = TlsElement(ctx, tls::kLights, light, 228);
        const uint32_t definition = Load32(Load32(kTagAddresses) + (Load32(data + 4) & 0xFFFF) * 8 + 4);
        ctx.r3.u64 = data;
        if ((Load32(definition) & kIsSpecial) != 0 ? !wantsSpecial : !wantsOthers)
            continue;
        const uint32_t seen = HowSeen(light);
        if (!True(Call(ctx, base, sound_source_update_place, data, Load32(kViewNow) + 4)))
            continue;
        ctx.r3.u64 = light;
        if ((Load32(definition) & kAlwaysCounts) != 0)
        {
            const double own = Real(seen + 12);
            Send(light, Single(Single(own * own) * strength));
            --mayCount;
            continue;
        }
        ctx.f1.f64 = Real(seen + 8);
        if (Call(ctx, base, best_sixteen_insert, light, 0u, scores, chosen, countAt) == kNone)
        {
            // There are 16 better ones: this one is off
            Store8(seen + 16 + which * 2, 0);
            Store8(seen + 17 + which * 2, kWait);
        }
    }

    const int32_t count = int32_t(Load32(countAt));
    // In a cutscene each light counts at once and wholly
    const uint32_t cutscene = TlsSlot(ctx, tls::kCinematics);
    if (cutscene != 0 && Load8(cutscene + 5) != 0)
    {
        const uint32_t tagAt = TlsSlot(ctx, tls::kCinematicNow), tag = tagAt == 0 ? kNone : Load32(tagAt);
        if (tag != kNone && Load16(TagData(tag) + 40) == 0)
        {
            for (int32_t i = 0; i < count; ++i)
            {
                const uint32_t light = Load32(chosen + uint32_t(i) * 4), view = HowSeen(light) + 16 + which * 2;
                Store8(view + 1, 0);
                Store8(view, 255);
                Send(light, strength);
            }
            return ctx.r3.u32;
        }
    }

    // How good must a light be, if there are more than may count?
    double least = Real(kZero);
    if (count > mayCount)
    {
        const int32_t last = std::min(std::max(mayCount, 0), count - 1);
        least = Single(Real(scores + uint32_t(last) * 4) + Real(kALittle));
    }
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t light = Load32(chosen + uint32_t(i) * 4), seen = HowSeen(light), share = seen + 16 + which * 2, wait = share + 1;
        const double score = Real(scores + uint32_t(i) * 4);
        ctx.r3.u64 = light;
        if (!(score < least) && mayCount > 0)
        {
            // It counts: a little more each time, once it has waited long enough
            if (Load8(wait) == 0)
                Store8(share, std::min(Load8(share) + 1u, 255u));
            else
                Store8(wait, Load8(wait) - 1u);
        }
        else
        {
            // It doesn't: less each time, and the faster the less good it is. Then it has to wait
            const int32_t less = std::max(ppc::Fctiwz(Single(ppc::Fnmsub(score, Real(kFalls), Real(kFrom)))), 1);
            const int32_t rest = std::max(int32_t(Load8(share)) - less, 0);
            Store8(share, uint32_t(rest));
            if ((rest & 0xFF) < int32_t(kFull))
                Store8(wait, kWait);
        }
        // Whatever is left of it is drawn
        const uint32_t now = Load8(share);
        if (now == 0)
            continue;
        const double part = Single(Single(Real(seen + 12) * FromWhole(std::min(now, kFull))) * Real(kALittle));
        Send(light, Single(Single(part * part) * strength));
    }
    return ctx.r3.u32;
})
