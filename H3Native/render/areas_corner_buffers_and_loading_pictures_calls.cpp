// Functions for drawing: the picture that is kept after a crash, the loading ring, areas that are shown with a color, and the buffers
// and lists for things that the graphics chip draws and moves.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214D200, drawing_kind_get_number);
H3_GAME_FUNCTION(8214D2D0, device_set_vertex_declaration);
H3_GAME_FUNCTION(8214D2E8, device_set_vertex_shader);
H3_GAME_FUNCTION(8214D5B0, device_set_pixel_shader);
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(8214E7F0, vertex_shader_set_rows);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(82161910, texture_get_place_in_pattern);
H3_GAME_FUNCTION(82166490, controller_get_fade);
H3_GAME_FUNCTION(82166568, screen_get_fade);
H3_GAME_FUNCTION(821665F8, screen_layer_prepare);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167A60, device_set_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167CC8, texture_set_edge_mode);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168C18, device_set_blend_operation);
H3_GAME_FUNCTION(82168C98, device_set_source_blend);
H3_GAME_FUNCTION(82168D18, device_set_destination_blend);
H3_GAME_FUNCTION(8216B798, picture_open_for_writing);
H3_GAME_FUNCTION(8216CA48, shader_set_atmosphere);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216D528, stencil_choose_way);
H3_GAME_FUNCTION(8216DF18, device_draw_whole_picture);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(82174830, material_choose);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(82179480, device_set_bones);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(82192020, menu_corners_draw);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(821A80D8, file_writer_write);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821E4F80, write_buffer_flush);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(82447CD8, color_pack_16);
H3_GAME_FUNCTION(82447DA8, color_10_bits_to_bytes);
H3_GAME_FUNCTION(82450558, target_choose_whole_screen);
H3_GAME_FUNCTION(82456F00, drawing_state_make_masks);
H3_GAME_FUNCTION(82457040, corner_lists_empty);
H3_GAME_FUNCTION(8245D2D8, light_get_shader_constants);
H3_GAME_FUNCTION(8245FE40, particle_gpu_tables_make);
H3_GAME_FUNCTION(8245FEE0, particle_buffers_make);
H3_GAME_FUNCTION(82462118, trail_gpu_tables_make);
H3_GAME_FUNCTION(824621B8, trail_buffers_make);
H3_GAME_FUNCTION(82463ED8, light_volume_gpu_tables_make);
H3_GAME_FUNCTION(82465420, beam_gpu_tables_make);
H3_GAME_FUNCTION(82468338, device_make_corner_layout);
H3_GAME_FUNCTION(8246AF10, corner_layout_get_size);
H3_GAME_FUNCTION(82472128, player_sees_through_helmet);
H3_GAME_FUNCTION(824A02D8, light_flares_draw);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A31F0, D3D_SetShaderConstantB);
H3_GAME_FUNCTION(825A42E0, texture_unlock_memory);
H3_GAME_FUNCTION(825A4B28, texture_get_level_description);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A4EA8, D3D_GetRenderState3bit);
H3_GAME_FUNCTION(825F1758, XGSetVertexBufferHeader);
H3_GAME_FUNCTION(825F2468, XGOffsetResourceAddress);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::whole_numbers;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kCornerLayouts = 0x82730580;  // how the corners of each kind lie in memory, 53 bytes each
    constexpr uint32_t kLastValues = 0x82836760;  // the last 90 numbers
    constexpr uint32_t kNextValue = 0x828368C8;  // which of the 90 numbers comes next
}

