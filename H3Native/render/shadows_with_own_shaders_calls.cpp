// The shadow of an object whose tag names a shader of its own for it.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/graphics_names.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CE98, object_get_marker_place);
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(82148950, screen_scale_and_offset);
H3_GAME_FUNCTION(82148C88, camera_get_projection);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214CE50, device_set_color_write_mask_1);
H3_GAME_FUNCTION(8214D5B0, device_set_pixel_shader);
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(8214E7F0, vertex_shader_set_rows);
H3_GAME_FUNCTION(82152520, matrix4x4_multiply_matrix4x3);
H3_GAME_FUNCTION(82163450, render_state_stack_pop);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167CC8, texture_set_edge_mode);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(8216CA48, shader_set_atmosphere);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216D528, stencil_choose_way);
H3_GAME_FUNCTION(82172F50, render_object_stack_pop);
H3_GAME_FUNCTION(82175810, device_set_model_matrix);
H3_GAME_FUNCTION(82179550, device_set_loop_constants);
H3_GAME_FUNCTION(8217BF18, lighting_targets_begin);
H3_GAME_FUNCTION(8217E710, view_make_camera);
H3_GAME_FUNCTION(8217EC20, shadow_map_draw_list);
H3_GAME_FUNCTION(8217EC80, device_begin_flat_drawing);
H3_GAME_FUNCTION(8217ED18, shapes_draw_now);
H3_GAME_FUNCTION(8217ED60, air_get_colors);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(82196118, device_set_mixing);
H3_GAME_FUNCTION(8220ECA0, shader_set_constants);
H3_GAME_FUNCTION(8244C9C8, matrix4x4_inverse);
H3_GAME_FUNCTION(8244CBD0, matrix4x4_determinant);
H3_GAME_FUNCTION(8245DB10, render_view_apply_window);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A5420, D3D_SetRenderState6bit);
H3_GAME_FUNCTION(825A8160, device_reset_drawing_modes_helper);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using h3::native::Four;
    using h3::native::FourMode;
    using h3::native::FromRegister;
    using h3::native::StoreFour;

    using namespace h3::native::vars;
    using h3::native::FourMode;
    using h3::native::Whole;
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into

    float AsFloat(uint32_t bits) { return std::bit_cast<float>(bits); }
    double FromWhole(int64_t value) { return Single(double(value)); }
    double MulAdd(double a, double b, double c) { return Single(std::fma(a, b, c)); }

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

    struct ShadowDrawing
    {
        static constexpr uint32_t kHalfReal = 0x82022DC0, kMinusHalf = 0x820254E4, kTwo = 0x820242D8, kMinusTwo = 0x82000ABC, kMinusOne = 0x82032938;
        static constexpr uint32_t kFifth = 0x8203385C, kTenth = 0x82022DBC, kThreeTenths = 0x82022518, kSizeOfBox = 0x8202B210;
        static constexpr uint32_t kTwoExactly = 0x82001258;
        // For the game's makers: show the box; and use the stencil in another way
        static constexpr uint32_t kShowsBox = 0x828C483A, kOtherWay = 0x828C483B;

        PPCContext& ctx;
        uint8_t* base;
        uint32_t view, room;  // room: memory for numbers
        uint32_t matrices = view + 140, camera = 0;

        // ---- the chip ----

        void SetColorMasks(uint32_t mask)
        {
            Call(ctx, base, device_set_color_write_mask_0, Load32(kGraphicsDevice), mask);
            Call(ctx, base, device_set_color_write_mask_1, Load32(kGraphicsDevice), mask);
        }
        void SetTest(uint32_t test) { Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), test); }
        void SetMixing(uint32_t way)
        {
            if (Load32(kBlendWay) == way)
                return;
            const uint32_t device = Load32(kGraphicsDevice);
            Store32(kBlendWay, way);
            Call(ctx, base, device_set_mixing, device, way);
        }
        void SetNumbers(uint32_t first, uint32_t rows, uint32_t numbers) { Call(ctx, base, shader_set_constants, first, rows, numbers); }
        void SetTestColor(uint32_t color, uint32_t red, uint32_t green, uint32_t blue)
        {
            StoreFloat(color, Real(red));
            StoreFloat(color + 4, Real(green));
            StoreFloat(color + 8, Real(blue));
            StoreFloat(color + 12, Real(kOne));
            SetNumbers(1, 1, color);
        }
        void UseSurface(uint32_t place, uint32_t surface)
        {
            Call(ctx, base, texture_choose_surface, place, surface);
            Call(ctx, base, device_set_texture_clamp, place, 1u, 1u, 1u);
            Call(ctx, base, texture_set_edge_mode, place, 1u);
        }
        void DrawBox()
        {
            constexpr uint32_t kBox = 0x82024D28;
            Call(ctx, base, shapes_draw_now, 6u, 14u, kBox, 8u);
        }
        // The size of the box, times something, and a second row with nothing
        void MakeBoxRows(uint32_t rows, double times)
        {
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(rows + i, Single(Real(view + 716 + i) * times));
            StoreFloat(rows + 12, Real(kOne));
            for (uint32_t i = 16; i < 32; i += 4)
                StoreFloat(rows + i, Real(kZero));
        }

        // ---- the steps ----

        // The same as in shadow_draw, but without drawing the object: only what belongs to the light's view is prepared
        void PrepareLight(uint32_t size)
        {
            Call(ctx, base, view_make_camera, view, size, size);
            Call(ctx, base, render_view_apply_window, view);
            // Keep two settings and the list of parts, as this step makes its own
            const uint32_t saved = Load32(kDrawingSteps + 30860) + 1;
            Store32(kDrawingSteps + 30860, saved);
            Store32(kDrawingSteps + 30864 + saved * 4, Load32(kDrawingSteps + 6276));
            Store32(kDrawingSteps + 30888 + saved * 4, Load32(kDrawingSteps + 30856));
            constexpr uint32_t kSavedCount = 0x3C00C, kSavedParts = 0x3C010, kSavedOthers = 0x3C028, kParts = 16384,
                kOthers = 0x3C004;
            const uint32_t list = TlsSlot(ctx, tls::kRenderObject), last = Load32(list + kSavedCount) + 1;
            Store32(list + kSavedCount, last);
            Store32(list + kSavedParts + last * 4, Load32(list + kParts));
            Store32(list + kSavedOthers + last * 4, Load32(list + kOthers));
            CallMethod(ctx, base, view, 12);

            // The view goes onto the pile of views, and away again. Whichever is on top then prepares the chip (function 1)
            constexpr int32_t kDeepestView = 3;
            if (const int32_t depth = int32_t(Load32(kDrawingDepth)); depth < kDeepestView)
            {
                Store32(kDrawingDepth, uint32_t(depth + 1));
                Store32(kDrawnViews + uint32_t(depth + 1) * 4, view);
                CallMethod(ctx, base, view, 4);
            }
            Call(ctx, base, device_begin_flat_drawing);
            const int32_t depth = int32_t(Load32(kDrawingDepth)) - 1;
            Store32(kDrawingDepth, uint32_t(depth));
            if (depth >= 0)
            {
                const uint32_t before = Load32(kDrawnViews + uint32_t(depth) * 4);
                CallMethod(ctx, base, before, 4);
            }
        }

        // Marks the points that lie inside of the box, by its sides that face the camera and those that don't
        void MarkBox()
        {
            constexpr uint32_t kFirstRow = 12, kNoColor = 0x8273A160;
            Call(ctx, base, device_set_model_matrix, view + 664);
            const uint32_t rows = room + 288;
            MakeBoxRows(rows, Real(kTwo));
            Call(ctx, base, device_set_constants, Load32(kGraphicsDevice), kFirstRow, rows, 2u, Whole{uint64_t(1) << 60});
            if (Load8(kShowsBox) == 0)
            {
                const uint32_t device = Load32(kGraphicsDevice);
                Copy(kLastMaterial, kNoColor, 16);
                Call(ctx, base, device_set_pixel_shader, device, 0u);
                if (Load32(kBlendWay) != 0)
                {
                    const uint32_t chip = Load32(kGraphicsDevice);
                    Store32(kBlendWay, 0);
                    Call(ctx, base, device_set_blend_enable, chip, 0u);
                }
            }
            else
            {
                SetMixing(1);
                SetTestColor(room + 208, kThreeTenths, kThreeTenths, kTenth);
            }
            Call(ctx, base, rasterizer_set_depth_mode, 1u);
            SetTest(6);
            Call(ctx, base, stencil_choose_way, 2u);
            DrawBox();
            Call(ctx, base, device_reset_drawing_modes_helper, Load32(kGraphicsDevice), 0u);
            if (Load8(kShowsBox) != 0)
            {
                SetMixing(1);
                SetTestColor(room + 224, kTenth, kFifth, kTenth);
            }
            SetTest(2);
            Call(ctx, base, stencil_choose_way, 3u);
            DrawBox();
        }

        // Marks the object's own points, too, without changing the picture
        void MarkObject()
        {
            Call(ctx, base, rasterizer_set_depth_mode, 1u);
            SetColorMasks(0);
            Call(ctx, base, stencil_choose_way, 13u);
            const uint32_t before = Load8(kKeepsStates);
            Store8(kKeepsStates, 1);
            Call(ctx, base, shadow_map_draw_list, 1u);
            Store8(kKeepsStates, before);
            Call(ctx, base, rasterizer_set_depth_mode, 1u);
            SetColorMasks(7);
            // The box for the shadow itself is smaller
            Call(ctx, base, device_set_model_matrix, view + 664);
            const uint32_t rows = room + 256;
            MakeBoxRows(rows, Real(kSizeOfBox));
            Call(ctx, base, vertex_shader_set_rows, 12u, 2u, rows);
        }

        // ---- numbers for the shader ----

        // From a point on the screen to a place in the light's view. Four matrices for that, one after the other
        void SetWayToLight(double size)
        {
            const uint32_t cameraMatrices = camera + 140;
            const auto Number = [&](uint32_t address) { return AsFloat(Load32(address)); };
            const double minusOne = Real(kMinusOne), zero = Real(kZero);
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
            const uint32_t unused = room + 432, projection = room + 64;
            for (const uint32_t to : {unused, projection})  // the original copies it twice, and never reads the first copy
                Call(ctx, base, memory_copy, to, matrices + 120, 64u);
            Matrix toMap;
            for (uint32_t i = 0; i < 4; ++i)
                for (uint32_t k = 0; k < 4; ++k)
                    toMap[i][k] = Number(projection + k * 16 + i * 4);
            toMap[0][3] = float(zero);
            toMap[1][3] = float(zero);
            // 5. From -1..1 to 0..1
            const double share = Single(size / FromWhole(int32_t(Load32(kScreenWidth + 16)))), middle = Single(share * Real(kHalfReal));
            const Matrix toPicture = {{{float(middle), 0, 0, float(middle)},
                                       {0, float(Single(share * Real(kMinusHalf))), 0, float(middle)},
                                       {0, 0, 1, 0},
                                       {0, 0, 0, 1}}};
            // (On the stack, its first two rows take the place of the light's matrix)
            for (uint32_t i = 0; i < 8; ++i)
                Store32(projection + i * 4, std::bit_cast<uint32_t>(toPicture[i / 4][i % 4]));
            const uint32_t rows = room + 368;
            {
                FourMode fourMode(ctx);
                const Matrix all = Multiply(toPicture, Multiply(toMap, Multiply(toLight, Multiply(toWorld, fromScreen))));
                for (uint32_t i = 0; i < 16; ++i)
                    Store32(rows + i * 4, std::bit_cast<uint32_t>(all[i / 4][i % 4]));
            }
            SetNumbers(1, 3, rows);

            // From where the light comes
            const uint32_t direction = room + 192;
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(direction + i, ppc::Neg(Real(matrices + 80 + i)));
            StoreFloat(direction + 12, zero);
            SetNumbers(10, 1, direction);
        }

        // From the screen to the world
        void SetWayToWorld()
        {
            const uint32_t from = Load32(kViewNow) + 4, scale = room + 16, numbers = room + 624, toScreen = room + 64, lastRow = room;
            Call(ctx, base, screen_scale_and_offset, from, scale);
            ctx.f1.f64 = Real(kZero);
            Call(ctx, base, camera_get_projection, from, scale, numbers);
            Call(ctx, base, matrix4x4_multiply_matrix4x3, numbers, numbers + 120, toScreen);
            const auto Eight = [&](uint32_t which) { return Whole{Load64(toScreen + which * 8)}; };
            Call(ctx, base, matrix4x4_determinant, Eight(0), Eight(1), Eight(2), Eight(3), Eight(4), Eight(5), Eight(6), Eight(7));
            StoreFour(scale, FromRegister(ctx.v1));
            Call(ctx, base, memory_copy, lastRow, toScreen + 48, 16u);  // an argument on the stack
            const uint32_t inverse = Call(ctx, base, matrix4x4_inverse, room + 560, scale, Eight(0), Eight(1), Eight(2), Eight(3), Eight(4),
                Eight(5));
            const uint32_t rows = room + 496;
            Copy(rows, inverse, 64);
            SetNumbers(100, 4, rows);
        }

        // From a point of the window to the pictures of the first pass (0 to 1), and to the screen (-1 to 1)
        void SetWindow()
        {
            const auto Edge = [&](uint32_t which) { return Short(kDrawnWindow + which * 2); };  // top, left, bottom, right
            const uint32_t toTexture = room + 160, toScreen = room + 176;
            const double one = Real(kOne), half = Real(kHalfReal), two = Real(kTwo), minusTwo = Real(kMinusTwo);
            double across = Single(one / FromWhole(Edge(3) - Edge(1))), down = Single(one / FromWhole(Edge(2) - Edge(0)));
            StoreFloat(toTexture, across);
            StoreFloat(toTexture + 4, down);
            StoreFloat(toTexture + 8, Single(across * half));
            StoreFloat(toTexture + 12, Single(down * half));
            SetNumbers(7, 1, toTexture);
            across = FromWhole(Edge(3) - Edge(1));
            down = FromWhole(Edge(2) - Edge(0));
            const double left = Single(Single(FromWhole(Edge(1)) * minusTwo) / across), top = Single(Single(FromWhole(Edge(0)) * two) / down);
            StoreFloat(toScreen, Single(two / across));
            StoreFloat(toScreen + 4, Single(minusTwo / down));
            StoreFloat(toScreen + 8, Single(left - one));
            StoreFloat(toScreen + 12, Single(top + one));
            SetNumbers(8, 1, toScreen);
        }

        // The air between the camera and the shadow: what light it adds, for the near end of the box and for the far one
        void SetAir()
        {
            const uint32_t cameraPlace = camera + 232, middleOfBox = room + 16, lost = room + 48, nearShine = room + 128, farShine = room + 32;
            const double zero = Real(kZero), depth = Real(view + 724);
            std::array<double, 3> away;
            for (uint32_t i = 0; i < 3; ++i)
            {
                const double place = MulAdd(Real(matrices + 80 + i * 4), depth, Real(matrices + 92 + i * 4));
                StoreFloat(middleOfBox + i * 4, place);
                away[i] = Single(Real(cameraPlace + i * 4) - place);
            }
            const auto LengthOf = [&](double x, double y, double z) { return Single(std::sqrt(MulAdd(z, z, MulAdd(x, x, Single(y * y))))); };
            const double radius = LengthOf(Real(view + 716), Real(view + 720), depth);
            const double distance = LengthOf(away[0], away[2], away[1]);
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
            const double perUnit = Single(Real(kOne) / span), back = ppc::Neg(nearest);
            const uint32_t shine = room + 336;
            for (uint32_t i = 0; i < 3; ++i)
            {
                const double slope = Single(Single(Real(farShine + i * 4) - Real(nearShine + i * 4)) * perUnit);
                StoreFloat(shine + i * 4, slope);
                StoreFloat(shine + 16 + i * 4, MulAdd(slope, back, Real(nearShine + i * 4)));
            }
            SetNumbers(4, 2, shine);
        }

        // How to turn a depth into a distance, and how large a point of the map and of the screen is
        void SetSizes(double size, double pointSize)
        {
            const uint32_t sizes = room + 144;
            const double toDistance = Single(Real(kMinusOne) / Real(camera + 316));
            StoreFloat(sizes, toDistance);
            StoreFloat(sizes + 4, Single(Real(camera + 300) * toDistance));
            StoreFloat(sizes + 8, Single(Single(std::sqrt(ppc::LoadDouble(kTwoExactly))) / size));
            StoreFloat(sizes + 12, ppc::Neg(pointSize));
            SetNumbers(9, 1, sizes);
        }

        // The rods of which the object seems to be made
        void SetLines(uint32_t object, uint32_t shader)
        {
            const uint32_t definition = TagData(shader);
            if (Load32(definition + 12) == kNone)
                return;
            constexpr uint32_t kMost = 20;
            const uint32_t begin = room + 32, end = room + 128, direction = room + 16, rows = room + 816, half = kHalfReal;
            uint32_t count = 0;
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 348)); i++)
            {
                // {the name of a place on the model, +4 which of these, +8 and +12 the same for the other end, +16 how thick}
                const uint32_t line = Load32(definition + 352) + i * 20;
                const uint32_t hasEnd = Call(ctx, base, object_get_marker_place, object, Load32(line + 8), Load32(line + 12), end);
                const uint32_t hasBegin = Call(ctx, base, object_get_marker_place, object, Load32(line), Load32(line + 4), begin);
                if (!True(hasEnd & hasBegin) || count >= kMost)
                    continue;
                // {the middle, how thick, the direction, half of the length}
                const uint32_t row = rows + count * 32;
                for (uint32_t k = 0; k < 12; k += 4)
                {
                    StoreFloat(direction + k, Single(Real(begin + k) - Real(end + k)));
                    StoreFloat(row + k, Single(Single(Real(end + k) + Real(begin + k)) * Real(half)));
                }
                Call(ctx, base, vector3d_normalize, direction);
                const double length = ctx.f1.f64;
                StoreFloat(row + 12, Real(line + 16));
                for (uint32_t k = 0; k < 12; k += 4)
                    StoreFloat(row + 16 + k, Real(direction + k));
                StoreFloat(row + 28, Single(length * Real(half)));
                count++;
            }
            if (count == 0)
                return;
            // How often the shader repeats its loop {how often, where it begins, what it adds each time}
            const uint32_t loop = room + 320;
            Store32(loop, count);
            Store32(loop + 4, 0);
            Store32(loop + 8, 2);
            Call(ctx, base, device_set_loop_constants, Load32(kGraphicsDevice), 1u, loop, 1u);
            SetNumbers(114, kMost * 2, rows);
        }
    };
}

