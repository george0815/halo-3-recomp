// Marks on the screen that stay at its edge, a player's own marks, full-screen flashes, the saved game, and the point of a triangle that is
// nearest to another point.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "render/device_changes.h"
#include "replace.h"
#include "types/network_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820A86B0, players_note_none_is_new);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(82116558, matrix4x3_from_angles);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(82136F08, direction_limit_turn);
H3_GAME_FUNCTION(82141D58, code_read_and_compare);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214D118, device_choose_vertex_shader);
H3_GAME_FUNCTION(8214D4B8, device_choose_pixel_shader);
H3_GAME_FUNCTION(82167268, view_set_shape);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168C18, device_set_blend_operation);
H3_GAME_FUNCTION(82168C98, device_set_source_blend);
H3_GAME_FUNCTION(82168D18, device_set_destination_blend);
H3_GAME_FUNCTION(8216DC58, device_set_low_precision_blend_all);
H3_GAME_FUNCTION(8216EF90, render_target_get_scale);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(82185AC8, light_flares_any_active);
H3_GAME_FUNCTION(8218B848, camera_project_point);
H3_GAME_FUNCTION(8218B9C8, camera_get_angles_to_screen_place);
H3_GAME_FUNCTION(8218F648, draw_depth_corners);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(82196118, device_set_mixing);
H3_GAME_FUNCTION(82199F60, saved_state_fits_level);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(8219BB40, delayed_work_run_all);
H3_GAME_FUNCTION(8219BCB0, saved_game_make_code);
H3_GAME_FUNCTION(8219BDA0, saved_game_is_valid);
H3_GAME_FUNCTION(8219BE58, saved_game_prepare);
H3_GAME_FUNCTION(8219C018, saved_game_matches);
H3_GAME_FUNCTION(8219C0D0, saved_game_check_code);
H3_GAME_FUNCTION(8219F058, sha1_make);  // sha1(data, bytes, ..., digest out)
H3_GAME_FUNCTION(821A81B8, render_frame_time_update);
H3_GAME_FUNCTION(821A9C08, main_suspend_count_change);
H3_GAME_FUNCTION(821B8600, game_options_match);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(821D62A0, work_finish);
H3_GAME_FUNCTION(821D6468, saved_game_begin_writing);
H3_GAME_FUNCTION(821D65F0, saved_game_read);
H3_GAME_FUNCTION(821D67A0, game_memory_before_saving);
H3_GAME_FUNCTION(821D6890, game_state_change_tell_first);
H3_GAME_FUNCTION(821D6948, game_memory_before_loading);
H3_GAME_FUNCTION(821D6A58, game_state_loaded_tell_all);
H3_GAME_FUNCTION(821D6FE8, game_time_set_paused);
H3_GAME_FUNCTION(821E35B0, level_begin);
H3_GAME_FUNCTION(823A1298, random_bytes_make);
H3_GAME_FUNCTION(823A2890, network_leave_all_sessions);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);
H3_GAME_FUNCTION(8249BA60, display_get_anchor_matrix);
H3_GAME_FUNCTION(8249CEC8, visor_part_prepare);
H3_GAME_FUNCTION(8249D7A8, screen_make_grid);
H3_GAME_FUNCTION(8249ED78, visor_piece_draw);
H3_GAME_FUNCTION(8249F1B8, chud_draw_state_initialize);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::render;
    using namespace h3::native::vars;
    namespace life_cycle = h3::native::life_cycle;  // what the console is doing in the network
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


    // The saved game: two places for it {.., +2 (byte) is there one, +3 was there one, +4 how many, +8 which is the last, .., +16 the head
    // of each, 63896 bytes, .., +kSaveNow where the running game's own head is}
    constexpr uint32_t kHeadSize = 63896;
    constexpr uint32_t kSaveTime = 0x1F340, kSaveWish = 0x1F344, kSaveMemory = 0x1F348, kAskedTime = 0x1F35C, kSaveNow = 0x1F360;
    // Inside of a head: a code of 20 bytes that says whether it was damaged
    constexpr uint32_t kCode = 63872, kCodeSize = 20, kMemorySize = 0x7E0000;
    constexpr uint32_t kNoCode = 0xBBBBBBBB;
    // How it is stored {.., +12 the game's memory, .., +20 its size, +24 1: only in memory, +28 the copy, +32 its size, +36 (byte) is the
    // copy ready, .., +40 one byte for each place: is it ready, .., +56 what runs in the background}
    constexpr uint32_t kInMemory = 1;

    // Is a game running that can be saved? (the third byte is far behind the first two)
    bool GameRuns(const PPCContext& ctx)
    {
        const uint32_t game = TlsSlot(ctx, kGame);
        return game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    }

    // Where a point of the whole display is in the part of one player, as the game's own pictures count it
    double MovedBack(double value, double corner, uint32_t axis)
    {
        const double moved = Single(Single(value - corner) - Real(kPictureMoveX + axis * 4));
        return Single(moved / Real(kPictureZoomX + axis * 4));
    }
}

