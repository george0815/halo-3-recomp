// Rectangles and text over the whole screen (fades, black bars, chapter titles, the camera's place), beginning a frame, the graphics
// library's messages for debuggers and its interrupt; vehicles pushed by the ground, what a character could take cover at, and bending
// two bones so that the last one reaches a place.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "types/way_links.h"
#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_players.h"
#include "types/variables_program.h"

#include <bit>
#include <algorithm>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__KeAcquireSpinLockAtRaisedIrql);
PPC_EXTERN_FUNC(__imp__KeReleaseSpinLockFromRaisedIrql);
PPC_EXTERN_FUNC(__imp___vsnprintf);
PPC_EXTERN_FUNC(__imp__sprintf);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82088CD0, player_mapping_get_appearance);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820C7F60, object_or_parent_is_hidden);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820C9240, actor_point_list_append);
H3_GAME_FUNCTION(820D0668, object_get_vault_markers);
H3_GAME_FUNCTION(820D06F0, object_get_mount_markers);
H3_GAME_FUNCTION(820D07B8, object_get_hoist_markers);
H3_GAME_FUNCTION(8210AE10, matrix_from_point_and_axes);
H3_GAME_FUNCTION(8210B0B8, matrix4x3_from_forward_up);
H3_GAME_FUNCTION(82148518, screen_get_sure_area);
H3_GAME_FUNCTION(8214C310, device_set_shader_threads);
H3_GAME_FUNCTION(8214DE98, device_begin_command_list);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167F60, device_set_high_precision_blend_all);
H3_GAME_FUNCTION(8216AA78, screen_effects_sum);
H3_GAME_FUNCTION(82175C68, level_surface_draw);
H3_GAME_FUNCTION(82179248, player_effects_fade_get);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(82189688, font_get);
H3_GAME_FUNCTION(821898A0, scissor_set_rectangle);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(821899C0, text_set_font);
H3_GAME_FUNCTION(82189A10, text_draw);
H3_GAME_FUNCTION(8218B400, text_draw_all);
H3_GAME_FUNCTION(8218B4D0, real_argb_color_to_pixel32);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(8218FEF0, draw_rectangle);
H3_GAME_FUNCTION(82190048, screen_draw_colored_picture);
H3_GAME_FUNCTION(82190190, vertices_scale);
H3_GAME_FUNCTION(821902A0, screen_picture_draw);
H3_GAME_FUNCTION(82191810, render_set_color);
H3_GAME_FUNCTION(82192118, render_object_list_constructor);
H3_GAME_FUNCTION(82192688, debugger_send_text);
H3_GAME_FUNCTION(82192F30, packed_counts_get);
H3_GAME_FUNCTION(8219F3B0, shared_state_begin_reading);  // takes the game state's lock, if this thread doesn't have it
H3_GAME_FUNCTION(8219F408, stored_settings_release);
H3_GAME_FUNCTION(821BF918, text_list_find);
H3_GAME_FUNCTION(82211E28, game_counts);
H3_GAME_FUNCTION(82215358, game_counts_and_is_shown);
H3_GAME_FUNCTION(8223FFE8, cinematic_get_bars);
H3_GAME_FUNCTION(822402A0, screen_get_letterbox);
H3_GAME_FUNCTION(822403E8, chapter_title_draw);
H3_GAME_FUNCTION(822902F8, color_argb_set_clamped);
H3_GAME_FUNCTION(82290508, text_draw_utf8);
H3_GAME_FUNCTION(822A3928, frame_get_picture_parts);
H3_GAME_FUNCTION(822A46E8, screenshot_clear_sum);
H3_GAME_FUNCTION(822A4D68, screenshot_draw_glow);
H3_GAME_FUNCTION(822A5340, screenshot_draw);
H3_GAME_FUNCTION(82348CA0, door_would_open_for);
H3_GAME_FUNCTION(823665F0, object_damp_velocity_against_normal);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(8246EEC8, view_draw_menus_and_frames);
H3_GAME_FUNCTION(82488B10, screen_update_aspect_scale);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825ABA40, library_print_for_debugger);
PPC_EXTERN_FUNC(sub_825A94B8);  // D3D_VblankHandler
PPC_EXTERN_FUNC(sub_825B2508);
PPC_EXTERN_FUNC(sub_825B2928);
PPC_EXTERN_FUNC(sub_825B3250);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace obstacles = h3::native::obstacles;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kDrawListType = 0x82040D9C, kTextLockType = 0x820010B0;  // tables of functions
    constexpr uint32_t kFontOffset = 8, kBlack = 0xFF000000;

    struct Size
    {
        int32_t width, height;
    };
    Size GetScreenSize(PPCContext& ctx, uint8_t* base)
    {
        if (Load32(Call(ctx, base, video_mode_get) + 12) == 0)
            return {640, 480};
        return {Short(kScreenWidth + 2), Short(kScreenWidth + 6)};
    }

    // Rectangles on the screen: 4 whole numbers of 16 bits
    void StoreRectangle(uint32_t at, int32_t top, int32_t left, int32_t bottom, int32_t right)
    {
        Store16(at, uint32_t(top));
        Store16(at + 2, uint32_t(left));
        Store16(at + 4, uint32_t(bottom));
        Store16(at + 6, uint32_t(right));
    }

    // Two places where the graphics library finds the functions of a debugger or profiler, if one listens.
    // Such a function gets a message's number and what belongs to it.
    constexpr uint32_t kDebugger = 0x820005E0, kProfiler = 0x820006D0;
    uint32_t Listener(uint32_t kind) { return Load32(Load32(kind)); }
    void Tell(PPCContext& ctx, uint8_t* base, uint32_t message, uint32_t what)
    {
        const uint32_t profiler = Listener(kProfiler);
        uint32_t function = 0;
        if (profiler != 0)
            function = Load32(profiler);
        else if (const uint32_t debugger = Listener(kDebugger))
            function = Load32(debugger + 24);
        if (function != 0)
            CallIndirect(ctx, base, function, message, what);
    }
}

// Draws a color over the whole view, if one of the player's effects asks for that (a flash when hit, a fade).
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8218EE00, screen_draw_player_fade, {
    constexpr uint32_t kPlainPicture = 1272;
    // How the color is mixed with the picture: the effect's kinds, and what the drawing calls them
    enum : uint32_t { kLighten = 0, kDarken = 1, kLightenMost = 2, kDarkenMost = 3, kTint = 4, kInvert = 5, kTintInverted = 6 };
    constexpr uint32_t kMixes[] = {1, 2, 3, 4, 6, 7, 10};
    GuestFrame frame(ctx, base, 96);
    const uint32_t textureAt = frame.Address(0), color = frame.Address(16), effect = frame.Address(32);
    const uint32_t alpha = color, red = color + 4, green = color + 8, blue = color + 12;
    // {the kind, +4 how strong, +8 the color: alpha, red, green, blue}
    Call(ctx, base, player_effects_fade_get, ctx.r3.u32, effect);
    const double strength = Real(effect + 4);
    if (!(strength > Real(kZero)) || Load8(kDrawsScreenFlashes) == 0)
        return ctx.r3.u32;
    const Size size = GetScreenSize(ctx, base);
    const uint32_t kind = Load32(effect);
    uint32_t mix = Load32(textureAt);
    Copy(color, effect + 8, 16);
    const auto Scale = [&](uint32_t part) { StoreFloat(part, Real(part) * strength); };
    if (kind <= kTintInverted)
        mix = kMixes[kind];
    switch (kind)
    {
    case kLighten:
    case kTint:
        for (const uint32_t part : {red, green, blue, alpha})
            Scale(part);
        break;
    case kDarken:
    case kDarkenMost:
        // Toward white, which changes nothing, the weaker it is
        for (const uint32_t part : {red, green, blue, alpha})
            StoreFloat(part, Single(Real(part) * strength) + Single(Real(kOne) - strength));
        break;
    case kLightenMost:
        Scale(alpha);
        break;
    case kInvert:
        for (const uint32_t part : {red, green, blue, alpha})
            Scale(part);
        Scale(alpha);
        break;
    case kTintInverted:
        StoreFloat(alpha, Single(Real(kOne) - strength) * Real(alpha));
        break;
    default:
        break;
    }
    const uint32_t pixel = Call(ctx, base, real_argb_color_to_pixel32, color);
    // It can't be seen at all: nothing to draw
    if ((pixel & 0xFF000000) == 0)
        return ctx.r3.u32;
    // The four corners, and a white picture that the color is drawn with
    const uint32_t corners = frame.Address(16);
    StoreRectangle(corners, 0, 0, size.width, 0);
    StoreRectangle(corners + 8, size.width, size.height, 0, size.height);
    Store32(textureAt, kNone);
    const uint32_t pictures = Load32(Load32(kGameGlobalsTag) + kPlainPicture);
    const uint32_t tag = pictures != kNone ? TagData(pictures) : 0;
    if (!True(Call(ctx, base, bitmap_get_image_texture, Load32(Load32(tag + 4) + 16), 0u, textureAt, frame.Address(4), 0u)))
        return ctx.r3.u32;
    Call(ctx, base, device_set_high_precision_blend_all);
    Call(ctx, base, screen_draw_colored_picture, corners, pixel, textureAt, 0u, mix);
    return ctx.r3.u32;
})