// Writes what is on the screen into a file, as a picture of the kind DDS with 16 bits for each point. It is used after a crash.
//   In:  r3 name: the name of the file
//        r4 isHalf: 1 for half the width and height: each point is then the mean of four
//   Out: r3 = 1 if it is written
H3_REPLACE_INT(824482A8, screen_write_to_file, {
    const uint32_t name = ctx.r3.u32, isHalf = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16960);
    constexpr uint32_t kForWriting = 2, kBufferSize = 4096, kMostColumns = 2048;
    const uint32_t reference = frame.Address(208);  // the file
    if (name == 0 || Load8(kShadersAreReady) == 0)
        return 0;
    // Create the file and open it
    Store32(frame.Address(0), 0);
    if (Call(ctx, base, file_reference_make, reference, name, 0u) == 0 || !True(Call(ctx, base, file_create, reference))
        || !True(Call(ctx, base, file_open, reference, kForWriting, frame.Address(0))))
        return 0;
    // The picture that is on the screen (1)
    const uint32_t picture = Load32(Call(ctx, base, drawing_table_find_entry, kDrawTargetTable, 1u) + 4);
    // What collects small pieces for the file: {the file, where they are collected, how much fits there, how much there is}
    const uint32_t writer = frame.Address(480);
    Store32(writer + 12, 0);
    Store32(writer + 8, kBufferSize);
    Store32(writer, reference);
    Store32(writer + 4, frame.Address(496));
    if (picture != 0)
    {
        // How large it is {.., +24 width, +28 height}, and where its points lie {how long a line is, +4 address}
        const uint32_t size = frame.Address(32), points = frame.Address(16);
        Call(ctx, base, texture_get_level_description, picture, 0u, size);
        Call(ctx, base, picture_open_for_writing, picture, 0u, points, 0u, 16u);
        const uint32_t width = Load32(size + 24), height = Load32(size + 28), factor = True(isHalf) ? 2 : 1;

        // The head of a DDS file: "DDS " and 31 numbers, the lowest byte of each first
        const uint32_t head = frame.Address(80), isWritten = frame.Address(0);
        enum { kSize = 0, kFlags = 4, kHeight = 8, kWidth = 12, kFormatSize = 72, kFormatFlags = 76, kBits = 84, kRed = 88, kGreen = 92,
            kBlue = 96, kKind = 104 };
        Call(ctx, base, memory_fill, head + 4, 0u, 120u);
        // The points of a line are first added up here, 6 bytes each: red, green and blue
        constexpr uint32_t kSumsSize = 0x3000;
        const uint32_t sums = frame.Address(4592);
        SetToZero(sums, 6);
        Call(ctx, base, memory_fill, sums + 6, 0u, kSumsSize - 6);
        Store32(head + kSize, 124);
        Store32(head + kFlags, 0x1007);  // it tells the size and the format
        Store32(head + kHeight, DivideUnsigned(height, factor));
        Store32(head + kWidth, DivideUnsigned(width, factor));
        Store32(head + kFormatSize, 32);
        Store32(head + kFormatFlags, 0x40);  // red, green and blue; the next numbers say which bits of a point they have
        Store32(head + kBits, 16);
        Store32(head + kRed, 0xF800);
        Store32(head + kGreen, 0x07E0);
        Store32(head + kBlue, 0x001F);
        Store32(head + kKind, 0x1000);  // a texture
        Store32(isWritten, 0x44445320);
        for (uint32_t i = 0; i < 124; i += 4)
            Store32(head + i, __builtin_bswap32(Load32(head + i)));
        Call(ctx, base, file_writer_write, writer, isWritten, 4u);
        Call(ctx, base, file_writer_write, writer, head, 124u);

        // Line by line
        const uint32_t color = frame.Address(4), pointsInOne = factor * factor;
        for (uint32_t line = 0; line < height && width <= kMostColumns; ++line)
        {
            for (uint32_t column = 0; column < width; ++column)
            {
                // The points lie in a pattern in memory. Get the color of one: red, green and blue, 0 to 255 (2 bytes each)
                const uint32_t number = Call(ctx, base, texture_get_place_in_pattern, column, line, Load32(points) >> 2, 4u);
                const uint32_t from = Call(ctx, base, color_10_bits_to_bytes, frame.Address(64), Load32(Load32(points + 4) + number * 4));
                const uint32_t sum = sums + column / factor * 6;
                for (uint32_t part = 0; part < 6; part += 2)
                    Store16(color + part, Load16(from + part));
                // Add it to the point of the file, with its part of the light
                for (uint32_t part = 0; part < 6; part += 2)
                    Store16(sum + part, Load16(color + part) / pointsInOne + Load16(sum + part));
            }
            // When a line of the file is complete, it is packed into 16 bits for each point, the lower byte first
            if (line % factor != factor - 1)
                continue;
            for (uint32_t i = 0; i < width / factor; ++i)
            {
                const uint32_t packed = Call(ctx, base, color_pack_16, sums + i * 6);
                Store16(isWritten, __builtin_bswap16(uint16_t(packed)));
                Call(ctx, base, file_writer_write, writer, isWritten, 2u);
            }
            Call(ctx, base, memory_fill, sums, 0u, kSumsSize);
        }
        Call(ctx, base, texture_unlock_memory, picture);
    }
    // Write the rest, and close the file
    Call(ctx, base, write_buffer_flush, writer);
    Call(ctx, base, file_close, reference);
    return picture != 0 ? 1 : 0;
})

// Makes a number smooth over time, for the ring of the loading screen: puts it into a list of the last 90, and gives a kind of mean of
// them, in which older numbers count more.
//   In:  f1 newValue: the new number
//   Out: f1 = the smooth one
H3_REPLACE_DOUBLE(82450C40, loading_ring_smooth, {
    constexpr uint32_t kPerValue = 0x8205860C;  // 1 / 90
    constexpr uint32_t kPerAge = 0x82058610;    // 2 / 90
    constexpr uint32_t kCount = 90;
    const double newValue = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // The list runs around in a ring: "next" is the oldest number. One counts the more the older it is: the last one 1 step of 2/90, the one
    // before 2 steps, up to 89 (and the oldest one, which goes away now, not at all). All steps together make 89, so this is nearly a mean
    const uint32_t next = Load32(kNextValue);
    const double perAge = Real(kPerAge);
    double sum = Real(kZero);
    for (uint32_t i = 0; i < kCount; ++i)
    {
        const uint32_t age = uint32_t(int32_t(next + kCount - i) % int32_t(kCount));
        sum = Single(Single(ToReal(age) * perAge) * Real(kLastValues + i * 4) + sum);
    }
    const double perValue = Real(kPerValue);
    // The new number takes the place of the oldest
    StoreFloat(kLastValues + (next << 2), newValue);
    Store32(kNextValue, uint32_t(int32_t(next + 1) % int32_t(kCount)));
    return Single(sum * perValue);
})