// Works out where on the screen the mark for a place in the level is. If the place can't be seen, the mark stays at the edge.
//   In:  r3 the mark {(byte) is it used, +4 the place, +16 where that is on the screen, +24 the same as the display counts it, +32 how far
//        outside it is, +36 (byte) 1: behind the camera, +40 passed on}; f1 how large the part of the screen for marks is, 0 to 1; or 0:
//        the whole one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218CB60, screen_mark_find_place, {
    constexpr uint32_t kEdgeSize = 108, kAngle = 0x82000B48;  // 75 degrees
    const uint32_t mark = ctx.r3.u32;
    const double limit = ctx.f1.f64;
    if (Load8(mark) == 0)
        return mark;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t onScreen = frame.Address(0), borders = frame.Address(8), way = frame.Address(16), turned = frame.Address(32);
    const uint32_t place = mark + 16, asDisplay = mark + 24, outside = mark + 32;
    const uint32_t view = Load32(kViewNow), camera = view + 4, forward = view + 16, matrix = view + 140;
    const double zero = Real(kZero), one = Real(kOne);
    const int32_t edges = int32_t(Load32(view + 10688));
    const double x = Single(Real(mark + 4) - Real(camera)), y = Single(Real(mark + 8) - Real(camera + 4));
    const double z = Single(Real(mark + 12) - Real(camera + 8));
    StoreFloat(way, x);
    StoreFloat(way + 4, y);
    StoreFloat(way + 8, z);
    // Turn it as the camera is turned. Nothing may be nearer than the camera can see
    ctx.f1.f64 = Real(kAngle);  // (takes the place of r6)
    Call(ctx, base, direction_limit_turn, way, forward, edges == -1 ? 0 : TlsSlot(ctx, tls::kPlayerControlGlobals) + uint32_t(edges + 9) * kEdgeSize,
        ctx.r6.u32, turned, mark + 40);
    Call(ctx, base, matrix4x3_transform_vector, matrix, turned, way);
    if (Real(way + 8) > Real(view + 96))
        StoreFloat(way + 8, Real(view + 96));
    double ahead = Single(Real(forward + 4) * y);
    ahead = Single(Real(forward + 8) * z + ahead);
    ahead = Single(Real(forward) * x + ahead);
    const bool isBehind = ahead < zero;
    StoreFloat(onScreen + 4, zero);
    StoreFloat(onScreen, zero);
    Store8(mark + 36, isBehind ? 1 : 0);
    Copy(borders, view + 52, 8);  // {top, left, bottom, right}, 16 bits each

    const auto Find = [&] { return True(Call(ctx, base, camera_project_point, camera, matrix, borders, way, onScreen)); };
    if (limit > zero)
    {
        // How far is it from the middle? 1 is the edge
        const int32_t top = Short(borders), left = Short(borders + 2);
        const double halfWide = Single(double((Short(borders + 6) - left) / 2)), halfHigh = Single(double((Short(borders + 4) - top) / 2));
        Find();
        StoreFloat(onScreen, MovedBack(Real(onScreen), Single(double(left)), 0));
        StoreFloat(onScreen + 4, MovedBack(Real(onScreen + 4), Single(double(top)), 1));
        const double fromMiddleX = Single(Real(onScreen) - halfWide), fromMiddleY = Single(Real(onScreen + 4) - halfHigh);
        const double shareX = Single(fromMiddleX / halfWide), shareY = Single(fromMiddleY / halfHigh);
        const double distance = Single(std::sqrt(Single(shareX * shareX + Single(shareY * shareY))));
        if (!(distance > limit) && !isBehind)
            StoreFloat(outside, zero);
        else
        {
            // Outside: bring it back to the edge
            const double tooFar = Single(distance - limit), least = Real(kAlmostNothing);
            StoreFloat(outside, tooFar > least ? tooFar : least);
            StoreFloat(onScreen, fromMiddleX);
            StoreFloat(onScreen + 4, fromMiddleY);
            if (distance > zero)
            {
                const double share = Single(limit / distance);
                StoreFloat(onScreen, Single(halfWide + Single(share * fromMiddleX)));
                StoreFloat(onScreen + 4, Single(halfHigh + Single(share * fromMiddleY)));
            }
            else
                StoreFloat(outside, zero);
        }
    }
    else
    {
        StoreFloat(outside, !isBehind && Find() ? zero : one);
        const double left = Single(double(Short(borders + 2))), top = Single(double(Short(borders)));
        StoreFloat(onScreen, MovedBack(Real(onScreen), left, 0));
        StoreFloat(onScreen + 4, MovedBack(Real(onScreen + 4), top, 1));
    }
    Copy(place, onScreen, 8);

    // The same in points of the display. There 0 is at the bottom
    if (!(Real(kDisplayNow + 136) > zero) || !(Real(kDisplayNow + 140) > zero))
    {
        Copy(asDisplay, onScreen, 8);
        return ctx.r3.u32;
    }
    const uint32_t screen = frame.Address(64);
    Call(ctx, base, view_set_shape, screen);
    Call(ctx, base, camera_get_angles_to_screen_place, screen, place, asDisplay, asDisplay + 4);
    const double fromTop = Single(one - Real(asDisplay + 4));
    StoreFloat(asDisplay, Single(Real(asDisplay) * Real(kDisplayNow + 136)));
    StoreFloat(asDisplay + 4, Single(fromTop * Real(kDisplayNow + 140)));
    return ctx.r3.u32;
})

