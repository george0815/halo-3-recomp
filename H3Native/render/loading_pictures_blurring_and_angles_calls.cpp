// How much a connection sends, what to draw into, moving shadows and blurring for the graphics chip, a loading picture, and the angles that
// light and the camera make with a surface.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8211A438, game_tan);  // tan
H3_GAME_FUNCTION(82131060, screen_get_rectangle);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214D200, drawing_kind_get_number);
H3_GAME_FUNCTION(8214D2D0, device_set_vertex_declaration);
H3_GAME_FUNCTION(8214D2E8, device_set_vertex_shader);
H3_GAME_FUNCTION(8214D5B0, device_set_pixel_shader);
H3_GAME_FUNCTION(8214D8E0, shader_set_numbers);
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(8216D1C0, renderer_draws_in_pieces);
H3_GAME_FUNCTION(8216D238, surface_get_size_at_68);
H3_GAME_FUNCTION(8216D278, surface_get_size_at_72);
H3_GAME_FUNCTION(8216D528, stencil_choose_way);
H3_GAME_FUNCTION(8216DF18, device_draw_whole_picture);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(8216ECD0, device_clear_parts);
H3_GAME_FUNCTION(8216FD28, rasterizer_set_alpha_to_coverage);
H3_GAME_FUNCTION(82177190, device_set_separate_alpha_blend);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(8217A188, device_set_pixel_constants);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(82184910, device_forget_choices);
H3_GAME_FUNCTION(82185D90, screen_step_draw);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(8220ECA0, shader_set_constants);
H3_GAME_FUNCTION(8239EAC0, list16_initialize);
H3_GAME_FUNCTION(82402F68, found_games_mark_bad);
H3_GAME_FUNCTION(824032D8, found_games_get_state);
H3_GAME_FUNCTION(82403378, found_games_get_description);
H3_GAME_FUNCTION(82445560, online_game_search_take_results);
H3_GAME_FUNCTION(82445820, online_game_search_count_states);
H3_GAME_FUNCTION(824459E8, online_game_search_begin_round);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(82450558, target_choose_whole_screen);
H3_GAME_FUNCTION(82451C20, loading_ring_draw);
H3_GAME_FUNCTION(824547B8, loading_picture_get_camera);
H3_GAME_FUNCTION(82454E40, resource_table_find);
H3_GAME_FUNCTION(824550D0, letter_store_add);
H3_GAME_FUNCTION(824560D8, bell_curve_fill);
H3_GAME_FUNCTION(824562C0, gradient_table_build);
H3_GAME_FUNCTION(8245A828, vertex_get_size);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A3DF0, D3DDevice_BlockUntilIdle);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A4EB8, D3DDevice_SetRenderState_FillMode);
H3_GAME_FUNCTION(825A5420, D3D_SetRenderState6bit);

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

    using objects::LoadFloat;
    namespace atomics = cseries::atomics;
    constexpr uint64_t FirstBits(uint32_t bits, uint32_t shift) { return uint64_t(bits) << shift; }

    // The time in milliseconds, or a fixed one while something must not see it go on
    uint32_t Milliseconds(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    }

    // a * b - c * d, as the console works it out: only the second product is rounded by itself
    double Cross(double a, double b, double c, double d) { return Single(a * b - Single(c * d)); }

    // Draws a picture into another one, unsharp in one direction (see bell_curve_fill)
    void Blur(PPCContext& ctx, uint8_t* base, uint32_t from, uint32_t to, uint32_t parts, uint32_t places, double other, uint32_t isSideways)
    {
        constexpr uint32_t kShader = 34, kPlaces = 5, kFirst = 3;
        ctx.f1.f64 = LoadFloat(LoadFloat(kOne) < other ? kHalf : kZero);
        Call(ctx, base, gradient_table_build, parts, places, kPlaces, isSideways);
        Call(ctx, base, device_set_pixel_constants, Load32(kDevice), kFirst, places, kPlaces, Whole{ FirstBits(3, 62) });
        ctx.f1.f64 = ctx.f2.f64 = ctx.f3.f64 = ctx.f4.f64 = LoadFloat(kOne);
        Call(ctx, base, screen_step_draw, kShader, from, to, 2u, 1u);
    }
    void MakeBell(PPCContext& ctx, uint8_t* base, uint32_t parts, double width, double square)
    {
        constexpr uint32_t kQuarter = 0x82033BC0, kFour = 0x8202A1A4, kFourAndHalf = 0x82058A40;
        if (square > LoadFloat(kOne))
        {
            ctx.f1.f64 = LoadFloat(kFourAndHalf);
            ctx.f2.f64 = Single(std::sqrt(Single(square - LoadFloat(kQuarter))));
            Call(ctx, base, bell_curve_fill, parts, 10u);
            return;
        }
        // A narrow one has its middle at a point, and nothing at the first of the ten places
        ctx.f1.f64 = LoadFloat(kFour);
        ctx.f2.f64 = width;
        Call(ctx, base, bell_curve_fill, parts + 4, 9u);
        StoreFloat(parts, LoadFloat(kZero));
    }
}