// Draws a picture over the screen, larger or smaller around one of its points, and adds its light to what is there. The loading screen
// uses it.
//   In:  r4 middle: where the point lies on the screen, two numbers from -1 to 1
//        r5 middleInPicture: the same point in the picture, two numbers from 0 to 1
//        r6 picture: the texture
//        f1 scale: how large
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82452B00, picture_draw_scaled_adding, {
    const double scale = ctx.f1.f64;
    const uint32_t middle = ctx.r4.u32, middleInPicture = ctx.r5.u32, picture = ctx.r6.u32;
    constexpr uint32_t kWide = 0x82000B84, kExactlyOne = 0x82000C88, kNarrow = 0x8205877C, kHigh = 0x820588D0, kLow = 0x820588E8;
    constexpr uint32_t kLoadingPixelShader = 0x8283691C, kLoadingVertexShader = 0x8283693C;
    constexpr uint32_t kSmooth = 2, kAdds = 1, kPixelNumbers = 6016;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const auto Device = [] { return Load32(kGraphicsDevice); };
    // The picture is the only texture (the last argument has one bit for each, from the highest on); smooth in both directions
    Call(ctx, base, device_set_texture, Device(), 0u, picture, 0x80000000u);
    if (Load32(kSamplerSettings) != kSmooth)
    {
        Store32(kSamplerSettings, kSmooth);
        Call(ctx, base, texture_set_filter_mode, Device(), 0u, 2u, 2u);
    }
    Call(ctx, base, device_set_texture_clamp, 0u, 3u, 3u, 1u);
    Call(ctx, base, device_set_texture, Device(), 1u, 0u, 0x40000000u);
    Call(ctx, base, device_set_texture, Device(), 2u, 0u, 0x20000000u);
    // The shaders for the loading screen, with a white color: row 1 of the numbers for pixel shaders. The bit says that it is new
    Call(ctx, base, device_set_pixel_shader, Device(), Load32(kLoadingPixelShader));
    Call(ctx, base, device_set_vertex_shader, Device(), Load32(kLoadingVertexShader));
    const uint32_t device = Device(), white = frame.Address(16);
    for (uint32_t at = 0; at < 16; at += 4)
    {
        StoreFloat(white + at, Real(kOne));
        StoreFloat(device + kPixelNumbers + 16 + at, Real(kOne));
    }
    Store64(device + 8, Load64(device + 8) | uint64_t(1) << 63);
    // The light is added to what is there
    if (Load32(kBlendWay) != kAdds)
    {
        const uint32_t chip = Device();
        Store32(kBlendWay, kAdds);
        Call(ctx, base, device_set_blend_enable, chip, 1u);
        Call(ctx, base, device_set_blend_operation, chip, 0u);
        Call(ctx, base, device_set_source_blend, chip, 1u);
        Call(ctx, base, device_set_destination_blend, chip, 1u);
    }
    // Both sides are seen
    Call(ctx, base, D3D_SetRenderState3bit, Device(), 0u);
    Call(ctx, base, device_set_vertex_declaration, Device(), Call(ctx, base, drawing_kind_get_number, 7u, 0u, 0u));
    // How large is the picture compared with the whole screen {.., +24 width, +28 height}?
    const uint32_t size = frame.Address(128);
    Call(ctx, base, texture_get_level_description, picture, 0u, size);
    const uint32_t width = Load32(size + 24), height = Load32(size + 28);
    Store64(frame.Address(40), width);
    Store64(frame.Address(32), height);
    const bool isWide = Load32(Call(ctx, base, video_mode_get) + 12) != 0;
    const double partX = Single(Single(double(width)) / Real(isWide ? kWide : kNarrow));
    const double partY = Single(Single(double(height)) / Real(isWide ? kHigh : kLow));
    const double wide = Single(partX * scale), high = Single(partY * scale);
    // Where its four edges lie
    const double pictureX = Real(middleInPicture), pictureY = Real(middleInPicture + 4), x = Real(middle), y = Real(middle + 4);
    const double exactlyOne = std::bit_cast<double>(Load64(kExactlyOne));
    const double left = -Single(pictureX * wide - x), right = Single((exactlyOne - pictureX) * wide + x);
    const double top = -Single(pictureY * high - y), bottom = Single((exactlyOne - pictureY) * high + y);
    // Four corners {x, y, and the place in the picture, 0 to 1, ..}, 20 bytes each
    const uint32_t corners = frame.Address(48);
    const auto PutCorner = [&](uint32_t i, double cornerX, double cornerY, double inPictureX, double inPictureY) {
        const uint32_t corner = corners + i * 20;
        StoreFloat(corner, cornerX);
        StoreFloat(corner + 4, cornerY);
        StoreFloat(corner + 8, inPictureX);
        StoreFloat(corner + 12, inPictureY);
    };
    const double zero = Real(kZero), one = Real(kOne);
    PutCorner(0, left, top, zero, one);
    PutCorner(1, right, top, one, one);
    PutCorner(2, right, bottom, one, zero);
    PutCorner(3, left, bottom, zero, zero);
    // Draw it as two triangles
    const uint32_t no = frame.Address(4), noToo = frame.Address(0);
    Store32(no, 0);
    Store32(noToo, 0);
    Call(ctx, base, device_set_bool_constants, Device(), 4u, no, 1u);
    Call(ctx, base, device_set_bool_constants, Device(), 5u, noToo, 1u);
    return Call(ctx, base, menu_corners_draw, corners, 1u);
})

// Draws the whole picture once more through one of the game's own shaders, which reads the finished picture while it does so. Large
// screenshots use it.
//   In:  r4 shader: which shader
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82455EE8, picture_draw_whole_with_shader, {
    const uint32_t shader = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kExactlyOne = 0x82000C88, kPicture = 1, kFourCorners = 7;
    constexpr uint32_t kPointSizeRow = 6032, kColorRow = 6048;  // in the device: two rows of four numbers for shaders
    constexpr uint64_t kNumbersHaveChanged = uint64_t(1) << 63;
    const uint32_t isChosen = Call(ctx, base, device_choose_own_shader, shader, kFourCorners, 0u, 0u);
    // (the shader isn't there)
    if (!True(isChosen))
        return isChosen;
    // The shader reads the picture that was drawn until now, without mixing its points
    Call(ctx, base, texture_choose_surface, 0u, kPicture);
    Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
    if (Load32(kSamplerSettings) != 1)
    {
        Store32(kSamplerSettings, 1);
        Call(ctx, base, texture_set_filter_mode, Load32(kGraphicsDevice), 0u, 1u, 1u);
    }
    // Draw onto the whole screen
    Call(ctx, base, target_choose_whole_screen);
    const auto Picture = [&] { return Call(ctx, base, drawing_table_find_entry, kDrawTargetTable, kPicture); };  // {.., +68 width, +72 height}
    const auto PointSize = [&](uint32_t points) {
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(points))));
        return Single(std::bit_cast<double>(Load64(kExactlyOne)) / double(int32_t(points)));
    };
    const auto SetRow = [&](uint32_t kept, uint32_t row, double first, double second, double rest) {
        const uint32_t device = Load32(kGraphicsDevice);
        for (uint32_t to : { kept, device + row })
        {
            StoreFloat(to, first);
            StoreFloat(to + 4, second);
            StoreFloat(to + 8, rest);
            StoreFloat(to + 12, rest);
        }
        Store64(device + 8, Load64(device + 8) | kNumbersHaveChanged);
    };
    // It gets the size of one point, and a white color
    const double pointWidth = PointSize(Load32(Picture() + 68)), pointHeight = PointSize(Load32(Picture() + 72));
    SetRow(frame.Address(16), kPointSizeRow, pointWidth, pointHeight, Real(kZero));
    SetRow(frame.Address(32), kColorRow, Real(kOne), Real(kOne), Real(kOne));
    // Draw; afterwards no texture is chosen
    const uint32_t height = Load32(Picture() + 72);
    Call(ctx, base, device_draw_whole_picture, Load32(Picture() + 68), height);
    const uint32_t noTexture = frame.Address(0);
    Store32(noTexture, kNone);
    return Call(ctx, base, device_choose_texture, 0u, noTexture);
})

