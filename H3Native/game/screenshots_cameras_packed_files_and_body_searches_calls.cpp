// Large screenshots that are drawn part by part, cameras, unpacking of files, crash files, sorting, and searches for bodies and
// animations of damage.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/random_seeds.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_players.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82098308, simulation_is_active);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214D770, device_wait_and_set_texture);
H3_GAME_FUNCTION(8214DAB8, device_end_writing_memory);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(82160D00, texture_describe_copy);
H3_GAME_FUNCTION(82167A60, device_set_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167F60, device_set_high_precision_blend_all);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168C18, device_set_blend_operation);
H3_GAME_FUNCTION(82168C98, device_set_source_blend);
H3_GAME_FUNCTION(82168D18, device_set_destination_blend);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(82184910, device_forget_choices);
H3_GAME_FUNCTION(82185600, screen_combine_pictures);
H3_GAME_FUNCTION(82185D90, screen_step_draw);
H3_GAME_FUNCTION(8218B4D0, real_argb_color_to_pixel32);
H3_GAME_FUNCTION(8218FEF0, draw_rectangle);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(82196118, device_set_mixing);
H3_GAME_FUNCTION(8220CD78, engine_event_send);
H3_GAME_FUNCTION(8220ECA0, shader_set_constants);
H3_GAME_FUNCTION(822A4750, screenshot_cut_out_middle);
H3_GAME_FUNCTION(822A4900, picture_blur_until_small);
H3_GAME_FUNCTION(822A6D50, function_kind_has_second_part);
H3_GAME_FUNCTION(822A74AC, crash_file_release_system);
H3_GAME_FUNCTION(822A74F0, minidump_write_head);
H3_GAME_FUNCTION(822A7678, minidump_write_directory);
H3_GAME_FUNCTION(822A7788, crash_file_write_system);
H3_GAME_FUNCTION(822A78F0, crash_file_write_threads);
H3_GAME_FUNCTION(822A7DF8, crash_file_write_modules);
H3_GAME_FUNCTION(822A7FD8, crash_file_write_module_names);
H3_GAME_FUNCTION(822A80B8, crash_file_write_exception);
H3_GAME_FUNCTION(822A81B8, crash_file_write_misc);
H3_GAME_FUNCTION(822A8310, crash_file_write_memory);
H3_GAME_FUNCTION(822AD230, numbers_sort_64);
H3_GAME_FUNCTION(822AD420, numbers_split);
H3_GAME_FUNCTION(822AD798, numbers_heap_put);
H3_GAME_FUNCTION(822FC4C8, animation_graph_find_damage_animation);
H3_GAME_FUNCTION(82317388, fiber_create);
H3_GAME_FUNCTION(82317420, fiber_holder_release);
H3_GAME_FUNCTION(82351C40, object_get_spawn_place);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(82455EE8, picture_draw_whole_with_shader);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82590BE0, memory_move_checked);
H3_GAME_FUNCTION(8259FE40, SwitchToFiber);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace vars = h3::native::vars;  // this file has its own kFadeColor, so the names that it needs are taken one by one
    using vars::kBlendWay, vars::kDeadCameraDistance, vars::kDrawTargets, vars::kFadeWasSent, vars::kGraphicsDevice, vars::kSamplerSettings,
        vars::kScreenHeight, vars::kScreenWidth, vars::kScreenshotIsFirst, vars::kScreenshotTexture, vars::kScreenshotWriteNumbers,
        vars::kTargetsAreSplit;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    using namespace h3::native::cseries::whole_numbers;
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
    // the state of the match {.., +63888 how dark each user's picture is, .., +63904 (byte) for which users, one bit each}

    // Places in the game's memory
    constexpr uint32_t kPerRandomStep = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kHundred = 0x82022BA4;  // 100.0
    constexpr uint32_t kTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kFullTurn = 0x820249C8;  // 6.2831855: 2 pi
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kNextDirection = 0x820331F4;  // (2 bytes each) which direction to try next
    constexpr uint32_t kQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kFadeColor = 0x8203ACB4;  // black: red, green, blue
    constexpr uint32_t kSigns = 0x820585D0;  // -1 and 1
    constexpr uint32_t kDownLeast = 0x820587E8;  // 0.47123894: 0.47: 27 degrees
    constexpr uint32_t kDownMore = 0x820587EC;  // 0.6283184: 0.63: 36 degrees
    constexpr uint32_t kDown = 0x820587F0;  // -0.62831855: -0.63: 36 degrees down
    constexpr uint32_t kUnpackFiber = 0x823169F8;  // the function that unpacks, in a fiber of its own
    constexpr uint32_t kFullAlpha = 0x827445E0;  // 1.95
    constexpr uint32_t kNextPart = 0x827446B0;  // (2 bytes each) which part of the body to try next
    constexpr uint32_t kUsualWidth = 0x82761454;  // 1.22: 70 degrees, how much the camera sees

    // Gives four numbers to the small programs that draw on the graphics chip, and notes that they have changed
    enum { kNumbersA = 6048, kNumbersB = 6064, kNumbersC = 6080, kNumbersD = 6096, kNumbersE = 6112 };  // where they are in kGraphicsDevice
    enum : uint64_t { kChangedCorners = uint64_t(1) << 63, kChangedPoints = uint64_t(1) << 62 };
    void ChooseNumbers(uint32_t place, uint64_t changed, double x, double y, double z, double w)
    {
        const uint32_t graphics = Load32(kGraphicsDevice);
        StoreFloat(graphics + place, x);
        StoreFloat(graphics + place + 4, y);
        StoreFloat(graphics + place + 8, z);
        StoreFloat(graphics + place + 12, w);
        Store64(graphics + 8, Load64(graphics + 8) | changed);
    }

    double Whole(uint32_t number) { return Single(double(int32_t(number))); }

    // Where one of the parts of a screenshot begins in a picture of the whole; stretch: how much the picture was made softer and smaller
    double PlaceOfPart(uint32_t number, uint32_t size, double stretch, uint32_t wholeSize)
    {
        const double half = Real(kHalf);
        const double middle = Single(Single(Whole(number) + half) * Whole(size));
        return Single(half - Single(Single(middle * stretch) / Whole(wholeSize)));
    }
}