// Draws what lies over a player's picture while others are marked: the arrow that shows where the player looks, once for each of the last
// four marks, and the frame around the picture.
//   In:  r3 the marks {.., 4 of 112 bytes: +56 until when, +100 how far turned, +108 how strong}; r4 whose
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218DE28, player_marks_draw, {
    constexpr uint32_t kAimSize = 968;
    constexpr uint32_t kForward = 0x8203AACC, kLeft = 0x8203AAD8, kUp = 0x8203AAE4;                            // three directions
    constexpr uint32_t kArrowLeft = 0x82058B00, kArrowSize = 0x8202A318, kArrowPlace = 0x8202A1A4;             // -40; 40; 4
    constexpr uint32_t kFrameStart = 0x82058AFC, kFrameMore = 0x82000B88, kMinusOne = 0x82032938;              // -200; 200; -1
    constexpr uint32_t kMarkCount = 4, kMarkSize = 112, kAllColors = 15, kGlowing = 5, kFrameTexture = 25;
    const uint32_t marks = ctx.r3.u32, user = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 13232);
    if (!True(Call(ctx, base, light_flares_any_active, marks, user)) || Load8(kDrawsScreenFlashes) == 0)
        return ctx.r3.u32;
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    // Which pictures to use is said in the tag for the display, for each way of sharing the screen (520 bytes)
    const uint32_t layer = Load32(Load32(kDisplaySettings) + 4) + Call(ctx, base, output_user_find_state_entry, user) * 520;
    const uint32_t point = frame.Address(0), box = frame.Address(16), shape = frame.Address(32), matrix = frame.Address(48);
    // Something to draw {middle, +8 turned, +12 scale, +20 .., +44 picture, +48 which kind, +52 its borders}
    const auto SetPiece = [&](uint32_t piece, double x, double y) {
        StoreFloat(piece + 8, zero);
        StoreFloat(piece + 12, one);
        StoreFloat(piece + 16, one);
        for (uint32_t i = 20; i < 44; i += 4)
            StoreFloat(piece + i, zero);
        StoreFloat(piece, x);
        StoreFloat(piece + 4, y);
    };
    const auto SetBorders = [&](uint32_t from, uint32_t inTexture, uint32_t piece) {
        ctx.f1.f64 = one;  // (these take the places of r7 and r8)
        ctx.f2.f64 = one;
        Call(ctx, base, screen_make_grid, from, from, inTexture, piece, ctx.r7.u32, ctx.r8.u32, 0u);
    };
    // The arrow
    if (Load32(layer + 264) != kNone)
    {
        const uint32_t piece = frame.Address(576), printer = frame.Address(144), screen = frame.Address(304);
        const uint32_t color = printer + 24, strengthAt = printer + 132, texture = piece + 44;
        Store32(texture, kNone);
        Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), kAllColors);
        Call(ctx, base, chud_draw_state_initialize, printer, 0u);
        const uint32_t view = Load32(kViewNow), borders = view + 52;
        // Where on the screen is the point that the player looks at?
        Call(ctx, base, output_user_find_state_entry, user);
        StoreFloat(point, zero);
        StoreFloat(point + 8, Real(kMinusOne));
        StoreFloat(point + 4, -Real(TlsSlot(ctx, tls::kObservers) + user * kAimSize + 372));
        Call(ctx, base, camera_project_point, view + 4, view + 140, borders, point, box);
        double x = Real(box), y = Real(box + 4);
        if (Load8(view + 120) != 0)
        {
            // The picture is only a part of a larger one
            const double scaleX = Real(view + 132), scaleY = Real(view + 136);
            const double wide = Single(double(Short(borders + 6) - Short(borders + 2)));
            const double high = Single(double(Short(borders + 4) - Short(borders)));
            const double shareX = Single(Real(view + 124) / scaleX), shareY = Single(Single(Real(view + 128) / scaleY) + one);
            const double left = -Single(shareX * half - half), top = Single(shareY * half);
            x = Single(-Single(left * wide - x) * scaleX + Single(wide * half));
            y = Single(-Single(top * high - y) * scaleY + Single(high * half));
        }
        // Counted from the corner of this player's part, and then as the curved display shows it
        StoreFloat(point + 4, Single(y - Single(double(Short(borders)))));
        StoreFloat(point, Single(x - Single(double(Short(borders + 2)))));
        Call(ctx, base, view_set_shape, screen);
        Call(ctx, base, camera_get_angles_to_screen_place, screen, point, box, shape);
        const double fromTop = Single(one - Real(shape));
        StoreFloat(point, Single(Real(box) * Real(kDisplayNow + 136)));
        StoreFloat(point + 8, zero);
        StoreFloat(point + 4, Single(fromTop * Real(kDisplayNow + 140)));

        // The arrow is a picture of 40 points above that place
        StoreFloat(box, Real(kArrowLeft));
        StoreFloat(box + 4, Real(kArrowSize));
        StoreFloat(box + 12, Real(kArrowSize));
        StoreFloat(box + 8, zero);
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(shape + i, (i & 4) != 0 ? one : zero);
        StoreFloat(matrix, one);
        Copy(matrix + 4, kForward, 12);
        Copy(matrix + 16, kLeft, 12);
        Copy(matrix + 28, kUp, 12);
        Copy(matrix + 40, point, 12);
        SetBorders(box, shape, piece);
        const double left = Real(piece + 52), top = Real(piece + 60);
        Store32(texture, kNone);
        SetPiece(piece, Single(Single(Real(piece + 56) - left) * half + left),
                 Single(Single(Real(piece + 64) - top) * Real(kArrowPlace) + top));
        if (const uint32_t bitmap = Load32(layer + 264); bitmap != kNone)
        {
            Call(ctx, base, bitmap_get_image_texture, bitmap, 0u, texture, box, 0u);
            Store32(piece + 48, 3);
        }
        const double strength = Real(strengthAt);
        // Red, once for each mark that isn't over yet
        StoreFloat(color, one);
        StoreFloat(color + 4, zero);
        StoreFloat(color + 8, zero);
        StoreFloat(color + 12, one);
        for (uint32_t i = 0; i < kMarkCount; ++i)
        {
            const uint32_t mark = marks + i * kMarkSize;
            if (int32_t(Load32(mark + 56)) <= int32_t(Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12)) || !(Real(mark + 108) > zero))
                continue;
            StoreFloat(piece + 32, Real(mark + 100));
            StoreFloat(strengthAt, Single(Real(mark + 108) * strength));
            if (True(Call(ctx, base, visor_part_prepare, printer, 0u)))
                Call(ctx, base, visor_piece_draw, piece, matrix, 0u, 0u);
        }
    }

    // The frame: a picture that is larger than the screen
    const uint32_t piece = frame.Address(6816), printer = frame.Address(416), texture = piece + 44;
    Store32(texture, kNone);
    Call(ctx, base, chud_draw_state_initialize, printer, 23u);
    Call(ctx, base, display_get_anchor_matrix, user, 0u, 0u, matrix);
    const uint32_t display = Load32(kDisplaySettings);
    const double scale = Real(display + 148) < one ? one : Real(display + 148);
    StoreFloat(point, Real(kFrameStart));
    StoreFloat(point + 8, Real(kFrameStart));
    StoreFloat(point + 12, Single(Real(kDisplayNow + 140) + Real(kFrameMore)));
    StoreFloat(point + 4, Single(Real(kDisplayNow + 136) + Real(kFrameMore)));
    const double smaller = Single(1.0 / scale);
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(box + i, Single(Real(point + i) * smaller));
    SetBorders(point, box, piece);
    Store32(texture, kNone);
    SetPiece(piece, zero, zero);
    uint32_t bitmap = Load32(Load32(display + 4) + Call(ctx, base, output_user_find_state_entry, user) * 520 + 232);
    if (bitmap == kNone)
        bitmap = Load32(display + 144);
    if (bitmap != kNone)
    {
        Call(ctx, base, bitmap_get_image_texture, bitmap, 0u, texture, box, 0u);
        Store32(piece + 48, 0);
    }
    // It glows: its colors are added to what is there
    if (Load32(kBlendWay) != kGlowing)
    {
        const uint32_t device = Load32(kDevice);
        Store32(kBlendWay, kGlowing);
        Call(ctx, base, device_set_blend_enable, device, 1u);
        Call(ctx, base, device_set_blend_operation, device, 0u);
        Call(ctx, base, device_set_source_blend, device, 1u);
        Call(ctx, base, device_set_destination_blend, device, 7u);
    }
    Call(ctx, base, device_set_low_precision_blend_all);
    if (True(Call(ctx, base, visor_part_prepare, printer, 0u)))
    {
        // What the display shows is its second picture
        Call(ctx, base, texture_choose_surface, 1u, kFrameTexture);
        Call(ctx, base, device_set_texture_clamp, 1u, 3u, 3u, 3u);
        Call(ctx, base, visor_piece_draw, piece, matrix, 0u, 0u);
    }
    return ctx.r3.u32;
})