// Sets the graphics chip up for the fog that drifts through a level in patches: how colors are mixed, the picture of its patches, how
// far away everything is, and the numbers of the air.
//   In:  r3 fog: the settings of the fog {.., +12 the picture of its patches}
//   Out: r3 = 1 if its shader is there
// (name unconfirmed)
H3_REPLACE_INT(824569E8, drifting_fog_prepare_drawing, {
    const uint32_t fog = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // It covers what is behind it by its own strength (7)
    if (Load32(kBlendWay) != 7)
    {
        const uint32_t device = Load32(kGraphicsDevice);
        Store32(kBlendWay, 7);
        Call(ctx, base, device_set_blend_enable, device, 1u);
        Call(ctx, base, device_set_blend_operation, device, 0u);
        Call(ctx, base, device_set_source_blend, device, 1u);
        Call(ctx, base, device_set_destination_blend, device, 7u);
    }
    // The picture of the patches repeats itself in both directions
    Call(ctx, base, rasterizer_set_depth_mode, 1u);
    Call(ctx, base, stencil_choose_way, 0u);
    Call(ctx, base, device_set_texture_clamp, 0u, 0u, 0u, 0u);
    Call(ctx, base, texture_set_edge_mode, 0u, 2u);
    const uint32_t bitmap = Load32(fog + 12);
    Store32(frame.Address(0), kNone);
    Call(ctx, base, bitmap_get_image_texture, bitmap, 0u, frame.Address(0), frame.Address(8), 0u);
    Store32(frame.Address(4), Load32(frame.Address(0)));
    Call(ctx, base, device_choose_texture, 0u, frame.Address(4));
    Call(ctx, base, device_set_texture_clamp, 1u, 1u, 1u, 1u);
    Call(ctx, base, texture_set_edge_mode, 1u, 1u);
    // The second texture (3) tells how far away each point is
    Call(ctx, base, texture_choose_surface, 1u, 3u);
    Call(ctx, base, shader_set_atmosphere, kAirSettings, 0u, 0u);
    return Call(ctx, base, device_choose_own_shader, 56u, 17u, 0u, 0u);
})

// Forgets everything that is noted about the state of drawing: all lists are empty, and everything counts as changed.
//   Out: r3 = the address of the state
// (name unconfirmed)
H3_REPLACE_INT(82456CC8, drawing_state_reset, {
    constexpr uint32_t kIsOpen = 0x8313CD98, kOpenPart = 0x8313CD9C;
    // 15 words of 8 bytes, one for each kind of thing that shaders read (rows of numbers, textures ..). Each bit stands for one or four rows
    constexpr uint32_t kChanges = 0x8313CE30, kWords = 15;
    GuestFrame frame(ctx, base, 16);
    // No memory was chosen, and no part is being drawn
    Store32(kDeviceHeap, 0);
    Store32(kDeviceMemory, 0);
    Store32(kDeviceBlock, 0);
    Store32(kOpenPart, kNone);
    Store8(kIsOpen, 0);
    // Every bit is something that must be told to the chip again. In four of the words some bits aren't used
    for (uint32_t i = 0; i < kWords; ++i)
    {
        uint64_t bits = ~uint64_t(0);
        switch (i)
        {
        case 7:
            bits = 0xFFFFFFFFFFE1FBF8ull;
            break;
        case 8:
        case 13:
            bits = 0xFFFFFFFFFFFFFFFEull;
            break;
        case 12:
            bits = 0xFFFFFFFFFFE1FFFFull;
            break;
        }
        Store64(kChanges + i * 8, bits);
    }
    // Then the lists that follow from it
    Call(ctx, base, drawing_state_make_masks);
    Call(ctx, base, corner_lists_empty);
    return kShaderRecords;
})

// Makes a buffer for corners of one kind, which the graphics chip can write to and read from.
//   In:  r3 buffer: gets {the kind, +1 the size of a corner, +2 how many, +4 the chip's buffer}
//        r4 kind: the kind of corners
//        r5 count: how many
//   Out: r3 = 1 if there was enough memory
// (name unconfirmed)
H3_REPLACE_INT(8245A2D0, corner_buffer_make, {
    const uint32_t buffer = ctx.r3.u32, kind = ctx.r4.u32, count = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // The layouts of the corners are in a table, 53 bytes each
    const uint32_t cornerSize = Call(ctx, base, corner_layout_get_size, kind * 53 + kCornerLayouts);
    Store8(buffer, kind);
    Store16(buffer + 2, uint32_t(uint16_t(count)));
    Store8(buffer + 1, uint32_t(uint8_t(cornerSize)));
    Store32(frame.Address(0), 0);
    const uint32_t error = Call(ctx, base, device_make_corner_layout, uint32_t(uint8_t(cornerSize)) * uint32_t(uint16_t(count)), 0u, 0u, 0u,
        frame.Address(0));
    // 0 or more: it was made
    if (int32_t(error) >= 0)
    {
        Store32(buffer + 4, Load32(frame.Address(0)));
        return 1;
    }
    return 0;
})