// Draws the surfaces of the level, in one of the ways to do that.
//   In:  r4 what is drawn
// (name unconfirmed)
H3_REPLACE_INT(8218F2C8, level_surface_draw_plain, {
    return Call(ctx, base, level_surface_draw, ctx.r4.u32, 3u, 4u);
})

// Draws a picture between four corners on the screen, in one color.
//   In:  r3 the corners {across, down}, 16 bits each; r4 the color; r5 where the picture's address is; r7 how it is mixed with what
//        is there
// (name unconfirmed)
H3_REPLACE_INT(82190048, screen_draw_colored_picture, {
    constexpr uint32_t kCorners = 4, kVertexBytes = 20;
    constexpr uint32_t kDescriptionWords = 38;
    const uint32_t corners = ctx.r3.u32, color = ctx.r4.u32, pictureAt = ctx.r5.u32, mix = ctx.r7.u32;
    GuestFrame frame(ctx, base, 352);
    const uint32_t place = frame.Address(0), pictureEdges = frame.Address(16), description = frame.Address(64);
    const uint32_t vertices = frame.Address(224);
    // Nothing is said about the drawing yet
    for (uint32_t i = 0; i < kDescriptionWords; ++i)
        Store32(description + i * 4, 0);
    // Which corner of the picture goes to which corner on the screen
    const double none = Real(kZero), all = Real(kOne);
    const double edges[kCorners * 2] = {none, none, none, all, all, all, all, none};
    for (uint32_t i = 0; i < kCorners * 2; ++i)
        StoreFloat(pictureEdges + i * 4, edges[i]);
    for (uint32_t i = 0; i < kCorners; ++i)
    {
        // {the place on the screen, +8 the place in the picture, +16 the color}
        const uint32_t vertex = vertices + i * kVertexBytes;
        StoreFloat(vertex + 8, Real(pictureEdges + i * 8));
        StoreFloat(vertex + 12, Real(pictureEdges + i * 8 + 4));
        Store32(vertex + 16, color);
        StoreFloat(vertex, double(Short(corners + i * 4)));
        StoreFloat(vertex + 4, double(Short(corners + i * 4 + 2)));
    }
    Call(ctx, base, screen_update_aspect_scale);
    Store64(place, Load64(kPictureScale));
    Call(ctx, base, vertices_scale, vertices, kCorners, place);
    Store32(description + 8, Load32(pictureAt));
    for (const uint32_t scale : {36u, 40u, 60u, 64u})
        StoreFloat(description + scale, all);
    Store32(description + 148, kNone);
    Store16(description + 144, mix);
    Store8(description + 146, 0);
    Call(ctx, base, screen_picture_draw, description, vertices);
    return ctx.r3.u32;
})

// Draws what lies over the picture while a film plays: its fade to black; and, if that was asked for, a line with the camera's place.
// (name unconfirmed)
H3_REPLACE_INT(821906A0, screen_draw_film_fade_and_camera_place, {
    constexpr uint32_t kTime = 1460, kLength = 1464;  // slot: {.., +1460 how far the fade is, +1464 how long it takes}
    constexpr uint32_t kIsShown = 1416, kShowsPlace = 1418;
    constexpr uint32_t kFadeColor = 0x8203ACB4, kTextColor = 0x8203AC90, kFullTurn = 0x820249C8, kToDegrees = 0x8202867C;
    constexpr uint32_t kPanCamera = 0x8203DC78, kNormalCamera = 0x8203BD58, kForm = 0x8203DC80;
    constexpr uint32_t kMostPlayers = 4, kLetters = 256, kFont = 4;
    GuestFrame frame(ctx, base, 2512);
    const uint32_t rectangle = frame.Address(80), textLock = frame.Address(88), color = frame.Address(96), text = frame.Address(112);
    const uint32_t list = frame.Address(368);
    if (True(Call(ctx, base, game_is_playback)))
    {
        const Size size = GetScreenSize(ctx, base);
        const uint32_t fade = TlsSlot(ctx, tls::kDirectors);
        StoreRectangle(rectangle, 0, 0, size.height, size.width);
        Copy(color + 4, kFadeColor, 12);
        // It goes away with the time; with a time below 0 it has yet to come
        const double time = Real(fade + kTime), length = Real(fade + kLength);
        const bool goes = !(time < Real(kZero)) && length > Real(kZero);
        if (goes || time < Real(kZero))
        {
            const double part = Single(time / length);
            StoreFloat(color, goes ? Real(kOne) - part : part);
            const uint32_t pixel = Call(ctx, base, real_argb_color_to_pixel32, color);
            Call(ctx, base, draw_rectangle, rectangle, pixel);
        }
    }

    // The line with the camera's place
    if (!True(Call(ctx, base, game_counts)))
        return ctx.r3.u32;
    const uint32_t settings = TlsSlot(ctx, tls::kPlayerControlGlobals);
    if (Load8(settings + kIsShown) == 0 || Load8(settings + kShowsPlace) == 0)
        return ctx.r3.u32;
    // Of the first player that there is
    uint32_t player = 0;
    while (player < kMostPlayers && Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + player * 4) == kNone)
        ++player;
    const uint32_t camera = Call(ctx, base, player_mapping_get_appearance, player < kMostPlayers ? player : kNone);
    if (camera == 0)
        return ctx.r3.u32;
    Call(ctx, base, render_object_list_constructor, list);
    Call(ctx, base, font_lock_holder_create, textLock);
    // Where it looks: two angles, shown in degrees
    const uint32_t angles = rectangle;
    Call(ctx, base, vector3d_to_angles, angles, camera + 40);
    double heading = Real(angles);
    if (heading < Real(kZero))
        heading = Single(heading + Real(kFullTurn));
    const uint32_t name = True(Call(ctx, base, game_counts_and_is_shown)) ? kPanCamera : kNormalCamera;
    const auto Number = [](double number) { return Whole{std::bit_cast<uint64_t>(number)}; };
    const double headingDegrees = Single(heading * Real(kToDegrees)), pitchDegrees = Single(Real(angles + 4) * Real(kToDegrees));
    Store64(frame.Address(0), std::bit_cast<uint64_t>(Real(kFlyingCameraSpeed)));
    Store32(frame.Address(12), name);
    Call(ctx, base, text_print_limited, text, kLetters, kForm, Number(Real(camera)), Number(Real(camera + 4)), Number(Real(camera + 8)),
         Number(headingDegrees), Number(pitchDegrees));

    // Near the upper left corner of what a television surely shows
    if (Load32(Call(ctx, base, video_mode_get) + 12) == 0)
    {
        if (Load32(Call(ctx, base, video_mode_get) + 16) == 0)
            StoreRectangle(rectangle, 36, 48, 444, 592);
        else
            StoreRectangle(rectangle, 24, 32, 456, 608);
    }
    else
        Call(ctx, base, screen_get_sure_area, rectangle);
    Store16(rectangle, Load16(rectangle) + 80);
    Store32(list + 8, kFont);
    Store32(list + 12, Call(ctx, base, font_get, kFont));
    Store32(list + 20, 0);
    Store32(list + 16, kNone);
    Call(ctx, base, scissor_set_rectangle, list, rectangle);
    Call(ctx, base, color_argb_set_clamped, list, kTextColor, 1u);
    Call(ctx, base, text_draw_utf8, list, textLock, text);
    Store32(textLock, kTextLockType);
    Call(ctx, base, font_lock_release, textLock + 4);
    return ctx.r3.u32;
})