// Counts how much was sent and received: begins a new part of the count when it is time. 20 parts are kept, with the sum of them all.
//   In:  r3 {+16 when this part began, +20 and +24 this part's two numbers, +32 how long a part is, +40 which part comes next, +44 the
//        parts, 8 bytes each, +204 and +208 the sums}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8243C9D0, traffic_count_update, {
    constexpr uint32_t kLock = 55, kLockCount = 0x8294A2B8, kParts = 20;
    const uint32_t count = ctx.r3.u32, beganAt = count + 16;
    GuestFrame frame(ctx, base, 48);
    // Is the part that is counted now long enough?
    const uint32_t began = Load32(beganAt), early = Milliseconds(ctx, base);
    if (began != 0 && int32_t(early - began) < int32_t(Load32(count + 32)))
        return early;
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kLock);
    const uint32_t before = Load32(beganAt);
    // Look again: another thread may have done it in the meantime
    int32_t passed = int32_t(Milliseconds(ctx, base) - before);
    // The very first part begins now
    if (Load32(beganAt) == 0)
        Store32(beganAt, Milliseconds(ctx, base));
    else if (const int32_t length = int32_t(Load32(count + 32)); passed >= int32_t(uint32_t(length) * kParts))
    {
        // Nothing for so long that all parts are too old
        Call(ctx, base, memory_fill, count + 44, 0u, kParts * 8);
        for (const uint32_t number : { 204u, 208u, 20u, 24u })
            Store32(count + number, 0);
        // It begins where a part would have begun if they had gone on
        const uint32_t now = Milliseconds(ctx, base);
        const int32_t part = int32_t(Load32(count + 32));
        Store32(beganAt, now - uint32_t(part != 0 ? passed % part : passed));
    }
    else
        while (passed >= int32_t(Load32(count + 32)))
        {
            // The oldest part makes room for the newest one, in the sums, too
            const uint32_t next = Load32(count + 40), part = count + 44 + next * 8;
            for (uint32_t i = 0; i < 8; i += 4)
            {
                const uint32_t newest = Load32(count + 20 + i);
                Store32(count + 204 + i, Load32(count + 204 + i) - Load32(part + i) + newest);
                Store32(part + i, newest);
                Store32(count + 20 + i, 0);
            }
            // The next part begins where this one ended
            const uint32_t length2 = Load32(count + 32);
            passed -= int32_t(length2);
            Store32(beganAt, Load32(beganAt) + length2);
            Store32(count + 40, uint32_t(int32_t(next + 1) % int32_t(kParts)));
        }
    atomics::Add(base, kLockCount, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kLockCount + 4);
})

// Looks after the lists of files that players share: asks for them when they are needed, and takes in what has come.
//   In:  r3 {+0 bits: 4 it waits for an answer, 16 it has one}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82445480, online_game_search_update, {
    enum : uint32_t { kWaits = 4, kHasAnswer = 16 };
    constexpr uint32_t kIsLoaded = 3, kKind = 11;
    const uint32_t shared = ctx.r3.u32;
    GuestFrame frame(ctx, base, 5248);
    const uint32_t stateAt = frame.Address(0), entry = frame.Address(16), problem = frame.Address(32), details = frame.Address(128);
    // Nothing asked yet: ask now
    if ((Load8(shared) & (kWaits | kHasAnswer)) == 0)
        Call(ctx, base, online_game_search_begin_round, shared);
    // It has asked: has the answer come?
    if ((Load8(shared) & kWaits) != 0)
        Call(ctx, base, online_game_search_take_results, shared);
    if ((Load8(shared) & kHasAnswer) == 0)
        return ctx.r3.u32;  // whatever the last function left
    // Go through all files that were found. A file whose description can't be read is marked as bad
    const int32_t count = int32_t(Load32(kFoundGames + 16));
    for (int32_t i = 0; i < count; ++i)
    {
        Call(ctx, base, found_games_get_state, kFoundGames, uint32_t(i), stateAt);
        if (Load32(stateAt) != kIsLoaded)
            continue;
        Call(ctx, base, list16_initialize, details);
        if (!True(Call(ctx, base, found_games_get_description, kFoundGames, uint32_t(i), entry)))
            Call(ctx, base, found_games_mark_bad, problem, kKind);
    }
    return Call(ctx, base, online_game_search_count_states, shared);
})