// Works out the numbers with which the shaders draw a lamp, and hands them to the graphics chip. What isn't given gets a usual number.
//   In:  r3 view: the view of the light {.., +4152 its numbers}
//        r4 and r5 its place, r6 and r7 its color, r10 and the stack its direction: three floats each, two of them in one register
//        f1 how large the lamp itself is
//        f2 distance: how far it shines, or 0 for 5
//        f3 angle: its cone, or 0 for a half
//        f4 power: how quickly it gets darker towards the cone's edge, or 0 for 1
//        f5 how much of it shines in all directions anyway
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8245D708, light_choose_shader_constants, {
    constexpr uint32_t kUsualDistance = 0x82024264;  // 5.0
    const uint32_t home = ctx.r1.u32, view = ctx.r3.u32, constants = view + 4152;  // home: the caller's part of the stack, for the arguments
    // Two floats fill a whole register, so all 64 bits matter
    const uint64_t placeXY = ctx.r4.u64, placeZ = ctx.r5.u64, colorRG = ctx.r6.u64, colorB = ctx.r7.u64, directionXY = ctx.r10.u64;
    const uint32_t directionZ = Load32(home + 88);
    const double distance = ctx.f2.f64, angle = ctx.f3.f64, power = ctx.f4.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    Store64(home + 40, placeZ);
    Store64(home + 56, colorB);
    // What isn't given
    const double zero = Real(kZero);
    ctx.f2.f64 = distance > zero ? distance : Real(kUsualDistance);
    ctx.f3.f64 = angle > zero ? angle : Real(kHalf);
    ctx.f4.f64 = power > zero ? power : Real(kOne);
    // Of the second register of each only the upper half is used: the third float
    using h3::native::Whole;
    constexpr uint64_t kUpperHalf = 0xFFFFFFFF00000000;
    Store32(frame.Address(8), directionZ);
    Call(ctx, base, light_get_shader_constants, constants, Whole{placeXY}, Whole{placeZ & kUpperHalf}, Whole{colorRG}, Whole{colorB & kUpperHalf},
        0u, 0u, Whole{directionXY});
    return Call(ctx, base, device_set_bones, constants, 1u);
})

// Makes a table of numbers for shaders ready: the graphics chip reads it like a buffer of corners, whose head is made here for memory
// that is there already.
//   In:  r3 table: the table {the kind of corners, +1 the size of one, +2 how many, +4 the buffer, +8 its head, .., +40 the memory, +44
//          the kind, +48 and +52 how many rows and columns}
//        r4 memory: where the numbers lie
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8245F1A8, shader_table_choose_memory, {
    const uint32_t table = ctx.r3.u32, memory = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t kind = Load32(table + 44);
    Store32(table + 4, 0);
    Store32(table + 40, memory);
    const uint32_t cornerSize = Call(ctx, base, corner_layout_get_size, kind * 53 + kCornerLayouts);
    const uint32_t rows = Load32(table + 48);
    const uint32_t columns = Load32(table + 52);
    Store8(table, kind);
    Store8(table + 1, uint32_t(uint8_t(cornerSize)));
    // The head of the buffer is made here, behind the first 8 bytes
    const uint32_t head = table + 8;
    Store32(table + 4, head);
    const uint32_t count = columns * rows;
    Store16(table + 2, uint32_t(uint16_t(count)));
    Call(ctx, base, XGSetVertexBufferHeader, uint32_t(uint8_t(cornerSize)) * uint32_t(uint16_t(count)), 4u, 0u, 0u, head);
    // It gets the address of the numbers
    return Call(ctx, base, XGOffsetResourceAddress, Load32(table + 4), memory);
})

// Makes the lists for the particles that the graphics chip moves: 576 groups, 448 rows of particles, and the memory in which a saved
// game keeps them.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8245F4D8, particle_gpu_stores_make, {
    constexpr uint32_t kEmitterName = 0x8204B810, kRowName = 0x8204B83C, kStorageName = 0x8204B870, kEmitterMemory = 0x827BE770,
        kRowMemory = 0x827BE77C, kStorageMemory = 0x827BE788, kParticleKind = 0x827BE7C0, kRowCount = 0x827BE7C4, kRowLength = 0x827BE7C8;
    GuestFrame frame(ctx, base, 32);
    // Both lists are kept in the list of this thread
    const uint32_t groups = Call(ctx, base, data_make, kEmitterName, 576u, 24u, 0u, kEmitterMemory);
    Store32(Load32(ctx.r13.u32) + tls::kParticleGpu, groups);
    const uint32_t rows = Call(ctx, base, data_make, kRowName, 448u, 20u, 0u, kRowMemory);
    Store32(Load32(ctx.r13.u32) + tls::kParticleGpu, rows);
    // How much room all rows take: the size of a particle, times how many are in a row, times the rows
    const uint32_t cornerSize = Call(ctx, base, corner_layout_get_size, Load32(kParticleKind) * 53 + kCornerLayouts);
    const uint32_t tables = Call(ctx, base, particle_gpu_tables_make, kStorageMemory, kEmitterName, kStorageName,
        ((uint32_t(uint8_t(cornerSize)) * Load32(kRowLength)) * Load32(kRowCount) + 127) & 0xFFFFFF80, 7u);
    Store32(Load32(ctx.r13.u32) + tls::kParticleEmitterStorage, tables);
    // And the buffers of the graphics chip
    return Call(ctx, base, particle_buffers_make);
})

