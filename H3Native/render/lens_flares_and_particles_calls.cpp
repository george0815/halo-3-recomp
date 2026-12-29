// Drawing with the graphics chip: making programs for it, lens flares, the view of a spotlight, particles and flat pictures
// in the world. And the texts that a player types when naming something that is saved.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"

#include <algorithm>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cosine
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084468, game_state_get_for_reading);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209B148, game_acos);  // acos
H3_GAME_FUNCTION(8209B150, transition_function_evaluate);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820DE710, object_function_value_get);
H3_GAME_FUNCTION(820EA4F8, function_evaluate);
H3_GAME_FUNCTION(820EA558, tag_function_evaluate);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(82116B10, color_function_evaluate);
H3_GAME_FUNCTION(8211A438, game_tan);  // tan
H3_GAME_FUNCTION(8214CEC0, vertex_buffer_use);
H3_GAME_FUNCTION(8214E9B8, draw_shapes);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(8214EAB8, device_draw_vertices);
H3_GAME_FUNCTION(82153830, matrix4x3_from_current_view);
H3_GAME_FUNCTION(8215EB80, geometry_get_vertex_buffer);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(8216CA48, shader_set_atmosphere);
H3_GAME_FUNCTION(82170020, render_globals_reset);
H3_GAME_FUNCTION(82170F30, device_set_viewport_planes);
H3_GAME_FUNCTION(82174830, material_choose);
H3_GAME_FUNCTION(82174DD8, device_draw_listed_vertices);
H3_GAME_FUNCTION(821799D0, shader_set_ambient_light_or_test);
H3_GAME_FUNCTION(82182718, particle_set_tables);
H3_GAME_FUNCTION(82182818, particle_set_numbers);
H3_GAME_FUNCTION(82183EF0, crc_checksum_buffer);
H3_GAME_FUNCTION(82183FA0, draw_flat_piece);
H3_GAME_FUNCTION(8218F2D8, device_begin_pieces_setting);
H3_GAME_FUNCTION(8218F488, screen_draw_picture);
H3_GAME_FUNCTION(8218F778, device_update_pieces);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(821AB1F0, string16_to_utf8);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821C29C8, game_rules_copy);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(821CEB10, saved_thing_set_name);
H3_GAME_FUNCTION(821D4038, forge_map_copy_for_storing);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(822659A8, record_set_wide_name);
H3_GAME_FUNCTION(82265A38, record_set_description);
H3_GAME_FUNCTION(82281DB0, wide_text_get_length_16);
H3_GAME_FUNCTION(822F6F20, wide_text_get_length_128);
H3_GAME_FUNCTION(8239DCE8, text_request_set);
H3_GAME_FUNCTION(823B5238, active_session_get_film);
H3_GAME_FUNCTION(82457368, render_object_add_textures);
H3_GAME_FUNCTION(824579C8, device_set_shader_pass);
H3_GAME_FUNCTION(82459E40, draw_corners_with_own_programs);
H3_GAME_FUNCTION(8245B2D8, shader_angle_to_camera);
H3_GAME_FUNCTION(8245B500, lens_flare_get_looks);
H3_GAME_FUNCTION(8245BCC0, sprite_project);
H3_GAME_FUNCTION(8245BE20, perpendicular_unit_from_reference);
H3_GAME_FUNCTION(8245BFB0, bitmap_get_image_aspect_scale);
H3_GAME_FUNCTION(824602B8, render_method_state_get_vertex_shader_constants);
H3_GAME_FUNCTION(82460330, shader_parameters_pick_5);
H3_GAME_FUNCTION(82460AC0, decal_set_shader_numbers);
H3_GAME_FUNCTION(8246CD60, lobby_choose_changed_map);
H3_GAME_FUNCTION(8246D168, lobby_choose_rules);
H3_GAME_FUNCTION(8246D3A8, lobby_choose_film);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp
H3_GAME_FUNCTION(8259F080, XGetLanguage);
H3_GAME_FUNCTION(825A3DF0, D3DDevice_BlockUntilIdle);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A4EA8, D3D_GetRenderState3bit);
H3_GAME_FUNCTION(825AADA0, D3DDevice_BeginCommandBuffer);
H3_GAME_FUNCTION(825AB218, D3DDevice_EndCommandBuffer);
PPC_EXTERN_FUNC(sub_825AABA8);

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

    constexpr uint32_t kDegree = 0x82024FD4, kPi = 0x82024F00;  // 0.01745: from degrees to radians
    constexpr uint32_t kMinusOne = 0x82032938, kByteToUnit = 0x82039294, kUnitToByte = 0x82000A2C;  // -1, 1/255, 255

    // Gives the chip's programs some numbers: copies them to their place in the chip's state, and marks them as changed there.
    //   place, count: which bytes; markAt: 0 or 8, which of the words with marks; bit: which mark in it
    void SetChipNumbers(uint32_t place, uint32_t from, uint32_t count, uint32_t markAt, uint32_t bit)
    {
        const uint32_t device = Load32(kDevice);
        Copy(device + place, from, count);
        Store64(device + markAt, Load64(device + markAt) | uint64_t(1) << bit);
    }

    // a * x + b * y + c * z of two directions; `y` first, as the original adds them (the order changes the last digits)
    double Dot(uint32_t a, double x, double y, double z)
    {
        const double sum = Single(Real(a + 8) * z + Single(Real(a + 4) * y));
        return Single(Real(a) * x + sum);
    }

    // How the chip counts points: for each way of drawing (triangles, strips, ...) {how many points for each piece, +4 and how many more}
    uint32_t PointsFor(uint32_t way, uint32_t pieces)
    {
        constexpr uint32_t kPointCounts = 0x82001D00;
        return Load32(kPointCounts + way * 8) * pieces + Load32(kPointCounts + way * 8 + 4);
    }
    // The chip's number for one of the game's ways of drawing
    uint32_t WayOfDrawing(uint32_t way) { return Load32(0x827372D8 + way * 4); }
}