// Describes for the graphics chip what the picture on the television shall be like.
//   In:  r3 where to put it, 124 bytes: {width, height, how colors are kept, .., +44 bits, .., +104 the television's picture, ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82448150, picture_describe, {
    constexpr uint32_t kColors = 0x28280136, kBuffer = 0x380000, kBlock = 0x8000, kNoBlackBars = 1;
    const uint32_t to = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t area = frame.Address(0);  // {top, left, bottom, right}, 2 bytes each
    // Begin with everything 0
    Call(ctx, base, memory_fill, to, 0u, 124u);
    Store32(to + 16, 0);
    Store32(to + 36, 0);
    Store32(to + 8, kColors);
    Store32(to + 12, 1);
    // As large as the screen, one picture behind the one that is shown
    Store32(to, Load32(kScreenWidth));
    Store32(to + 4, Load32(kScreenWidth + 4));
    Store32(to + 24, 1);
    // How many refreshes of the television each picture stays: one bit for each number, or it doesn't wait at all
    uint32_t every = 0;
    switch (Load32(kScreenRefreshes))
    {
    case 1: every = 1; break;
    case 2: every = 2; break;
    case 3: every = 4; break;
    case 4: every = 8; break;
    case 5: every = 0x80000000; break;
    default: break;
    }
    // +56 and +60: the game makes the pictures itself, the device needn't
    Store32(to + 52, every);
    Store32(to + 56, 1);
    Store32(to + 60, 1);
    Store32(to + 64, kColors);
    Store32(to + 68, 0);
    // How much memory the chip's commands get, and in how large pieces they are given to it
    Store32(to + 84, kBuffer);
    Store32(to + 76, kBlock);
    Call(ctx, base, screen_get_rectangle, area);
    // A television of the old shape (4:3) shall not get black bars above and below
    const uint32_t mode = Call(ctx, base, video_mode_get);
    if (Load32(mode + 12) == 0)
        Store32(to + 44, Load32(to + 44) | kNoBlackBars);
    Store32(to + 96, 0);
    Store32(to + 100, 0);
    // From the whole picture to this size on the television
    Store32(to + 104, Load32(kScreenWidth));
    Store32(to + 108, Load32(kScreenWidth + 4));
    Store32(to + 112, uint32_t(int32_t(Short(area + 6))));
    Store32(to + 116, uint32_t(int32_t(Short(area + 4))));
    return mode;
})

// Tells the graphics chip how to get from the world into a box in front of the camera, and back: from 0 to 1 to the side, up, and away. It
// moves particles there, such as rain, so that they need no list of their own.
//   In:  f1 how near and f2 how far away the box begins and ends
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82449D80, particle_box_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPlace = kPlayerViews + 332, kForward = kPlayerViews + 344, kUp = kPlayerViews + 356, kAngle = kPlayerViews + 372;
    constexpr uint32_t kWindow = kPlayerViews + 400, kLeastAngle = 0x82049FA0, kTwo = 0x820242D8;  // {top, left, bottom, right}
    constexpr uint32_t kFromWorld = 26, kToWorld = 23, kRows = 3;
    const double near = ctx.f1.f64, far = ctx.f2.f64;
    GuestFrame frame(ctx, base, 256);
    const uint32_t sideAt = frame.Address(16), fromWorld = frame.Address(32), toWorld = frame.Address(80);
    double forward[3], up[3], side[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        forward[i] = LoadFloat(kForward + i * 4);
        up[i] = LoadFloat(kUp + i * 4);
    }
    StoreFloat(sideAt, Cross(forward[2], up[1], up[2], forward[1]));
    StoreFloat(sideAt + 4, Cross(up[2], forward[0], forward[2], up[0]));
    StoreFloat(sideAt + 8, Cross(forward[1], up[0], up[1], forward[0]));
    double place[3];
    for (uint32_t i = 0; i < 3; ++i)
        place[i] = LoadFloat(kPlace + i * 4);
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, sideAt);

    // How large the picture is at the far end
    const double angle = LoadFloat(kAngle), least = LoadFloat(kLeastAngle);
    const int32_t wide = Short(kWindow + 6) - Short(kWindow + 2), tall = Short(kWindow + 4) - Short(kWindow);
    ctx.f1.f64 = Single((angle > least ? angle : least) * LoadFloat(kHalf));
    const double shape = Single(Single(double(wide)) / Single(double(tall)));
    Call(ctx, base, game_tan);
    const double one = LoadFloat(kOne), two = LoadFloat(kTwo), depth = Single(far - near);
    const double halfHeight = Single(Single(ctx.f1.f64) * far), halfWidth = Single(halfHeight * shape);
    const double height = Single(halfHeight * two), width = Single(halfWidth * two);
    for (uint32_t i = 0; i < 3; ++i)
        side[i] = LoadFloat(sideAt + i * 4);

    // The box's corner, down on one side at the near end; and from the box into the world
    double corner[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        const double sidewards = Single(up[i] * -halfHeight + Single(side[i] * -halfWidth));
        corner[i] = Single(Single(forward[i] * near + sidewards) + place[i]);
        StoreFloat(toWorld + i * 16, Single(forward[i] * depth));
        StoreFloat(toWorld + i * 16 + 4, Single(side[i] * width));
        StoreFloat(toWorld + i * 16 + 8, Single(up[i] * height));
        StoreFloat(toWorld + i * 16 + 12, corner[i]);
    }
    // And from the world into the box
    const auto SetRow = [&](uint32_t row, const double* axis, double size) {
        const double part = Single(one / size);
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(row + i * 4, Single(part * axis[i]));
        const double along = Single(corner[0] * axis[0] + Single(corner[2] * axis[2] + Single(corner[1] * axis[1])));
        StoreFloat(row + 12, -Single(along * part));
    };
    SetRow(fromWorld, forward, depth);
    SetRow(fromWorld + 16, side, width);
    SetRow(fromWorld + 32, up, height);
    Call(ctx, base, device_set_constants, Load32(kDevice), kFromWorld, fromWorld, kRows, Whole{ FirstBits(3, 56) });
    return Call(ctx, base, device_set_constants, Load32(kDevice), kToWorld, toWorld, kRows, Whole{ FirstBits(3, 57) });
})