// Takes the middle of a picture, as large as a part of a big screenshot is, and draws it as large as the whole picture into another one.
//   In:  r3 from: the picture to read
//        r4 to: the picture to draw into; can be the same
//        r5 width: how wide the part is
//        r6 height: how high it is
//        r7 program: which small program of the graphics chip draws it
//   Out: r3 = nothing of use
H3_REPLACE_INT(822A4750, screenshot_cut_out_middle, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32, width = ctx.r5.u32, height = ctx.r6.u32, program = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t screenWidth = Load32(kScreenWidth), screenHeight = Load32(kScreenHeight);
    if (width == screenWidth && height == screenHeight && from == to)
        return program;
    // The edges of the part in the picture, 0 to 1
    const double half = Real(kHalf), one = Real(kOne), zero = Real(kZero);
    const double left = Single(Single(Whole(screenWidth - width) * half) / Whole(screenWidth));
    const double top = Single(Single(Whole(screenHeight - height) * half) / Whole(screenHeight));
    ChooseNumbers(kNumbersC, kChangedPoints, left, top, Single(one - left), Single(one - top));
    ChooseNumbers(kNumbersB, kChangedCorners, one, one, zero, zero);
    Store32(frame.Address(12), 0);  // the whole picture (an argument on the stack)
    ctx.f1.f64 = ctx.f2.f64 = ctx.f3.f64 = ctx.f4.f64 = one;
    Call(ctx, base, screen_step_draw, program, from, to, 1u, 1u);
    return Call(ctx, base, surface_copy_to_memory, to, 0u, 0u, 0u, 0u);
})

// Makes the light that glows around bright things for one part of a big screenshot.
//   In:  r3 settings: the screenshot {.., +8 the picture's settings, .., +68 the whole width, +72 height, +76 the width of a part, +80
//          height, ..}
//        r4 column: which part from left to right
//        r5 row: which part from top to bottom
//   Out: r3 = nothing of use
H3_REPLACE_INT(822A4A80, screenshot_make_glow_of_part, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kBright = 14, kSoft = 21, kGlow = 30;  // pictures
    const uint32_t settings = ctx.r3.u32, column = ctx.r4.u32, row = ctx.r5.u32;
    GuestFrame frame(ctx, base, 176);
    // The bright things of this part
    Call(ctx, base, device_forget_choices, 0u);
    const uint32_t height = Load32(settings + 80), width = Load32(settings + 76);
    Store8(kTargetsAreSplit, 0);
    Call(ctx, base, screenshot_cut_out_middle, kBright, kBright, width, height, 40u);
    const uint32_t light = Load32(settings + 8);
    const double one = Real(kOne), zero = Real(kZero), quarter = Real(kQuarter);
    const double glow = Real(light + 276), glowToo = Real(light + 280);
    Store32(frame.Address(20), 0);  // the whole picture (an argument on the stack)
    Store8(kTargetsAreSplit, 0);
    ctx.f1.f64 = glow;
    ctx.f2.f64 = glowToo;
    ctx.f3.f64 = ctx.f4.f64 = one;
    Call(ctx, base, screen_combine_pictures, 5u, 0u, kBright, kSoft, 1u, 1u);
    Call(ctx, base, surface_copy_to_memory, kSoft, 0u, 0u, 0u, 0u);
    // Make them softer, as far as the size of the whole picture needs it
    const uint32_t wholeWidth = Load32(settings + 68), wholeHeight = Load32(settings + 72);
    const uint32_t partWidth = Load32(settings + 76), partHeight = Load32(settings + 80);
    const uint32_t softWidth = frame.Address(32), softHeight = frame.Address(40);
    StoreFloat(softWidth, Single(Whole(partWidth) * quarter));
    StoreFloat(softHeight, Single(Whole(partHeight) * quarter));
    const double widthLimit = Single(Single(Single(Whole(partWidth) / Whole(wholeWidth)) * Whole(Load32(kScreenWidth))) * quarter);
    const double heightLimit = Single(Single(Single(Whole(partHeight) / Whole(wholeHeight)) * Whole(Load32(kScreenHeight))) * quarter);
    ctx.f1.f64 = widthLimit;
    ctx.f2.f64 = heightLimit;
    Call(ctx, base, picture_blur_until_small, softWidth, softHeight, 0u, 0u, kSoft);
    // Add them to the glow of the whole picture, at the place of this part
    const double stretchX = Single(Real(softWidth) / widthLimit), stretchY = Single(Real(softHeight) / heightLimit);
    Store32(frame.Address(20), 0);
    ChooseNumbers(kNumbersB, kChangedCorners, PlaceOfPart(column, Load32(settings + 76), stretchX, Load32(settings + 68)),
        PlaceOfPart(row, Load32(settings + 80), stretchY, Load32(settings + 72)), zero, zero);
    ctx.f1.f64 = stretchX;
    ctx.f2.f64 = ctx.f3.f64 = zero;
    ctx.f4.f64 = stretchY;
    Call(ctx, base, screen_combine_pictures, 30u, kSoft, kGlow, kGlow, 2u, 3u);
    return Call(ctx, base, surface_copy_to_memory, kGlow, 0u, 0u, 0u, 0u);
})

// Makes the picture black in which several pictures of one part are added up.
//   Out: r3 = nothing of use
H3_REPLACE_INT(822A4E30, screenshot_begin_sum, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, device_forget_choices, 1u);
    // Everything 0: no picture, no color
    const double zero = Real(kZero);
    ChooseNumbers(kNumbersE, kChangedPoints, zero, zero, zero, zero);
    ChooseNumbers(kNumbersB, kChangedCorners, zero, zero, zero, zero);
    ChooseNumbers(kNumbersC, kChangedPoints, zero, zero, zero, zero);
    ChooseNumbers(kNumbersD, kChangedPoints, zero, zero, zero, zero);
    Call(ctx, base, picture_draw_whole_with_shader, 1u, 50u);
    return Call(ctx, base, surface_copy_to_memory, 1u, 0u, 0u, 0u, 0u);
})