// Makes one of the graphics chip's programs (shaders) fit to what is drawn: draws the thing once into nowhere, while the chip's own library
// notes the finished commands. They are kept in one large piece of memory.
//   In:  r4 the program's entry {+8 its commands, +12 bits: how far it is}; r5 the shader tag's data; r6 the shader's tag, or -1; r7 what
//        is drawn; r8 its part {.., +44 bits, +46 kind of points, +47 what is mixed how}; r9 {+4 first, +6 how many short numbers}; r10
//        which pass (8: find out)
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82458438, shader_program_make, {
    constexpr uint32_t kCommands = 0x4700C, kCommandsUsed = 0x47010, kTexts = 0x47014, kTextsUsed = 0x47018;
    constexpr uint32_t kRecorder = 0x4701C, kMadeNow = 0x47020, kProblem = 0x47024, kIsSimple = 0x47028, kFormat = 0x47030;
    constexpr uint32_t kSizeA = 0x47034, kSizeB = 0x47038, kSeesThrough = 0x470B8, kPlace = 0x470C0, kMadeEver = 0x47140, kFailed = 0x47148;
    constexpr uint32_t kSettingsClear = 0x470E8, kSettingsSolid = 0x47110;
    constexpr uint32_t kPassFor = 0x8204AEE0;
    constexpr uint32_t kMostCommands = 0x1C0000, kMostTexts = 0xC0000;
    constexpr uint32_t kStateBits = 0x03800000, kIsReady = 0x01000000, kCannotBeMade = 0x00800000;
    constexpr uint32_t kFindOut = 8, kStrip = 5;
    const uint32_t program = ctx.r4.u32, shader = ctx.r5.u32, shaderTag = ctx.r6.u32, thing = ctx.r7.u32, part = ctx.r8.u32;
    const uint32_t range = ctx.r9.u32;
    uint32_t pass = ctx.r10.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t commandBytes = frame.Address(0), textBytes = frame.Address(4), way = frame.Address(8);
    const auto Kept = [&](uint32_t which) { return Load32(kShaderRecords + which); };
    const auto Add = [&](uint32_t which, uint32_t more) { Store32(kShaderRecords + which, Kept(which) + more); };

    // Begin to record. Things that can be seen through need other settings
    const bool seesThrough = shaderTag != kNone && Load32(Load32(TagData(shaderTag) + 44) + 104) != 0;
    Store32(kShaderRecords + kSeesThrough, seesThrough ? 1 : 0);
    Call(ctx, base, D3DDevice_BeginCommandBuffer, Load32(kPictureDevice), Kept(kRecorder), Kept(kFormat),
         kShaderRecords + (seesThrough ? kSettingsClear : kSettingsSolid), kShaderRecords + kPlace, Kept(kSizeB), Kept(kSizeA));
    Add(kMadeNow, 1);
    Add(kMadeEver, 1);
    Store32(kShaderRecords + kProblem, 0);

    // Tell the chip everything, and draw
    const auto Draw = [&] {
        if (!True(Call(ctx, base, render_object_add_textures, kShaderRecords, program, thing, part, way)))
            return false;
        const uint32_t mixing = Load8(part + 47);
        if (pass == kFindOut)
            pass = (Load8(part + 44) & 1) != 0 ? 14 : Load8(kShaderRecords + kIsSimple) != 0 ? 5 : Load32(kPassFor + mixing * 4);
        if (!True(Call(ctx, base, device_set_shader_pass, kShaderRecords, program, shader, uint32_t(Load8(part + 46)), mixing, pass)))
            return false;
        const uint32_t device = Load32(kPictureDevice);
        Store64(device + 16, Load64(device + 16) & ~uint64_t(0x20000));
        // In a strip each point makes a new triangle with the two before it; otherwise each three points are one
        const uint32_t points = Load16(range + 6), kind = Load32(way);
        const uint32_t triangles = kind == kStrip ? points - 2 : points / 3;
        const uint32_t chipWay = WayOfDrawing(kind);
        Call(ctx, base, device_draw_listed_vertices, Load32(kPictureDevice), chipWay, 0u, uint32_t(Load16(range + 4)),
            PointsFor(chipWay, triangles));
        return true;
    };
    const bool isDrawn = Draw();
    Call(ctx, base, D3DDevice_EndCommandBuffer, Load32(kPictureDevice));

    // Copies what was recorded to its place. First only asks how large it is
    const auto Keep = [&] {
        Call(ctx, base, sub_825AABA8, Kept(kRecorder), 0u, 0u, textBytes, 0u, commandBytes);
        uint32_t commands;
        if ((Load32(program + 12) & kStateBits) != 0)
            commands = Load32(Load32(program + 8) + 16);  // it has a place already
        else
        {
            const uint32_t texts = Load32(textBytes), used = Kept(kTextsUsed);
            const uint32_t bytes = Load32(commandBytes);
            if (used + texts > kMostTexts || Kept(kCommandsUsed) + bytes > kMostCommands)
                return false;  // no room left
            Store32(program + 8, Kept(kTexts) + used);
            commands = Kept(kCommands) + Kept(kCommandsUsed);
            // Each place begins at a round number: a multiple of 16, or of 32
            Store32(kShaderRecords + kTextsUsed, ((texts + 15) & ~15u) + Kept(kTextsUsed));
            Store32(kShaderRecords + kCommandsUsed, ((bytes + 31) & ~31u) + Kept(kCommandsUsed));
        }
        Call(ctx, base, sub_825AABA8, Kept(kRecorder), 0u, Load32(program + 8), textBytes, commands, commandBytes);
        const uint32_t header = Load32(program + 8);
        Store32(program + 12, (Load32(program + 12) & ~kStateBits) | kIsReady);
        Store32(header + 16, commands);
        return true;
    };
    if (isDrawn && Keep())
        return 1;
    // Note that it doesn't work, so that nobody tries again
    Store32(program + 12, (Load32(program + 12) & ~kStateBits) | kCannotBeMade);
    Add(kFailed, 1);
    return 0;
})