// How bright the picture may get, and how fast that changes: from the level, or from the place where the player is.
//   In:  r3 the level's {+0 (byte) switched on, .., +48, +52 darkest, +56 brightest, +60 seconds}, r4 the place's {+0 bit 0: use it, +4 and
//        +8, +12, +16 the same in other units}, or 0; r5 where to put the middle, r6 the time, r7 half the range, r8 the last number
//   Out: r3 = 1 if any is switched on
// (name unconfirmed)
H3_REPLACE_INT(8244A7F0, exposure_get_settings, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kHalfPercent = 0x820226B4, kPercent = 0x820334A8, kLeast = 0x82000DC0, kFastest = 0x82000C88, kLastFactor = 0x82058618;
    const uint32_t level = ctx.r3.u32, place = ctx.r4.u32, middle = ctx.r5.u32, time = ctx.r6.u32, range = ctx.r7.u32, last = ctx.r8.u32;
    const auto Exact = [](uint32_t address) { return std::bit_cast<double>(Load64(address)); };
    // Only a place that asks for it counts
    const bool usesPlace = place != 0 && (Load32(place) & 1) != 0;
    double lastValue;
    // The place gives its numbers in percent, and how fast instead of how long
    if (usesPlace)
    {
        StoreFloat(middle, Single(Single(LoadFloat(place + 4) + LoadFloat(place + 8)) * LoadFloat(kHalfPercent)));
        const double wanted = Single(LoadFloat(place + 12) * LoadFloat(kPercent)), least = Exact(kLeast);
        StoreFloat(time, Exact(kFastest) / (wanted > least ? wanted : least));
        const double difference = std::fabs(Single(LoadFloat(place + 8) - LoadFloat(place + 4)));
        StoreFloat(range, Single(difference * LoadFloat(kHalfPercent)));
        lastValue = Single(LoadFloat(place + 16) * LoadFloat(kLastFactor));
    }
    else
    {
        // The level: the middle between darkest and brightest, and half of the way between them
        const double half = LoadFloat(kHalf);
        StoreFloat(middle, Single(Single(LoadFloat(level + 52) + LoadFloat(level + 56)) * half));
        StoreFloat(time, LoadFloat(level + 60));
        StoreFloat(range, Single(Single(LoadFloat(level + 56) - LoadFloat(level + 52)) * half));
        lastValue = LoadFloat(level + 48);
    }
    // Either of them can switch it on
    const uint32_t isOn = Load8(level);
    StoreFloat(last, lastValue);
    return isOn != 0 || usesPlace ? 1 : 0;
})