// Adds a picture of one part of a screenshot to the sum of its pictures.
//   In:  r3 settings: the screenshot {.., +68 the whole width, +72 height, +76 the width of a part, +80 height, ..}
//        r4 column: which part from left to right
//        r5 row: which part from top to bottom
//   Out: r3 = nothing of use
H3_REPLACE_INT(822A4F70, screenshot_add_to_sum, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kSum = 1, kSoft = 11;  // pictures
    const uint32_t settings = ctx.r3.u32, column = ctx.r4.u32, row = ctx.r5.u32;
    GuestFrame frame(ctx, base, 240);
    Call(ctx, base, device_forget_choices, 1u);
    const uint32_t input = Load8(kScreenshotIsFirst);
    const double one = Real(kOne), zero = Real(kZero), color = input != 0 ? zero : one;
    ChooseNumbers(kNumbersD, kChangedPoints, color, color, color, Real(kFullAlpha));
    // Make the picture softer, as far as the size of the whole picture needs it
    Call(ctx, base, screenshot_cut_out_middle, input == 0 ? 10u : 9u, kSoft, Load32(settings + 76), Load32(settings + 80), 38u);
    const uint32_t partWidth = Load32(settings + 76), partHeight = Load32(settings + 80);
    const uint32_t softWidth = frame.Address(32), softHeight = frame.Address(40);
    StoreFloat(softWidth, Whole(partWidth));
    StoreFloat(softHeight, Whole(partHeight));
    const double widthLimit = Single(Single(Whole(partWidth) / Whole(Load32(settings + 68))) * Whole(Load32(kScreenWidth)));
    const double heightLimit = Single(Single(Whole(partHeight) / Whole(Load32(settings + 72))) * Whole(Load32(kScreenHeight)));
    ctx.f1.f64 = widthLimit;
    ctx.f2.f64 = heightLimit;
    Call(ctx, base, picture_blur_until_small, softWidth, softHeight, 0u, 0u, kSoft);
    ChooseNumbers(kNumbersC, kChangedPoints, zero, zero, one, one);
    ChooseNumbers(kNumbersB, kChangedCorners, one, one, zero, zero);
    Call(ctx, base, picture_draw_whole_with_shader, 1u, 40u);
    // New colors are added to those that are there
    if (Load32(kBlendWay) != 1)
    {
        const uint32_t graphics = Load32(kGraphicsDevice);
        Store32(kBlendWay, 1);
        Call(ctx, base, device_set_blend_enable, graphics, 1u);
        Call(ctx, base, device_set_blend_operation, graphics, 0u);
        Call(ctx, base, device_set_source_blend, graphics, 1u);
        Call(ctx, base, device_set_destination_blend, graphics, 1u);
    }
    // Draw it at the place of this part
    const double stretchX = Single(Real(softWidth) / widthLimit), stretchY = Single(Real(softHeight) / heightLimit);
    const uint32_t place = frame.Address(128);
    StoreFloat(place, PlaceOfPart(column, Load32(settings + 76), stretchX, Load32(settings + 68)));
    StoreFloat(place + 4, PlaceOfPart(row, Load32(settings + 80), stretchY, Load32(settings + 72)));
    StoreFloat(place + 8, zero);
    StoreFloat(place + 12, zero);
    Call(ctx, base, shader_set_constants, 3u, 1u, place);
    Store32(frame.Address(20), 0);  // the whole picture (an argument on the stack)
    ctx.f1.f64 = stretchX;
    ctx.f2.f64 = ctx.f3.f64 = zero;
    ctx.f4.f64 = stretchY;
    Call(ctx, base, screen_combine_pictures, 30u, kSoft, 0u, 1u, 2u, 3u);
    const uint32_t result = Call(ctx, base, surface_copy_to_memory, kSum, 0u, 0u, 0u, 0u);
    if (Load32(kBlendWay) == 0)
        return result;
    // No mixing any more
    const uint32_t graphics = Load32(kGraphicsDevice);
    Store32(kBlendWay, 0);
    return Call(ctx, base, device_set_mixing, graphics, 0u);
})