// Draws one picture of a lens flare (the glow around a bright light): either flat on the screen, or, to find out how much of the light is
// hidden, as a square in the world.
//   In:  r3 the view, or -1 for any; r4 which flare; r6 a question to the chip that was asked before (-1: none); r7 1: draw it, 0: only the
//        square that is counted; f1 how much of it can be seen
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8245AD00, lens_flare_draw, {
    constexpr uint32_t kFlares = 0x82836ECC, kFlareSize = 80;
    constexpr uint32_t kTwoAsDouble = 0x82001258, kUsualPower = 0x8202A1A4, kSettings = 0x8204B7A8;
    constexpr uint32_t kOnlyMarked = 4, kOnlyUnmarked = 8;  // bits of the tag
    constexpr uint32_t kNumbersPlace = 5760, kNumbersSize = 5776, kNumbersColor = 6832;
    const uint32_t view = ctx.r3.u32, handle = ctx.r4.u32, asked = ctx.r6.u32, isShown = ctx.r7.u32;
    // A flare {its tag, +4 place, +16 direction, .., +48 how many points it has on the screen, .., +60 bits, +64 its view}
    const uint32_t flare = kFlares + handle * kFlareSize, tag = Load32(flare), definition = TagData(tag);
    if (int32_t(Load32(definition + 64)) <= 0)
        return view;  // it has no picture
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 528);
    // looks {turned by nothing, +4 angle, +8 size, +12 direction to the camera, .., +48 to the side, +60 color}
    const uint32_t place = frame.Address(16), size = frame.Address(32), shape = frame.Address(40), numbers = frame.Address(64);
    const uint32_t corners = frame.Address(96), looks = frame.Address(144), matrix = frame.Address(224), points = frame.Address(288);
    const uint32_t picture = Load32(definition + 68);
    const bool isInView = view == kNone || view == Load32(flare + 64);
    // Some are only for flares with a mark, others only for those without
    const uint32_t bits = Load16(definition + 48);
    const bool isMarked = (Load8(flare + 60) & 1) != 0;
    const bool isWanted = (bits & (kOnlyMarked | kOnlyUnmarked)) == 0 || (bits & (isMarked ? kOnlyMarked : kOnlyUnmarked)) != 0;

    uint32_t result = Call(ctx, base, transition_function_evaluate, uint32_t(Load16(definition + 60)));
    const double strength = ctx.f1.f64, one = Real(kOne);
    if (!isInView || !isWanted || !(strength > Real(kAlmostNothing)))
        return result;
    // Where on the screen is it?
    Call(ctx, base, bitmap_get_image_aspect_scale, Load32(definition + 44), uint32_t(Short(picture + 4)), shape);
    ctx.f1.f64 = one;
    result = Call(ctx, base, sprite_project, flare + 4, flare + 4, shape, place, size);
    if (!True(result))
        return result;
    ctx.f1.f64 = strength;
    result = Call(ctx, base, lens_flare_get_looks, handle, tag, ctx.r5.u32, looks);
    if (!True(result))
        return result;

    if (True(isShown))
    {
        // Flat on the screen. Tell the chip's program the place and angle, the size, and the color
        if ((Load16(picture) & 4) != 0)
            StoreFloat(looks + 8, Single(Real(looks + 8) * strength));
        Copy(numbers, place, 8);
        Store32(numbers + 8, Load32(looks + 4));  // the fourth number is whatever is on the stack
        SetChipNumbers(kNumbersPlace, numbers, 16, 0, 3);
        Copy(numbers + 16, size, 8);
        Store32(numbers + 24, Load32(looks + 8));
        SetChipNumbers(kNumbersSize, numbers + 16, 16, 0, 3);
        SetChipNumbers(kNumbersColor, looks + 60, 16, 8, 51);
        const double power = Real(picture + 44) > Real(kAlmostNothing) ? Real(picture + 44) : Real(kUsualPower);
        // If the chip was asked before how much is hidden, it skips this by itself where nothing can be seen
        if (asked != kNone)
            Call(ctx, base, device_begin_pieces_setting, Load32(kDevice), asked);
        ctx.f1.f64 = Real(looks);
        ctx.f2.f64 = Real(picture + 28);
        ctx.f3.f64 = power;
        result = Call(ctx, base, screen_draw_picture, kSettings, Load32(definition + 44), uint32_t(Short(picture + 4)));
        if (asked != kNone)
            result = Call(ctx, base, device_update_pieces, Load32(kDevice));
        return result;
    }

    // A square in the world. The tag makes it smaller by a power of two
    ctx.f1.f64 = Real(looks + 4);
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = Real(looks + 4);
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64);
    ctx.f1.f64 = ppc::LoadDouble(kTwoAsDouble);
    ctx.f2.f64 = Single(double(Short(definition + 14)));
    Call(ctx, base, game_pow);
    StoreFloat(looks + 8, Single(Real(looks + 8) / Single(ctx.f1.f64)));
    if (Load8(kScreenshotIsTaken) == 0)
    {
        // How many points of the screen does it cover? The window's corners {top, left, bottom, right} are short numbers
        const uint32_t window = Load32(kViewNow) + 380;
        const int32_t top = Short(window), left = Short(window + 2);
        const double tall = Single(double(int16_t(Short(window + 4) - top))), wide = Single(double(int16_t(Short(window + 6) - left)));
        const double half = Real(kHalf), smaller = Real(looks + 8);
        // `at` goes from 0 to 2 over the window. Gives the distance between the two edges, in whole points
        const auto Length = [&](double at, double length, double from, double extent) {
            const double middle = Single(Single(Single(at * length) * half + from) - half);
            const double reach = Single(Single(Single(length * extent) * half) * smaller);
            const int32_t low = ppc::Fctiwz(Single(middle - reach)), high = ppc::Fctiwz(Single(reach + middle));
            return int32_t(int16_t(high - low));
        };
        const int32_t across = Length(Single(Real(place) + one), wide, Single(double(left)), Real(size));
        const int32_t down = Length(Single(one - Real(place + 4)), tall, Single(double(top)), Real(size + 4));
        Store32(flare + 48, uint32_t(std::max(down * across, 1)));  // never 0: something is divided by it
    }
    // It faces the camera: a matrix from the direction and what stands straight on it
    Call(ctx, base, perpendicular_unit_from_reference, looks + 12, place, looks + 48);
    Call(ctx, base, matrix4x3_from_forward_and_up, matrix, looks + 12, place);
    Copy(matrix + 40, flare + 4, 12);
    const double width = Single(Real(shape) * Real(looks + 8)), height = Single(Real(shape + 4) * Real(looks + 8));
    const double sides[4][2] = {{-width, -height}, {-width, height}, {width, height}, {width, -height}};
    for (uint32_t i = 0; i < 4; ++i)
    {
        Store32(corners + i * 12, Load32(kZero));
        StoreFloat(corners + i * 12 + 4, sides[i][0]);
        StoreFloat(corners + i * 12 + 8, sides[i][1]);
    }
    const int32_t moved = Short(definition + 12);  // 0: towards the camera, 2: not at all, else along its own direction
    for (uint32_t i = 0; i < 4; ++i)
    {
        // Turn each corner by the angle, bring it into the world, and move it a little, so that it isn't inside of the lamp
        const uint32_t corner = corners + i * 12, point = points + i * 32;
        const double x = Real(corner + 4), y = Real(corner + 8);
        StoreFloat(corner + 8, Single(x * sine + Single(y * cosine)));
        StoreFloat(corner + 4, Single(x * cosine - Single(y * sine)));
        Call(ctx, base, matrix4x3_transform_point, matrix, corner, point);
        if (moved == 2)
            continue;
        const uint32_t along = moved == 0 ? looks + 12 : flare + 16;
        const double by = Real(definition + 8);
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(point + k, Single(Real(along + k) * by + Real(point + k)));
    }
    return Call(ctx, base, draw_flat_piece, points);
})