// Draws what lies over the picture in scenes that the game plays by itself: black bars, up to four titles, and a fade.
//   In:  r4 1 if titles are drawn
// (name unconfirmed)
H3_REPLACE_INT(821909C0, screen_draw_scene_overlay, {
    constexpr uint32_t kTitles = 4, kPlayedBytes = 6, kTitleBytes = 40;
    constexpr uint32_t kSideMargin = 0x8200217C, kUpMargin = 0x82022838, kBrightest = 0x82022510, kNumberToUnit = 0x82039294;
    constexpr uint32_t kNumberMost = 0x82000A2C;  // 255.0
    constexpr int32_t kUsualMargin = 40, kUsualTop = 75, kUsualBottom = 25;
    enum : uint32_t { kLeft = 0, kRight = 1, kMiddle = 2, kMiddleToo = 3 };
    const uint32_t drawsTitles = ctx.r4.u32;
    GuestFrame frame(ctx, base, 2960);
    const uint32_t rectangle = frame.Address(0), textLock = frame.Address(16), secondBar = frame.Address(24), color = frame.Address(32);
    const uint32_t otherColor = frame.Address(64), list = frame.Address(144), text = frame.Address(2240);
    const uint32_t scene = TlsSlot(ctx, tls::kCinematics);
    if (scene != 0)
    {
        if (Real(scene) > Real(kZero))
        {
            Call(ctx, base, screen_get_letterbox, frame.Address(48), rectangle, secondBar);
            Call(ctx, base, draw_rectangle, rectangle, kBlack);
            Call(ctx, base, draw_rectangle, secondBar, kBlack);
        }
        for (uint32_t i = 0; True(drawsTitles) && i < kTitles; ++i)
        {
            // {which title, or -1, +2 for how many ticks it is there}
            const uint32_t played = TlsSlot(ctx, tls::kCinematics) + 8 + i * kPlayedBytes, level = Load32(kScenario);
            const int32_t number = Short(played);
            if (number == -1)
                continue;
            // {its name, +4 the rectangle, +12 how the rows are placed, +14 how it is lined up, +16 the font, +20 and +24 two colors,
            //  +28 how long it takes to appear, +32 how long it stays, +36 how long it takes to go}
            const uint32_t title = Load32(level + 1100) + uint32_t(number) * kTitleBytes, texts = Load32(level + 1136);
            if (texts == kNone)
                continue;
            Call(ctx, base, render_object_list_constructor, list);
            Store16(text, 0);
            Call(ctx, base, font_lock_holder_create, textLock);
            Call(ctx, base, text_list_find, texts, Load32(title), text);
            Call(ctx, base, text_set_font, list, uint32_t(Short(title + 16)));
            if (True(Call(ctx, base, text_draw, list, textLock, text, Load32(list + kFontOffset))))
            {
                // Where: inside of what a television surely shows
                Store64(rectangle, Load64(title + 4));
                Size size = GetScreenSize(ctx, base);
                const int32_t top = int16_t(ppc::Fctiwz(Single(double(size.height) * Real(kUpMargin))));
                const int32_t left = int16_t(ppc::Fctiwz(Single(double(size.width) * Real(kSideMargin))));
                const int32_t bottom = int16_t(size.height - top), right = int16_t(size.width - left);
                const auto KeepInside = [&] {
                    const auto Limit = [](uint32_t at, int32_t low, int32_t high) {
                        Store16(at, uint32_t(std::min(std::max(Short(at), low), high)));
                    };
                    Limit(rectangle + 2, left, right);
                    Limit(rectangle + 6, left, right);
                    Limit(rectangle, top, bottom);
                    Limit(rectangle + 4, top, bottom);
                };
                KeepInside();
                if (Load16(rectangle + 6) == Load16(rectangle + 2) || Load16(rectangle + 4) == Load16(rectangle))
                {
                    // The title says nothing about it: at the bottom of the screen
                    size = GetScreenSize(ctx, base);
                    StoreRectangle(rectangle, size.height - kUsualTop, kUsualMargin, size.height - kUsualBottom, size.width - kUsualMargin);
                    KeepInside();
                }

                // How visible it is after this time
                const double none = Real(kZero), all = Real(kOne);
                const double time = Single(Real(TlsSlot(ctx, kGameTime) + 8) * Single(double(Short(played + 2))));
                const double appears = Real(title + 28), stays = Real(title + 32);
                double visible = all;
                if (time < appears)
                    visible = Single(time / appears);
                else if (time > stays)
                    visible = Single(all - Single(Single(time - stays) / Real(title + 36)));
                visible = !(visible > none) ? none : visible < all ? visible : all;

                // Its colors. What is nearly white is made a little darker
                const auto StoreColor = [&](uint32_t at, uint32_t pixel) {
                    StoreFloat(at, visible);
                    for (uint32_t part = 0; part < 3; ++part)
                        StoreFloat(at + 4 + part * 4, Single(double(pixel >> (16 - part * 8) & 0xFF)) * Real(kNumberToUnit));
                };
                StoreColor(color, Load32(title + 20));
                const auto IsFull = [&](uint32_t part) { return std::fabs(Single(Real(part) - all)) < Real(kAlmostNothing); };
                if (IsFull(color + 4) && IsFull(color + 8) && IsFull(color + 12))
                {
                    for (const uint32_t part : {color + 4, color + 8, color + 12})
                    {
                        if (Real(part) > Real(kBrightest))
                            StoreFloat(part, Real(kBrightest));
                    }
                }
                StoreColor(otherColor, Load32(title + 24));

                // How it is lined up
                const uint32_t linedUp = uint32_t(Short(title + 14)), bits = Load32(list + 4);
                if (linedUp == kRight)
                    Store32(list + 4, bits & ~0xCu);
                else if (linedUp == kMiddle)
                    Store32(list + 4, bits | 4);
                else if (linedUp <= kMiddleToo)
                    Store32(list + 4, bits | 8);
                Store32(list + 20, uint32_t(Short(title + 12)));
                Store32(list + 4, Load32(list + 4) | 1);
                Call(ctx, base, color_argb_set_clamped, list, color, 0u);
                Call(ctx, base, render_set_color, list, otherColor);
                Call(ctx, base, scissor_set_rectangle, list, rectangle);
                Call(ctx, base, text_draw_all, list, textLock, text);
            }
            Store32(textLock, kTextLockType);
            Call(ctx, base, font_lock_release, textLock + 4);
            Store32(list, kDrawListType);
        }
    }
    // The fade: black, more or less
    if (Load8(TlsSlot(ctx, tls::kCinematics) + 48) != 0)
    {
        Call(ctx, base, cinematic_get_bars);
        const double dark = ctx.f1.f64;
        const Size size = GetScreenSize(ctx, base);
        StoreRectangle(rectangle, 0, 0, size.height, size.width);
        Call(ctx, base, draw_rectangle, rectangle, ToWhole(Single(dark * Real(kNumberMost))) << 24);
    }
    Call(ctx, base, chapter_title_draw);
    return ctx.r3.u32;
})

// Draws one of the full screen's pictures of a view over all of it, as the view says.
//   In:  r3 the view {.., +660 how it is mixed, +664 which picture}
// (name unconfirmed)
H3_REPLACE_INT(82191318, view_draw_cover_picture, {
    constexpr uint32_t kFourCorners = 4;
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t rectangle = frame.Address(0);
    const Size size = GetScreenSize(ctx, base);
    StoreRectangle(rectangle, 0, 0, size.height, size.width);
    return Call(ctx, base, view_draw_menus_and_frames, kNone, kNone, kFourCorners, rectangle, Load32(view + 664), Load8(view + 660));
})

