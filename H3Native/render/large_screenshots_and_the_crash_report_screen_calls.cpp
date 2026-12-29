// Two things that the player rarely sees: how a part of a large screenshot is finished, and the screen that stays after a crash.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "render/pile_of_views.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080320, input_update);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82088880, async_tasks_update);
H3_GAME_FUNCTION(8208AA70, network_get_cable_state);
H3_GAME_FUNCTION(8208F5E0, online_signin_update);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(82096988, online_service_update);
H3_GAME_FUNCTION(820A3EA0, status_line_print);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(821469E0, textures_set_sharpness);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(82167F60, device_set_high_precision_blend_all);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(8216EDB0, device_set_brightness);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(82184910, device_forget_choices);
H3_GAME_FUNCTION(821849E8, shader_set_color_matrix);
H3_GAME_FUNCTION(82185D90, screen_step_draw);
H3_GAME_FUNCTION(82186130, picture_finish_with_all_effects);
H3_GAME_FUNCTION(82186930, hud_draw_view);
H3_GAME_FUNCTION(8218E730, screen_get_areas);
H3_GAME_FUNCTION(8218EE00, screen_draw_player_fade);
H3_GAME_FUNCTION(8218F918, menu_view_begin);
H3_GAME_FUNCTION(821909C0, screen_draw_scene_overlay);
H3_GAME_FUNCTION(82191318, view_draw_cover_picture);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(82192880, picture_finish);
H3_GAME_FUNCTION(8219A738, csnzappendf);
H3_GAME_FUNCTION(821A01F0, font_set_emergency);
H3_GAME_FUNCTION(821A1F08, controllers_stop_rumble);
H3_GAME_FUNCTION(821A9C08, main_suspend_count_change);
H3_GAME_FUNCTION(821AAB08, crash_write_thread_notes);
H3_GAME_FUNCTION(821AAF98, string_length_256);
H3_GAME_FUNCTION(821AD158, crash_folder_prepare);
H3_GAME_FUNCTION(821C20B8, locks_release_all);
H3_GAME_FUNCTION(821E1160, film_file_close);
H3_GAME_FUNCTION(821E4900, report_get_text);
H3_GAME_FUNCTION(821E4C00, report_send_history);
H3_GAME_FUNCTION(821E4CA8, report_send);
H3_GAME_FUNCTION(8220D230, whole_screen_draw);
H3_GAME_FUNCTION(8220EF98, movie_draw);
H3_GAME_FUNCTION(8239E0E8, user_show_keyboard);
H3_GAME_FUNCTION(823A3668, servers_reset);
H3_GAME_FUNCTION(823A7360, network_transport_initialize);
H3_GAME_FUNCTION(823A74F8, network_begin);
H3_GAME_FUNCTION(823A7710, network_end);
H3_GAME_FUNCTION(823A7A58, report_upload_update);
H3_GAME_FUNCTION(823A7CE0, report_upload_failed);
H3_GAME_FUNCTION(82456548, picture_blur_by);
H3_GAME_FUNCTION(8247F168, view_draw_menus);
H3_GAME_FUNCTION(8258F458, game_abort);
H3_GAME_FUNCTION(8259E540, Sleep);
PPC_EXTERN_FUNC(sub_82589DD8);  // XGetOverlappedResult

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace atomics = h3::native::cseries::atomics;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace shaders = h3::native::shaders;    // the game's own names for the shaders of the whole screen
    namespace surfaces = h3::native::surfaces;  // and for the pictures that it draws into
    namespace tls = h3::native::game::tls;      // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::render::PopView;
    using h3::native::render::PushView;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // ---- a part of a large screenshot ----

    // What screenshot_draw knows about the picture
    namespace screenshot
    {
        enum : uint32_t
        {
            kCamera = 4,       // {.., +96 the nearest distance that is drawn, +100 the farthest}
            kLessHue = 16, kMoreHue = 20,
            kMoreSaturation = 24, kLessSaturation = 28,
            kContrast = 32,
            kBrighter = 36, kDarker = 40,
            kFactors = 44,     // for red, green and blue
            kSubtracted = 56,  // from red, green and blue
            kWidth = 68, kHeight = 72,          // the whole picture
            kPartWidth = 76, kPartHeight = 80,  // one part of it
            kHasDepthOfField = 92,              // (byte) 1: far or near things are out of focus
        };
    }

    // ---- the screen after a crash ----

    // {(4 bytes) 1 while a report is sent, +4 the same when that is over, +8 the same when it was received}
    constexpr uint32_t kReportIsRunning = 0x8296DF30, kReportIsOver = 0x8296DF34, kReportWorked = 0x8296DF38;
    constexpr uint32_t kTextBytes = 0x6000, kDescriptionLetters = 256;

    // Writes behind a text what is known about the sending of the report. The text begins at "text", and has room for kTextBytes
    void AppendProgress(PPCContext& ctx, uint8_t* base, uint32_t text, uint32_t progress)
    {
        if (!True(Call(ctx, base, report_get_text, progress)))
            return;
        uint32_t length = 0;
        while (length < kTextBytes && Load8(text + length) != 0)
            ++length;
        Call(ctx, base, csstrncpy, text + length, progress, kTextBytes - length);
        Store8(text + kTextBytes - 1, 0);
    }

    // Makes a text with one byte for each letter out of what somebody has typed. Other letters than the English ones become "?".
    // Gives how long it is, with the 0 at its end
    uint32_t MakePlainText(uint32_t to, uint32_t typed)
    {
        for (uint32_t i = 0; i < kDescriptionLetters; ++i)
        {
            const uint32_t letter = Load16(typed + i * 2);
            Store8(to + i, i == kDescriptionLetters - 1 ? 0 : letter <= 127 ? letter : '?');
            if (letter == 0)
                return i + 1;
        }
        return kDescriptionLetters;
    }

    // Begins or ends the use of the network when somebody plugs the cable in or pulls it out
    void FollowNetworkCable(PPCContext& ctx, uint8_t* base)
    {
        constexpr uint32_t kLastCableState = 0x8319A484, kCableIsIn = 0x82809DF2;
        uint32_t isIn = Load8(kNetworkCanBeUsed);
        if (isIn == 0)
            return;
        const uint32_t cable = Call(ctx, base, network_get_cable_state);
        if (Load32(kLastCableState) != cable)
            Store32(kLastCableState, cable);
        if ((cable & 1) == 0)
            isIn = 0;
        if (Load8(kCableIsIn) != isIn)
        {
            Store8(kCableIsIn, isIn);
            if (isIn != 0)
                Call(ctx, base, network_begin);
            else
                Call(ctx, base, network_end);
        }
        Call(ctx, base, online_signin_update);
    }
}