// Works out how a lens flare looks now: how bright, how large, which color and at which angle. It gets weaker far away, very close,
// and when the light doesn't point to the camera.
//   In:  r3 which flare; r4 its tag; r6 where to put it {+0 how bright, +4 angle, +8 size, +12 direction to the camera, +24 where the
//        camera looks, +36 its up, +48 to the side, +60 red, green, blue and 1}; f1 how much of it can be seen
//   Out: r3 = 0: it can't be seen at all
// (name unconfirmed)
H3_REPLACE_INT(8245B500, lens_flare_get_looks, {
    constexpr uint32_t kFlares = 0x82836ECC, kFlareSize = 80, kAlmostOne = 0x820019E0;
    constexpr uint32_t kFixedColor = 16, kIsTurned = 1, kGrowsWithView = 4, kGrowsWithDistance = 2;  // bits of a picture
    const uint32_t handle = ctx.r3.u32, definition = TagData(ctx.r4.u32), out = ctx.r6.u32;
    const double visible = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t shared = frame.Address(0), color = frame.Address(40);
    // {.., +4 place, +16 direction, +28 color, +32 a value for its curves, +36 and +40 for its size, .., +52 whose light, +56 its kind}
    const uint32_t flare = kFlares + handle * kFlareSize;
    const double zero = Real(kZero), one = Real(kOne);
    // The view {+332 the camera's place, +344 where it looks, +356 its up, .., +468 a matrix}
    const uint32_t camera = Load32(kViewNow) + 332, matrix = Load32(kViewNow) + 468;
    const uint32_t time = TlsSlot(ctx, kGameTime);
    double seconds = zero;
    if (time != 0 && Load8(time) != 0)
        seconds = Single(ToReal(Load32(time + 12)) * Real(time + 8));

    // From the camera to the flare
    double away[3];
    for (uint32_t i = 0; i < 3; ++i)
        away[i] = Single(Real(flare + 4 + i * 4) - Real(camera + i * 4));
    const double depth = Dot(camera + 12, away[0], away[1], away[2]);
    Copy(out + 24, camera + 12, 12);
    Copy(out + 36, camera + 24, 12);
    // To the side: what stands straight on both of them (their cross product)
    const uint32_t ahead = camera + 12, up = camera + 24, side = out + 48;
    StoreFloat(side + 8, Single(Real(up) * Real(ahead + 4) - Single(Real(ahead) * Real(up + 4))));
    StoreFloat(side, Single(Real(ahead + 8) * Real(up + 4) - Single(Real(up + 8) * Real(ahead + 4))));
    StoreFloat(side + 4, Single(Real(up + 8) * Real(ahead) - Single(Real(ahead + 8) * Real(up))));
    Call(ctx, base, vector3d_normalize, side);
    const uint32_t toCamera = out + 12;
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(toCamera + i * 4, -away[i]);
    Call(ctx, base, vector3d_normalize, toCamera);

    // How much of it is left, from 0 to 1. Pairs of equal limits are switched off
    double part = one;
    const auto Between = [&](double value, double from, double to) {
        return ClampToUnit(Single(Single(value - from) / Single(to - from)));
    };
    if (const double most = Real(definition + 24), least = Real(definition + 28); most != least)
        part = Between(depth, least, most);
    if (const double none = Real(definition + 16), all = Real(definition + 20); none != all && depth < all)
        part = Single(Between(depth, none, all) * part);
    if (const double inner = Real(definition), outer = Real(definition + 4); inner != outer)
    {
        // The angle between where the light points and the camera. (The arc cosine only takes numbers from -1 to 1)
        const double along = Dot(flare + 16, Real(toCamera), Real(toCamera + 4), Real(toCamera + 8));
        ctx.f1.f64 = !(along > Real(kMinusOne)) ? Real(kMinusOne) : along < one ? along : one;
        Call(ctx, base, game_acos);
        if (const double angle = Single(ctx.f1.f64); angle > inner)
            part = Single(Single(one - Between(angle, inner, outer)) * part);
    }
    double bright = Single(part * visible);

    if ((Load16(definition + 76) & 1) == 0)
    {
        // Not all of them flicker at the same time. (The original works out a number from the handle for this, and then doesn't use it)
        Store32(shared, handle >> 5);
        Call(ctx, base, crc_checksum_buffer, kNone, shared, 4u);
        seconds = Single(Single(seconds + Real(kAlmostOne)) + Real(kUnitToByte));
    }
    // The value of one of the tag's curves
    const auto Curve = [&](uint32_t curve, double at) {
        ctx.f1.f64 = at;
        ctx.f2.f64 = zero;
        Call(ctx, base, function_evaluate, curve);
        return ctx.f1.f64;
    };
    const auto Has = [&](uint32_t block) { return int32_t(Load32(definition + block)) > 0; };
    const auto First = [&](uint32_t block) { return Load32(definition + block + 4); };
    if (Has(80))
        bright = Single(Curve(First(80), seconds) * bright);
    if (Has(92))
        bright = Single(Curve(First(92), Real(flare + 32)) * bright);
    if (!(bright > zero))
        return 0;

    // The angle: how the tag wants it, and how the flare lies on the screen
    ctx.f1.f64 = Real(definition + 56);
    Call(ctx, base, shader_angle_to_camera, uint32_t(Short(definition + 52)), ctx.r4.u32, flare + 4, flare + 16);
    double turned = ctx.f1.f64;
    // The matrix keeps the numbers of one row 12 bytes apart
    const auto Row = [&](uint32_t column) {
        const double sum = Single(Real(matrix + column + 20) * away[2] + Single(Real(matrix + column + 16) * away[1]));
        return Single(Real(matrix + column + 12) * away[0] + sum);
    };
    ctx.f2.f64 = Row(56);
    ctx.f1.f64 = Row(44);
    Call(ctx, base, game_atan2);
    const double screenAngle = Single(ctx.f1.f64);

    // The color: one curve for the time, and one for the flare's own value. If the light belongs to an object, that can give the value
    double red = one, green = one, blue = one;
    const auto CurveColor = [&](uint32_t block, double at) {
        const uint32_t record = First(block), curve = record + 16;
        Curve(curve, at);
        if (Load32(flare + 56) == 2 && Load32(flare + 52) != kNone && Load32(record) != 0)
            Call(ctx, base, object_function_value_get, Load32(flare + 52), Load32(record), Load32(flare));
        ctx.f2.f64 = one;
        Call(ctx, base, tag_function_evaluate, curve);
        Call(ctx, base, color_function_evaluate, curve, ctx.r4.u32, color);
    };
    if (Has(104))
    {
        CurveColor(104, seconds);
        red = Real(color);
        green = Real(color + 4);
        blue = Real(color + 8);
    }
    if (Has(116))
    {
        CurveColor(116, Real(flare + 32));
        red = Single(Real(color) * red);
        green = Single(Real(color + 4) * green);
        blue = Single(Real(color + 8) * blue);
    }
    if (Has(128))
        turned = Single(Curve(First(128), seconds) * Real(kPi) + turned);
    if (Has(140))
        turned = Single(Curve(First(140), Real(flare + 32)) * Real(kPi) + turned);

    // Its picture has limits for brightness (+20, +24) and size (+12, +16)
    const uint32_t picture = Load32(definition + 68);
    const auto Mix = [&](uint32_t limits) {
        return Single(Single(Real(limits + 4) - Real(limits)) * Real(flare + 36) + Real(limits));
    };
    bright = Single(ClampToUnit(Mix(picture + 20)) * bright);
    double size = Single(Mix(picture + 12) * Real(flare + 40));
    if (!(bright > zero) || !(size > zero))
        return 0;
    const uint32_t bits = Load16(picture);
    double angle = Single(Real(picture + 8) * Real(kDegree) + turned);
    red = Single(Real(picture + 32) * red);
    green = Single(Real(picture + 36) * green);
    blue = Single(Real(picture + 40) * blue);
    if ((bits & kFixedColor) == 0)
    {
        // Mixed with the light's own color: a byte for each part
        const uint32_t own = Load32(flare + 28);
        const auto Part = [&](uint32_t shift) { return Single(Single(double(own >> shift & 0xFF)) * Real(kByteToUnit)); };
        red = Single(Part(16) * red);
        green = Single(Part(8) * green);
        blue = Single(Part(0) * blue);
    }
    if ((bits & kIsTurned) != 0)
        angle = Single(angle + screenAngle);
    if ((bits & kGrowsWithView) != 0)
        size = Single(ClampToUnit(Single(Single(visible + one) * Real(kHalf))) * size);
    if ((bits & kGrowsWithDistance) != 0)
        size = Single(size * depth);
    StoreFloat(out + 4, angle);
    StoreFloat(out + 8, size);
    StoreFloat(out + 60, red);
    StoreFloat(out + 64, green);
    StoreFloat(out + 68, blue);
    StoreFloat(out + 72, one);
    StoreFloat(out, bright);
    return 1;
})