// Makes the lists for the trails behind shots that the graphics chip moves: 160 trails, 160 rows of points, and the memory in which a
// saved game keeps them.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82461210, contrail_gpu_stores_make, {
    constexpr uint32_t kStorageName = 0x8204B870, kContrailName = 0x8204B954, kRowName = 0x8204B964, kOwnerName = 0x8204B97C,
        kContrailMemory = 0x827BE954,
        kRowMemory = 0x827BE960, kStorageMemory = 0x827BE96C, kPointKind = 0x827BE9A4, kRowCount = 0x827BE9A8, kRowLength = 0x827BE9AC;
    GuestFrame frame(ctx, base, 32);
    // Both lists are kept in the list of this thread
    const uint32_t trails = Call(ctx, base, data_make, kContrailName, 160u, 16u, 0u, kContrailMemory);
    Store32(Load32(ctx.r13.u32) + tls::kContrailGpu, trails);
    const uint32_t rows = Call(ctx, base, data_make, kRowName, 160u, 20u, 0u, kRowMemory);
    Store32(Load32(ctx.r13.u32) + tls::kContrailGpu, rows);
    // How much room all rows take: the size of a point, times how many are in a row, times the rows
    const uint32_t cornerSize = Call(ctx, base, corner_layout_get_size, Load32(kPointKind) * 53 + kCornerLayouts);
    const uint32_t tables = Call(ctx, base, trail_gpu_tables_make, kStorageMemory, kOwnerName, kStorageName,
        ((uint32_t(uint8_t(cornerSize)) * Load32(kRowLength)) * Load32(kRowCount) + 127) & 0xFFFFFF80, 7u);
    Store32(Load32(ctx.r13.u32) + tls::kContrailStorage, tables);
    // And the buffers of the graphics chip
    return Call(ctx, base, trail_buffers_make);
})

// Makes the lists for the beams of light in the air that the graphics chip draws: 160 beams, 160 rows of points, and the memory in which
// a saved game keeps them.
//   Out: r3 = the address of that memory
// (name unconfirmed)
H3_REPLACE_INT(824638F0, light_volume_gpu_stores_make, {
    constexpr uint32_t kStorageName = 0x8204B870, kOwnerName = 0x8204B97C, kVolumeName = 0x8204B9B8, kRowName = 0x8204B9CC,
        kVolumeMemory = 0x827BF2D0,
        kRowMemory = 0x827BF2DC, kStorageMemory = 0x827BF2E8, kPointKind = 0x827BF320, kRowCount = 0x827BF324, kRowLength = 0x827BF328;
    GuestFrame frame(ctx, base, 32);
    // Both lists are kept in the list of this thread
    const uint32_t volumes = Call(ctx, base, data_make, kVolumeName, 160u, 16u, 0u, kVolumeMemory);
    Store32(Load32(ctx.r13.u32) + tls::kLightVolumeGpu, volumes);
    const uint32_t rows = Call(ctx, base, data_make, kRowName, 160u, 12u, 0u, kRowMemory);
    Store32(Load32(ctx.r13.u32) + tls::kLightVolumeGpu, rows);
    // How much room all rows take: the size of a point, times how many are in a row, times the rows
    const uint32_t cornerSize = Call(ctx, base, corner_layout_get_size, Load32(kPointKind) * 53 + kCornerLayouts);
    const uint32_t tables = Call(ctx, base, light_volume_gpu_tables_make, kStorageMemory, kOwnerName, kStorageName,
        ((uint32_t(uint8_t(cornerSize)) * Load32(kRowLength)) * Load32(kRowCount) + 127) & 0xFFFFFF80, 7u);
    Store32(Load32(ctx.r13.u32) + 672, tables);
    return tables;
})

// Makes the lists for the beams that the graphics chip draws: 160 beams, 160 rows of points, and the memory in which a saved game keeps
// them.
//   Out: r3 = the address of that memory
// (name unconfirmed)
H3_REPLACE_INT(824646B0, beam_gpu_stores_make, {
    constexpr uint32_t kStorageName = 0x8204B870, kOwnerName = 0x8204B97C, kBeamName = 0x8204BA00, kRowName = 0x8204BA0C, kBeamMemory = 0x827BF4E4,
        kRowMemory = 0x827BF4F0, kStorageMemory = 0x827BF4FC, kPointKind = 0x827BF534, kRowCount = 0x827BF538, kRowLength = 0x827BF53C;
    GuestFrame frame(ctx, base, 32);
    // Both lists are kept in the list of this thread
    const uint32_t beams = Call(ctx, base, data_make, kBeamName, 160u, 16u, 0u, kBeamMemory);
    Store32(Load32(ctx.r13.u32) + tls::kBeamGpu, beams);
    const uint32_t rows = Call(ctx, base, data_make, kRowName, 160u, 12u, 0u, kRowMemory);
    Store32(Load32(ctx.r13.u32) + tls::kBeamGpu, rows);
    // How much room all rows take: the size of a point, times how many are in a row, times the rows
    const uint32_t cornerSize = Call(ctx, base, corner_layout_get_size, Load32(kPointKind) * 53 + kCornerLayouts);
    const uint32_t tables = Call(ctx, base, beam_gpu_tables_make, kStorageMemory, kOwnerName, kStorageName,
        ((uint32_t(uint8_t(cornerSize)) * Load32(kRowLength)) * Load32(kRowCount) + 127) & 0xFFFFFF80, 7u);
    Store32(Load32(ctx.r13.u32) + 676, tables);
    return tables;
})