// Writes one part of a big screenshot to its place in the finished picture, smaller or larger as needed. The graphics chip does it: its
// small program writes points into the memory of the picture.
//   In:  r3 column: which part from left to right
//        r4 row: which part from top to bottom
//        r5 width: how wide a part is
//        r6 height: how high it is
//        r7 wholeWidth: how wide all parts are together
//        r8 wholeHeight: how high they are
//        r10 picture: the picture with this part
//   Out: r3 = nothing of use
H3_REPLACE_INT(822A5658, screenshot_write_part, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPictureSize = 80, kSoft = 10, kShader = 83, kThreeCorners = 3, kCornerSize = 20;
    const uint32_t column = ctx.r3.u32, row = ctx.r4.u32, width = ctx.r5.u32, height = ctx.r6.u32;
    const uint32_t wholeWidth = ctx.r7.u32, wholeHeight = ctx.r8.u32, picture = ctx.r10.u32;
    GuestFrame frame(ctx, base, 432);
    Call(ctx, base, device_forget_choices, 1u);
    // How large the picture that one can draw into is, and the texture that it is written to: {.., +4 width, +8 height, .., +20 bytes in a
    // row, .., +28 bits of a point, ..}
    const uint32_t entries = kDrawTargets + picture * kPictureSize;
    const uint32_t drawnWidth = Load32(Call(ctx, base, drawing_table_find_entry, entries, picture) + 68);
    const uint32_t drawnHeight = Load32(Call(ctx, base, drawing_table_find_entry, entries, picture) + 72);
    const uint32_t texture = frame.Address(192);
    Call(ctx, base, texture_describe_copy, kScreenshotTexture, 0u, texture);
    const double one = Real(kOne), half = Real(kHalf), two = Real(kTwo), zero = Real(kZero), minusOne = Real(kMinusOne);
    ChooseNumbers(kNumbersD, kChangedPoints, one, one, one, one);
    // Make the part softer if the finished picture is smaller
    Call(ctx, base, screenshot_cut_out_middle, picture, kSoft, width, height, 38u);
    const uint32_t softWidth = frame.Address(32), softHeight = frame.Address(24);
    StoreFloat(softHeight, Whole(height));
    StoreFloat(softWidth, Whole(width));
    ctx.f1.f64 = Single(Single(Whole(width) / Whole(wholeWidth)) * Single(double(Load32(texture + 4))));
    ctx.f2.f64 = Single(Single(Whole(height) / Whole(wholeHeight)) * Single(double(Load32(texture + 8))));
    Call(ctx, base, picture_blur_until_small, softWidth, softHeight, 0u, 0u, kSoft);
    // The chip must not read the finished picture any more while it is changed
    const uint32_t graphics = Load32(kGraphicsDevice);
    Call(ctx, base, device_wait_and_set_texture, graphics, 0u, kScreenshotTexture, 1u);
    if (True(Call(ctx, base, device_choose_own_shader, kShader, 7u, 0u, 0u)))
    {
        Call(ctx, base, texture_choose_surface, 0u, picture);
        Call(ctx, base, device_set_texture_clamp, 0u, 3u, 3u, 3u);
        if (Load32(kSamplerSettings) != 2)
        {
            const uint32_t graphicsNow = Load32(kGraphicsDevice);
            Store32(kSamplerSettings, 2);
            Call(ctx, base, texture_set_filter_mode, graphicsNow, 0u, 2u, 2u);
        }
        Call(ctx, base, device_set_texture, Load32(kGraphicsDevice), 1u, kScreenshotTexture, 0x40000000u);
        Call(ctx, base, render_target_choose, 0u, kSoft);
        Call(ctx, base, render_target_choose, 1u, 0u);

        // Where the part is in the finished picture, in points; with two more on each side, but not over the edge
        const uint32_t textureWidth = Load32(texture + 4), textureHeight = Load32(texture + 8);
        const auto Edge = [&](uint32_t number, uint32_t size, uint32_t wholeSize, uint32_t textureSize) {
            return Single(Single(double(textureSize)) * Single(Whole(number * size) / Whole(wholeSize)));
        };
        const auto Round = [&](h3::native::GuestFunction function, double number) {
            ctx.f1.f64 = number;
            Call(ctx, base, function);
            return Single(ctx.f1.f64);
        };
        const auto Clip = [](double number, uint32_t most) {
            const uint32_t clipped = uint32_t(std::max(0, int32_t(int16_t(ppc::Fctiwz(number)))));
            return Signed16(std::min(clipped, most));
        };
        const double left = Edge(column, width, wholeWidth, textureWidth), right = Edge(column + 1, width, wholeWidth, textureWidth);
        const double top = Edge(row, height, wholeHeight, textureHeight), bottom = Edge(row + 1, height, wholeHeight, textureHeight);
        const double leftDown = Round(game_floor, left), rightUp = Round(game_ceil, right);
        const double topDown = Round(game_floor, top), bottomUp = Round(game_ceil, bottom);
        const uint32_t firstX = Clip(Single(leftDown - two), textureWidth), lastX = Clip(Single(rightUp + two), textureWidth);
        const uint32_t firstY = Clip(Single(topDown - two), textureHeight), lastY = Clip(Single(bottomUp + two), textureHeight);
        ChooseNumbers(kNumbersA, kChangedCorners, one, one, Whole(firstX), Whole(firstY));

        // From a point of the finished picture to the place in the soft one: times this, and then this added
        struct Way
        {
            double scale, move;
        };
        const auto WayTo = [&](double soft, uint32_t drawn, double first, double last) {
            const double share = Single(soft / Whole(drawn));
            const double end = Single(Single(share + one) * half), begin = -Single(share * half - half);
            const double scale = Single(Single(end - begin) / Single(last - first));
            return Way{ scale, -Single(Single(first - half) * scale - begin) };
        };
        const Way x = WayTo(Real(softWidth), drawnWidth, left, right), y = WayTo(Real(softHeight), drawnHeight, top, bottom);
        ChooseNumbers(kNumbersB, kChangedCorners, x.scale, y.scale, x.move, y.move);
        // How many points a row of the finished picture takes in memory, and the whole picture
        const double pointsInRow = Single(double(DivideUnsigned(Load32(texture + 20), Load32(texture + 28) >> 3)));
        const double points = Single(Single(double(Load32(texture + 8))) * pointsInRow);
        ChooseNumbers(kNumbersC, kChangedPoints, pointsInRow, points, Real(kFullAlpha), zero);
        for (uint32_t i = 0; i < 4; ++i)
            StoreFloat(graphics + kNumbersD + i * 4, Real(kScreenshotWriteNumbers + i * 4));
        Store64(graphics + 8, Load64(graphics + 8) | kChangedPoints);

        // Draw as many points as the part has: three corners of a rectangle {x, y, two more}
        const uint32_t corners = frame.Address(128);
        const double cornerRight = Single(Single(Single(Whole(lastX - firstX) * two) / Whole(drawnWidth)) - one);
        const double cornerBottom = Single(one - Single(Single(Whole(lastY - firstY) * two) / Whole(drawnHeight)));
        const double places[kThreeCorners][4] = {
            { minusOne, one, zero, zero }, { cornerRight, one, one, zero }, { minusOne, cornerBottom, zero, one } };
        for (uint32_t corner = 0; corner < kThreeCorners; ++corner)
            for (uint32_t i = 0; i < 4; ++i)
                StoreFloat(corners + corner * kCornerSize + i * 4, places[corner][i]);
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), 0u);
        Call(ctx, base, device_change_block, graphics, 0u);
        Call(ctx, base, device_draw_corners_now, graphics, 8u, kThreeCorners, corners, kCornerSize);
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), 2u);
    }
    return Call(ctx, base, device_end_writing_memory, graphics, 0u, kScreenshotTexture, 0u);
})

// Makes the picture of a user darker or black, such as at the beginning of a round and while the game is not running yet.
//   In:  r3 user: which user, 0 to 3, or -1: all black
//   Out: r3 = nothing of use
H3_REPLACE_INT(8229A740, player_view_draw_fade, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kUsers = 4, kFades = 63888, kFadingUsers = 63904, kSmallWidth = 640, kSmallHeight = 480;
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    if (user >= kUsers)
        return user;
    // The other consoles are told once that this player's picture goes dark
    if ((uint32_t(Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + kFadingUsers)) & ShiftBit(user)) != 0)
        Call(ctx, base, engine_event_send, 0u, Signed8(user));
    else
        Store8(kFadeWasSent + user, 0);
    // All black while the game doesn't run yet; otherwise as dark as the match says
    double howDark = Real(kOne);
    const uint32_t isActive = Call(ctx, base, simulation_is_active);
    if (True(isActive))
    {
        howDark = Real(TlsSlot(ctx, tls::kGameEngineGlobals) + kFades + user * 4);
        if (!(howDark > Real(kZero)))
            return isActive;
    }
    // Draw over the whole picture {top, left, bottom, right}
    const uint32_t mode = Call(ctx, base, video_mode_get);
    const bool isWide = Load32(mode + 12) != 0;
    const uint32_t edges = frame.Address(0), color = frame.Address(16);
    Store16(edges, 0);
    Store16(edges + 2, 0);
    Store16(edges + 4, isWide ? Load32(kScreenHeight) : kSmallHeight);
    Store16(edges + 6, isWide ? Load32(kScreenWidth) : kSmallWidth);
    // How strong the color covers the picture, and the color itself
    StoreFloat(color, howDark);
    for (uint32_t i = 0; i < 3; ++i)
        Store32(color + 4 + i * 4, Load32(kFadeColor + i * 4));
    Call(ctx, base, device_set_high_precision_blend_all);
    return Call(ctx, base, draw_rectangle, edges, Call(ctx, base, real_argb_color_to_pixel32, color));
})