// Works out how the world looks from a spotlight. The game draws that view to know what is in the light's shadow.
//   In:  r3 the result {+4 place and directions, .., +140 matrix from the world to the light, +260 from there to the picture, .., +4052 the
//        same for textures, +4116 1: all rays go in the same direction, +4120 size, .., +4136 width and height in points};
//        r4 the light's place {place, .., +40 where it points, +52 its up}; r5 the light {+0 kind, +4 size, .., +12 angle, .., +60 its
//        middle, .., +84 how much wider than high, .., +100 how far}; r6, r7 how many points wide and high
//   Out: r3 = 1, or 0 if it has no such view
// (name unconfirmed)
H3_REPLACE_INT(8245C4C0, spotlight_view_make, {
    constexpr uint32_t kHalfCircle = 0x820588D8, kMinusHalf = 0x820254E4, kTwo = 0x820242D8, kNearPart = 0x820334A8;
    constexpr uint32_t kMinusOneAsDouble = 0x82000D48, kOneAsDouble = 0x82000C88;
    const uint32_t out = ctx.r3.u32, place = ctx.r4.u32, light = ctx.r5.u32, width = ctx.r6.u32, height = ctx.r7.u32;
    // A light that shines to all sides can't be seen as one picture
    if (!(Real(light + 12) < Real(kHalfCircle)) || (Load32(light) & 0xFFFF) == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t up = frame.Address(0), side = frame.Address(16), back = frame.Address(32);
    const uint32_t toLight = out + 140, toWorld = toLight + 52, toPicture = toLight + 120, toTexture = out + 4052, pose = out + 4;
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf), minusHalf = Real(kMinusHalf);
    Store32(out + 4136, width);
    Store32(out + 4140, height);
    // How many times higher than wide
    const double narrow = Single(one / Real(light + 84));
    Copy(out + 4120, light + 4, 4);
    StoreFloat(out + 4124, Single(Real(light + 84) * Real(light + 4)));
    // With no angle at all, all of its rays go in the same direction. Else they all come from one point, which lies behind the lamp:
    // that far away the cone is as wide as the lamp
    const bool isFlat = Real(light + 12) < Real(kAlmostNothing);
    Store8(out + 4116, isFlat ? 1 : 0);
    double zoom = 0, behind = zero;
    // The angle says how much the picture is made larger
    if (!isFlat)
    {
        ctx.f1.f64 = Single(Real(light + 12) * half);
        Call(ctx, base, game_tan);
        zoom = Single(one / Single(ctx.f1.f64));
        behind = Single(Single(zoom * Real(out + 4120)) * half);
    }

    // Three directions that stand straight on each other, from where it points and its up
    // (each is two of the others multiplied as vectors)
    const uint32_t ahead = place + 40, above = place + 52;
    double a[3], b[3], c[3], d[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        a[i] = Real(ahead + i * 4);
        b[i] = Real(above + i * 4);
    }
    c[0] = Single(b[2] * a[1] - Single(b[1] * a[2]));
    c[1] = Single(b[0] * a[2] - Single(a[0] * b[2]));
    c[2] = Single(a[0] * b[1] - Single(b[0] * a[1]));
    d[0] = Single(a[2] * c[1] - Single(a[1] * c[2]));
    d[1] = Single(a[0] * c[2] - Single(a[2] * c[0]));
    d[2] = Single(a[1] * c[0] - Single(a[0] * c[1]));
    for (uint32_t i = 0; i < 3; ++i)
    {
        StoreFloat(back + i * 4, -a[i]);
        StoreFloat(side + i * 4, c[i]);
        StoreFloat(up + i * 4, d[i]);
    }
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, side);
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, up);
    Call(ctx, base, vector3d_normalize, back);
    // The matrix from the light to the world {scale, side, up, back, place}, and the one the other way round
    Copy(toWorld + 4, side, 12);
    Copy(toWorld + 16, up, 12);
    Copy(toWorld + 28, back, 12);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(toWorld + 40 + i, Single(Real(ahead + i) * -behind + Real(place + i)));
    StoreFloat(toWorld, one);
    Call(ctx, base, matrix4x3_inverse, toWorld, toLight);
    // Keep the place and the directions
    Copy(pose, toWorld + 40, 12);
    Copy(pose + 12, ahead, 12);
    Copy(pose + 24, above, 12);

    // The matrix from there to the picture: 4 x 4 numbers. It is moved so that the light's middle is in the picture's middle
    Call(ctx, base, memory_fill, toPicture, 0u, 64u);
    Call(ctx, base, matrix4x3_transform_vector, toLight, light + 60, back);
    // How far from the middle does the light's middle lie, for each step away from the lamp?
    const double over = Single(one / Real(back + 8));
    const double x = -Single(over * Real(back)), y = -Single(over * Real(back + 4));
    double far = Real(light + 100);
    const auto Cell = [&](uint32_t row, uint32_t column) { return toPicture + row * 16 + column * 4; };
    const auto CopyToTexture = [&] { Call(ctx, base, memory_copy, toTexture, toPicture, 64u); };
    // The picture goes from -1 to 1, a texture from 0 to 1, and the other way round for up and down
    const auto Scale = [&](uint32_t cell, double by) { StoreFloat(toTexture + cell, Single(Real(toTexture + cell) * by)); };
    const double columns = ToReal(width), rows = ToReal(height);
    if (isFlat)
    {
        const double wide = Single(Real(kTwo) / Real(out + 4120)), high = Single(wide * narrow);
        StoreFloat(out + 4132, far);
        StoreFloat(out + 4128, zero);
        StoreFloat(Cell(0, 0), wide);
        StoreFloat(Cell(3, 3), one);
        StoreFloat(Cell(2, 0), Single(wide * x));
        StoreFloat(Cell(1, 1), high);
        // Half a point to the side: the chip counts from the middle of each point
        StoreFloat(Cell(3, 0), Single(ppc::LoadDouble(kMinusOneAsDouble) / columns));
        StoreFloat(Cell(3, 1), Single(ppc::LoadDouble(kOneAsDouble) / rows));
        StoreFloat(Cell(2, 2), Single(Real(kMinusOne) / far));
        StoreFloat(Cell(2, 1), Single(high * y));
        StoreFloat(Cell(3, 2), Single(zero / far));
        CopyToTexture();
        Scale(0, half);
        Scale(20, minusHalf);
        Scale(32, half);
        Scale(36, minusHalf);
        StoreFloat(toTexture + 48, half);
        StoreFloat(toTexture + 52, half);
    }
    else
    {
        // It begins to see a little in front of the lamp, but at least a hundredth of the way
        far = Single(far + behind);
        const double least = Single(far * Real(kNearPart)), near = behind > least ? behind : least;
        const double range = Single(far - near), high = Single(zoom * narrow);
        const double moveX = Single(x * zoom), moveY = Single(high * y);
        StoreFloat(out + 4128, near);
        StoreFloat(out + 4132, far);
        StoreFloat(Cell(2, 3), Real(kMinusOne));
        StoreFloat(Cell(0, 0), zoom);
        StoreFloat(Cell(1, 1), high);
        const double lastX = Single(moveX * behind), lastY = Single(moveY * behind);
        StoreFloat(Cell(3, 0), lastX);
        StoreFloat(Cell(3, 1), lastY);
        StoreFloat(Cell(2, 2), -Single(far / range));
        StoreFloat(Cell(3, 2), -Single(Single(near * far) / range));
        StoreFloat(Cell(2, 0), Single(Single(one / columns) + moveX));
        StoreFloat(Cell(2, 1), Single(moveY - Single(one / rows)));
        CopyToTexture();
        Scale(0, half);
        Scale(20, minusHalf);
        StoreFloat(toTexture + 48, Single(lastX * half));
        StoreFloat(toTexture + 52, Single(lastY * minusHalf));
        StoreFloat(toTexture + 32, Single(moveX * half - half));
        StoreFloat(toTexture + 36, Single(moveY * minusHalf - half));
    }
    // Keep all of it once more, as what was used last
    Call(ctx, base, memory_copy, out + 332, pose, 136u);
    Call(ctx, base, memory_copy, out + 468, toLight, 192u);
    return 1;
})