// Begins to draw pictures while something is loaded: forgets all choices of the renderer, and empties the screen.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824508D0, loading_picture_begin, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPieces = kLoadingPicture + 368, kPieceCount = 2048, kFarAway = 0x447A0000;  // 1000.0
    constexpr uint32_t kPicture = 67;
    GuestFrame frame(ctx, base, 48);
    const uint32_t white = frame.Address(0);
    // It is on, and belongs to this thread; no time at which it ends yet
    Store8(kLoadingPicture, 1);
    Store8(kLoadingPicture + 1, 0);
    Store32(kLoadingPicture + 8, TlsSlot(ctx, tls::kThreadIndex));
    Store32(kLoadingPicture + 28, kNone);
    // All pieces of the ring are far away
    for (uint32_t i = 0; i < kPieceCount; ++i)
        Store32(kPieces + i * 4, kFarAway);
    // Begin with everything 0
    Call(ctx, base, memory_fill, kLoadingPicture + 10136, 0u, 360u);
    Store32(kLoadingPicture + 10496, 0);
    Call(ctx, base, device_forget_choices, 0u);

    // How corners are read, which shaders work, and what may change
    const uint32_t layout = Call(ctx, base, drawing_kind_get_number, 7u, 0u, 0u);
    Call(ctx, base, device_set_vertex_declaration, Load32(kDevice), layout);
    Call(ctx, base, device_set_pixel_shader, Load32(kDevice), Load32(kMenuPixelShaders + 28));
    const uint32_t corners = Load32(kMenuPixelShaders + 60);
    Call(ctx, base, device_set_vertex_shader, Load32(kDevice), corners);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    Call(ctx, base, rasterizer_set_alpha_to_coverage, 0u);
    if (Load32(kAlphaWay) != 0)
    {
        const uint32_t device = Load32(kDevice);
        Store32(kAlphaWay, 0);
        Call(ctx, base, device_set_separate_alpha_blend, device, 0u);
    }
    Call(ctx, base, stencil_choose_way, 0u);
    Call(ctx, base, D3DDevice_SetRenderState_FillMode, Load32(kDevice), 0u);
    Call(ctx, base, D3D_SetRenderState6bit, Load32(kDevice), 0u);
    Call(ctx, base, texture_choose_surface, 0u, 1u);
    Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
    if (Load32(kSamplerSettings) != 1)
    {
        const uint32_t device = Load32(kDevice);
        Store32(kSamplerSettings, 1);
        Call(ctx, base, texture_set_filter_mode, device, 0u, 1u, 1u);
    }
    Call(ctx, base, target_choose_whole_screen);
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat(white + i * 4, LoadFloat(kOne));
    // Everything in its own color
    Call(ctx, base, shader_set_constants, 2u, 1u, white);

    // The whole screen
    const uint32_t height = Call(ctx, base, surface_get_size_at_72, 1u);
    const uint32_t width = Call(ctx, base, surface_get_size_at_68, 1u);
    Call(ctx, base, device_draw_whole_picture, width, height);
    Call(ctx, base, render_target_choose, 0u, kPicture);
    return Call(ctx, base, surface_copy_to_memory, kPicture, 0u, 0u, 0u, 0u);
})

// Draws the next of the pictures while something is loaded. They get darker at the end. Only the thread that began it may do so.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82451168, loading_ring_draw_next, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kWhole = 0x82000C88, kPerMillisecond = 0x82058A48, kScreen = 17;  // 1; 1 / 2900
    const uint32_t thread = TlsSlot(ctx, tls::kThreadIndex);
    if (Load32(kDeviceThread) != thread || Load32(kLoadingPicture + 8) != thread)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t firstAt = frame.Address(0), secondAt = frame.Address(4), to = frame.Address(16), from = frame.Address(32);
    // Empty the screen
    Call(ctx, base, render_target_choose, 0u, kScreen);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    const float one = LoadFloat(kOne), zero = LoadFloat(kZero);
    ctx.f1.f64 = one;
    Call(ctx, base, device_clear_parts, Load32(kDevice), 0u, 0u, 1u, 0u, 0u, 0u);
    // Where the camera is now
    ctx.f1.f64 = LoadFloat(kLoadingPicture + 36);
    ctx.f2.f64 = LoadFloat(kLoadingPicture + 32);
    Call(ctx, base, loading_picture_get_camera, kLoadingPicture + 10100, from, to, 0u, 0u, firstAt, secondAt);
    const double size = ctx.f1.f64;

    // How bright: from the end on it gets darker, for not quite three seconds
    double shown = std::bit_cast<double>(Load64(kWhole));
    if (Load32(kLoadingPicture + 28) != kNone)
    {
        const uint32_t now = Call(ctx, base, system_milliseconds);
        shown = -(double(now - Load32(kLoadingPicture + 28)) * std::bit_cast<double>(Load64(kPerMillisecond)) - shown);
    }
    const double wanted = Single(shown), part = wanted > zero ? (wanted < one ? wanted : double(one)) : double(zero);
    // Everything that shines gets weaker by the same amount
    ctx.f2.f64 = Single(part * LoadFloat(firstAt));
    ctx.f3.f64 = Single(part * LoadFloat(secondAt));
    ctx.f4.f64 = LoadFloat(kLoadingPicture + 32);
    ctx.f1.f64 = Single(part * size);
    return Call(ctx, base, loading_ring_draw, kLoadingPicture + 52, 0u, 0u, 0u, 0u, from, to);
})