// Draws a picture over a part of the screen, with one or two textures.
//   In:  r3 what to draw {.., +8 the texture, +12 the second one, or 0, .., +20 and +21 (bytes) 1: they repeat, .., +144 how colors are
//        mixed, +146 (byte) 1: no soft edges, +148 which shader, or -1}; r4 the four corners {place x and y, .., 20 bytes
//        each}, are changed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821902A0, screen_picture_draw, {
    constexpr uint32_t kMinusTwo = 0x82000ABC, kTwo = 0x820242D8;
    constexpr uint32_t kUsualShader = 2, kShaderSize = 32, kCorners = 4, kCornerSize = 20;
    const uint32_t picture = ctx.r3.u32, corners = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const auto DataOrNone = [](uint32_t tag) { return tag == kNone ? 0 : TagData(tag); };
    const uint32_t usual = DataOrNone(Load32(Load32(kGameGlobalsTag) + 1272)), which = Load32(picture + 148);
    const uint32_t shaders = Load32(usual + 60) + (which == kNone ? kUsualShader : which) * kShaderSize;
    const uint32_t vertexShader = DataOrNone(Load32(shaders + 12)), pixelShader = DataOrNone(Load32(shaders + 28));
    const auto IsThere = [](uint32_t texture) { return texture != 0 && texture != kNone; };
    // Which programs of the chip: from the list in the tag for the whole game
    if (pixelShader == 0 || vertexShader == 0 || !IsThere(Load32(picture + 8)))
        return vertexShader;
    Call(ctx, base, device_choose_vertex_shader, vertexShader, 7u, 0u, 0u);
    Call(ctx, base, device_choose_pixel_shader, pixelShader, 0u);
    // Both textures, with their settings
    const auto SetTexture = [&](uint32_t slot) {
        const uint32_t texture = frame.Address(0);
        Store32(texture, Load32(picture + 8 + slot * 4));
        Call(ctx, base, device_choose_texture, slot, texture);
        const uint32_t ends = Load8(picture + 20 + slot) == 0 ? 1 : 0;
        Call(ctx, base, device_set_texture_clamp, slot, ends, ends, ends);
        // (2: soft edges between the points of the picture, 1: none)
        const uint32_t filter = Load8(picture + 146) == 0 ? 2 : 1, settings = kSamplerSettings + slot * 4;
        if (Load32(settings) != filter)
        {
            Store32(settings, filter);
            Call(ctx, base, texture_set_filter_mode, Load32(kDevice), slot, filter, filter);
        }
    };
    SetTexture(0);
    if (IsThere(Load32(picture + 12)))
        SetTexture(1);
    // The color: white, as bright as the picture is stored
    const double one = Real(kOne);
    Call(ctx, base, render_target_get_scale, 0u);
    const double bright = ctx.f1.f64;
    const uint32_t device = Load32(kDevice);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(device + 6048 + i, one);
    StoreFloat(device + 6060, bright);
    Store64(device + 8, Load64(device + 8) | uint64_t(1) << 63);
    // How it is mixed with what is there
    if (const uint32_t way = uint32_t(Short(picture + 144)); way != Load32(kBlendWay))
    {
        Store32(kBlendWay, way);
        Call(ctx, base, device_set_mixing, Load32(kDevice), way);
    }

    // The corners: from points to the chip's own way of counting, -1 to 1 and upwards
    int32_t top = 0, left = 0, bottom = 0, right = 0;
    if (const uint32_t view = Load32(kViewNow); view != 0)
    {
        top = Short(view + 52);
        left = Short(view + 54);
        bottom = Short(view + 56);
        right = Short(view + 58);
    }
    else
    {
        right = int16_t(Load32(kScreenWidth));
        bottom = int16_t(Load32(kScreenWidth + 4));
    }
    const double perPointX = Single(one / Single(double(right - left))), perPointY = Single(one / Single(double(bottom - top)));
    const double two = Real(kTwo), half = Real(kHalf);
    const double moveX = Single(Single(Single(double(left)) * perPointX) * Real(kMinusTwo));
    const double moveY = Single(Single(Single(double(top)) * perPointY) * two);
    const double scaleX = Single(perPointX * two), scaleY = Single(perPointY * two);
    // (Up is positive for the chip, so y is turned around)
    for (uint32_t i = kCorners; i-- > 0;)
    {
        const uint32_t corner = corners + i * kCornerSize;
        const double x = Single(Single(Real(corner) * Real(kPictureZoomX) + Real(kPictureMoveX)) - half);
        const double y = Single(Single(Real(kPictureZoomX + 4) * Real(corner + 4) + Real(kPictureMoveX + 4)) - half);
        StoreFloat(corner, Single(Single(x * scaleX - one) + moveX));
        StoreFloat(corner + 4, Single(moveY - Single(y * scaleY - one)));
    }
    return Call(ctx, base, draw_depth_corners, corners);
})