// Begins a frame, if one can be drawn now: what was asked for before, effects over the screen, and everything that is made before the
// views are drawn.
//   In:  r3 the frame {1 if it is not drawn, +4 the lists of what is drawn, +8 r5, +12 .., +96 r6}; r5 and r6 what is kept in it
//   Out: r3 = 0 if it is drawn, 1 if not
// (name unconfirmed)
H3_REPLACE_INT(821921A8, frame_begin, {
    // {1 if it is off, .., +20 1 while a frame is drawn, +21 .., +23 1 if a frame was asked for, +24 and +25 1 if the views are drawn,
    //  .., +32 frames to wait, +36 .., +116 where to say which commands are the frame's}
    constexpr uint32_t kCatchesErrors = 0x8272CD3F;
    constexpr uint32_t kWholeScreen = 0xFF000000;
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    Store32(view + 8, ctx.r5.u32);
    Store32(view + 96, ctx.r6.u32);
    const int32_t wait = int32_t(Load32(kFrameState + 32));
    Store32(view + 4, kPlayerViews);
    Store8(view, 1);
    if (wait > 0)
        Store32(kFrameState + 32, Load32(kFrameState + 32) - 1);
    h3::native::cseries::atomics::Barrier();
    if (Load8(kMainWishStop) != 0 || Load32(kFrameState + 32) != 0 || Load8(kFrameState + 23) == 0 || Load8(kFrameState) != 0)
        return Load8(view);

    Store8(view, 0);
    if (True(Call(ctx, base, frame_get_picture_parts, view)))
    {
        // Errors are not caught while it is drawn
        const uint32_t caughtErrors = Load8(kCatchesErrors);
        Store8(kCatchesErrors, 0);
        Store8(kFrameState + 20, 1);
        // Give the shaders their usual share of the graphics chip again
        if (Load32(kShaderThreadMode) != 0)
        {
            Store32(kShaderThreads, 0);
            Store32(kShaderThreads + 4, 0);
            Call(ctx, base, device_set_shader_threads, Load32(kDevice), 0u, 0u, 0u);
            Store32(kShaderThreadMode, 0);
            Call(ctx, base, packed_counts_get, Load32(kDevice), frame.Address(0), kShaderThreads, kShaderThreads + 4);
        }
        const uint32_t lists = Load32(view + 4);
        Call(ctx, base, screen_effects_sum, lists + 4, lists + 16, view + 12, 0u);
        if (Load8(kFrameState + 24) == 0 && Load8(kFrameState + 25) == 0)
            Call(ctx, base, screenshot_clear_sum, kWholeScreen);  // nothing to see: only black
        else
            Call(ctx, base, screenshot_draw_glow, view);
        Call(ctx, base, screenshot_draw, view);
        if (Load32(kFrameState + 116) != 0)
        {
            const uint32_t commands = Call(ctx, base, device_begin_command_list, Load32(kDevice));
            Store32(kParticleFence, commands);
            const uint32_t place = Load32(kFrameState + 116);
            h3::native::cseries::atomics::Barrier();
            h3::native::cseries::atomics::Exchange(base, place, commands);
        }
        Store8(kCatchesErrors, caughtErrors);
        StoreFloat(kPictureZoomX, Real(kOne));
        StoreFloat(kPictureZoomX + 4, Real(kOne));
        StoreFloat(kPictureMoveX, Real(kZero));
        StoreFloat(kPictureMoveX + 4, Real(kZero));
    }
    // This frame is done with; the next one must be asked for
    for (const uint32_t bit : {20u, 23u, 21u})
        Store8(kFrameState + bit, 0);
    Store8(kFrameState + 22, 1);
    for (const uint32_t bit : {24u, 25u, 26u, 0u, 27u})
        Store8(kFrameState + bit, 0);
    Store8(kFrameState + 28, 1);
    Store8(kFrameState + 36, 0);
    Store8(kFrameState + 29, 0);
    Store32(kFrameState + 40, 0);
    Store8(kFrameState + 44, 0);
    Store32(kFrameState + 116, 0);
    return Load8(view);
})

// Tells a debugger that a named part of the drawing begins, for its list of what was drawn.
//   In:  f1 the color of the part; r4 the name, a form for numbers and texts, which follow in r5..r10 and on the stack
// (name unconfirmed)
H3_REPLACE_INT(821925D8, debugger_begin_part, {
    constexpr uint32_t kWords = 39, kBegins = 0x02200000;
    const uint32_t name = ctx.r4.u32, colorAt = ctx.r1.u32 + 20;  // in the caller's part of the stack, like the numbers
    const uint32_t numbers = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 32);
    StoreFloat(colorAt, ctx.f1.f64);
    if (const uint32_t debugger = Listener(kDebugger))
        CallIndirect(ctx, base, Load32(debugger + 24), kWords, kBegins);
    if (const uint32_t debugger = Listener(kDebugger))
        CallIndirect(ctx, base, Load32(debugger + 24), kWords, Load32(colorAt));
    const uint32_t list = frame.Address(0);
    // Last the name, with its numbers put in
    Store32(list, numbers);
    return Call(ctx, base, debugger_send_text, name, list);
})

// Gives a debugger a text, 4 letters at a time.
//   In:  r3 the form of the text; r4 where the address of its numbers is
// (name unconfirmed)
H3_REPLACE_INT(82192688, debugger_send_text, {
    constexpr uint32_t kWords = 39, kMostLetters = 31, kIsText = 22;
    const uint32_t form = ctx.r3.u32, numbersAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t message = frame.Address(0), text = message + 4;  // {how many words follow and that it is a text, +4 the letters}
    // Most have no numbers in them: those are only copied
    uint32_t end = text;
    for (;;)
    {
        const uint32_t letter = Load8(form + (end - text));
        if (letter == 0)
            break;
        if (letter == '%')
        {
            end = text + Call(ctx, base, __imp___vsnprintf, text, kMostLetters, form, Load32(numbersAt));
            if (end < text)
                end = text + kMostLetters;  // it was too long
            break;
        }
        Store8(end++, letter);
        if (end - text >= kMostLetters)
            break;
    }
    const uint32_t words = (end - message + 4) >> 2;
    Store8(end, 0);
    Store32(message, words << 24 | kIsText);
    for (uint32_t i = 0; i < words; ++i)
    {
        if (const uint32_t debugger = Listener(kDebugger))
            CallIndirect(ctx, base, Load32(debugger + 24), kWords, Load32(message + i * 4));
    }
    return ctx.r3.u32;
})

// If a profiler wants to see a frame, writes down how the device stands, or says that this can't be done.
//   In:  r3 the device; r4 the picture that is shown
// (name unconfirmed)
H3_REPLACE_INT(821934F0, device_capture_frame, {
    constexpr uint32_t kCapture = 0x827CE428;  // {.., +260 the whole frame, +261 only its numbers, +262 whether anything is wanted}
    constexpr uint32_t kForm = 0x820084A8, kFileCreated = 0x820084B4, kFailed = 0x80004005, kText = 27;
    const uint32_t device = ctx.r3.u32, picture = ctx.r4.u32;
    GuestFrame frame(ctx, base, 272);
    if (Load8(kCapture + 262) == 0)
        return ctx.r3.u32;
    if ((Load8(device + 22268) & 0x10) != 0)
    {
        // It has begun already
        if (Load8(kCapture + 260) != 0)
            Call(ctx, base, sub_825B2508, device, picture, kCapture);
        else if (Load8(kCapture + 261) != 0)
            Call(ctx, base, sub_825B2928, device, picture);
        return ctx.r3.u32;
    }
    // Make the file, and say how that went
    const uint32_t result = Call(ctx, base, sub_825B3250, device, picture, kCapture) != 0 ? 0 : kFailed;
    const uint32_t text = frame.Address(0);
    Call(ctx, base, __imp__sprintf, text, kForm, kFileCreated, result);
    Tell(ctx, base, kText, text);
    return ctx.r3.u32;
})