// Finds something that belongs to a key in the renderer's table of resources, or makes it if it isn't there yet.
//   In:  r3 {+0 functions: +8 use one, +20 find the key and the size}, r4 which kind of map, r5 the key, r7 where to put the address, or 0,
//        r8 where to put its number in the table, or 0
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82454F20, resource_table_get, {
    constexpr uint32_t kEntries = kLetterStore + 1064, kEntrySize = 20;
    const uint32_t table = ctx.r3.u32, kind = ctx.r4.u32, key = ctx.r5.u32, to = ctx.r7.u32, numberTo = ctx.r8.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t addressAt = frame.Address(0), otherKeyAt = frame.Address(4), sizeAt = frame.Address(8);
    uint32_t found = kNone, address = 0, hasOne = 0;
    const auto Finish = [&] {
        if (numberTo != 0)
            Store32(numberTo, found);
        if (to != 0)
            Store32(to, address);
        return hasOne;
    };
    if (Load8(kLetterStore) == 0)
        return Finish();
    // The key with the number of the map
    const uint32_t maps = Load32(kFontHeader), map = maps != 0 && kind < 16 ? Load32(maps + (kind + 50) * 4) : kNone;
    const uint32_t wholeKey = map != kNone ? map << 16 | (key & 0xFFFF) : kNone;
    found = Call(ctx, base, resource_table_find, table, wholeKey);
    if (found == kNone)
    {
        // Not there under this key. Ask for the picture: perhaps it has another key, which many can share
        if (!True(CallMethod(ctx, base, table, 20, kind, key, ctx.r6.u32, otherKeyAt, sizeAt, addressAt)))
            return Finish();
        const uint32_t otherKey = Load32(otherKeyAt);
        if (otherKey != wholeKey)
            found = Call(ctx, base, resource_table_find, table, otherKey);
        if (found == kNone)
        {
            if (Load32(kDeviceThread) != TlsSlot(ctx, tls::kThreadIndex))
            {
                // Only the thread that draws may add one. The others get it without a number
                if (numberTo == 0)
                {
                    address = Load32(addressAt);
                    hasOne = 1;
                }
                return Finish();
            }
            found = Call(ctx, base, letter_store_add, table, kind, key, otherKey, Load32(sizeAt), Load32(addressAt));
            if (found == kNone)
                return Finish();
        }
    }
    // Tell the table that this one is in use, so that it stays, and hand out its address
    const uint32_t entry = kEntries + found * kEntrySize;
    if (Load8(kUsesEmergencyFont) == 0)
        CallMethod(ctx, base, table, 8, Load32(entry + 4));
    address = Load32(entry + 8);
    hasOne = 1;
    return Finish();
})

// Makes a picture unsharp: first upwards or sideways into another picture, then in the other direction back into the first.
//   In:  r3 the picture, r4 another one of the same size, f1 and f2 how much in each direction
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82456368, picture_blur, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t picture = ctx.r3.u32, other = ctx.r4.u32;
    const double first = ctx.f1.f64, second = ctx.f2.f64, firstSquare = Single(first * first), secondSquare = Single(second * second);
    GuestFrame frame(ctx, base, 256);
    const uint32_t parts = frame.Address(16), places = frame.Address(64);
    Store32(frame.Address(12), 0);  // all of the picture
    MakeBell(ctx, base, parts, first, firstSquare);
    Blur(ctx, base, picture, other, parts, places, secondSquare, 1);
    Call(ctx, base, surface_copy_to_memory, other, 0u, 0u, 0u, 0u);
    if (secondSquare != firstSquare)
        MakeBell(ctx, base, parts, second, secondSquare);
    Store32(frame.Address(12), 0);
    Blur(ctx, base, other, picture, parts, places, firstSquare, 0);
    return ctx.r3.u32;  // whatever the last function left
})