// Empties the description of a game: its options, its kind and its sixteen players.
//   In:  r3 the description
//   Out: r3 the same
// (name unconfirmed)
H3_REPLACE_INT(8219A840, game_description_clear, {
    constexpr uint32_t kKind = 552, kKindSize = 608, kMap = 1168, kPlayers = 58768, kPlayerSize = 296, kPlayerCount = 16;
    const uint32_t description = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const auto Clear = [&](uint32_t at, uint32_t size) { Call(ctx, base, memory_fill, at, 0u, size); };
    // No kind of game, no rules
    Store32(description + kKind, 0);
    Clear(description + kKind + 4, kKindSize);
    Clear(description + kKind + 4, kKindSize);  // (the original does this twice)
    // No changed map
    Call(ctx, base, map_variant_construct, description + kMap);
    // The players: how they look, what they chose, and no controller (+256, +260)
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        const uint32_t player = description + kPlayers + i * kPlayerSize;
        Clear(player + 24, 200);
        Clear(player + 224, 72);
        Store32(player + 260, kNone);
        Store32(player + 256, kNone);
    }
    return description;
})

// Saves the game: the head, and all of its memory, either in the background or only as a copy in memory.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8219B310, game_save_now, {
    constexpr uint32_t kWhy = 512;  // a bit for those who must know about it
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, main_suspend_count_change, 1u);
    // Take the other place, so that the last saved game stays until this one is ready
    const int32_t next = int32_t(Load32(kSavedGames + 8) + 1), count = int32_t(Load32(kSavedGames + 4));
    Store16(kSavedGames + kSaveWish, 0);
    Store32(kSavedGames + kSaveTime, Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    Store8(kSavedGames + 3, Load8(kSavedGames + 2));
    Store32(kSavedGames + 8, uint32_t(count != 0 ? next % count : next));
    Call(ctx, base, game_memory_before_saving, kWhy);
    // To the disk, in the background
    if (Load32(kStateMemoryIsThere + 24) == kInMemory)
    {
        // Only as a copy. While it isn't complete it doesn't count (+36)
        Store8(kStateMemoryIsThere + 36, 0);
        Call(ctx, base, memory_copy, Load32(kStateMemoryIsThere + 28), Load32(kStateMemoryIsThere + 12), Load32(kStateMemoryIsThere + 20));
        Store32(kStateMemoryIsThere + 32, Load32(kStateMemoryIsThere + 20));
        Call(ctx, base, saved_game_make_code, 0u, Load32(kStateMemoryIsThere + 28));
        Store8(kStateMemoryIsThere + 36, 1);
    }
    else
        Call(ctx, base, saved_game_begin_writing, Load32(kSavedGames + 8));
    Call(ctx, base, game_state_change_tell_first, kWhy);
    // The head of the running game goes to the new place; from now on there is a saved game
    const uint32_t head = Load32(kSavedGames + kSaveNow), to = kSavedGames + 16 + Load32(kSavedGames + 8) * kHeadSize;
    Store8(kSavedGames + 2, 1);
    Call(ctx, base, memory_copy, to, head, kHeadSize);
    // That took time, which doesn't count for the picture
    Call(ctx, base, render_frame_time_update);
    Call(ctx, base, players_note_none_is_new);
    return Call(ctx, base, main_suspend_count_change, 0u);
})