// Works out how a camera moves along a way for a script: it gets faster for some time, keeps its speed, and gets slower at the end. The
// way has the length 1.
//   In:  r3 pan: gets {+0 the first speed, +4 the full speed, +8 how it grows, +12 how it shrinks at the end, +16, +18, +20 (2 bytes
//          each) how many ticks each of the three takes, +22 (byte) it moves}
//        f1 seconds: how long it has its full speed
//        f2 growing: how many seconds it gets faster
//        f3 shrinking: how many seconds it gets slower
//        f4 firstShare: its speed at the beginning, as a share of the full one
//        f5 lastShare: its speed at the end
//   Out: r3 = 1 if it moves, 0 if that isn't possible
H3_REPLACE_INT(82290BF8, camera_pan_prepare, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kIsMoving = 22;
    const uint32_t pan = ctx.r3.u32;
    const double seconds = ctx.f1.f64, growing = ctx.f2.f64, shrinking = ctx.f3.f64, firstShare = ctx.f4.f64, lastShare = ctx.f5.f64;
    const double ticksPerSecond = double(int16_t(Load16(TlsSlot(ctx, kGameTime) + 4)));
    const double half = Real(kHalf), one = Real(kOne), two = Real(kTwo), zero = Real(kZero);
    Store8(pan + kIsMoving, 0);
    // Round it to the nearest whole number
    const auto Ticks = [&](double time) { return int32_t(int16_t(ppc::Fctiwz(Single(ticksPerSecond * time + half)))); };
    const int32_t steadyTicks = Ticks(seconds);
    if (steadyTicks <= 0)
        return 0;
    const int32_t growingTicks = Ticks(growing), shrinkingTicks = Ticks(shrinking);
    // How far would it go with twice the speed 1? That gives the speed with which it goes just as far as the way is
    const double grows = Single(double(growingTicks)), shrinks = Single(double(shrinkingTicks));
    const double less = Single(firstShare - one), lessAtEnd = Single(lastShare - one);
    const double length = Single(Single(less * grows + Single(shrinks * lessAtEnd)) + Single(double(steadyTicks * 2)));
    if (!(length > Real(kThousandth)))
        return 0;
    const double speed = Single(two / length), firstSpeed = Single(speed * firstShare);
    // How much faster it gets in each tick: the difference of both speeds, spread over the time
    StoreFloat(pan + 4, speed);
    StoreFloat(pan, firstSpeed);
    StoreFloat(pan + 8, growingTicks > 0 ? Single(Single(speed - firstSpeed) / Single(grows * two)) : zero);
    StoreFloat(pan + 12, shrinkingTicks > 0 ? Single(Single(speed * lessAtEnd) / Single(shrinks * two)) : zero);
    Store16(pan + 16, uint32_t(growingTicks));
    Store16(pan + 18, uint32_t(shrinkingTicks));
    Store16(pan + 20, uint32_t(steadyTicks));
    Store8(pan + kIsMoving, 1);
    return 1;
})

// Prepares the camera that looks at a body from outside and turns around it, such as after dying in a multiplayer game.
//   In:  r3 camera: the camera {.., +4 what it looks at, .., +28 its two angles, +36 how far away, +40 how much it sees, +44 0, .., +52
//          whom to look at next, +56 0}
//        r4 object: what it looks at, or kNone
//   Out: r3 = nothing of use
H3_REPLACE_INT(822976A8, watching_camera_begin, {
    const uint32_t camera = ctx.r3.u32, object = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kUnits = 0x1003, kMultiplayer = 2, kAttackers = 4, kAttackerBytes = 16;
    // The usual settings
    StoreFloat(camera + 40, Real(kUsualWidth));
    Store32(camera + 4, object);
    StoreFloat(camera + 36, Real(kDeadCameraDistance));
    StoreFloat(camera + 44, Real(kZero));
    Store8(camera + 56, 0);
    uint32_t last = camera;
    if (object != kNone)
    {
        // It begins where the body looks, and 36 degrees above it
        last = Call(ctx, base, vector3d_to_angles, camera + 28, Data(ctx, object) + 96);
        StoreFloat(camera + 32, Real(kDown));
    }
    else
    {
        // There is none: any direction, between 27 and 63 degrees above. A random number from 0 to 1:
        const auto NextRandom = [&]
        {
            Store32(LocalRandomSeed(), Load32(LocalRandomSeed()) * 0x19660D + 0x3C6EF35F);
            return Single(Single(double(Load16(LocalRandomSeed()))) * Real(kPerRandomStep));
        };
        StoreFloat(camera + 28, Single(NextRandom() * Real(kFullTurn)));
        StoreFloat(camera + 32, -Single(NextRandom() * Real(kDownMore) + Real(kDownLeast)));
    }
    Store32(camera + 52, kNone);
    // In a multiplayer game: who did this?
    const uint32_t body = Load32(camera + 4);
    if (body == kNone || Load32(TlsSlot(ctx, kGame) + 16) != kMultiplayer || (ShiftBit(Load8(ObjectEntry(ctx, body) + 3)) & kUnits) == 0)
        return last;
    // The body keeps four attackers {how much, +4 the object, +8 the player, ..}; the one who did most counts
    const uint32_t attackers = Data(ctx, body) + 928;
    uint32_t worst = 0;
    for (uint32_t i = 1; i < kAttackers; ++i)
        if (Real(attackers + i * kAttackerBytes) > Real(attackers + worst * kAttackerBytes))
            worst = i;
    const uint32_t attacker = attackers + worst * kAttackerBytes, player = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers),
        Load32(attacker + 8));
    if (player != 0)
    {
        // The body of that player
        Store32(camera + 52, Load32(player + 40));
        return player;
    }
    // No player: then the object that did it, if it is still there
    const uint32_t killer = Load32(attacker + 4), isThere = Call(ctx, base, object_try_and_get_and_verify_type, killer, kNone);
    if (isThere != 0)
        Store32(camera + 52, killer);
    return isThere;
})