// Tells a debugger that a frame was shown.
//   In:  r3 the device
// (name unconfirmed)
H3_REPLACE_INT(821950E8, device_tell_frame_shown, {
    constexpr uint32_t kFrameEnd = 82, kFrameNumber = 46, kMessage = 6132, kAnswerFunction = 0x825AF198, kIsTelling = 1;
    const uint32_t device = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // {the frame's number, +4 a number, +8 1, +12 the result, .., +24 what to call, +28 the device}
    const uint32_t message = frame.Address(0);
    Call(ctx, base, memory_fill, message + 4, 0u, 40u);
    const uint32_t bits = Load8(device + 10943) | kIsTelling;
    Store32(message + 28, device);
    Store32(message, Load32(device + 16544));
    Store32(message + 24, kAnswerFunction);
    Store8(device + 10943, bits);
    Store32(message + 12, 0);
    Store32(message + 4, kMessage);
    Store32(message + 8, 1);
    uint32_t wasTaken = 0;
    // If a debugger listens, it gets the message; else only the frame's number is noted
    if (const uint32_t debugger = Listener(kDebugger))
        wasTaken = CallIndirect(ctx, base, Load32(debugger + 24), kFrameEnd, message);
    else
        ctx.r3.u64 = 0;
    if (wasTaken == 0)
        Tell(ctx, base, kFrameNumber, Load32(device + 16544));
    // Done with telling
    Store8(device + 10943, Load8(device + 10943) & ~kIsTelling);
    return ctx.r3.u32;
})

// The graphics chip's interrupt: something that was put into its commands is reached, or a picture was sent to the screen.
//   In:  r3 0 for the screen, 1 for the commands; r4 the device
// (name unconfirmed)
H3_REPLACE_INT(821951F8, device_take_interrupt, {
    constexpr uint32_t kBadCallback = 0x0BADF00D, kUnexpected = 0x820053C8, kScreenStatus = 0x7FC86544;  // the last one is the chip's
    constexpr uint32_t kProcessorNumber = 268, kAllProcessors = 0x3F;
    enum : uint32_t { kScreen = 0, kCommands = 1 };
    const uint32_t source = ctx.r3.u32, device = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (source == kCommands)
    {
        // {for which processors it waits, .., +16 the function to call, +20 what it is given}
        const uint32_t function = Load32(Load32(device + 10900) + 16);
        if (function == kBadCallback)
            Call(ctx, base, library_print_for_debugger, kUnexpected);  // here the console would stop for a debugger
        if (function != 0)
            CallIndirect(ctx, base, function, Load32(Load32(device + 10900) + 20));
        // This processor has seen it
        const uint32_t processor = uint32_t(1) << Load8(ctx.r13.u32 + kProcessorNumber), lock = device + 10904;
        const uint32_t waits = Load32(device + 10900);
        Call(ctx, base, __imp__KeAcquireSpinLockAtRaisedIrql, lock);
        Store32(waits, Load32(waits) & ~processor & kAllProcessors);
        Call(ctx, base, __imp__KeReleaseSpinLockFromRaisedIrql, lock);
    }
    else if (source == kScreen && (Load32(kScreenStatus) & 1) != 0)
        Call(ctx, base, sub_825A94B8, device);
    return ctx.r3.u32;
})

// Tells how bright the picture is, as the player has chosen it for this console. Threads that have no such place get 2.
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(82195908, stored_settings_get_brightness, {
    constexpr uint32_t kSettingsThread = 3, kBrightness = 0x2C16C, kUsual = 2;
    GuestFrame frame(ctx, base, 32);
    if (Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == kSettingsThread)
        return kUsual;
    // Other threads may change the settings, so they are read under a lock
    const uint32_t lock = frame.Address(0);
    Call(ctx, base, shared_state_begin_reading, lock);
    const uint32_t number = Load32(TlsSlot(ctx, tls::kPreferences) + kBrightness);
    Call(ctx, base, stored_settings_release, lock);
    return number;
})

// Changes a vehicle's speed where it touches something: tracks grip, things that hover glide.
//   In:  r3 the contact {.., +4 the direction away from the ground, .., +20 how deep, .., +32 a direction, .., +41 how many wheels};
//        r4 the vehicle; r5 its speed there
// (name unconfirmed)
H3_REPLACE_INT(82195C50, vehicle_change_contact_speed, {
    enum : uint32_t { kTank = 0, kJeep = 1, kFighter = 4, kMantis = 6, kLastKind = 9 };
    const uint32_t contact = ctx.r3.u32, vehicle = ctx.r4.u32, speed = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t kind = Call(ctx, base, vehicle_get_physics_type, vehicle);
    if (kind > kLastKind)
        return std::nullopt;  // the original has no code for it
    const uint32_t data = Data(ctx, vehicle), tag = TagData(Load32(data));
    if (kind == kTank)
    {
        ctx.f1.f64 = Real(Load32(tag + 788) + 84);
        Call(ctx, base, object_damp_velocity_against_normal, vehicle, data + 108, speed);
    }
    else if (kind == kJeep)
    {
        ctx.f1.f64 = Real(Load32(tag + 800) + 60);
        Call(ctx, base, object_damp_velocity_against_normal, vehicle, contact + 32, speed);
    }
    else if (kind == kFighter)
    {
        // Slower, the deeper it is
        const double x = Real(speed), y = Real(speed + 4), z = Real(speed + 8);
        const double kept = Single(-std::fma(Real(data + 684), Real(contact + 20), -Real(kOne)));
        StoreFloat(speed, x * kept);
        StoreFloat(speed + 4, y * kept);
        StoreFloat(speed + 8, z * kept);
    }
    else if (kind == kMantis && Byte(contact + 41) > 0)
    {
        // Along the ground it becomes slower; straight up or down it stays
        const double upX = Real(contact + 4), upY = Real(contact + 8), upZ = Real(contact + 12);
        const double x = Real(speed), y = Real(speed + 4), z = Real(speed + 8), kept = Real(Load32(tag + 860) + 116);
        const double away = Single(std::fma(upX, x, Single(std::fma(upZ, z, Single(upY * y)))));
        const double awayX = Single(away * upX), awayY = Single(upY * away), awayZ = Single(upZ * away);
        StoreFloat(speed, Single(Single(x - awayX) * kept) + awayX);
        StoreFloat(speed + 4, Single(kept * Single(y - awayY)) + awayY);
        StoreFloat(speed + 8, Single(kept * Single(z - awayZ)) + awayZ);
    }
    return ctx.r3.u32;
})