// Goes back to the last saved game.
//   In:  r3 bits: 1 and 2 what is to be kept as it is
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8219B518, game_load_saved, {
    const uint32_t options = ctx.r3.u32;
    GuestFrame frame(ctx, base, 63952);
    const uint32_t head = frame.Address(0);
    // Is there a saved game that is complete?
    const auto IsReady = [&] {
        if (Load8(kSavedGames + 2) == 0)
            return false;
        const uint32_t which = Load32(kSavedGames + 8);
        if (Load32(kStateMemoryIsThere + 24) == kInMemory)
            return Load8(kStateMemoryIsThere + 36) != 0;
        if (const uint32_t work = Load32(kStateMemoryIsThere + 56); work != 0)
            Call(ctx, base, work_finish, work);  // wait until it is written
        return Load8(kStateMemoryIsThere + 40 + which) != 0;
    };
    const auto IsSameGame = [&] { return True(Call(ctx, base, saved_game_matches, Load32(kSavedGames + kSaveNow), head)); };
    const auto Load = [&] {
        if (!IsReady())
            return false;
        // Look at the head first: is it in order, and does it belong to this game and this level?
        Call(ctx, base, game_description_clear, frame.Address(304));
        Call(ctx, base, memory_copy, head, kSavedGames + 16 + Load32(kSavedGames + 8) * kHeadSize, kHeadSize);
        if (!True(Call(ctx, base, saved_game_is_valid, head)) || !True(Call(ctx, base, saved_game_prepare, head, 1u, 0u, 0u))
            || !IsSameGame()) return false;
        const uint32_t kept = (options << 4 & 16) | ((options & 2) != 0 ? 32 : 0);
        // Then the memory itself, from the disk or from the copy
        if (Load32(kStateMemoryIsThere + 24) != kInMemory)
        {
            if (!True(Call(ctx, base, saved_game_read, Load32(kSavedGames + 8), kept)))
                return false;
        }
        else
        {
            if (Load8(kStateMemoryIsThere + 36) == 0 || !True(Call(ctx, base, saved_game_check_code, Load32(kStateMemoryIsThere + 28), 0u)))
            {
                ctx.r3.u64 = 0;
                return false;
            }
            Call(ctx, base, game_memory_before_loading, kept);
            Call(ctx, base, memory_copy, Load32(kStateMemoryIsThere + 12), Load32(kStateMemoryIsThere + 28),
                Load32(kStateMemoryIsThere + 20));
            Call(ctx, base, delayed_work_run_all);
            Call(ctx, base, game_state_loaded_tell_all, kept);
            ctx.r3.u64 = 1;
        }
        // It must still be the same game afterwards
        if (!IsSameGame())
            return false;
        Call(ctx, base, players_note_none_is_new);
        // What changes among the players by this isn't announced
        if (GameRuns(ctx))
            Store8(Load32(kSimulation + 24) + 5109, 1);
        return true;
    };
    // It didn't work: begin the level again
    if (!Load())
    {
        Store8(kMainRequests + 71, 1);
        Store8(kMainRequests + 72, 0);
    }
    return ctx.r3.u32;
})

// Works out the code that later shows whether a saved game was damaged, and stores it in the head.
//   In:  r3 (byte) 1: only store a mark that there is no code; r4 the copy of the game's memory, or 0: the running game's
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8219BCB0, saved_game_make_code, {
    const uint32_t copy = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t memory = copy != 0 ? copy : Load32(kSavedGames + kSaveMemory), head = copy != 0 ? copy : Load32(kSavedGames + kSaveNow);
    const uint32_t code = head + kCode, made = frame.Address(0);
    if (True(ctx.r3.u32))
    {
        for (uint32_t i = 0; i < kCodeSize; i += 4)
            Store32(code + i, kNoCode);
        return ctx.r3.u32;
    }
    Call(ctx, base, random_bytes_make, kCodeSize, code - kCodeSize);  // random bytes, so that no two codes are the same
    for (uint32_t i = 0; i < kCodeSize; i += 4)
        Store32(code + i, 0);
    // The code itself lies in the memory that is counted, so it is 0 while that is done
    if (True(Call(ctx, base, sha1_make, memory, kMemorySize, 1u, made)))
        Call(ctx, base, memory_copy, code, made, kCodeSize);
    return ctx.r3.u32;
})