// Works out where something comes out of a teleporter: in front of the exit, and so high that it keeps its height over the ground.
//   In:  r3 entrance: the teleporter that it goes into {.., +96 its object, ..}
//        r4 exit: the one where it comes out
//        r5 object: what is sent
//        r6 out: gets the place
//   Out: r3 = nothing of use
H3_REPLACE_INT(8229D8D8, teleporter_get_exit_place, {
    const uint32_t entrance = ctx.r3.u32, exit = ctx.r4.u32, object = ctx.r5.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    Call(ctx, base, object_get_origin, Load32(entrance + 96), frame.Address(16));
    Call(ctx, base, object_get_origin, object, frame.Address(0));
    const uint32_t exitObject = Load32(exit + 96);
    const double entranceZ = Real(frame.Address(24));
    const double objectZ = Real(frame.Address(8));
    Call(ctx, base, object_get_origin, exitObject, frame.Address(16));
    // The place in front of the exit, and how it is turned.
    Call(ctx, base, object_get_spawn_place, exitObject, frame.Address(0), frame.Address(32), frame.Address(48));
    const double exitX = Real(frame.Address(16));
    const double spawnX = Real(frame.Address(0));
    const double exitY = Real(frame.Address(20));
    const double spawnY = Real(frame.Address(4));
    const double exitZ = Real(frame.Address(24));
    const double spawnZ = Real(frame.Address(8));
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, frame.Address(32));
    const uint32_t up = frame.Address(48);
    Call(ctx, base, vector3d_normalize, up);
    // As far in front of that place as the place is in front of the exit.
    StoreFloat(out, Single(Single(spawnX - exitX) + spawnX));
    StoreFloat(out + 4, Single(Single(spawnY - exitY) + spawnY));
    const double zero = Real(kZero);
    const double spawnHeight = Single(spawnZ - exitZ);
    const double objectHeight = Single(objectZ - entranceZ);
    StoreFloat(out + 8, Single((Single(((Real(kSigns + (!(spawnHeight < zero) ? 4 : 0)) >= 0.0 ? spawnHeight : -spawnHeight))
        + ((Real(kSigns + (!(objectHeight < zero) ? 4 : 0)) >= 0.0 ? objectHeight : -objectHeight)))) + spawnZ));
    return up;
})

// Makes the head of a picture ("bitm") as it stands in the game's tags, for a picture that the game makes itself.
//   In:  r3 head: gets the head, 48 bytes
//        r4 width: how wide
//        r5 height: how high
//        r7 format: how its points are stored
//        r9 isTiled: (bool) the points lie in the order that the graphics chip likes
//   Out: r3 = nothing of use
H3_REPLACE_INT(822A6E60, picture_head_make, {
    // The bits at +14, and those at +9
    enum { kIsPowerOfTwo = 1, kIsPacked = 2, kIsNotTiled = 8, kAlways = 0x30 };
    constexpr uint32_t kHeadSize = 48, kNameBitm = 0x6269746D;
    const uint32_t head = ctx.r3.u32, format = ctx.r7.u32, isTiled = ctx.r9.u32;
    const int32_t width = int16_t(ctx.r4.u32), height = int16_t(ctx.r5.u32);
    GuestFrame frame(ctx, base, 48);
    // Begin with everything 0
    Call(ctx, base, memory_fill, head, 0u, kHeadSize);
    Store32(head, kNameBitm);
    Store16(head + 4, uint32_t(width));
    Store16(head + 6, uint32_t(height));
    Store8(head + 8, 1);
    Store16(head + 12, format);
    Store32(head + 40, kNone);
    Store16(head + 10, 0);
    Store8(head + 20, 0);
    Store8(head + 21, 0);
    const bool isPowerOfTwo = ((width - 1) & width) == 0 && ((height - 1) & height) == 0;
    Store16(head + 14, kAlways | (True(isTiled) ? 0 : kIsNotTiled) | (isPowerOfTwo ? kIsPowerOfTwo : 0));
    // Some formats store small blocks of points instead of single ones
    const uint32_t isPacked = Call(ctx, base, function_kind_has_second_part, format);
    if (True(isPacked))
        Store16(head + 14, uint32_t(Load16(head + 14)) | kIsPacked);
    Store32(head + 44, 0);
    Store8(head + 9, (uint32_t(Load8(head + 9)) | 6) & 0xF7);
    return isPacked;
})

// Writes a crash file in the form of a "minidump", which debuggers can open: the head and the list of parts, then each part, and then
// the list once more, since only now it is known where the parts are.
//   In:  r3 writer: what writes the file {+0 the file, +4 what crashed, .., +12 what knows about the system, .., +24 a function that
//          shows how far it is, ..}
//   Out: r3 = 1 if all of it worked
H3_REPLACE_INT(822A7188, crash_file_write_parts, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kBehindHead = 32;  // here the list of parts begins
    const uint32_t writer = ctx.r3.u32, home = ctx.r1.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(home + 20, writer);
    // The file, and what knows about the system, are objects with functions of their own
    const auto AskFile = [&](uint32_t function, auto... arguments) {
        const uint32_t file = Load32(writer);
        return CallMethod(ctx, base, file, function, arguments...);
    };
    const auto AskSystem = [&](uint32_t function, auto... arguments) {
        const uint32_t system = Load32(writer + 12);
        return CallMethod(ctx, base, system, function, arguments...);
    };
    const auto IsReady = [&] { return True(AskFile(8)) && Load32(writer + 12) != 0; };
    const auto Write = [&](h3::native::GuestFunction part) { return True(Call(ctx, base, part, writer)); };
    const auto ShowProgress = [&](double percent) {
        if (const uint32_t function = Load32(writer + 24); function != 0)
        {
            ctx.f1.f64 = percent;
            CallIndirect(ctx, base, function);
        }
    };
    if (!IsReady())
        return 0;
    AskSystem(8);
    uint32_t isFine = 0;
    if (True(AskSystem(0, Load32(writer + 4))))
    {
        ShowProgress(Real(kZero));
        // Head and list, system, threads; modules and their names; what went wrong, more facts, memory
        isFine = Write(minidump_write_head) && Write(minidump_write_directory) && Write(crash_file_write_system) && Write(crash_file_write_threads)
            && IsReady() && Write(crash_file_write_modules) && Write(crash_file_write_module_names) && Write(crash_file_write_exception)
            && Write(crash_file_write_misc) && Write(crash_file_write_memory);
        // Back to the list: now it is known where everything is
        isFine = isFine != 0 && True(AskFile(16, kBehindHead)) && Write(minidump_write_directory);
        AskSystem(4);
        ShowProgress(Real(kHundred));
    }
    // Clean up. This piece of the original expects the writer in r29, and gives it back as it was
    const auto kept = ctx.r29;
    ctx.r29.u64 = writer;
    ctx.r12.u64 = home;
    Call(ctx, base, crash_file_release_system);
    ctx.r29 = kept;
    return isFine;
})