// Draws an area that the players must see, such as the place that they have to hold: as a cylinder, a ball, or a box, in its color and
// with a material that moves over it.
//   In:  r3 area: {its shape: 0 cylinder, 1 ball, 2 box, +4 its material, +8 the color, .., +28 how it is turned and where it lies (12
//          numbers), +76 its radius or width, ..
//          A cylinder: +80 how far it goes up, +84 and down. A box: +80 its length, +84 how far it goes up, +88 and down}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82467118, shown_area_draw, {
    constexpr uint32_t kOneThird = 0x820008D8, kMinusQuarterTurn = 0x82000A18, kQuarterTurn = 0x82000A90, kPerRing = 0x82000AE8, kTwo = 0x820242D8;
    constexpr uint32_t kAlmostFlat = 0x8202490C, kFullTurn = 0x820249C8, kHalfTurn = 0x82024F00, kMinusHalf = 0x820254E4, kFour = 0x8202A1A4;
    constexpr uint32_t kAreaShader = 64, kCornerKind = 20, kCornerBytes = 20, kStrip = 6;
    constexpr uint32_t kRingCorners = 5892, kRingCornerCount = 128;  // corners that are always there: a ring of 64 steps, each below and above
    enum { kCylinder = 0, kBall = 1, kBox = 2 };
    const uint32_t area = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 560);

    // The time in thirds of a second: the material moves with it
    const uint32_t tick = Load32(TlsSlot(ctx, kGameTime) + 12);
    const double secondsPerTick = Real(TlsSlot(ctx, kGameTime) + 8);
    Store64(frame.Address(16), uint64_t(int64_t(int32_t(tick))));
    const double turns = Single(Single(ToReal(tick) * secondsPerTick) * Real(kOneThird));
    ctx.f1.f64 = turns;
    Call(ctx, base, game_floor);
    const double wholeTurns = ctx.f1.f64;
    // The game's own shader for areas, with the material of this one
    const uint32_t hasShader = Call(ctx, base, device_choose_own_shader, kAreaShader, kCornerKind, 0u, 0u);
    if (!True(hasShader))
        return hasShader;
    const uint32_t device = Load32(kGraphicsDevice);
    Call(ctx, base, device_change_block, device, 0u);
    const uint32_t material = Load32(area + 4);
    if (material != kNone)
        Call(ctx, base, material_choose, material, TagData(material), kCornerKind, 0u, 5u, 1u);

    // Gives a row of four numbers to the shaders. The device keeps them from +1920 on; the bit says that some of the rows 20 to 23 are new
    const auto SetRow = [&](uint32_t row, double x, double y, double z, double w)
    {
        const uint32_t deviceNow = Load32(kGraphicsDevice), to = deviceNow + 1920 + row * 16;
        StoreFloat(to, x);
        StoreFloat(to + 4, y);
        StoreFloat(to + 8, z);
        StoreFloat(to + 12, w);
        Store64(deviceNow, Load64(deviceNow) | uint64_t(1) << 58);
    };
    // The same with a copy on the stack, as the original has it
    const auto SetRowFrom = [&](uint32_t row, uint32_t numbers, double x, double y, double z, double w)
    {
        StoreFloat(numbers, x);
        StoreFloat(numbers + 4, y);
        StoreFloat(numbers + 8, z);
        StoreFloat(numbers + 12, w);
        SetRow(row, x, y, z, w);
    };
    // Areas are seen from both sides. Gives back how it was before
    const auto ShowBothSides = [&]
    {
        const uint32_t before = Call(ctx, base, D3D_GetRenderState3bit, Load32(kGraphicsDevice));
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), 0u);
        return before;
    };
    // The material repeats a whole number of times, and at least once
    const auto WholeTimes = [&](double times)
    {
        ctx.f1.f64 = times;
        Call(ctx, base, game_floor);
        const double whole = Single(ctx.f1.f64), one = Real(kOne);
        return whole < one ? one : whole;
    };

    // Its color (stored as opaqueness, red, green, blue; the shader wants the opaqueness last), and whether it isn't a box
    const uint32_t shape = Load32(area);
    Store32(frame.Address(16), shape != kBox ? 1u : 0u);
    SetRowFrom(20, frame.Address(48), Real(area + 12), Real(area + 16), Real(area + 20), Real(area + 8));
    Call(ctx, base, D3D_SetShaderConstantB, Load32(kGraphicsDevice), 7u, frame.Address(16), 1u);
    // How it is turned, and where it lies: the shader wants the 12 numbers in rows, not in columns
    const uint32_t matrix = frame.Address(112);
    for (uint32_t i = 0; i < 12; ++i)
        StoreFloat(matrix + i * 4, Real(area + 28 + (i / 4) * 4 + (i % 4) * 12));
    Call(ctx, base, device_set_constants, Load32(kGraphicsDevice), 24u, matrix, 3u, h3::native::Whole{uint64_t(1) << 57});

    const double one = Real(kOne), nothing = Real(kZero), half = Real(kHalf);
    const double moved = Single(turns - Single(wholeTurns));
    const uint32_t ring = TlsSlot(ctx, tls::kImplicitGeometry) + kRingCorners;
    uint32_t sidesBefore = 0, corners = ring, cornerCount = kRingCornerCount;
    if (shape == kCylinder)
    {
        // How often the material repeats around it: as wide as it is high
        const double radius = Real(area + 76), up = Real(area + 80), down = Real(area + 84);
        const double height = Single(down + up), perHeight = Single(one / height);
        const double repeats = WholeTimes(Single(Single(Single(radius * perHeight) * Real(kFullTurn)) + half));
        SetRowFrom(21, frame.Address(80), repeats, one, moved, nothing);
        // Its lower edge, its radius, and its height (0 if it is almost flat)
        const double perHeightNow = height > Real(kAlmostFlat) ? perHeight : nothing;
        const double middle = -Single(height * half - up);
        const double lowerEdge = Single(-Single(Single(down * perHeightNow) * height) - middle);
        SetRow(23, lowerEdge, radius, Single(Single(Single(up * perHeightNow) * height - middle) - lowerEdge), nothing);
        sidesBefore = ShowBothSides();
    }
    else
    {
        if (shape == kBall)
        {
            // 32 rings one over the other. Here is the angle of an edge between two rings, from -90 to 90 degrees
            const double lowest = Real(kMinusQuarterTurn), highest = Real(kQuarterTurn), halfTurn = Real(kHalfTurn);
            const double perRing = Real(kPerRing), four = Real(kFour), two = Real(kTwo);
            const auto EdgeAngle = [&](double part)
            {
                const double angle = Single(part * halfTurn - highest);
                return !(angle > lowest) ? lowest : !(angle < highest) ? highest : angle;
            };
            const auto Get = [&](auto&& function, double angle)
            {
                ctx.f1.f64 = angle;
                function();
                return Single(ctx.f1.f64);
            };
            const auto Cosine = [&] { Call(ctx, base, math_cosine); };
            const auto Sine = [&] { Call(ctx, base, math_sine); };
            uint32_t lastDevice = 0;
            for (uint32_t i = 0; i < 32; ++i)
            {
                Store64(frame.Address(168), uint64_t(int64_t(int32_t(i))));
                Store64(frame.Address(160), uint64_t(int64_t(int32_t(i + 1))));
                const double part = Single(ToReal(i) * perRing), nextPart = Single(ToReal(i + 1) * perRing);
                const double angle = EdgeAngle(part), nextAngle = EdgeAngle(nextPart), radius = Real(area + 76);
                // How wide and how high the ball is at the lower edge, and how much that changes up to the upper edge
                const double width = Single(Get(Cosine, angle) * radius), height = Single(Get(Sine, angle) * radius);
                const double nextWidth = Single(Get(Cosine, nextAngle) * radius), nextHeight = Single(Get(Sine, nextAngle) * radius);
                // The material repeats four times around the ball, and twice from the bottom to the top
                SetRowFrom(21, frame.Address(64), four, Single(Single(nextPart - part) * two), moved, Single(part * two));
                SetRowFrom(23, frame.Address(32), height, width, Single(nextHeight - height), Single(nextWidth - width));
                const uint32_t before = ShowBothSides();
                Call(ctx, base, device_draw_corners_now, device, kStrip, kRingCornerCount, TlsSlot(ctx, tls::kImplicitGeometry) + kRingCorners,
                    kCornerBytes);
                lastDevice = Load32(kGraphicsDevice);
                Call(ctx, base, D3D_SetRenderState3bit, lastDevice, before);
            }
            return lastDevice;
        }
        // A box: its four sides as one strip of 5 times 2 corners (the first two once more at the end).
        // A corner has 20 bytes: {x, y, z, how far around the box it is, 0 to 1, and 1 above or 0 below}
        const double width = Real(area + 76), length = Real(area + 80), up = Real(area + 84), down = Real(area + 88);
        const double two = Real(kTwo), minusHalf = Real(kMinusHalf);
        const double middle = -Single(Single(up + down) * half - up);
        const double allAround = Single(Single(width + length) * two), perAround = Single(one / allAround);
        corners = frame.Address(176);
        cornerCount = 10;
        double around = nothing;
        for (uint32_t i = 0; i < cornerCount; ++i)
        {
            const uint32_t to = corners + i * kCornerBytes, side = i / 2, corner = side % 4;
            const bool isBelow = i % 2 != 0;
            StoreFloat(to, Single(width * (corner >= 2 ? half : minusHalf)));
            StoreFloat(to + 4, Single(length * (corner == 1 || corner == 2 ? half : minusHalf)));
            StoreFloat(to + 12, around);
            StoreFloat(to + 8, Single((isBelow ? -down : up) - middle));
            StoreFloat(to + 16, isBelow ? nothing : one);
            // The way to the next corner goes along the length and the width in turn
            if (isBelow)
                around = Single(Single((side % 2 != 0 ? width : length) * perAround) + around);
        }
        // How often the material repeats: as wide as the box is high
        const double repeats = WholeTimes(Single(Single(allAround / Single(up + down)) + half));
        const uint32_t row = frame.Address(96);
        StoreFloat(row, repeats);
        StoreFloat(row + 4, one);
        StoreFloat(row + 8, moved);
        StoreFloat(row + 12, nothing);
        Call(ctx, base, vertex_shader_set_rows, 21u, 1u, row);
        sidesBefore = ShowBothSides();
    }
    // Draw it, and put the old state back
    Call(ctx, base, device_draw_corners_now, device, kStrip, cornerCount, corners, kCornerBytes);
    const uint32_t deviceNow = Load32(kGraphicsDevice);
    Call(ctx, base, D3D_SetRenderState3bit, deviceNow, sidesBefore);
    return deviceNow;
})