// Draws all particles (sparks, smoke, ...) of one kind that one part of an effect has made.
//   In:  r3 the emitter {.., +4 its particle system, +8 which place, +12 its location, +16 the first group of particles, or -1}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8245F680, particle_emitter_draw, {
    constexpr uint32_t kSystemSize = 88, kLocationSize = 144, kEffectSize = 96;
    constexpr uint32_t kShaderValuesSize = 508;  // slots, and sizes of their elements
    constexpr uint32_t kIdentity = 0x8203AAC8;  // the matrix that changes nothing
    constexpr uint32_t kFourNumbersAt = 0x827BF860, kMeshSettings = 0x827C8728, kUsualSettings = 0x8204B884;
    // Bits of the particle's tag
    constexpr uint32_t kNoValuesOfOwn = 1 << 8, kNoAlpha = 1 << 9, kNeedsAir = 1 << 10, kHasValues = 1 << 11, kIsMesh = 1 << 15;
    const uint32_t emitter = ctx.r3.u32;
    if (Load32(emitter + 16) == kNone)
        return emitter;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t copied = frame.Address(16), camera = frame.Address(80);
    const uint32_t system = TlsElement(ctx, tls::kParticleSystems, Load32(emitter + 4), kSystemSize);
    const uint32_t location = TlsElement(ctx, tls::kParticleEmitters, Load32(emitter + 12), kLocationSize);
    // What its tag says: a list of events, each with a list of particle systems
    const uint32_t event = Load32(TagData(Load32(system + 12)) + 48) + Load8(system + 16) * 68;
    const uint32_t definition = Load32(event + 60) + Load16(system + 10) * 92;
    const bool isInWorld = Load16(definition + 24) != 0;
    const uint32_t particle = TagData(Load32(definition + 16));
    const auto Bits = [&] { return Load32(particle + 16); };
    uint32_t matrix = isInWorld ? location + 92 : kIdentity;
    // Only the first of four numbers is set for some of the shader's values. The others are what earlier calls left on the stack,
    // and that is what the original kept in these registers. (Those made from a number below 0 fill all 64 bits)
    KeptRegister keepParticle(ctx.r18, particle), keepSlots(ctx.r20, Load32(ctx.r13.u32)), keepDevice(ctx.r25, 0u);
    KeptRegister keepEmitter(ctx.r27, emitter), keepTags(ctx.r28, 0u), keepSystem(ctx.r29, system);
    const uint64_t callers = ctx.r30.u64;  // until there are settings, that of the caller stays
    KeptRegister keepSettings(ctx.r30, 0u), keepLast(ctx.r31, isInWorld ? 1u : 0u);
    ctx.r25.s64 = int32_t(0x828C0000);
    ctx.r28.s64 = int32_t(0x827D0000);
    ctx.r30.u64 = callers;

    // Effects in front of the player's own eyes (such as the smoke of the own weapon) move with the camera
    if ((Load32(TlsElement(ctx, tls::kParticleLocations, Load32(location + 20), kEffectSize) + 4) & 1) != 0)
    {
        Call(ctx, base, memory_copy, copied, matrix, 52u);
        if (isInWorld)
        {
            Call(ctx, base, matrix4x3_from_current_view, camera);
            Call(ctx, base, matrix4x3_multiply, camera, copied, copied);
        }
        matrix = copied;
    }
    ctx.r31.u64 = 1ull << 55;
    // The chip gets the matrix in four rows: three directions and the place, each with a fourth number that isn't used
    SetChipNumbers(2448, matrix + 4, 16, 0, 55);
    SetChipNumbers(2464, matrix + 16, 16, 0, 55);
    SetChipNumbers(2480, matrix + 28, 16, 0, 55);
    SetChipNumbers(2496, matrix + 40, 16, 0, 54);
    Call(ctx, base, vertex_buffer_use, kParticleCorners);
    SetChipNumbers(2432, Load32(kFourNumbersAt), 16, 0, 55);
    if ((Bits() & kNeedsAir) != 0 && Load32(kAirNow) != uint32_t(-2))
    {
        Store32(kAirNow, uint32_t(-2));
        Call(ctx, base, shader_set_atmosphere, kAirSettings, 1u, 1u);
    }
    uint32_t before = 0;
    if ((Bits() & kNoAlpha) != 0)
    {
        before = Call(ctx, base, D3D_GetRenderState3bit, Load32(kDevice));
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    }
    // Most are flat pictures. But they can also be small models, such as splinters {way of drawing, .., +16 points for each, +20 pieces}
    uint32_t settings = kUsualSettings;
    if ((Bits() & kIsMesh) != 0)
    {
        settings = kMeshSettings;
        const uint32_t model = TagData(Load32(particle + 364));
        ctx.r30.s64 = int32_t(settings);
        ctx.r31.u64 = model;
        Call(ctx, base, vertex_buffer_use, Call(ctx, base, geometry_get_vertex_buffer, model, uint32_t(Load16(Load32(model + 8) + 24))));
        Call(ctx, base, device_set_viewport_planes, Load32(model + 20));
        Store32(settings + 16, uint32_t(ppc::Fctidz(Real(Load32(model + 136) + 4))));
        Store32(settings + 20, Load32(settings + 16) - 2);
    }
    // Its shader, and which values that wants
    ctx.r30.s64 = int32_t(settings);
    const uint32_t shader = particle + 60;
    const auto Values = [&] { return Load32(settings) + 4; };
    if (const uint32_t state = Load32(settings); Load32(state) == 0)
    {
        Store32(state, shader);
        const uint32_t wanted = Call(ctx, base, render_method_state_get_vertex_shader_constants, state);
        Call(ctx, base, shader_parameters_pick_5, state + 4, wanted);
    }
    ctx.r28.u64 = shader;
    ctx.r31.u64 = Load32(settings);
    Call(ctx, base, particle_set_tables, emitter, Values());
    Call(ctx, base, particle_set_numbers, emitter, Values(), Load32(settings + 16));
    if ((Bits() & kNoValuesOfOwn) != 0)
        Call(ctx, base, decal_set_shader_numbers, emitter, Values());
    if ((Bits() & kHasValues) != 0)
    {
        // Light that shines on them
        uint32_t light = kUsualLight;
        if (const uint32_t handle = Load32(system + 24); handle != kNone)
        {
            if (const uint32_t own = TlsSlot(ctx, tls::kEffectLightprobes) + (handle & 0xFFFF) * kShaderValuesSize; (Load8(own) & 1) != 0)
                light = own + 4;
        }
        ctx.f1.f64 = Real(kOne);
        Call(ctx, base, shader_set_ambient_light_or_test, light + 12, light + 156, light + 300);
    }
    Store8(kShaderObjectIsKnown, 1);
    if (True(Call(ctx, base, material_choose, Load32(system + 12), shader, Load32(settings + 4), 0u, 0u, 0u)))
    {
        // The particles lie in groups of 16, which are a chain {+0 its number, .., +8 the next, +12 which one, +14 how many}
        uint32_t handle = Load32(emitter + 16);
        const auto Group = [&]() -> uint32_t {
            const uint32_t table = TlsSlot(ctx, tls::kParticleGpuRows);
            if (handle == kNone || int32_t(handle & 0xFFFF) >= int32_t(Load32(table + 56)))
                return 0;
            const uint32_t group = Load32(table + 68) + Load32(table + 36) * (handle & 0xFFFF);
            return Load16(group) != 0 && Load16(group) == handle >> 16 ? group : 0;
        };
        while (const uint32_t group = Group())
        {
            const auto Count = [&] { return uint32_t(Load8(group + 14)); };
            // They are filled from the end
            const auto First = [&] { return ((Load16(group + 12) + 1) << 4) - Count(); };
            if (Load8(settings + 8) == 0)
                Call(ctx, base, draw_shapes, Load32(settings + 12), First() * Load32(settings + 16), Load32(settings + 20) * Count());
            else
            {
                // Each one by itself
                for (uint32_t i = 0; i < Count(); ++i)
                {
                    const uint32_t from = (First() + i) * Load32(settings + 16), pieces = Load32(settings + 20);
                    const uint32_t way = Load32(settings + 12);
                    Call(ctx, base, device_change_block, Load32(kDevice), 0u);
                    const uint32_t chipWay = WayOfDrawing(way);
                    Call(ctx, base, device_draw_vertices, Load32(kDevice), chipWay, from, PointsFor(chipWay, pieces));
                }
            }
            if (Load8(kParticlesSendAtOnce) != 0)
                Call(ctx, base, D3DDevice_BlockUntilIdle, Load32(kDevice));
            handle = Load32(group + 8);
        }
    }
    if ((Bits() & kNoAlpha) != 0)
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), before);
    Store8(kShaderObjectIsKnown, 0);
    // Forget what the chip was told
    return Call(ctx, base, render_globals_reset);
})