// Sorts numbers of 64 bits, as the C++ library does: it divides them into small and large ones again and again; short lists are put into
// order one by one; and if dividing goes on for too long, a heap does it.
//   In:  r3 first: the first number
//        r4 last: the place behind the last one
//        r5 depth: how often it may still divide
//   Out: r3 = nothing of use
H3_REPLACE_INT(822AD230, numbers_sort_64, {
    constexpr int32_t kFew = 32;
    uint32_t first = ctx.r3.u32, last = ctx.r4.u32;
    int32_t depth = int32_t(ctx.r5.u32);
    GuestFrame frame(ctx, base, 64);
    uint32_t leftover = first;
    const auto Count = [&] { return int32_t(last - first) >> 3; };
    while (Count() > kFew && depth > 0)
    {
        // Small ones to the left, large ones to the right; between them those that are the same as the one in the middle
        Call(ctx, base, numbers_split, frame.Address(0), first, last);
        const uint32_t middle = Load32(frame.Address(0)), middleEnd = Load32(frame.Address(4));
        depth = depth / 2 + depth / 2 / 2;
        // Sort the shorter side by itself, and go on with the longer one
        if (int32_t((middle - first) & 0xFFFFFFF8) < int32_t((last - middleEnd) & 0xFFFFFFF8))
        {
            leftover = Call(ctx, base, numbers_sort_64, first, middle, uint32_t(depth));
            first = middleEnd;
        }
        else
        {
            leftover = Call(ctx, base, numbers_sort_64, middleEnd, last, uint32_t(depth));
            last = middle;
        }
    }
    if (Count() > kFew)
    {
        // Divided too often: make a heap, with the largest number on top
        for (uint32_t i = uint32_t(Count() / 2); i > 0; --i)
            Call(ctx, base, numbers_heap_put, first, i - 1, uint32_t(Count()), h3::native::Whole{Load64(first + (i - 1) * 8)});
        // Take the top away to the end, again and again
        for (uint32_t bytes = last - first; int32_t(bytes) >> 3 > 1; bytes -= 8)
        {
            const uint32_t end = first + bytes - 8;
            const uint64_t number = Load64(end);
            Store64(end, Load64(first));
            Call(ctx, base, numbers_heap_put, first, 0u, uint32_t(int32_t(bytes - 8) >> 3), h3::native::Whole{number});
        }
        return first;
    }
    if (Count() <= 1)
        return leftover;
    // Only a few: put one after the other into its place among those before it
    for (uint32_t at = first + 8; at != last; at += 8)
    {
        const uint64_t number = Load64(at);
        if (number < Load64(first))
        {
            // The smallest so far: move all others at once
            const uint32_t bytes = (at - first) & 0xFFFFFFF8;
            leftover = Call(ctx, base, memory_move_checked, at - bytes + 8, bytes, first, bytes);
            Store64(first, number);
            continue;
        }
        uint32_t place = at;
        for (; number < Load64(place - 8); place -= 8)
            Store64(place, Load64(place - 8));
        Store64(place, number);
    }
    return leftover;
})

// Begins to unpack a stream. The unpacking runs in a fiber of its own, so that it can stop in the middle when there is no more to read
// or no more room.
//   In:  r3 stream: the stream {+4 and +12 where the unpacked bytes go and how much room there is, .., +24 the fiber's data, +36 ..,
//          +6192 the fiber, .., +38976 .., +38980 (byte) bits}
//        r4 room: where to put the unpacked bytes, and how many fit there (4 bytes each)
//   Out: r3 = 1
H3_REPLACE_INT(822AF740, inflate_stream_begin, {
    const uint32_t stream = ctx.r3.u32, room = ctx.r4.u32;
    const uint64_t place_and_size = ctx.r4.u64;
    GuestFrame frame(ctx, base, 32);
    // From the beginning, and from here on.
    Store64(stream + 4, place_and_size);
    Store64(stream + 12, place_and_size);
    const uint32_t fiber = stream + 6192;
    // The fiber of the stream before.
    Call(ctx, base, fiber_holder_release, fiber, room);
    const uint32_t bits = Load8(stream + 38980);
    // Nothing has gone wrong yet.
    Store32(stream + 38976, 0);
    Store32(stream + 36, 0);
    Store8(stream + 38980, bits | 32);
    Call(ctx, base, fiber_create, fiber, kUnpackFiber, stream + 24, 0u, 0x8000u, 0x20000u);
    return 1;
})

// Unpacks the next bytes of a stream, as many as are there.
//   In:  r3 stream: the stream {.., +4, .., +12 where the next unpacked bytes go, +16 how much room there is, .., +6164 what the fiber
//          works with, .., +6196 its answer, +6200 the fiber, .., +38980 (byte) bits, +38984 below 0: it went wrong}
//        r4 packed: where the packed bytes are, and how many (4 bytes each)
//        r5 out: gets where the new bytes are and how many, or 0
//   Out: r3 = 1 if nothing went wrong
H3_REPLACE_INT(822AF7D8, inflate_stream_unpack, {
    const uint32_t stream = ctx.r3.u32, out = ctx.r5.u32, callersStack = ctx.r1.u32;
    const uint64_t packed = ctx.r4.u64;
    constexpr uint32_t kWindow = 4, kTo = 12, kRoom = 16, kAnswer = 6196, kFiber = 6200, kBits = 38980, kProblem = 38984;
    // what the fiber gets
    constexpr uint32_t kTaken = 6164, kWritten = 6168, kFrom = 6172, kBytes = 6176, kFiberWindow = 6180, kFiberTo = 6184, kFiberRoom = 6188;
    GuestFrame frame(ctx, base, 96);
    const uint32_t taken = frame.Address(0), written = frame.Address(8);
    Store64(callersStack + 24, packed);
    Store64(written, packed);
    // Until all is read, or something goes wrong
    const uint32_t begin = Load32(stream + kTo);
    uint32_t from = uint32_t(packed >> 32), left = uint32_t(packed);
    while (Load32(stream + kProblem) == 0 && left != 0)
    {
        // The fiber reads at "from" and writes at "to", until it needs more. In two numbers it says how much it took and how much it wrote; they
        // begin with the most that is possible
        const uint32_t to = Load32(stream + kTo), room = Load32(stream + kRoom), window = Load32(stream + kWindow);
        Store32(taken, left);
        Store32(written, room);
        Store32(stream + kTaken, taken);
        Store32(stream + kWritten, written);
        Store32(stream + kFrom, from);
        Store32(stream + kBytes, left);
        Store32(stream + kFiberWindow, window != 0 ? window : to);
        Store32(stream + kFiberTo, to);
        Store32(stream + kFiberRoom, room);
        Store8(stream + kBits, Load8(stream + kBits) & 0x3F);
        if (const uint32_t fiber = Load32(stream + kFiber); fiber != 0)
            Call(ctx, base, SwitchToFiber, fiber);
        // Go on behind that
        Store32(stream + kProblem, Load32(stream + kAnswer));
        Store32(stream + kTo, Load32(stream + kTo) + Load32(written));
        Store32(stream + kRoom, Load32(stream + kRoom) - Load32(written));
        from += Load32(taken);
        left -= Load32(taken);
    }
    // What is new? (Below 0 is a problem; more than 0 only means that the end was reached)
    const bool isGood = int32_t(Load32(stream + kProblem)) >= 0;
    if (out != 0 && isGood)
    {
        Store32(out, begin);
        Store32(out + 4, Load32(stream + kTo) - begin);
    }
    return isGood ? 1 : 0;
})