// Finishes one part of a large screenshot, after the game's picture was drawn for it: what is out of focus, the colors, and then what lies
// over the picture (menus, the display, a fade, a film). The part ends up in a picture of its own, from where the caller takes it.
//   In:  r3 settings: of the large picture, see "screenshot" above
//        r4 column, r5 row: which part of it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822A40A8, screenshot_finish_part, {
    constexpr uint32_t kLargestFactor = 0x82022850, kSmallestFactor = 0x820334A8;  // 10.0; 0.01
    constexpr uint32_t kGammaFactor = 0x82058B54, kScreenExponent = 0x820397E8;    // 0.51282; 7.0
    constexpr uint32_t kPixelFactors = 9728;  // in the device: four numbers for the shaders of points
    constexpr uint32_t kPictureChoice = kRenderSettings + 8;  // how the picture is finished: 1 as the caller wants it, 3 more simply
    constexpr uint32_t kHasCurveSetting = kRenderSettings + 41, kShowsScreen = 0x828C4346;  // (bytes)
    constexpr uint32_t kMenuViewFunctions = 0x82000E70, kFirstUser = 0;
    enum ViewPart : uint32_t { kViewIsMixed = 660 };
    const uint32_t settings = ctx.r3.u32, column = ctx.r4.u32, row = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 944 - 80);
    // Three things go to other functions on the stack: which area, which part of the picture, and which player's view
    const uint32_t areaForStep = frame.Address(12), partForStep = frame.Address(20), viewForStep = frame.Address(28);
    const uint32_t part = frame.Address(32), factors = frame.Address(80), menuView = frame.Address(96);
    Call(ctx, base, device_forget_choices, 1u);
    const double one = Real(kOne);

    // Depth of field: a copy of the picture that is out of focus. The larger the whole picture is, the more points it is spread over
    if (Load8(settings + screenshot::kHasDepthOfField) != 0)
    {
        constexpr uint32_t kSmallestBlur = 0x82001B78, kAlreadyBlurred = 0x82022C0C, kShare = 0x82033BC0;  // 0.004; 2.5; 0.25
        constexpr uint32_t kBlur = 48;  // of the state of the depth of field
        Store32(areaForStep, 0);
        Store8(kTargetsAreSplit, 0);
        ctx.f1.f64 = one;
        ctx.f2.f64 = one;
        ctx.f3.f64 = one;
        ctx.f4.f64 = one;
        Call(ctx, base, screen_step_draw, shaders::kCopy, surfaces::kAccumLDR, surfaces::kAuxDepthOfField, 2u, 1u);
        Call(ctx, base, surface_copy_to_memory, surfaces::kAuxDepthOfField, 0u, 0u, 0u, 0u);
        // Two blurs one after the other add up like the sides of a right triangle. The step above makes the picture a bit softer already
        const double wanted = Real(TlsSlot(ctx, tls::kDepthOfField) + kBlur), smallest = Real(kSmallestBlur);
        const double missing = Single(std::sqrt(Single(Single(wanted * wanted) - Real(kAlreadyBlurred))));
        const double blur = Single((missing > smallest ? missing : smallest) * Real(kShare));
        const double width = Single(ToReal(Load32(settings + screenshot::kWidth)));
        const double height = Single(ToReal(Load32(settings + screenshot::kHeight)));
        ctx.f1.f64 = Single(Single(width * blur) / Single(ToReal(Load32(kScreenWidth))));
        ctx.f2.f64 = Single(Single(height * blur) / Single(ToReal(Load32(kScreenHeight))));
        Call(ctx, base, picture_blur_by);
    }

    // When several pictures are added up, there must be room for more than the usual brightness
    const uint32_t isAddedUp = Load8(kScreenshotIsFirst);
    const uint32_t target = isAddedUp != 0 ? surfaces::kScreenshotComposite16f : surfaces::kScreenshotComposite16i;
    // Where the whole picture lies, seen from this part: its left, right, top and bottom edge, with the width and height of the screen as 1
    const auto StoreEdges = [&](uint32_t to, uint32_t size, uint32_t whole, uint32_t partSize, uint32_t number) {
        const double ofScreen = Single(ToReal(size)), half = Real(kHalf);
        const double before = -Single(Single(ToReal(size - partSize)) * half - Single(ToReal(partSize * number)));
        const double first = -Single(before / ofScreen);
        StoreFloat(to, first);
        StoreFloat(to + 4, Single(Single(Single(ToReal(whole)) / ofScreen) + first));
    };
    StoreEdges(part, Load32(kScreenWidth), Load32(settings + screenshot::kWidth), Load32(settings + screenshot::kPartWidth), column);
    StoreEdges(part + 8, Load32(kScreenHeight), Load32(settings + screenshot::kHeight), Load32(settings + screenshot::kPartHeight), row);

    // The colors: which ones, how strong, how different and how bright
    ctx.f1.f64 = Single(Real(settings + screenshot::kMoreHue) - Real(settings + screenshot::kLessHue));
    ctx.f2.f64 = Single(Real(settings + screenshot::kMoreSaturation) - Real(settings + screenshot::kLessSaturation));
    ctx.f3.f64 = Real(settings + screenshot::kContrast);
    Call(ctx, base, shader_set_color_matrix, TlsSlot(ctx, tls::kHueSaturation), 0u, 0u, 0u, settings + screenshot::kFactors,
        settings + screenshot::kSubtracted);
    const double smallest = Real(kSmallestFactor), largest = Real(kLargestFactor);
    const double bright = Single(Single(Real(settings + screenshot::kBrighter) + one) - Real(settings + screenshot::kDarker));
    const double factor = !(bright > smallest) ? smallest : bright < largest ? bright : largest;
    // The four numbers are a row of the shaders' numbers. The bit says that the row is new
    const uint32_t device = Load32(kDevice);
    for (uint32_t i = 4; i-- > 0;)
        StoreFloat(factors + i * 4, factor);
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat(device + kPixelFactors + i * 4, Real(factors + i * 4));
    Store64(device + 8, Load64(device + 8) | 32);

    // Put the picture together
    const uint32_t choiceBefore = Load32(kPictureChoice);
    Store32(kPictureChoice, 1);
    if (Load8(kScreenshotIsFirst) != 0)
        Store32(kPictureChoice, 3);
    const uint32_t hasCurve = Load8(kScreenshotIsFirst) == 0 && Load8(kFrameState) == 0 && Load8(kHasCurveSetting) != 0 ? 1u : 0u;
    const uint32_t hasDepthOfField = Load8(settings + screenshot::kHasDepthOfField);
    const uint32_t shader = hasDepthOfField != 0 && Load8(kScreenshotIsFirst) == 0 ? shaders::kScreenshotCombineDof : shaders::kScreenshotCombine;
    const uint32_t camera = Load32(settings + screenshot::kCamera), isAlone = Load8(kScreenshotIsFirst) == 0 ? 1u : 0u;
    Store32(viewForStep, 0);
    Store32(areaForStep, 0);
    Store32(partForStep, part);
    ctx.f1.f64 = one;
    ctx.f2.f64 = Real(camera + 96);
    ctx.f3.f64 = Real(camera + 100);
    Call(ctx, base, picture_finish_with_all_effects, shader, target, surfaces::kAuxSmall, 0u, hasCurve, isAlone, hasDepthOfField);

    // What lies over the picture, unless several pictures are added up
    if (Load8(kShowsScreen) != 0 && Load8(kScreenshotIsFirst) == 0)
    {
        const uint32_t cameraNow = Load32(settings + screenshot::kCamera);
        Store32(kViewNow, cameraNow);
        PushView(ctx, base, cameraNow);
        Call(ctx, base, render_target_choose, 0u, target);
        ctx.f1.f64 = one;
        ctx.f2.f64 = one;
        ctx.f3.f64 = Real(kScreenExponent);
        Call(ctx, base, device_set_brightness, 0u, 0u, 0u, 1u);
        Call(ctx, base, screen_get_areas, 0u, 0u, part);
        Call(ctx, base, device_set_high_precision_blend_all);
        Call(ctx, base, render_target_choose, 0u, target);
        Call(ctx, base, render_target_choose, 1u, surfaces::kNone);
        Call(ctx, base, view_draw_menus, kMenus, 0u, 0u, part, 1u);
        Call(ctx, base, hud_draw_view, kFirstUser);
        Call(ctx, base, screen_draw_player_fade, kFirstUser);
        PopView(ctx, base);

        // Then in a view of its own: a short film, titles and black bars, and the picture that covers everything
        Store8(menuView + kViewIsMixed, 0);
        Store32(kViewNow, 0);
        Store32(menuView, kMenuViewFunctions);
        Call(ctx, base, menu_view_begin, menuView, 0u, target);
        PushView(ctx, base, menuView);
        if (Load8(kMoviesAreReady) != 0 && Load8(kMovieRuns) != 0)
            Call(ctx, base, movie_draw);
        Call(ctx, base, screen_draw_scene_overlay, 1u, 1u);
        Store8(menuView + kViewIsMixed, 1);
        Call(ctx, base, view_draw_cover_picture, menuView);
        PopView(ctx, base);
    }

    // Take it out of the chip's own memory. A picture that isn't added to others gets the usual curve of brightness at last, and 8 bits
    uint32_t result = Call(ctx, base, surface_copy_to_memory, target, 0u, 0u, 0u, 0u);
    if (Load8(kScreenshotIsFirst) == 0)
    {
        Call(ctx, base, device_forget_choices, 0u);
        Store32(areaForStep, 0);
        ctx.f1.f64 = Real(kGammaFactor);
        ctx.f2.f64 = one;
        ctx.f3.f64 = one;
        ctx.f4.f64 = one;
        Call(ctx, base, screen_step_draw, shaders::kGammaCorrect, target, surfaces::kScreenshotComposite8bit, 1u, 1u);
        result = Call(ctx, base, surface_copy_to_memory, surfaces::kScreenshotComposite8bit, 0u, 0u, 0u, 0u);
    }
    Store32(kPictureChoice, choiceBefore);
    return result;
})