// Draws the shine around bright lights for one player, as long as the picture is seen through the eyes of the character. When the
// picture fades, the shine fades, too.
//   In:  r3 player: which player's screen, 0 to 3
//   Out: r3 = 1 if something was drawn
// (name unconfirmed)
H3_REPLACE_INT(824722F8, player_view_draw_light_flares, {
    const uint32_t player = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t canShow = Call(ctx, base, player_sees_through_helmet, player);
    // Only as long as the weapon is seen
    if (True(canShow) && Load32(kDisplaySettings) != 0 && player <= 3)
    {
        const uint32_t userOffset = player * 0x2880;
        // Each player has 0x2880 bytes about what is shown
        const double strength = Real(TlsSlot(ctx, tls::kChudUserData) + userOffset + 568);
        Call(ctx, base, controller_get_fade, player);
        const double ownFade = ctx.f1.f64;
        Call(ctx, base, screen_get_fade);
        const double screenFade = ctx.f1.f64;
        ctx.f1.f64 = Single(Single(ownFade * screenFade) * strength);
        // Draw into a picture of its own (25)
        const uint32_t isPrepared = Call(ctx, base, screen_layer_prepare, player, 0u, 0u, 0u);
        if (True(isPrepared))
        {
            Call(ctx, base, depth_target_choose, 0u);
            Call(ctx, base, render_target_choose, 0u, 25u);
            Call(ctx, base, render_target_choose, 1u, 0u);
            // Without mixing with what is there
            if (Load32(kBlendWay) != 0)
            {
                const uint32_t device = Load32(kGraphicsDevice);
                Store32(kBlendWay, 0);
                Call(ctx, base, device_set_blend_enable, device, 0u);
            }
            const uint32_t isDrawn = Call(ctx, base, light_flares_draw, TlsSlot(ctx, tls::kChudUserData) + userOffset + 120, player);
            // Keep that picture, so that it can be added to the whole
            if (True(isDrawn))
                Call(ctx, base, surface_copy_to_memory, 25u, 0u, 0u, 0u, 0u);
            Call(ctx, base, depth_target_choose, 3u);
            return isDrawn;
        }
    }
    return 0;
})