// Draws a small flat picture in the world, which always turns to the camera.
//   In:  r3 the pictures' tag; r5 which one; r7 its place; r8 where its upper side points to; f2 how large; on the stack (+92) its color
//        {how solid, red, green, blue}, each from 0 to 1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824679B8, sprite_draw_in_world, {
    const uint32_t bitmap = ctx.r3.u32, sequence = uint32_t(int32_t(int16_t(ctx.r5.u32))), point = ctx.r7.u32, direction = ctx.r8.u32;
    const uint32_t color = Load32(ctx.r1.u32 + 92);
    const double size = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    const uint32_t texture = frame.Address(0), scratch = frame.Address(8), place = frame.Address(24), corners = frame.Address(48);
    const uint32_t along = frame.Address(52), across = frame.Address(64);
    // Two matrices of the camera: from the world to the camera, and back
    const uint32_t toCamera = Load32(kViewNow) + 140, toWorld = toCamera + 52;
    const uint32_t definition = TagData(bitmap);
    // Which part of the picture {+0 which image, .., +8 left, right, top and bottom, +24 its middle}
    const uint32_t sprite = Load32(Load32(definition + 88) + sequence * 64 + 56);
    const uint32_t image = Load32(definition + 100) + uint32_t(Short(sprite)) * 48;
    Call(ctx, base, matrix4x3_transform_point, toCamera, point, place);
    if (direction != 0)
    {
        double turned[3];
        for (uint32_t i = 0; i < 3; ++i)
        {
            const uint32_t row = toCamera + 4 + i * 4;
            const double sum = Single(Real(row + 24) * Real(direction + 8) + Single(Real(row + 12) * Real(direction + 4)));
            turned[i] = Single(Real(row) * Real(direction) + sum);
        }
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(scratch + i * 4, turned[i]);
    }
    Copy(along, scratch, 12);  // without a direction this is whatever was on the stack, as in the original
    Call(ctx, base, vector3d_normalize, along);
    // The other side stands straight on it and on the line to the camera
    const double x = Real(place), y = Real(place + 4), z = Real(place + 8);
    const double dx = Real(along), dy = Real(along + 4), dz = Real(along + 8);
    StoreFloat(across + 8, Single(dy * x - Single(y * dx)));
    StoreFloat(across + 4, Single(z * dx - Single(dz * x)));
    StoreFloat(across, Single(dz * y - Single(z * dy)));
    Call(ctx, base, vector3d_normalize, across);
    const double sx = Real(across), sy = Real(across + 4), sz = Real(across + 8);

    // The color as one word, a byte for each part
    uint32_t packed = 0;
    for (uint32_t i = 0; i < 16; i += 4)
        packed = packed << 8 | ToWhole(Single(Real(color + i) * Real(kUnitToByte)));
    const double scale = Single(Single(double(Short(image + 4))) * size), zero = Real(kZero);
    const double middleX = Single(Real(sprite + 8) + Real(sprite + 24)), middleY = Single(Real(sprite + 28) + Real(sprite + 16));
    for (uint32_t i = 0; i < 4; ++i)
    {
        // Its place on the picture, and from there its place in front of the camera. (The products with 0 are what is left of an angle)
        const double u = Real(sprite + (i < 2 ? 12 : 8)), v = Real(sprite + ((i & 1) == 0 ? 16 : 20));
        const double right = Single(u - middleX), down = Single(middleY - v);
        const double a = Single(ppc::Fnmsub(down, zero, right)), b = Single(Single(right * zero) + down);
        const double matrixScale = Real(toWorld);
        const auto Corner = [&](double d, double s, double at) {
            return Single(Single(Single(s * b + Single(d * a)) * scale + at) * matrixScale);
        };
        const double cx = Corner(dx, sx, x), cy = Corner(dy, sy, y), cz = Corner(dz, sz, z);
        // Back into the world. A corner is {place, u, v, color}
        const uint32_t corner = corners + i * 24;
        for (uint32_t k = 0; k < 12; k += 4)
        {
            double sum = Single(cx * Real(toWorld + 4 + k));
            sum = Single(cz * Real(toWorld + 28 + k) + sum);
            sum = Single(cy * Real(toWorld + 16 + k) + sum);
            StoreFloat(corner + k, Single(sum + Real(toWorld + 40 + k)));
        }
        StoreFloat(corner + 12, u);
        Store32(corner + 20, packed);
        StoreFloat(corner + 16, v);
    }
    Store32(texture, kNone);
    Call(ctx, base, bitmap_get_image_texture, bitmap, uint32_t(Short(sprite)), texture, scratch, 0u);
    Call(ctx, base, device_choose_texture, 0u, texture);
    Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
    if (Load32(kSamplerSettings) != 2)
    {
        Store32(kSamplerSettings, 2);
        Call(ctx, base, texture_set_filter_mode, Load32(kDevice), 0u, 2u, 2u);
    }
    return Call(ctx, base, draw_corners_with_own_programs, corners);
})