// After a crash: stops the game, asks the player what they were doing, and sends the report to the makers of the game. It draws a screen of
// its own that says how far this is, and doesn't come back: the console has to be turned off. (Only versions for testing show it.)
//   In:  nothing
//   Out: r3 = 0, but only for a second crash, and only if that may end the program
// (name unconfirmed)
H3_REPLACE_INT(821AA498, crash_report_ask_and_send, {
    constexpr uint32_t kHasBegun = 0x8319A3E4, kIsTest = 0x8319A3E5, kMayEnd = 0x8319A3E6;  // (bytes)
    // (Bytes) 1: nobody is there to answer; the reports of the program's tests are made this way. The second one only drops the question
    constexpr uint32_t kIsAlone = 0x828A1EFD, kAsksNothing = 0x828A1EFE, kSendsNothing = 0x828A1F74;
    constexpr uint32_t kServersAreReset = kServerConnections + 1, kServersLock = 28;
    constexpr uint32_t kTransfer = 0x83088818, kTransferSecond = 0x8308A0FC;  // two numbers of a transfer of files; both -1 for none
    constexpr uint32_t kReadsText = 2, kIsWaiting = 997;                     // the console's word for "not finished"
    constexpr uint32_t kTimeName = 0x8203B284, kTimeText = 0x82000D3C;       // "system_milliseconds", "time %d"
    constexpr uint32_t kTestName = 0x8203AE48, kTestText = 0x8203AE44, kTestKind = 0x8203B27C;  // "test-type", "%s", "default"
    constexpr uint32_t kKeyboardTitle = 0x8203B408, kKeyboardText = 0x8203B298, kEmptyText = 0x82000A74;  // "Help us out!", ..
    constexpr uint32_t kTestDescription = 0x8203B424;                                                     // "crash fast"
    // "Oops, something bad happened! ..", and the same with "(Please don't reboot)"
    constexpr uint32_t kSorry = 0x8203B430, kSorryDontReboot = 0x8203B488;
    enum Screen : uint32_t { kUsualScreen = 4, kReportWasSent = 5 };  // for whole_screen_draw
    GuestFrame frame(ctx, base, 27200 - 80);
    const uint32_t isOverAt = frame.Address(32), wasSentAt = frame.Address(33), reportsAt = frame.Address(36), task = frame.Address(48);
    const uint32_t testDescription = frame.Address(80), emptyText = frame.Address(336), plain = frame.Address(592), typed = frame.Address(848);
    const uint32_t progress = frame.Address(1360), text = frame.Address(2384);

    Call(ctx, base, main_suspend_count_change, 1u);
    if (Load8(kHasBegun) != 0)
    {
        // It has crashed again while this was going on
        if (Load8(kMayEnd) == 0)
            for (;;)
                atomics::Barrier();
        Call(ctx, base, game_abort);
        Call(ctx, base, main_suspend_count_change, 0u);
        return 0;
    }

    // Stop everything else, and let go of what the crashed thread may have kept for itself
    Store8(emptyText, 0);
    Call(ctx, base, main_suspend_count_change, 1u);
    Call(ctx, base, locks_release_all);
    Call(ctx, base, crash_folder_prepare);
    Call(ctx, base, system_milliseconds);
    Store8(isOverAt, 0);
    Store8(wasSentAt, 0);
    const bool isShown = Load8(kCrashReportsAreShown) != 0 || Load8(kCrashReportsAreFull) != 0;
    Store8(kHasBegun, 1);
    Call(ctx, base, status_line_print, kTimeName, kTimeText, Call(ctx, base, system_milliseconds));
    Call(ctx, base, crash_write_thread_notes, 0u);
    // From now on: letters that are always there, the network, no rumbling, and nobody who wants to show lines of text
    Call(ctx, base, font_set_emergency);
    Call(ctx, base, network_transport_initialize);
    Call(ctx, base, controllers_stop_rumble);
    Store32(kStatusShowFunction, 0);
    Store32(kStatusReportFunction, 0);
    Store32(kStatusHideFunction, 0);
    Store32(kStatusFunctionValue, 0);
    Call(ctx, base, film_file_close);
    Call(ctx, base, lock_take, kServersLock);
    Call(ctx, base, servers_reset, kServerConnections);
    Store8(kServersAreReset, 1);
    Call(ctx, base, lock_release, kServersLock);
    // A report about a match that is just being sent has to stand back, and so has a transfer of files
    const uint32_t reportsAreWanted = Load8(kReportsAreWanted);
    Store32(reportsAt, kReportsAreAllowed);
    if (reportsAreWanted != 0 && Load32(kReportStep) != 0)
        Call(ctx, base, report_upload_failed, 1u);
    if (Load32(kTransferSecond) == kNone)
        Store32(kTransfer, kNone);
    if (Load8(kIsTest) != 0)
    {
        // Settings for a program that tests itself
        Store8(0x82737703, 1);
        Store8(0x828A1F00, 1);
        Store8(0x828A1EFC, 1);
        Store8(kAsksNothing, 1);
        Store8(kSendsNothing, 0);
        Call(ctx, base, status_line_print, kTestName, kTestText, kTestKind);
    }

    // Begin to send the report. Another thread does that, and tells with these three numbers how far it is
    Store8(emptyText, 0);
    for (const uint32_t number : {kReportIsOver, kReportIsRunning, kReportWorked})
    {
        atomics::Barrier();
        atomics::Exchange(base, number, 0u);
    }
    atomics::Barrier();
    uint32_t sendsNothing = Load8(kSendsNothing);
    if (sendsNothing == 0)
    {
        Call(ctx, base, report_send);
        sendsNothing = Load8(kSendsNothing);
    }
    const bool isSending = Load32(kReportIsRunning) != 0;
    atomics::Barrier();

    // "Please enter a description of what you were doing": the console shows its keyboard
    bool isAsking = Load8(kIsAlone) != 0;
    if (!isAsking && isShown && sendsNothing == 0 && Load8(kAsksNothing) == 0)
    {
        SetToZero(task, 28);
        isAsking = Call(ctx, base, user_show_keyboard, 0u, kReadsText, kEmptyText, kKeyboardTitle, kKeyboardText, typed, kDescriptionLetters, task)
            == kIsWaiting;
    }

    // From here on the program does nothing but draw this screen, and look after the network
    for (;;)
    {
        const uint32_t chip = Call(ctx, base, graphics_chip_take);
        Call(ctx, base, system_milliseconds);
        if (isShown)
        {
            Call(ctx, base, textures_set_sharpness);
            Call(ctx, base, depth_target_choose, surfaces::kDepthStencil);
            Call(ctx, base, render_target_choose, 0u, surfaces::kAccumLDR);
            Call(ctx, base, render_target_choose, 1u, surfaces::kNone);
            Call(ctx, base, render_target_choose, 2u, surfaces::kNone);
            Call(ctx, base, render_target_choose, 3u, surfaces::kNone);
        }
        Store8(text, 0);
        if (isSending)
            AppendProgress(ctx, base, text, progress);

        // Has the player finished typing? Then that is sent, too
        if (isAsking && Load8(kIsAlone) != 0)
        {
            isAsking = false;
            Call(ctx, base, csstrncpy, testDescription, kTestDescription, kDescriptionLetters);
            Store8(testDescription + kDescriptionLetters - 1, 0);
            const uint32_t length = Call(ctx, base, string_length_256, testDescription);
            Call(ctx, base, report_send_history, testDescription, length + 1);
        }
        else if (isAsking && Load32(task) != kIsWaiting)
        {
            isAsking = false;
            if (Call(ctx, base, sub_82589DD8, task, 0u, 0u) == 0)
                if (const uint32_t length = MakePlainText(plain, typed); length > 1)
                    Call(ctx, base, report_send_history, plain, length);
        }

        // While the report is on its way, the end of the text changes every second
        const uint32_t isOver = Load8(isOverAt);
        uint32_t screen = kUsualScreen;
        if (isOver == 0)
        {
            const bool isOddSecond = (Call(ctx, base, time_get_seconds, 0u) & 1) != 0;
            Call(ctx, base, csnzappendf, text, kTextBytes, isOddSecond ? kSorry : kSorryDontReboot);
        }
        else if (Load8(wasSentAt) != 0)
        {
            screen = kReportWasSent;
        }
        if (isShown)
        {
            Call(ctx, base, whole_screen_draw, screen, text);
            Call(ctx, base, picture_finish);
        }

        // What still has to go on: work in the background, controllers, and the network
        Call(ctx, base, async_tasks_update);
        Call(ctx, base, input_update);
        Call(ctx, base, online_service_update, kServerConnections);
        if (Load8(kReportsAreWanted) != 0 && !True(Call(ctx, base, report_upload_update)))
            if (Load32(Load32(reportsAt) + (kReportStep - kReportsAreAllowed)) != 0)
                Call(ctx, base, report_upload_failed, 0u);
        FollowNetworkCable(ctx, base);

        // How far is the report?
        if (isSending && isOver == 0)
        {
            const auto Read = [&](uint32_t number) {
                const uint32_t value = Load32(number);
                atomics::Barrier();
                return value;
            };
            Store8(wasSentAt, Read(kReportIsOver) != 0 && Read(kReportWorked) != 0 ? 1 : 0);
            Store8(isOverAt, Read(kReportIsRunning) == 0 && Read(kReportIsOver) == 1 ? 1 : 0);
        }
        Call(ctx, base, Sleep, 0u);
        Call(ctx, base, graphics_chip_release, chip);
    }
})