// Empties the lists for things that are drawn from corners made by the game itself. Waits first until the graphics chip has read the
// old ones.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82457040, corner_lists_empty, {
    constexpr uint32_t kFirstSize = 0xF000, kPieceCount = 0x47030, kPieceHeight = 0x47034, kPieces = 0x47038;
    constexpr uint32_t kHowMany[] = { kFirstSize, 0x2F000, 0x47008, 0x47018, 0x47010, 0x47138, 0x4713C, 0x47140, 0x47144, 0x47148, 0x4714C };
    constexpr uint32_t kDivided = 0x820254F8, kDividedSize = 152;
    GuestFrame frame(ctx, base, 16);
    if (const uint32_t device = Load32(kDevice); device != 0)
        Call(ctx, base, D3DDevice_BlockUntilIdle, device);
    for (const uint32_t count : kHowMany)
        Store32(kShaderRecords + count, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, kShaderRecords + kFirstSize + 4, 0u, 0xBFFCu);
    // Begin with everything 0
    Call(ctx, base, memory_fill, kShaderRecords, 0u, kFirstSize);
    Store32(kShaderRecords + kPieceCount, 16);
    Store32(kShaderRecords + kPieces, 0);
    Store32(kShaderRecords + kPieceHeight, 0);
    const uint32_t inPieces = Call(ctx, base, renderer_draws_in_pieces);
    if (!True(inPieces))
        return inPieces;
    // The picture is drawn in several pieces: which ones depends on its size
    const uint32_t pieces = kDivided + (Load32(kSmoothingKind) * 6 + Load32(kPieceLayout)) * kDividedSize;
    Store32(kShaderRecords + kPieceCount, 18);
    Store32(kShaderRecords + kPieceHeight, Load32(pieces + 16));
    Store32(kShaderRecords + kPieces, pieces + 24);
    return inPieces;
})

// Draws over the whole picture with the shader that is chosen now.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82459200, screen_draw_over, {
    ppc::FlushModeOff flushModeOff(ctx);
    // Three corners of a rectangle {x, y, where in a texture: u, v, color}. The chip finds the fourth
    constexpr uint32_t kMinusOne = 0x82032938, kRectangles = 8, kCornerSize = 20;
    GuestFrame frame(ctx, base, 80);
    const uint32_t corners = frame.Address(0);
    const float less = LoadFloat(kMinusOne), one = LoadFloat(kOne), zero = LoadFloat(kZero);
    const float places[3][4] = { { less, one, zero, zero }, { one, one, one, zero }, { less, less, zero, one } };
    for (uint32_t corner = 0; corner < 3; ++corner)
    {
        for (uint32_t i = 0; i < 4; ++i)
            StoreFloat(corners + corner * kCornerSize + i * 4, places[corner][i]);
        Store32(corners + corner * kCornerSize + 16, 0xFFFFFFFF);  // white
    }
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    Call(ctx, base, device_change_block, Load32(kDevice), 0u);
    Call(ctx, base, device_draw_corners_now, Load32(kDevice), kRectangles, 3u, corners, kCornerSize);
    return Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 2u);
})

// How large the vertices of a kind are, and what is read next to them: the light, or numbers for each copy of the thing.
//   In:  r3 the kind of vertices, r4 the kind of numbers for each copy, r5 the way of drawing, r6 where to put them {+0 the vertices, +8
//        for each copy, +16 the light}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8245A5F0, vertex_get_sizes, {
    constexpr uint32_t kUsual = 0, kLight = 1, kCopies = 2;  // which lists of vertex_get_size
    const uint32_t vertices = ctx.r3.u32, copies = ctx.r4.u32, way = ctx.r5.u32, to = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // The points themselves
    Store32(to, 0);
    const uint32_t size = Call(ctx, base, vertex_get_size, kUsual, vertices);
    Store32(to, size);
    uint32_t light = kNone;
    // What else is read depends on the way of drawing
    switch (way)
    {
    case 3: case 13: light = 2; break;
    case 4: light = 3; break;
    case 14: light = 1; break;
    // Many copies of the same thing: numbers for each copy instead of light
    case 6: case 7: case 8: case 12:
    {
        Store32(to + 16, 0);
        const uint32_t copySize = Call(ctx, base, vertex_get_size, kCopies, copies);
        Store32(to + 8, copySize);
        return copySize;
    }
    default: return size;
    }
    // The light that was worked out before for each point
    const uint32_t lightSize = Call(ctx, base, vertex_get_size, kLight, light);
    Store32(to + 16, lightSize);
    Store32(to + 8, 0);
    return lightSize;
})