// Puts a part of an effect to the end of an event's list.
//   In:  r3 event: the event {.., +4 its first part, ..}
//        r4 the part
//   Out: r3 = nothing of use
H3_REPLACE_INT(822B6698, effect_event_append_part, {
    const uint32_t event = ctx.r3.u32, part = ctx.r4.u32;
    constexpr uint32_t kPartSize = 44;
    // Where the number of the next part stands: first in the event, then in each part
    uint32_t linkAt = event + 4;
    while (Load32(linkAt) != kNone)
        linkAt = TlsElement(ctx, tls::kLightVolumes, Load32(linkAt), kPartSize) + 4;
    Store32(linkAt, part);
    return ctx.r3.u32;
})

// Finds which part of a vehicle's physics carries a bone of its model. When the bone has none, the bone that it hangs on counts, and so
// on.
//   In:  r3 physics: the physics of the vehicle {.., +8 the vehicle, .., +32 its parts, 72 bytes each {.., +12 numbers of bodies
//          (bytes), +16 how many, ..}, +36 how many, ..}
//        r4 node: the bone
//   Out: r3 = the part, or kNone
H3_REPLACE_INT(82250D40, vehicle_find_body_of_node, {
    constexpr uint32_t kBodySize = 176, kNodeSize = 12, kPartSize = 72, kNoNode = 0xFFFF;
    const uint32_t physics = ctx.r3.u32, firstNode = ctx.r4.u32;
    // From the vehicle to its model, and from there to the tag of its physics {.., +88 bodies: how many, +92 where, .., +312 bones: how
    // many, +316 where, ..}
    const uint32_t vehicleTag = TagData(Load32(Data(ctx, Load32(physics + 8))));
    const uint32_t definition = TagData(Load32(TagData(Load32(vehicleTag + 64)) + 60));
    const auto FindBody = [&](auto isWanted) {
        const int32_t count = int32_t(Load32(definition + 88));
        const uint32_t bodies = Load32(definition + 92);
        for (int32_t i = 0; i < count; ++i)
            if (isWanted(Load16(bodies + uint32_t(i) * kBodySize)))
                return uint32_t(i);
        return kNone;
    };
    // The body of this bone, or of the bone that it hangs on, and so on
    uint32_t body = kNone;
    if (int32_t(firstNode) < int32_t(Load32(definition + 312)))
        for (uint32_t node = firstNode; body == kNone && node != kNone; node = SignedShort(Load32(definition + 316) + node * kNodeSize + 6))
            body = FindBody([&](uint32_t itsNode) { return Signed16(itsNode) == node; });
    // None of them has one: the body that belongs to no bone
    if (body == kNone)
        body = FindBody([](uint32_t itsNode) { return itsNode == kNoNode; });
    // Which part has this body? The last one that is found counts
    uint32_t found = kNone;
    const int32_t partCount = int32_t(Load32(physics + 36));
    for (int32_t part = 0; part < partCount; ++part)
    {
        const uint32_t entry = Load32(physics + 32) + uint32_t(part) * kPartSize, numbers = Load32(entry + 12);
        const int32_t count = int32_t(Load32(entry + 16));
        for (int32_t i = 0; i < count; ++i)
            if (Signed8(Load8(numbers + uint32_t(i))) == body)
            {
                found = uint32_t(part);
                break;
            }
    }
    return found;
})

// Finds an animation for being hurt or dying. When there is none for this direction and this part of the body, it tries others that are
// near.
//   In:  r3 out: gets the animation {+0, +2 (2 bytes each)}
//        r4 animations: the unit's animations {.., +124 the tag, .., +136 the class of weapon, +140 the weapon, ..}
//        r5 mode: how the unit stands or sits
//        r6 action: what is done to it
//        r7 direction: from where
//        r8 part: which part of the body
//        r9 directionOut: gets for which direction it is, or 0
//        r10 partOut: gets for which part it is, or 0
//   Out: r3 = the same as out
H3_REPLACE_INT(8228E980, object_find_damage_animation, {
    constexpr uint32_t kDirections = 4, kParts = 11, kNoAnimation = 0x8000;
    const uint32_t out = ctx.r3.u32, animations = ctx.r4.u32, mode = ctx.r5.u32, action = ctx.r6.u32;
    const uint32_t direction = ctx.r7.u32, part = ctx.r8.u32, directionOut = ctx.r9.u32, partOut = ctx.r10.u32;
    GuestFrame frame(ctx, base, 208);
    const uint32_t graphTag = Load32(animations + 124);
    Store16(out, kNone);
    Store16(out + 2, kNone);
    const uint32_t graph = TagData(graphTag);
    // More arguments on the stack: where to put under which mode, class and weapon it was found. Nobody wants to know here
    const uint32_t unused = frame.Address(36);
    uint32_t directionNow = direction, partNow = part;
    bool isFound = false, hasMoreDirections = true;
    for (uint32_t i = 0; i < kDirections && !isFound && hasMoreDirections; ++i)
    {
        // One direction: all parts of the body, from the hit one to others, until the first one would come again
        partNow = part;
        bool hasMoreParts = true;
        for (uint32_t k = 0; k < kParts && !isFound && hasMoreParts; ++k)
        {
            Store32(frame.Address(32), unused + 8);
            Store32(frame.Address(20), unused);
            Store32(frame.Address(12), unused + 4);
            Store32(frame.Address(4), unused + 8);
            const uint32_t animation = Call(ctx, base, animation_graph_find_damage_animation, frame.Address(48), graph, mode,
                Load32(animations + 136), Load32(animations + 140), action, Signed16(directionNow), Signed16(partNow));
            const uint32_t numbers = Load16(animation + 2), number = Load16(animation);
            Store16(out + 2, numbers);
            Store16(out, number);
            isFound = numbers < kNoAnimation;
            // Upper bit not set: there is one
            if (isFound)
                break;
            const uint32_t next = Load16(kNextPart + Signed16(partNow) * 2);
            hasMoreParts = Signed16(next) != Signed16(part);
            partNow = next;
        }
        if (isFound)
            break;
        const uint32_t next = Load16(kNextDirection + Signed16(directionNow) * 2);
        hasMoreDirections = Signed16(next) != Signed16(direction);
        directionNow = next;
    }
    // Tell the caller for which direction and part it was found
    if (Load16(out + 2) < kNoAnimation)
    {
        if (directionOut != 0)
            Store16(directionOut, directionNow);
        if (partOut != 0)
            Store16(partOut, partNow);
    }
    return out;
})