// Is a saved game for the game and the level that are running, or can they be loaded for it?
//   In:  r3 the head; r4 (byte) 0: tell the film recorder first; r5 (byte) 1: load the level if it is another one; r6 where to note that,
//        or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8219BE58, saved_game_prepare, {
    constexpr uint32_t kOptions = 304, kParts = 63808;
    const uint32_t head = ctx.r3.u32, mayLoad = ctx.r5.u32, noteAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    // It was chosen in the menu: leave all other consoles, and tell the film recorder
    if (!True(ctx.r4.u32))
    {
        if (Load32(kLifeCycle + life_cycle::kState) == life_cycle::kInGame)
            Store8(kLifeCycle + 39368, Load8(kLifeCycle + 39368) | 2);
        Call(ctx, base, network_leave_all_sessions);
    }
    // Some options needn't be the same
    Store8(head + kOptions + 4, 1);
    Store16(head + kOptions + 304, 0);
    Store8(Load32(kSavedGames + kSaveNow) + kOptions + 4, 1);
    // Is it the level that is running? If not, begin that one
    bool isLoaded = GameRuns(ctx) && True(Call(ctx, base, game_options_match, TlsSlot(ctx, kGame) + 16, head + kOptions));
    if (!isLoaded && True(mayLoad))
    {
        if (noteAt != 0)
            Store8(noteAt, 1);
        isLoaded = True(Call(ctx, base, level_begin, head + kOptions));
    }
    // Which parts of the level are loaded must be the same, too
    if (!isLoaded || !True(Call(ctx, base, saved_state_fits_level, head + kParts)))
        return 0;
    // The running game's head says from now on which parts are loaded
    const uint32_t parts = Load32(kSavedGames + kSaveNow) + kParts;
    Store32(parts, 1);
    Store32(parts + 4, Load32(kZoneSet));
    Store32(parts + 12, Load32(kActiveParts));
    Store32(parts + 8, Load32(kActiveParts + 8));
    Store32(parts + 16, Load32(kActiveParts + 4));
    Store32(parts + 20, Load32(kActiveParts + 12));
    Store32(parts + 24, Load32(kActiveParts + 16));
    return 1;
})

// Was a saved game damaged? Works out its code again and compares it with the stored one.
//   In:  r3 the copy of the game's memory, or 0: the running game's; r4 (byte) 1: it is in order without a code, too
//   Out: r3 = 1 if it is in order
// (name unconfirmed)
H3_REPLACE_INT(8219C0D0, saved_game_check_code, {
    const uint32_t copy = ctx.r3.u32, mayHaveNone = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    Call(ctx, base, system_milliseconds);
    const uint32_t memory = copy != 0 ? copy : Load32(kSavedGames + kSaveMemory), head = copy != 0 ? copy : Load32(kSavedGames + kSaveNow);
    const uint32_t code = head + kCode, stored = frame.Address(0), made = frame.Address(32);
    uint32_t result = 0;
    // All words have the mark "there is no code"?
    if (True(mayHaveNone))
    {
        result = 1;
        for (uint32_t i = 0; i < kCodeSize; i += 4)
            if (Load32(code + i) != kNoCode)
                result = 0;
    }
    if (result == 0)
    {
        // The code itself was 0 when it was made, so it has to be 0 now
        Call(ctx, base, memory_copy, stored, code, kCodeSize);
        for (uint32_t i = 0; i < kCodeSize; i += 4)
            Store32(code + i, 0);
        result = Call(ctx, base, code_read_and_compare, memory, kMemorySize, 1u, stored, made);
        Call(ctx, base, memory_copy, code, stored, kCodeSize);
    }
    if (True(result))
        Call(ctx, base, system_milliseconds);
    else if (copy == 0)
        Call(ctx, base, game_stop_for_bad_disc);  // the running game itself is damaged: stop
    return result;
})

// Asks for the game to be saved, and notes when that was.
//   In:  nothing
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8219C210, game_ask_to_save, {
    constexpr uint32_t kReason = 2;
    Store32(kSavedGames + kAskedTime, Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    return Call(ctx, base, game_time_set_paused, 0u, kReason);
})

// Makes two directions out of two angles: forward and up.
//   In:  r3 where to put forward; r4 where to put up; r5 the angles: around, and up or down
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8219D360, angles_to_directions, {
    const uint32_t forward = ctx.r3.u32, up = ctx.r4.u32, angles = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t matrix = frame.Address(0);  // {scale, +4 forward, +16 left, +28 up, ..}
    ctx.f1.f64 = Real(angles);
    ctx.f2.f64 = Real(angles + 4);
    ctx.f3.f64 = Real(kZero);  // not tilted
    Call(ctx, base, matrix4x3_from_angles, matrix);
    const uint32_t words[] = {Load32(matrix + 4), Load32(matrix + 8), Load32(matrix + 12), Load32(matrix + 28), Load32(matrix + 32),
                              Load32(matrix + 36)};
    for (uint32_t i = 0; i < 3; ++i)
        Store32(forward + i * 4, words[i]);
    for (uint32_t i = 0; i < 3; ++i)
        Store32(up + i * 4, words[3 + i]);
    return ctx.r3.u32;
})