// Looks after the three places where a player can type a name and a description for something: what is played now, one of the two kinds of
// saved settings, or a map. Asks the console to check that the texts are decent, waits for its answer, and then stores them. What isn't
// allowed gets a usual text instead, and the player is told.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8246E080, typed_names_update, {
    constexpr uint32_t kRequestSize = 2408;
    constexpr uint32_t kNothing = 0, kAsk = 1, kAsked = 2;  // how far a request is
    constexpr uint32_t kNameLength = 16, kTextLength = 128;
    // The numbers of the messages to the player, and of the usual texts
    GuestFrame frame(ctx, base, 61264);  // three large copies of what is changed
    const uint32_t texts = frame.Address(0), shortText = frame.Address(16), session = frame.Address(144);
    const uint32_t otherA = frame.Address(768), otherB = frame.Address(896), map = frame.Address(1024), wide = frame.Address(1568);
    const uint32_t saved = frame.Address(3616);
    const uint32_t mode = Call(ctx, base, network_session_get_mode), game = Call(ctx, base, game_state_get_for_reading);
    const auto Tell = [&](uint32_t message) { Call(ctx, base, player_message_show, kPlayerMessages, message, 0u, 0u, 255u, 0u, 1u); };
    // Reads one of the game's own texts into `wide`
    const auto ReadUsual = [&](uint32_t which) {
        Store16(wide, 0);
        const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get);
        const uint32_t list = globals != 0 ? Load32(globals + 28) : kNone;
        return list != kNone && True(Call(ctx, base, text_list_read, list, which, wide));
    };
    // From 16 bits for each letter to 8
    const auto Shorten = [&](uint32_t to, uint32_t from) { Call(ctx, base, string16_to_utf8, from, to, kTextLength); };

    for (uint32_t i = 0; i < 3; ++i)
    {
        // {how far, +4 the console's own data {.., +6 its state, .., +12 the name before, +524 the description before, +2064 the name is
        // decent, +2065 the description is}, .., +2120 the typed name, +2152 the typed description}
        const uint32_t request = kNamesWanted + i * kRequestSize, job = request + 4, name = request + 2120, text = request + 2152;
        const auto HasName = [&] { return Call(ctx, base, wide_text_get_length_16, name) != 0; };
        const auto HasText = [&] { return Call(ctx, base, wide_text_get_length_128, text) != 0; };
        const auto IsWaiting = [&] { return Short(job + 6) >= 1 && Short(job + 6) <= 3; };

        const auto StoreForSession = [&](bool nameIsGood, bool textIsGood) {
            const uint32_t from = game + 36, bits = session + 428;
            if (mode != 2 || from == 0)
                return;
            // Copy it, change the copy, and send that to everybody
            const auto MarkChanged = [&] { Store16(bits, Load16(bits) & ~1u); };
            Store32(session, 0);
            Call(ctx, base, memory_fill, session + 4, 0u, 608u);
            Call(ctx, base, memory_fill, session + 4, 0u, 608u);
            Call(ctx, base, game_rules_copy, session, from);
            bool isTold = false;
            if (nameIsGood)
            {
                MarkChanged();
                Call(ctx, base, record_set_wide_name, session + 4, name);
            }
            else
            {
                Tell(alerts::kNetworkStringFailedGameVariantName);
                isTold = true;
                if (ReadUsual(menu::kGameVariantNameInvalid))
                {
                    MarkChanged();
                    Call(ctx, base, record_set_wide_name, session + 4, wide);
                    nameIsGood = true;
                }
            }
            if (textIsGood)
                Shorten(shortText, text);
            else
            {
                if (!isTold)
                    Tell(alerts::kNetworkStringFailedGameVariantDescription);  // one message is enough
                if (ReadUsual(menu::kGameVariantDescriptionInvalid))
                {
                    Shorten(shortText, wide);
                    textIsGood = true;
                }
            }
            if (textIsGood)
            {
                MarkChanged();
                Call(ctx, base, record_set_description, session + 4, shortText);
            }
            if (nameIsGood || textIsGood)
                Call(ctx, base, lobby_choose_rules, session, 0u);
        };
        const auto StoreForSaved = [&](bool nameIsGood, bool textIsGood) {
            const uint32_t from = mode == 2 ? game + 920 : mode == 3 ? game + 58688 : 0;
            if (from == 0)
                return;
            Call(ctx, base, map_variant_construct, saved);
            Call(ctx, base, forge_map_copy_for_storing, from, saved);
            bool isTold = false;
            if (nameIsGood)
                Call(ctx, base, saved_thing_set_name, saved, name);
            else
            {
                Tell(alerts::kNetworkStringFailedMapVariantName);
                isTold = true;
                if (ReadUsual(menu::kMapVariantNameInvalid))
                {
                    Call(ctx, base, saved_thing_set_name, saved, wide);
                    nameIsGood = true;
                }
            }
            const auto SetText = [&](uint32_t scratch, uint32_t source) {
                Shorten(scratch, source);
                Call(ctx, base, memory_fill, saved + 40, 0u, kTextLength);
                Call(ctx, base, csstrncpy, saved + 40, scratch, kTextLength);
                Store8(saved + 297, 0);  // both ends of the text
                Store8(saved + 167, 0);
            };
            if (textIsGood)
                SetText(otherB, text);
            else
            {
                if (!isTold)
                    Tell(alerts::kNetworkStringFailedMapVariantDescription);
                if (ReadUsual(menu::kMapVariantDescriptionInvalid))
                {
                    SetText(otherA, wide);
                    textIsGood = true;
                }
            }
            if (nameIsGood || textIsGood)
                Call(ctx, base, lobby_choose_changed_map, saved, 0u);
        };
        const auto StoreForMap = [&](bool nameIsGood) {
            const uint32_t from = Call(ctx, base, active_session_get_film), mapName = map + 272;
            if (from == 0)
                return;
            Call(ctx, base, memory_copy, map, from, 536u);
            const auto SetName = [&](uint32_t source, uint32_t length) {
                Call(ctx, base, memory_fill, mapName, 0u, 256u);
                Call(ctx, base, ustrncpy, mapName, source, length);
            };
            if (nameIsGood)
                SetName(name, kNameLength);
            else
            {
                Tell(alerts::kNetworkStringFailedFilmName);
                if (ReadUsual(menu::kFilmNameInvalid))
                {
                    SetName(wide, kTextLength);
                    nameIsGood = true;
                }
            }
            if (nameIsGood)
                Call(ctx, base, lobby_choose_film, map, 0u);
        };

        uint32_t state = Load32(request);
        if (state == kAsked && !IsWaiting())
        {
            // The answer is there. If the player typed something else in the meantime, ask again
            const auto IsSame = [&](uint32_t typed, uint32_t before, uint32_t length) {
                return Call(ctx, base, game_wcsncmp, typed, before, length) == 0;
            };
            if ((HasName() && !IsSame(name, job + 12, kNameLength)) || (HasText() && !IsSame(text, job + 524, kTextLength)))
            {
                state = kAsk;
                Store32(request, state);
            }
            else
            {
                Store16(wide, 0);
                // What the player left empty is good
                const bool nameIsGood = !HasName() || Load8(job + 2064) != 0, textIsGood = !HasText() || Load8(job + 2065) != 0;
                if (i == 0)
                    StoreForSession(nameIsGood, textIsGood);
                else if (i == 1)
                    StoreForSaved(nameIsGood, textIsGood);
                else
                    StoreForMap(nameIsGood);
                Store32(request, kNothing);
                continue;
            }
        }
        if (state != kAsk || IsWaiting())
            continue;
        // Ask the console to check both texts
        Store32(texts, name);
        Store32(texts + 4, text);
        uint32_t waiter = Load32(kConsoleLanguage);
        if (waiter == kNone)
        {
            Call(ctx, base, XGetLanguage);
            waiter = Call(ctx, base, language_from_console);
            Store32(kConsoleLanguage, waiter);
        }
        const uint32_t started = Call(ctx, base, text_request_set, job, waiter, texts, 2u);
        if (True(Call(ctx, base, shared_places_add, started)))
            Store32(request, kAsked);
    }
    return ctx.r3.u32;
})