// Looks at one object near a way that a character might go, and writes down the places that it takes up: in one list if it is in the way,
// in the other one if the character could do something about it (jump over it, climb it, destroy it, follow it; see obstacles in
// types/way_links.h).
//   In:  r3 the character, or -1; r4 the object; r5 what is asked for {the place, +12 how far around it, +16 the settings of the search, +20 what
//        the character can do, +24 its body, +28 the ignore size, +30 the smashable size, +32 and +34 the leap sizes, +36 and +37 (bytes) it goes
//        nearly straight on, +40 the way's direction, .., +64 1 for every form, +68 and +72 objects that don't count, +76 and +80 the heights}; r6
//        which direction is up and r7 on which side it is seen from; r8 the list of what is in the way, or 0; r9 the other one, or 0
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82196B98, avoidance_add_object, {
    enum : uint32_t { kBiped = 0, kVehicle = 1, kEquipment = 3, kMachine = 7, kCrate = 10 };
    constexpr uint32_t kUnits = 0x1003;  // characters, vehicles and giants: one bit for each kind of object
    constexpr uint32_t kActionBytes = 144, kPropBytes = 60;
    constexpr uint32_t kMarkerBytes = 112, kMostMarkers = 32, kNodeBytes = 52, kSphereBytes = 20;
    constexpr uint32_t kAxes = 0x8203AB30;  // which two directions lie flat, for each direction that is up and each side
    constexpr double kBehind = -0.7071067690849304, kDiagonal = 0.7071067690849304, kSteep = 0.20000000298023224;
    const uint32_t actorIndex = ctx.r3.u32, object = ctx.r4.u32, query = ctx.r5.u32;
    const uint32_t up = ctx.r6.u32, side = ctx.r7.u32, inTheWay = ctx.r8.u32, usable = ctx.r9.u32;
    GuestFrame frame(ctx, base, 3920);
    const uint32_t direction = frame.Address(8), unitAt = frame.Address(24), seenAt = frame.Address(32), matrix = frame.Address(48);
    const uint32_t markers = frame.Address(112);
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t data = Data(ctx, object), tag = TagData(Load32(data));
    const uint32_t actor = actorIndex != kNone ? Actor(ctx, actorIndex) : 0;
    const auto Has = [&](uint32_t ability) { return (Load32(query + 20) & ability) != 0; };
    const auto AreEnemies = [&](uint32_t one, uint32_t other) { return True(Call(ctx, base, teams_are_enemies, one, other)); };
    const auto Team = [](uint32_t who) { return uint32_t(Short(who + 32)); };
    const uint32_t goes = query + 40;  // where the way goes
    // How far something lies along the way
    const auto Along = [&](double x, double y, double z) {
        return Single(std::fma(x, Real(goes), Single(std::fma(Real(goes + 8), z, Single(Real(goes + 4) * y)))));
    };

    // Objects that never count
    if (object == Load32(query + 68) || object == Load32(query + 72) || (Load16(tag + 2) >> 3 & 1) != 0)
        return 0;
    bool isKnown = false;
    if (const uint32_t kinds = Load32(Load32(query + 16) + 24))
    {
        // Three objects that this kind of character knows about {the object, .., +6 bits}
        for (uint32_t i = 0; i < 3 && !isKnown; ++i)
        {
            const uint32_t known = kinds + i * 8;
            if ((Load16(known + 6) >> 1 & 1) == 0 || Load32(known) != object)
                continue;
            if ((Load16(known + 6) & 1) != 0)
                return 0;
            isKnown = true;
        }
    }
    const uint32_t objectBits = Load32(data + 4);
    const bool needsSolid = (objectBits >> 22 & 1) != 0;
    if (!needsSolid && (objectBits >> 23 & 1) != 0)
        return 0;
    if (True(Call(ctx, base, object_or_parent_is_hidden, object)))
        return 0;
    const uint32_t body = Load32(query + 24);
    if (body != 0 && Load8(body + 1218) == 1 && Load32(body + 1316) == object)
        return 0;  // it holds that one
    const uint32_t actionIndex = Load32(data + 160);
    const uint32_t action = actionIndex != kNone ? Load32(Load32(kPhysicsBodies) + 68) + (actionIndex & 0xFFFF) * kActionBytes : 0;

    // What about this kind of object?
    const uint32_t type = uint32_t(Byte(data + 154));
    bool isIgnored = false, isDoor = false, isSeen = false, isUsable = false;
    uint32_t bits = 0;
    double margin = zero;

    // Doesn't another character come toward this one? Then one can stay behind them
    const auto GoesTheSameWay = [&](uint32_t other) {
        if ((Load32(other + 1720) & 1) == 0)
            return (Load32(other + 1720) & 0x08000000) != 0;
        // From where the way begins to where they are: is that against the direction in which they go?
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(direction + i * 4, Real(seenAt + i * 4) - Real(query + i * 4));
        Call(ctx, base, vector3d_normalize, direction);
        if (!(ctx.f1.f64 > zero))
            return false;
        const double x = Real(other + 2056), y = Real(other + 2060), z = Real(other + 2064);
        const double squared = Single(std::fma(z, z, Single(std::fma(x, x, Single(y * y)))));
        const double alongYZ = Single(std::fma(z, Real(direction + 8), Single(y * Real(direction + 4))));
        const double along = Single(std::fma(Real(direction), x, alongYZ));
        return !(Single(along / Single(std::sqrt(squared))) < kBehind);
    };

    // Another character, or the body of a player. Gives false if it doesn't count
    const auto LookAtCharacter = [&] {
        if (actor != 0 && True(Call(ctx, base, record_object_is_creature, actor)))
            return false;
        if ((Load32(data + 276) >> 2 & 1) != 0)
            return false;
        if (actor != 0)
        {
            const uint32_t prop = Call(ctx, base, actor_find_prop_of_object, actorIndex, object, 0u, 0u);
            if (prop != kNone && Byte(TlsElement(ctx, kProps, prop, kPropBytes) + 28) < 1)
                return false;
        }
        if (action != 0 && int32_t(Load32(action + 36)) > 0)
        {
            isSeen = true;
            Copy(seenAt, Load32(Load32(action + 32) + 64) + 224, 12);
        }
        if (Load32(data + 364) == kNone)
        {
            // A player's body
            if (actor == 0 || Load32(data + 380) == kNone)
                return true;
            const bool isEnemy = AreEnemies(Team(actor), Load32(data + 376));
            if (Load32(actor + 904) != kNone && !isEnemy)
                margin = Real(0x820226CC);  // 0.7
            else if (isEnemy && Load8(actor + 832) != 0)
                margin = Real(kHalf);
            isIgnored = !isEnemy;
            return true;
        }

        // Another character
        const uint32_t other = Actor(ctx, Load32(data + 364));
        const bool isEnemy = actor != 0 && AreEnemies(Team(other), Team(actor));
        if (Has(obstacles::kIgnoresPeople))
            return false;
        isIgnored = !isEnemy;
        if (actor == 0)
            return true;
        const bool hasTarget = Load32(actor + 904) != kNone;
        const bool isFollowed = !hasTarget && isSeen && Has(obstacles::kFollows) && GoesTheSameWay(other);
        if (hasTarget && !isEnemy)
            margin = (Load32(other + 1720) & 1) != 0 ? Real(0x82022DB8) : Real(0x8203385C);  // 0.4, 0.2
        else if (isEnemy && Load8(actor + 832) != 0)
            margin = Real(kHalf);
        else if (isFollowed)
        {
            bits = obstacles::kCanFollow;
            margin = Real(0x82022518);  // 0.3
            isUsable = true;
        }
        return true;
    };

    // A door or another machine. Gives false if it doesn't count
    const auto LookAtMachine = [&] {
        const uint32_t machineBits = Load16(tag + 402);
        if ((machineBits & 1) == 0)
            return false;
        if ((machineBits & 2) != 0 && Load16(tag + 400) == 0)
        {
            // A door: does it stand open, or would it open?
            if (Real(data + 372) == one)
                isDoor = true;
            else if ((Load32(data + 552) & 1) == 0 && Real(data + 360) > zero && actor != 0)
            {
                const uint32_t target = Load32(actor + 904);
                Store32(unitAt, target != kNone ? target : Load32(actor + 20));
                isDoor = True(Call(ctx, base, door_would_open_for, object, unitAt, 1u));
            }
        }
        return true;
    };

    switch (type)
    {
    case kBiped:
        if (!LookAtCharacter())
            return 0;
        break;
    case kVehicle: isIgnored = actor != 0 && Load32(actor + 904) == kNone && !AreEnemies(Load32(data + 376), Team(actor)); break;
    case kEquipment:
        if ((Load16(tag + 438) & 1) == 0)
            return 0;
        break;
    case kMachine:
        if (!LookAtMachine())
            return 0;
        break;
    case kCrate:
        if (action != 0 && Byte(action + 14) <= 1)
            return 0;
        break;
    default: break;
    }

    // Is it near at all?
    const double around = Single(Real(data + 44) + Real(query + 12));
    const double awayX = Single(Real(data + 32) - Real(query)), awayY = Single(Real(data + 36) - Real(query + 4));
    const double awayZ = Single(Real(data + 40) - Real(query + 8));
    if (Single(std::fma(awayY, awayY, Single(std::fma(awayX, awayX, Single(awayZ * awayZ))))) > Single(around * around))
        return 0;

    bool blocks = true;
    uint32_t material = 0;  // {bits; 2 = it can be destroyed, .., +12 how large it is}

    // How large is it: does it matter at all, or can the character run through it or leap over it?
    const auto LookAtSize = [&] {
        int32_t size = 0;
        if (int32_t(Load32(tag + 160)) > 0)
        {
            material = Load32(tag + 164);
            if ((Load32(material) & 2) != 0 && !(Real(data + 248) > zero))
                blocks = false;  // it is destroyed already
            else
                size = Short(material + 12);
        }
        if (action != 0 && size == 0)
            size = Byte(action + 14);
        if (blocks && size > 0)
        {
            if (Short(query + 28) >= size)
            {
                // Too small to matter; but an own vehicle with somebody in it does
                blocks = type == kVehicle && !AreEnemies(Load32(data + 376), Team(actor)) && Load32(data + 664) != kNone;
            }
            else if (Short(query + 30) >= size && Load8(query + 37) != 0)
            {
                bits |= obstacles::kCanSmash;
                isUsable = true;
            }
            else if (Short(query + 32) <= size && Short(query + 34) >= size && Load8(data + 154) != 0)
            {
                bits |= obstacles::kCanLeap;
                isUsable = true;
            }
        }
    };

    // Does it have places where one gets over it or up on it?
    const auto LookForMarkers = [&] {
        const auto Form = [&] { return Load32(Load32(query + 16) + 4) & 0xFFFF; };
        const auto IsUpright = [&](uint32_t marker) {
            const double sum = Single(Real(marker + 64) + Real(marker + 60));
            return Single(std::fma(sum, zero, Real(marker + 68))) > Real(0x8202215C);  // 0.95
        };
        // {.., +60 its up, +72 along it, +84 across it, +96 where it is, +108 how wide}: is the way's beginning in front of it, and
        // does the way go straight toward it?
        const auto IsReached = [&](uint32_t marker, double nearest, double farthest) {
            const double y = Single(Real(query + 4) - Real(marker + 100)), x = Single(Real(query) - Real(marker + 96));
            const double z = Single(Real(query + 8) - Real(marker + 104));
            const double farYZ = Single(std::fma(Real(marker + 92), z, Single(Real(marker + 88) * y)));
            const double far = Single(std::fma(Real(marker + 84), x, farYZ));
            if (far < nearest || !(far < farthest))
                return false;
            const double straightYZ = Single(std::fma(Real(goes + 8), Real(marker + 80), Single(Real(goes + 4) * Real(marker + 76))));
            const double straight = Single(std::fma(Real(goes), Real(marker + 72), straightYZ));
            return !(std::fabs(straight) < Real(0x820265BC));  // 0.9
        };
        const auto Find = [&](int32_t count, auto&& matches, uint32_t bit) {
            for (int32_t i = 0; i < count; ++i)
            {
                if (!matches(markers + uint32_t(i) * kMarkerBytes))
                    continue;
                bits |= bit;
                isUsable = true;
                return;
            }
        };
        if (Has(obstacles::kVaults) && Load8(query + 36) != 0)
        {
            const int32_t count = int16_t(Call(ctx, base, object_get_vault_markers, object, markers, kMostMarkers, Form()));
            const auto Matches = [&](uint32_t marker) {
                return IsUpright(marker) && IsReached(marker, Real(0x8202AAF0), Single(Real(marker + 108) + Real(0x8203385C)));
            };
            Find(count, Matches, obstacles::kCanVault);
        }
        if (Has(obstacles::kMounts) && Load8(query + 37) != 0)
        {
            const int32_t count = int16_t(Call(ctx, base, object_get_mount_markers, object, markers, kMostMarkers, Form()));
            const double edge = Real(0x82022DBC);  // 0.1
            const auto Matches = [&](uint32_t marker) {
                return IsUpright(marker) && IsReached(marker, edge, Single(Real(marker + 108) - edge));
            };
            Find(count, Matches, obstacles::kCanMount);
        }
        if (Has(obstacles::kHoists) && Load8(query + 37) != 0)
        {
            const int32_t count = int16_t(Call(ctx, base, object_get_hoist_markers, object, markers, kMostMarkers, Form()));
            Find(count, IsUpright, obstacles::kCanHoist);
        }
    };

    // In a vehicle: is there one ahead, of the own side and with somebody in it, that goes the same way? Then stay behind that
    const auto LookForOneToFollow = [&] {
        const uint32_t kinds = uint32_t(1) << (Load8(data + 154) & 31);
        if (actor == 0 || Load32(actor + 904) == kNone || !Has(obstacles::kFollows) || Load8(data + 154) >= 32 || (kinds & kUnits) == 0)
            return;
        Call(ctx, base, object_get_origin, object, direction);
        const double y = Single(Real(direction + 4) - Real(query + 4)), z = Single(Real(direction + 8) - Real(query + 8));
        const bool isAhead = Along(Single(Real(direction) - Real(query)), y, z) > zero;
        const uint32_t team = Load32(data + 376), driver = Load32(data + 664);
        if (!isAhead || driver == kNone || (team != Team(actor) && AreEnemies(team, Team(actor))))
            return;
        // Where does it go: where it looks, or, if the driver is an AI character that moves, where that one wants to go
        Copy(direction, data + 120, 12);
        const uint32_t other = Load32(Data(ctx, driver) + 364);
        if (other != kNone && (Load32(Actor(ctx, other) + 1720) & 1) != 0)
            Copy(direction, Actor(ctx, other) + 2056, 12);
        Call(ctx, base, vector3d_normalize, direction);
        if (!(ctx.f1.f64 > zero))
            return;
        const double sameZ = Single(Real(goes + 8) * Real(direction + 8));
        const double sameYZ = Single(std::fma(Real(goes + 4), Real(direction + 4), sameZ));
        const double same = Single(std::fma(Real(direction), Real(goes), sameYZ));
        const bool goesAlong = same > kDiagonal ? Along(Real(data + 120), Real(data + 124), Real(data + 128)) > zero : same > kBehind;
        if (!goesAlong)
            return;
        bits |= obstacles::kCanFollow;
        margin = Real(0x8202A1A4);  // 4
        isUsable = true;
    };

    if (!isIgnored && !isKnown)
    {
        LookAtSize();
        if (blocks && Load32(query + 16) != 0)
        {
            LookForMarkers();
            LookForOneToFollow();
        }
    }
    if (!blocks || (isUsable ? usable : inTheWay) == 0)
        return 0;
    const uint32_t destroyable = material != 0 && Has(obstacles::kDestroys) && (Load32(material) & 2) != 0 ? obstacles::kCanDestroy : 0;

    // The balls that its form is made of, for finding ways
    const uint32_t model = Load32(tag + 64);
    if (model == kNone)
        return 0;
    const uint32_t formTag = Load32(TagData(model) + 28);
    if (formTag == kNone)
        return 0;
    const uint32_t form = TagData(formTag);
    if (int32_t(Load32(form + 44)) <= 0)
        return 0;
    Call(ctx, base, object_get_world_matrix, object, matrix);
    if (isSeen)
        Copy(matrix + 40, seenAt, 12);
    const uint32_t place = direction, axes = kAxes + (uint32_t(int32_t(int16_t(up))) * 2 + (side & 0xFF)) * 6;
    for (int32_t i = 0; i < int32_t(Load32(form + 44)); i = int16_t(i + 1))
    {
        // {to which bone it belongs, or -1, +2 bits, +4 where it is, +16 how large}
        const uint32_t ball = Load32(form + 48) + uint32_t(i) * kSphereBytes;
        const uint32_t ballBits = Load16(ball + 2);
        if ((isDoor && (ballBits & 1) == 0) || (needsSolid && (ballBits & 4) == 0) || (Load8(query + 64) == 0 && (ballBits & 2) != 0))
            continue;
        const int32_t bone = Short(ball);
        const uint32_t bones = Data(ctx, object) + uint32_t(Short(Data(ctx, object) + 316));
        const uint32_t boneMatrix = bone == -1 ? matrix : bones + uint32_t(bone) * kNodeBytes;
        const double matrixSize = Real(matrix);
        Call(ctx, base, matrix4x3_transform_point, boneMatrix, ball + 4, place);
        const double size = Single(Real(ball + 16) * (bone == -1 ? matrixSize : Real(boneMatrix)));

        // Not above or below the way; unless the way goes up or down to it
        const double height = Real(place + 8), highest = Single(height + size), lowest = Single(height - size);
        if (highest < Real(query + 76) || lowest > Real(query + 80))
            continue;
        if (Single(highest + one) < Real(query + 8) && Real(goes + 8) > -kSteep)
            continue;
        if (Single(lowest - one) > Real(query + 8) && Real(goes + 8) < kSteep)
            continue;

        // Seen from above: the directions change places, so that the third one is up
        const uint32_t first = uint32_t(Short(axes)) * 4, second = uint32_t(Short(axes + 2)) * 4, third = uint32_t(Short(axes + 4)) * 4;
        const double y = Real(place + second), z = Real(place + third), x = Real(place + first);
        StoreFloat(place + 4, y);
        const double farY = Single(y - Real(query + second));
        StoreFloat(place + 8, z);
        const double farZ = Single(z - Real(query + third)), farX = Single(x - Real(query + first));
        StoreFloat(place, x);
        const double reach = Single(Real(query + 12) + size);
        const double flat = Single(std::fma(Single(farZ * farZ), Real(0x8202A1A4), Single(farY * farY)));  // up counts more
        if (Single(std::fma(farX, farX, flat)) > Single(reach * reach))
            continue;

        uint32_t written = bits;
        if (!isUsable)
        {
            written = uint32_t(int32_t(int16_t(destroyable | bits)));
            // Somebody who walks ahead in the same direction may be left out if there is no other way
            if (Load8(data + 154) == kBiped && Along(farX, farY, farZ) > zero &&
                Along(Real(data + 120), Real(data + 124), Real(data + 128)) > Real(0x820242D8))
                written |= obstacles::kMayBeSkipped;
        }
        ctx.f1.f64 = Single(size + margin);
        Call(ctx, base, actor_point_list_append, isUsable ? usable : inTheWay, object, written, place);
    }
    return 0;
})