// How far is a point from a triangle? Finds the nearest point of the triangle: inside of it, on an edge, or a corner.
//   In:  r3 the point; r4 the triangle, three points; r5 where to put the nearest point, or 0
//   Out: f1 the distance
// (name unconfirmed)
H3_REPLACE_FLOAT(8219D880, triangle_get_distance, {
    constexpr uint32_t kTiny = 0x8202989C, kTwo = 0x820242D8;  // 0.000001
    const uint32_t point = ctx.r3.u32, a = ctx.r4.u32, b = a + 12, c = a + 24, out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne), tiny = Real(kTiny);
    struct Vector
    {
        double x, y, z;
    };
    const auto Load = [](uint32_t at) { return Vector{Real(at), Real(at + 4), Real(at + 8)}; };
    const auto Minus = [](const Vector& u, const Vector& v) {
        return Vector{Single(u.x - v.x), Single(u.y - v.y), Single(u.z - v.z)};
    };
    const auto Dot = [](const Vector& u, const Vector& v) {
        return Single(u.x * v.x + Single(u.z * v.z + Single(u.y * v.y)));
    };
    const Vector from = Load(point), corner = Load(a);
    const Vector first = Minus(Load(b), corner), second = Minus(Load(c), corner), away = Minus(corner, from);  // the two edges at a
    const double firstSquare = Dot(first, first), both = Dot(second, first), secondSquare = Dot(second, second);
    const double alongFirst = Dot(away, first), alongSecond = Dot(away, second);
    // Every point of the triangle's plane is a + first * s + second * t. These are s and t of the nearest one, times `area`
    const double area = Single(secondSquare * firstSquare - Single(both * both));
    const double s = Single(alongSecond * both - Single(alongFirst * secondSquare));
    const double t = Single(alongFirst * both - Single(alongSecond * firstSquare));

    const auto OnEdge = [&](const Vector& edge, double along, double square) {
        const double share = square > tiny ? -Single(along / square) : zero;
        return Vector{Single(edge.x * share + corner.x), Single(edge.y * share + corner.y), Single(edge.z * share + corner.z)};
    };
    const auto Mix = [&](double u, double v) {
        const auto One = [&](double alongU, double alongV, double start) {
            return Single(Single(alongU * u + Single(alongV * v)) + start);
        };
        return Vector{One(first.x, second.x, corner.x), One(first.y, second.y, corner.y), One(first.z, second.z, corner.z)};
    };
    const auto OnFirst = [&] { return OnEdge(first, alongFirst, firstSquare); };
    const auto OnSecond = [&] { return OnEdge(second, alongSecond, secondSquare); };
    // On the edge from b to c: how far from one of them, as a part of its length
    const double edgeSquare = Single(-Single(both * Real(kTwo) - firstSquare) + secondSquare);
    const auto FromSecondCorner = [&](double part) {
        if (!(part < edgeSquare) || edgeSquare < tiny)
            return Load(b);
        const double u = Single(part / edgeSquare);
        return Mix(u, Single(one - u));
    };
    const auto FromFirstCorner = [&](double part) {
        if (!(part < edgeSquare) || edgeSquare < tiny)
            return Load(c);
        const double v = Single(part / edgeSquare);
        return Mix(Single(one - v), v);
    };

    // Seven cases: inside, beyond one of the three edges, or beyond one of the corners
    const auto Nearest = [&] {
        // On this side of the edge from b to c: inside, or beyond the first or the second edge, or at corner a
        if (!(Single(t + s) > area))
        {
            const bool beyondSecond = s < zero, beyondFirst = t < zero;
            if (!beyondSecond && !beyondFirst)
            {
                const double scale = std::fabs(area) > tiny ? Single(one / area) : zero;
                return Mix(Single(scale * s), Single(scale * t));
            }
            if (beyondFirst && alongFirst < zero)
                return -alongFirst < firstSquare ? OnFirst() : Load(b);
            if (!beyondSecond || !(alongSecond < zero))
                return Load(a);
            return -alongSecond < secondSquare ? OnSecond() : Load(c);
        }
        // Beyond the edge from b to c and the second edge: near corner c
        if (s < zero)
        {
            const double atFirst = Single(alongFirst + both), atSecond = Single(alongSecond + secondSquare);
            if (atSecond > atFirst)
                return FromSecondCorner(Single(atSecond - atFirst));
            if (!(atSecond > zero))
                return Load(c);
            return alongSecond < zero ? OnSecond() : Load(a);
        }
        // Beyond the edge from b to c and the first edge: near corner b
        if (t < zero)
        {
            const double atSecond = Single(alongSecond + both), atFirst = Single(alongFirst + firstSquare);
            if (atFirst > atSecond)
                return FromFirstCorner(Single(atFirst - atSecond));
            if (!(atFirst > zero))
                return Load(b);
            return alongFirst < zero ? OnFirst() : Load(a);
        }
        // Beyond the edge from b to c only
        const double part = Single(Single(Single(alongSecond + secondSquare) - both) - alongFirst);
        return part > zero ? FromSecondCorner(part) : Load(c);
    };
    // The distance is the length of the way there
    const Vector nearest = Nearest(), way = Minus(nearest, from);
    if (out != 0)
    {
        StoreFloat(out, nearest.x);
        StoreFloat(out + 4, nearest.y);
        StoreFloat(out + 8, nearest.z);
    }
    return Single(std::sqrt(Single(way.y * way.y + Single(way.x * way.x + Single(way.z * way.z)))));
})