// Which way something is turned as seen from the camera, for shaders whose look depends on it.
//   In:  r3 how: 1 against the camera's direction, 2 only its own direction, 3 and 4 as seen from the camera's place, f1 a factor, r5 its
//        place, r6 its direction
//   Out: f1 = the angle, where the factor stands for half a turn
// (name unconfirmed)
H3_REPLACE_FLOAT(8245B2D8, shader_angle_to_camera, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kByCamera = 1, kByDirection = 2, kFromCamera = 3, kByPlace = 4 };
    constexpr uint32_t kPerHalfTurn = 0x820008D4;  // 0.31830987: 1 / pi
    const uint32_t how = ctx.r3.u32, thing = ctx.r5.u32, direction = ctx.r6.u32, camera = Load32(kViewNow);
    const uint32_t from = camera + 332, matrix = camera + 468;
    const double factor = ctx.f1.f64;
    const float zero = LoadFloat(kZero);
    GuestFrame frame(ctx, base, 32);
    const auto Get = [](uint32_t address, uint32_t i) { return double(LoadFloat(address + i * 4)); };
    double upwards, sideways;
    // How far does the thing look at the camera, and how far aside?
    if (how == kByCamera || how == kFromCamera)
    {
        const double d[3] = { Get(direction, 0), Get(direction, 1), Get(direction, 2) };
        double c[3];  // where the camera looks, or where the thing is as seen from it
        for (uint32_t i = 0; i < 3; ++i)
            c[i] = how == kByCamera ? Get(from + 12, i) : Single(Get(thing, i) - Get(from, i));
        const double along = Single(d[1] * c[1]);
        sideways = how == kByCamera ? -Single(c[2] * d[2] + Single(d[0] * c[0] + along)) : -Single(d[0] * c[0] + Single(d[2] * c[2] + along));
        // Two directions that stand upright on the thing's own
        const double mx = Get(matrix, 14), my = Get(matrix, 15), mz = Get(matrix, 16);
        const double e0 = Cross(d[1], mz, d[2], my), e1 = Cross(mx, d[2], d[0], mz), e2 = Cross(d[0], my, mx, d[1]);
        const double w0 = Cross(d[2], e1, d[1], e2), w1 = Cross(d[0], e2, d[2], e0), w2 = Cross(d[1], e0, d[0], e1);
        upwards = Single(c[0] * w0 + Single(c[1] * w1 + Single(c[2] * w2)));
    }
    // On the camera's own axes: how far up, and how far aside
    else
    {
        if (how != kByDirection && how != kByPlace)
            return zero;
        double v[3];
        for (uint32_t i = 0; i < 3; ++i)
            v[i] = how == kByDirection ? -Get(direction, i) : Single(Get(thing, i) - Get(from, i));
        const auto Along = [&](uint32_t row) { return Single(Get(matrix, row + 1) * v[1] + Single(Get(matrix, row + 2) * v[2])); };
        upwards = Single(Get(matrix, 14) * v[0] + Along(14));
        sideways = -Single(Get(matrix, 20) * v[0] + Along(20));
    }
    if (upwards == zero)
        return zero;
    // Both together make an angle
    ctx.f1.f64 = upwards;
    ctx.f2.f64 = sideways;
    Call(ctx, base, game_atan2);
    return float(Single(Single(Single(ctx.f1.f64) * factor) * LoadFloat(kPerHalfTurn)));
})

// Gives the numbers of a decal (a mark on a wall) to the shaders: its size, and how strong it is.
//   In:  r3 {+4 (2 bytes) which decal}, r4 the shader {.., +4 its values}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82460AC0, decal_set_shader_numbers, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kDecalSize = 88, kFactors = 0x828C43B0;
    const uint32_t shader = ctx.r4.u32, which = Load32(ctx.r3.u32 + 4) & 0xFFFF;
    GuestFrame frame(ctx, base, 64);
    const uint32_t numbers = frame.Address(0), factors = Load32(kFactors);
    const uint32_t decal = Load32(TlsSlot(ctx, tls::kParticleSystems) + 68) + which * kDecalSize;
    // The decal's definition, one of its parts, and a picture of that part: this has the sizes
    const uint32_t part = Load32(TagData(Load32(decal + 12)) + 48) + Load8(decal + 16) * 68;
    const uint32_t picture = TagData(Load32(Load32(part + 60) + Load16(decal + 10) * 92 + 16));
    // The last number of each row isn't set, as in the original: the shader doesn't read it
    for (uint32_t row = 0; row < 2; ++row)
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(numbers + row * 16 + i * 4, Single(LoadFloat(factors + 16 + (row * 3 + i) * 4) * LoadFloat(picture + 48 + row * 4)));
    StoreFloat(numbers + 32, LoadFloat(picture + 56));
    Store32(numbers + 36, 0);
    Store32(numbers + 40, 0);
    return Call(ctx, base, shader_set_numbers, shader, Load32(shader + 4) + 48, numbers);
})