// Compares two texts; large and small letters count as the same.
//   In:  r3 and r4 the texts
//   Out: r3 = 0 if they are the same, 1 if the first one comes later in the alphabet, -1 if earlier
// (name unconfirmed)
H3_REPLACE_INT(8219A4A0, text_compare_any_case, {
    const auto Small = [](int32_t letter) { return letter >= 'A' && letter <= 'Z' ? letter + 32 : letter; };
    for (uint32_t i = 0;; ++i)
    {
        const int32_t one = Small(Byte(ctx.r3.u32 + i)), other = Small(Byte(ctx.r4.u32 + i));
        // A text that ends first comes earlier
        if (one == 0)
            return other == 0 ? 0 : kNone;
        if (other == 0)
            return 1;
        if (one != other)
            return one > other ? 1 : kNone;
    }
})

// Gives back its second argument.
// (name unconfirmed)
H3_REPLACE_INT(8219A838, return_second_argument, {
    return ctx.r4.u32;
})

// Bends an arm or a leg so that its end reaches a place: the upper part turns, the lower part turns against it, and the end gets the
// place and the turn that are wanted.
//   In:  four bones, 52 bytes each {the size, +4 three directions, +40 the place}: r3 where the end shall be, r4 the upper part (which
//        stays where it is), r5 the lower part, r6 the end
// (name unconfirmed)
H3_REPLACE_INT(8219E430, limb_reach, {
    constexpr uint32_t kUpOffset = 28, kPlace = 40, kDirectionWords = 9;
    constexpr uint32_t kNearlyStraight = 0x82028FCC, kNearlyFolded = 0x820008F4;  // 0.98 and 1.02
    constexpr uint32_t kMinusTwo = 0x82000ABC, kTiny = 0x82000A6C;
    const uint32_t goal = ctx.r3.u32, upper = ctx.r4.u32, lower = ctx.r5.u32, end = ctx.r6.u32;
    const uint32_t shoulder = upper + kPlace, elbow = lower + kPlace;
    GuestFrame frame(ctx, base, 336);
    const uint32_t lowerWay = frame.Address(0), upperWay = frame.Address(48), endWay = frame.Address(16), goalWay = frame.Address(32);
    const uint32_t reached = frame.Address(64), upperMatrix = frame.Address(80), lowerMatrix = frame.Address(144);
    const auto StoreWay = [](uint32_t way, uint32_t to, uint32_t from) {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(way + i, Real(to + i) - Real(from + i));
    };
    // How long both parts are
    StoreWay(upperWay, elbow, shoulder);
    StoreWay(lowerWay, end + kPlace, elbow);
    Call(ctx, base, vector3d_normalize, upperWay);
    const double upperLength = ctx.f1.f64;
    Call(ctx, base, vector3d_normalize, lowerWay);
    const double lowerLength = ctx.f1.f64;
    if (!(upperLength > Real(kAlmostNothing)) || !(lowerLength > Real(kAlmostNothing)))
        return ctx.r3.u32;
    StoreWay(endWay, end + kPlace, shoulder);
    Call(ctx, base, vector3d_normalize, endWay);
    StoreWay(goalWay, goal + kPlace, shoulder);
    Call(ctx, base, vector3d_normalize, goalWay);

    // How far it can reach: never quite straight, never quite folded
    const double most = Single(Single(lowerLength + upperLength) * Real(kNearlyStraight));
    double least = Single(std::fabs(Single(upperLength - lowerLength)) * Real(kNearlyFolded));
    if (!(most > least))
        least = most;
    double length = ctx.f1.f64;
    const double notNearer = length > least ? length : least;
    length = !(notNearer < most) ? most : notNearer;
    const double reachedX = Single(std::fma(Real(goalWay), length, Real(shoulder)));
    const double reachedY = Single(std::fma(Real(goalWay + 4), length, Real(shoulder + 4)));
    const double reachedZ = Single(std::fma(Real(goalWay + 8), length, Real(shoulder + 8)));
    StoreFloat(reached, reachedX);
    StoreFloat(reached + 4, reachedY);
    StoreFloat(reached + 8, reachedZ);

    // Three matrices: the limb as it is, seen from the shoulder; the lower part; and the limb as it will be
    Call(ctx, base, matrix_from_point_and_axes, lowerMatrix, shoulder, endWay, upperWay);
    for (uint32_t i = 0; i < 10; ++i)
        StoreFloat(upperMatrix + i * 4, i == 0 || i == 1 || i == 5 || i == 9 ? Real(kOne) : Real(kZero));
    Copy(upperMatrix + kPlace, elbow, 12);
    Call(ctx, base, matrix_from_point_and_axes, upperMatrix, elbow, lowerWay, upperWay);
    Call(ctx, base, matrix4x3_from_forward_up, upperMatrix, shoulder, goalWay, lowerMatrix + kUpOffset);

    // The angle at the shoulder, from the three lengths
    const double difference = Single(std::fma(lowerLength, lowerLength, -Single(length * length)));
    const double sides = Single(Single(length * upperLength) * Real(kMinusTwo));
    const double cosine = Single(Single(-std::fma(upperLength, upperLength, -difference)) / sides);
    const double left = Single(-std::fma(cosine, cosine, -Real(kOne)));
    const double sineSquared = left > Real(kTiny) ? left : Real(kTiny);
    const uint32_t bend = endWay, newElbow = lowerWay;
    StoreFloat(bend, cosine * upperLength);
    StoreFloat(bend + 8, Real(kZero));
    StoreFloat(bend + 4, Single(std::sqrt(sineSquared)) * upperLength);
    Call(ctx, base, matrix4x3_transform_point, upperMatrix, bend, newElbow);

    // The lower part goes from the new elbow to the place, the upper part from the shoulder to the elbow
    const double elbowX = Real(newElbow), elbowY = Real(newElbow + 4), elbowZ = Real(newElbow + 8);
    StoreFloat(endWay, reachedX - elbowX);
    StoreFloat(endWay + 4, reachedY - elbowY);
    StoreFloat(endWay + 8, reachedZ - elbowZ);
    Call(ctx, base, matrix4x3_from_forward_up, lowerMatrix, newElbow, endWay, upper + kUpOffset);
    StoreFloat(newElbow, elbowX - Real(upperMatrix + kPlace));
    StoreFloat(newElbow + 4, elbowY - Real(upperMatrix + kPlace + 4));
    StoreFloat(newElbow + 8, elbowZ - Real(upperMatrix + kPlace + 8));
    Call(ctx, base, matrix4x3_from_forward_up, upperMatrix, shoulder, newElbow, upper + kUpOffset);

    // Write the directions and places; the end takes its directions from where it shall be
    Copy(upper + 4, upperMatrix + 4, kDirectionWords * 4);
    Copy(shoulder, upperMatrix + kPlace, 12);
    Copy(lower + 4, lowerMatrix + 4, kDirectionWords * 4);
    Copy(elbow, lowerMatrix + kPlace, 12);
    Copy(end + 4, goal + 4, kDirectionWords * 4);
    Copy(end + kPlace, reached, 12);
    return ctx.r3.u32;
})