// Draws the shadow of an object whose tag names a shader for that. Unlike shadow_draw it makes no map of the shadow: the shader works it
// out for each point from lines between places on the object's model, as if the object were made of thick rods.
//   In:  r3 view: the shadow's view {.., +4 the light's camera, +140 its matrices, .., +664 a matrix for the box, +716, +720, +724 its
//          size}
//        r6 the object
//        r7 shader: the tag of the shader {.., +348 how many lines, +352 those, 20 bytes each}
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8245DB78, shadow_draw_with_shader, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kShadowRoom = 1824 - 80;
    const uint32_t view = ctx.r3.u32, object = ctx.r6.u32, shader = ctx.r7.u32;
    const double strength = ctx.f1.f64, size = ctx.f2.f64;
    GuestFrame frame(ctx, base, kShadowRoom);
    ShadowDrawing drawing{ctx, base, view, frame.Address(0)};

    // How many points would a map have? 16 to 512
    const int32_t wanted = ppc::Fctiwz(Single(FromWhole(int32_t(Load32(kScreenWidth + 16))) * size));
    const int32_t points = std::min(std::max(wanted, 16), 512);
    constexpr uint32_t kEighth = 0x82029C6C;  // 0.125
    ctx.f1.f64 = Single(FromWhole(points + 1) * Real(kEighth));
    Call(ctx, base, game_ceil);  // nobody uses the result
    drawing.PrepareLight(uint32_t(points));

    // In the scene only the colors may be changed, not how opaque they are
    Call(ctx, base, lighting_targets_begin, 1u, 1u);
    drawing.SetColorMasks(7);
    if (True(Call(ctx, base, device_choose_own_shader, 52u, 16u, 0u, 0u)))
        drawing.MarkBox();
    drawing.MarkObject();
    Call(ctx, base, stencil_choose_way, Load8(ShadowDrawing::kOtherWay) == 0 ? 6u : 5u);
    const uint32_t color = frame.Address(240);
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(color + i, strength);
    drawing.SetNumbers(11, 1, color);

    // The shadow itself
    if (True(Call(ctx, base, device_choose_own_shader, 53u, 16u, 0u, 1u)))
    {
        Call(ctx, base, rasterizer_set_depth_mode, 2u);
        drawing.SetTest(6);
        drawing.SetMixing(10);
        constexpr uint32_t kNoFog = uint32_t(-2);
        if (Load32(kAirNow) != kNoFog)
        {
            Store32(kAirNow, kNoFog);
            Call(ctx, base, shader_set_atmosphere, kAirSettings, 1u, 1u);
        }
        drawing.camera = Load32(kViewNow);
        drawing.SetWayToLight(FromWhole(points));
        drawing.SetWayToWorld();
        drawing.SetWindow();
        const double pointSize = Single(Single(Real(ShadowDrawing::kTwo) / Real(drawing.camera
            + 280)) / FromWhole(int32_t(Load32(kScreenWidth + 4))));
        drawing.SetAir();
        drawing.SetSizes(FromWhole(points), pointSize);
        drawing.SetLines(object, shader);
        // The depths of the scene and the directions of its surfaces
        drawing.UseSurface(0, surfaces::kDepthStencil);
        drawing.UseSurface(2, surfaces::kNormal);
        drawing.DrawBox();
    }

    // Everything as it was
    Call(ctx, base, D3D_SetRenderState6bit, Load32(kGraphicsDevice), 0u);
    Call(ctx, base, stencil_choose_way, 0u);
    Call(ctx, base, rasterizer_set_depth_mode, 1u);
    drawing.SetMixing(0);
    drawing.SetColorMasks(15);
    Call(ctx, base, render_state_stack_pop);
    return Call(ctx, base, render_object_stack_pop);
})
