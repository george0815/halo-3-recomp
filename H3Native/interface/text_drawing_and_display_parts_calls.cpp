// Text on the screen: reading its characters and commands, finding where a line ends, drawing it, and the C library's printing of wide
// text; and what each player's display shows in the end: marks, bars, icons and the numbers of a screen effect.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"

#include <bit>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82082F00, crt_data_block_get);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82089778, menu_messages_find);
H3_GAME_FUNCTION(8208B288, menu_page_find_for_controller);
H3_GAME_FUNCTION(8208B370, controller_get_output_user);
H3_GAME_FUNCTION(8208CC70, game_may_pause);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(82101E00, get_last_error_thunk);
H3_GAME_FUNCTION(82103AD8, get_current_thread_id);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(82166490, controller_get_fade);
H3_GAME_FUNCTION(82166568, screen_get_fade);
H3_GAME_FUNCTION(821665F8, screen_layer_prepare);
H3_GAME_FUNCTION(8216A978, chud_widget_draw);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(8217A188, device_set_pixel_constants);
H3_GAME_FUNCTION(82185D90, screen_step_draw);
H3_GAME_FUNCTION(82186B80, hud_get_color);
H3_GAME_FUNCTION(82187790, crt_errno_address);
H3_GAME_FUNCTION(821877C8, crt_get_thread_data);
H3_GAME_FUNCTION(82187888, crt_prepare_thread);
H3_GAME_FUNCTION(821878D0, set_last_error_thunk);
H3_GAME_FUNCTION(821885A0, character_to_wide);
H3_GAME_FUNCTION(821898A0, scissor_set_rectangle);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(82189D60, text_read_next);
H3_GAME_FUNCTION(8218AF38, font_get_pair_correction);
H3_GAME_FUNCTION(8218B4D0, real_argb_color_to_pixel32);
H3_GAME_FUNCTION(8218BC20, motion_tracker_draw);
H3_GAME_FUNCTION(8218C630, screen_marks_draw);
H3_GAME_FUNCTION(8218D498, hud_draw_game_parts);
H3_GAME_FUNCTION(8218E438, hud_draw_effect_numbers);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(8218EC50, menu_is_open_for_user);
H3_GAME_FUNCTION(82192118, render_object_list_constructor);
H3_GAME_FUNCTION(8219A738, csnzappendf);
H3_GAME_FUNCTION(821AB328, character_is_space);
H3_GAME_FUNCTION(821AB390, text_can_break_between);
H3_GAME_FUNCTION(82290508, text_draw_utf8);
H3_GAME_FUNCTION(822987C8, pixel32_to_real_argb);
H3_GAME_FUNCTION(82454E40, resource_table_find);
H3_GAME_FUNCTION(82454F20, resource_table_get);
H3_GAME_FUNCTION(82472128, player_sees_through_helmet);
H3_GAME_FUNCTION(824721F0, player_display_is_shown);
H3_GAME_FUNCTION(82472B88, player_has_motion_sensor);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82487FD0, visor_ring_draw);
H3_GAME_FUNCTION(82488100, screen_effect_set_numbers);
H3_GAME_FUNCTION(82488460, screen_glow_draw);
H3_GAME_FUNCTION(824886F0, screen_effect_draw);
H3_GAME_FUNCTION(8249BA60, display_get_anchor_matrix);
H3_GAME_FUNCTION(8249C9D8, chud_animation_apply);
H3_GAME_FUNCTION(8249CEC8, visor_part_prepare);
H3_GAME_FUNCTION(8249DE08, interface_text_measure);
H3_GAME_FUNCTION(8249ED78, visor_piece_draw);
H3_GAME_FUNCTION(8249F130, pixel32_to_real_rgba_color);
H3_GAME_FUNCTION(8249F1B8, chud_draw_state_initialize);
H3_GAME_FUNCTION(824A07D0, hud_prepare_full_picture);
H3_GAME_FUNCTION(824EFF20, dynamic_picture_give_back);
H3_GAME_FUNCTION(8258F820, isleadbyte);
PPC_EXTERN_FUNC(sub_8258F860);
H3_GAME_FUNCTION(82590D78, game_free);
H3_GAME_FUNCTION(82590DD8, crt_malloc);
H3_GAME_FUNCTION(825917C8, crt_calloc);
H3_GAME_FUNCTION(82591FF8, crt_get_printf_count_output);
H3_GAME_FUNCTION(825932B0, invalid_parameter);
H3_GAME_FUNCTION(82594B50, crt_write_wide_letter);
H3_GAME_FUNCTION(8259AD00, crt_wide_format_values);
H3_GAME_FUNCTION(825A0410, OutputDebugStringW);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
PPC_EXTERN_FUNC(__imp__KeTlsGetValue);
PPC_EXTERN_FUNC(__imp__KeTlsSetValue);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kViews = 4, kHudBytes = 10368;  // slot: what each player's display shows
    constexpr uint32_t kNumberToUnit = 0x82039294;     // 1/255
    constexpr uint32_t kColorsBytes = 520, kColorsOffset = 4;

    bool Bit(uint32_t bits, uint32_t bit) { return (bits >> bit & 1) != 0; }

    // One of the colors in a table, both numbers brought into their limits
    uint32_t DisplayColor(int32_t table, int32_t color)
    {
        const uint32_t settings = Load32(kDisplaySettings);
        const int32_t count = int32_t(Load32(settings));
        if (count <= 0)
            return 0;
        table = std::min(std::max(table, 0), count - 1);
        color = std::min(std::max(color, 0), 27);
        return Load32(Load32(settings + 4) + uint32_t(table) * kColorsBytes + kColorsOffset + uint32_t(color) * 4);
    }

    // Draws everything in one of a view's two lists of things on the display {.., +2 which kind, .., +12 the next one, or -1}
    void DrawHudList(PPCContext& ctx, uint8_t* base, uint32_t view, uint32_t listOffset)
    {
        constexpr uint32_t kThings = 680, kThingBytes = 24, kKindsPerView = 864, kKindBytes = 12;
        uint32_t index = Load32(TlsSlot(ctx, tls::kChudUserData) + view * kHudBytes + listOffset);
        while (index != kNone)
        {
            const uint32_t thing = TlsElement(ctx, kThings + view * 4, index, kThingBytes);
            const uint32_t kind = uint32_t(Byte(thing + 2)) + view * kKindsPerView;
            Call(ctx, base, chud_widget_draw, view, thing, Load32(TlsSlot(ctx, tls::kChudUserData) + kind * kKindBytes), 0u);
            index = Load32(thing + 12);
        }
    }

    // Writes a matrix that turns nothing and moves by one distance to the side {size, 3 directions, the place}
    void WriteSideMatrix(uint32_t matrix, float distance)
    {
        for (uint32_t i = 0; i < 13; ++i)
            StoreFloat(matrix + i * 4, i == 0 || i == 1 || i == 5 || i == 9 ? 1.0f : 0.0f);
        StoreFloat(matrix + 44, distance);
    }

    // A piece of the display {where, +8 0, +12 and +16 its size, +20 and +24 an offset, .., +44 -1, .., +52 left, right, top, bottom}
    void PlacePiece(uint32_t piece, float acrossPart, float downPart, float size, float offsetX, float offsetY)
    {
        const float left = float(Real(piece + 52)), right = float(Real(piece + 56));
        const float top = float(Real(piece + 60)), bottom = float(Real(piece + 64));
        StoreFloat(piece, std::fma(right - left, acrossPart, left));
        StoreFloat(piece + 4, std::fma(bottom - top, downPart, top));
        for (const uint32_t at : {8u, 28u, 32u, 36u, 40u})
            StoreFloat(piece + at, 0.0f);
        StoreFloat(piece + 12, size);
        StoreFloat(piece + 16, size);
        StoreFloat(piece + 20, offsetX);
        StoreFloat(piece + 24, offsetY);
    }

    void ReleaseLock(PPCContext& ctx, uint8_t* base, uint32_t which)
    {
        const uint32_t lock = kLocks + which * 36;
        h3::native::cseries::atomics::Add(base, lock + 8, -1);
        Call(ctx, base, __imp__RtlLeaveCriticalSection, lock + 12);
    }

    // The C library: where it keeps which place of a thread is its own, and with which functions it reads and sets that
    constexpr uint32_t kThreadPlace = 0x82720894, kGetterPlace = 0x82720898, kSetThreadPlace = 0x827C8BDC, kGetter = 0x827C8BD8;
}

// Draws two layers of the screen one after the other: the first one as it is, the second one in a color.
//   In:  r3 the picture; r4 the target; f1, f2 and f3 the color
// (name unconfirmed)
H3_REPLACE_INT(82186058, screen_draw_two_steps, {
    constexpr uint32_t kNumbers = 0x8204AE90, kFirstStep = 11, kSecondStep = 34;
    const uint32_t picture = ctx.r3.u32, target = ctx.r4.u32;
    const double red = ctx.f1.f64, green = ctx.f2.f64, blue = ctx.f3.f64;
    GuestFrame frame(ctx, base, 80);
    const uint32_t lastArgument = frame.Address(12);  // the tenth one, which no register is left for
    const auto Draw = [&](uint32_t step, uint32_t from, uint32_t to, double r, double g, double b) {
        ctx.f1.f64 = r;
        ctx.f2.f64 = g;
        ctx.f3.f64 = b;
        ctx.f4.f64 = 1.0;
        Store32(lastArgument, 0);
        Call(ctx, base, screen_step_draw, step, from, to, 2u, 1u);
    };
    // The first step goes into the other picture; what comes out is kept, because the second step reads it
    Draw(kFirstStep, picture, target, 1.0, 1.0, 1.0);
    Call(ctx, base, surface_copy_to_memory, target, 0u, 0u, 0u, 0u);
    Call(ctx, base, device_set_pixel_constants, Load32(kGraphicsDevice), 3u, kNumbers, 5u, Whole{uint64_t(3) << 62});
    Draw(kSecondStep, target, picture, red, green, blue);
    return ctx.r3.u32;
})

// Draws a player's display: the list of things in front, the motion tracker, marks, bars and icons; then a screen effect, if there is one.
//   In:  r3 which of the four views
// (name unconfirmed)
H3_REPLACE_INT(82186930, hud_draw_view, {
    constexpr uint32_t kFade = 568, kFrontList = 5504, kScreen = 17, kGlow = 67;
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const auto HudAt = [&](uint32_t offset) { return TlsSlot(ctx, tls::kChudUserData) + view * kHudBytes + offset; };
    const bool isShown = True(Call(ctx, base, player_sees_through_helmet, view));
    if (isShown && Load32(kDisplaySettings) != 0 && view < kViews)
    {
        // How visible all of it is
        const double fade = Real(HudAt(kFade));
        Call(ctx, base, controller_get_fade, view);
        const double controllerFade = ctx.f1.f64;
        Call(ctx, base, screen_get_fade);
        ctx.f1.f64 = Single(Single(controllerFade * ctx.f1.f64) * fade);
        // The list of things in front, the motion tracker, marks at places and players, the parts of the game, an effect
        if (True(Call(ctx, base, screen_layer_prepare, view, 0u, 1u, 0u)))
        {
            DrawHudList(ctx, base, view, kFrontList);
            if (True(Call(ctx, base, player_has_motion_sensor, view)))
                Call(ctx, base, motion_tracker_draw, HudAt(580));
            if (Load8(TlsSlot(ctx, tls::kPlayersGlobals) + 216) == 0)
                Call(ctx, base, screen_marks_draw, HudAt(5684), view);
            Call(ctx, base, hud_draw_game_parts, HudAt(8112), view);
            Call(ctx, base, hud_draw_effect_numbers, HudAt(5208), view);
        }
    }
    // In the campaign there can be an effect over all of it (Cortana's or the Gravemind's voice)
    const auto HasEffect = [&] { return Load32(TlsSlot(ctx, tls::kCortanaEffect)) != kNone; };
    if (!HasEffect() || Load32(kDisplaySettings) == 0 || view >= kViews)
        return ctx.r3.u32;
    ctx.f1.f64 = 1.0;
    if (!True(Call(ctx, base, screen_layer_prepare, view, 0u, 1u, 0u)) || !HasEffect())
        return ctx.r3.u32;
    Call(ctx, base, screen_effect_set_numbers);
    Call(ctx, base, render_target_choose, 0u, kGlow);
    Call(ctx, base, surface_copy_to_memory, kGlow, 0u, 0u, 0u, 0u);
    Call(ctx, base, screen_glow_draw);
    Call(ctx, base, visor_ring_draw);
    Call(ctx, base, surface_copy_to_memory, kScreen, 0u, 0u, 0u, 0u);
    Call(ctx, base, screen_effect_draw);
    return ctx.r3.u32;
})

// Gets a color of the display.
//   In:  r3 a number that isn't used; r4 which table; r5 which color in it
//   Out: r3 = the color, or 0 if there are no tables
// (name unconfirmed)
H3_REPLACE_INT(82186B80, hud_get_color, {
    Store32(ctx.r1.u32 + 20, ctx.r3.u32);  // the original keeps its first argument in the caller's part of the stack
    return DisplayColor(ctx.r4.s32, ctx.r5.s32);
})

// Writes numbers and texts into a wide text, as a form says; with the language that is set.
//   In:  r3 the text; r4 how much fits there; r5 how much to write; r6 the form; r7 the numbers
// (name unconfirmed)
H3_REPLACE_INT(82187780, crt_wide_print, {
    return Call(ctx, base, sub_8258F860, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, 0u, ctx.r7.u32);
})

// Gets where the C library keeps the number of this thread's last error.
//   Out: r3 = the address
// (name unconfirmed)
H3_REPLACE_INT(82187790, crt_errno_address, {
    constexpr uint32_t kForAll = 0x82720F88;  // when there is no place for this thread
    GuestFrame frame(ctx, base, 16);
    const uint32_t thread = Call(ctx, base, crt_get_thread_data);
    return thread == 0 ? kForAll : thread + 8;
})

// Gets what the C library knows about this thread, and makes it if there is nothing yet. The system's last error stays what it was.
//   Out: r3 = 196 bytes {the thread's number, -1, +8 the last error, .., +20 1, .., +92 the letters' table}, or 0
// (name unconfirmed)
H3_REPLACE_INT(821877C8, crt_get_thread_data, {
    constexpr uint32_t kThreadBytes = 196, kLetters = 0x827210B0;
    GuestFrame frame(ctx, base, 32);
    // All that is called here may change the last error, so it is kept and put back
    const uint32_t lastError = Call(ctx, base, get_last_error_thunk);
    Call(ctx, base, crt_prepare_thread);
    const uint32_t place = Load32(kThreadPlace), get = Call(ctx, base, __imp__KeTlsGetValue, Load32(kGetterPlace));
    // Has this thread its own block already?
    uint32_t thread = CallIndirect(ctx, base, get, place);
    if (thread == 0)
    {
        thread = Call(ctx, base, crt_calloc, 1u, kThreadBytes);
        if (thread != 0)
        {
            // Note it for this thread, and fill it in
            if (CallIndirect(ctx, base, Load32(kSetThreadPlace), Load32(kThreadPlace), thread) == 0)
            {
                Call(ctx, base, game_free, thread);
                thread = 0;
            }
            else
            {
                Store32(thread + 20, 1);
                Store32(thread + 92, kLetters);
                Store32(thread, Call(ctx, base, get_current_thread_id));
                Store32(thread + 4, kNone);
            }
        }
    }
    Call(ctx, base, set_last_error_thunk, lastError);
    return thread;
})

// Makes sure that this thread knows the function with which the C library reads its own place of a thread.
// (name unconfirmed)
H3_REPLACE_INT(82187888, crt_prepare_thread, {
    GuestFrame frame(ctx, base, 16);
    if (Call(ctx, base, __imp__KeTlsGetValue, Load32(kGetterPlace)) == 0)
        Call(ctx, base, __imp__KeTlsSetValue, Load32(kGetterPlace), Load32(kGetter));
    return ctx.r3.u32;
})

// Prints a wide text with numbers and texts in it, as a form says ("%d", "%s" ..). This is the C library's "_woutput".
//   In:  r3 where to print {.., +8 the memory, or 0, +12 bits}; r4 the form; r6 the numbers and texts, 8 bytes each
//   Out: r3 = how many letters, or -1
// (name unconfirmed)
H3_REPLACE_INT(82187A40, crt_wide_output, {
    // What a letter means in the form, and what comes after it: {the classes of the letters from ' ' to 'x'}, mixed with 9 states for each
    constexpr uint32_t kSteps = 0x82004028;
    enum { kPlain = 0, kPercent = 1, kFlag = 2, kWidth = 3, kDot = 4, kPrecision = 5, kSize = 6, kType = 7, kWrong = 8 };
    enum { kPlus = 1, kSpace = 2, kLeft = 4, kZeros = 8, kLong = 0x10, kShort = 0x20, kSigned = 0x40, kOther = 0x80, kNegative = 0x100,
           kOctalZero = 0x200, kWide = 0x800, kLongLong = 0x1000, k64Bits = 0x8000 };
    constexpr uint32_t kNullText = 0x820037A4, kNullWideText = 0x820037A8;
    constexpr uint32_t kBadArgument = 22, kBadLetter = 42;               // errors
    constexpr int32_t kBufferBytes = 512, kMostPrecision = 163;
    constexpr uint32_t kConsoleLetters = 512;
    const uint32_t stream = ctx.r3.u32;
    uint32_t form = ctx.r4.u32, arguments = ctx.r6.u32;
    GuestFrame frame(ctx, base, 2256);
    const uint32_t writtenAt = frame.Address(0), letterAt = frame.Address(4), narrowAt = frame.Address(6), prefix = frame.Address(8);
    const uint32_t fraction = frame.Address(32), buffer = frame.Address(48), console = frame.Address(1072);

    const auto Fail = [&] {
        Store32(Call(ctx, base, crt_errno_address), kBadArgument);
        Call(ctx, base, invalid_parameter, 0u, 0u, 0u, 0u, 0u);
        return kNone;
    };
    if (stream == 0 || form == 0)
        return Fail();
    // The console's own outputs: print into a buffer, and give that to the system
    if (stream == Call(ctx, base, crt_data_block_get) + 32 || stream == Call(ctx, base, crt_data_block_get) + 64)
    {
        uint32_t count = Call(ctx, base, crt_wide_format_values, console, kConsoleLetters, form, arguments);
        if (count == kNone)
        {
            count = kConsoleLetters - 1;
            Store16(console + (kConsoleLetters - 1) * 2, 0);
        }
        Call(ctx, base, OutputDebugStringW, console);
        return count;
    }

    // What was read of the current "%...": the bits of its flags, how wide, how many digits, its text
    uint32_t state = kPlain, flags = 0, text = kSteps, heap = 0, prefixLetters = 0, hexLetters = 0, isBig = kSteps;
    int32_t width = 0, precision = 0, length = 0;
    bool isWide = false, printsNothing = false;
    Store32(writtenAt, 0);
    const auto Written = [&] { return int32_t(Load32(writtenAt)); };
    const auto Write = [&](uint32_t letter) { Call(ctx, base, crt_write_wide_letter, letter, stream, writtenAt); };
    const auto Pad = [&](uint32_t letter, int32_t count) {
        while (count-- > 0)
        {
            Write(letter);
            if (Written() == -1)
                break;
        }
    };
    // Writes wide letters. One that can't be written becomes a '?'. False: another error came
    const auto WriteAll = [&](uint32_t letters, int32_t count) {
        if ((Load32(stream + 12) & 0x40) != 0 && Load32(stream + 8) == 0)
        {
            // Only counts them
            Store32(writtenAt, Load32(writtenAt) + uint32_t(count));
            return true;
        }
        for (int32_t i = 0; i < count; ++i)
        {
            Write(Load16(letters + uint32_t(i) * 2));
            if (Written() != -1)
                continue;
            if (Load32(Call(ctx, base, crt_errno_address)) != kBadLetter)
                return false;
            Write('?');
        }
        return true;
    };
    // Each argument takes 8 bytes; its number is in the last 4 of them
    const auto NextArgument = [&] {
        arguments = ((arguments + 7) & ~7u) + 8;
        return Load32(arguments - 4);
    };
    const auto TextLength = [&] {
        uint32_t end = text;
        while (Load8(end) != 0)
            ++end;
        return int32_t(end - text);
    };
    const auto ToWide = [&](uint32_t to, uint32_t from) {
        return int32_t(Call(ctx, base, character_to_wide, to, from, Load32(Load32(kLibraryLanguage) + 172)));
    };

    for (uint32_t letter = Load16(form); letter != 0; letter = Load16(form))
    {
        form += 2;
        if (Written() < 0)
            break;
        // Go to the next state: what does this letter mean after the ones before?
        const uint32_t kind = letter >= 32 && letter <= 120 ? Load8(kSteps + letter - 32) & 0xF : 0;
        state = Load8(kSteps + kind * 9 + state) >> 4;
        if (state == kWrong)
            return Fail();
        switch (state)
        {
        case kPlain:
            isWide = true;
            Write(letter);
            continue;
        // A new "%": forget what was read of the last one
        case kPercent:
            isBig = 0;
            printsNothing = false;
            width = 0;
            prefixLetters = 0;
            flags = 0;
            precision = -1;
            isWide = false;
            continue;
        case kFlag:
            flags |= letter == ' ' ? kSpace : letter == '#' ? kOther : letter == '+' ? kPlus : letter == '-' ? kLeft : letter == '0' ? kZeros : 0;
            continue;
        // The width: digits, or '*' for an argument. A negative one means "to the left"
        case kWidth:
            if (letter != '*')
                width = int32_t(uint32_t(width) * 10 + letter - '0');
            else if (width = int32_t(NextArgument()); width < 0)
            {
                flags |= kLeft;
                width = int32_t(0u - uint32_t(width));
            }
            continue;
        case kDot:
            precision = 0;
            continue;
        case kPrecision:
            if (letter != '*')
                precision = int32_t(uint32_t(precision) * 10 + letter - '0');
            else
                precision = std::max(int32_t(NextArgument()), -1);
            continue;
        // How large the argument is: "h" short, "l" long, "ll" and "I64" 64 bits, "w" wide letters
        case kSize:
            if (letter == 'w')
                flags |= kWide;
            else if (letter == 'h')
                flags |= kShort;
            else if (letter == 'l' && Load16(form) == 'l')
            {
                form += 2;
                flags |= kLongLong;
            }
            else if (letter == 'l')
                flags |= kLong;
            else if (letter == 'I')
            {
                const uint32_t next = Load16(form);
                if (next == '6' && Load16(form + 2) == '4')
                {
                    form += 4;
                    flags |= k64Bits;
                }
                else if (next == '3' && Load16(form + 2) == '2')
                {
                    form += 4;
                    flags &= ~uint32_t(k64Bits);
                }
                else if (next != 'd' && next != 'i' && next != 'o' && next != 'u' && next != 'x' && next != 'X')
                {
                    // Only a letter
                    state = kPlain;
                    isWide = true;
                    Write(letter);
                }
            }
            continue;
        case kType:
            break;
        default:
            continue;
        }

        // The type: make the text of the number
        uint32_t radix = 0;
        switch (letter)
        {
        // One letter
        case 'C':
        case 'c':
        {
            if (letter == 'C' && (flags & (kWide | kLong | kShort)) == 0)
                flags |= kShort;
            const uint32_t value = NextArgument() & 0xFFFF;
            length = 1;
            isWide = true;
            Store16(letterAt, value);
            if ((flags & kShort) != 0)
            {
                Store8(narrowAt, value);
                Store8(narrowAt + 1, 0);
                if (ToWide(buffer, narrowAt) < 0)
                    printsNothing = true;
            }
            else
                Store16(buffer, value);
            text = buffer;
            break;
        }
        case 'Z':
            // A text with its length {how many bytes, .., +4 the text}
            if (const uint32_t counted = NextArgument(); counted != 0 && Load32(counted + 4) != 0)
            {
                text = Load32(counted + 4);
                isWide = (flags & kWide) != 0;
                length = isWide ? Short(counted) / 2 : Short(counted);
            }
            else
            {
                text = Load32(kNullText);
                length = TextLength();
            }
            break;
        // A text. Without one "(null)" is printed
        case 'S':
        case 's':
        {
            if (letter == 'S' && (flags & (kWide | kLong | kShort)) == 0)
                flags |= kShort;
            int32_t most = precision == -1 ? 0x7FFFFFFF : precision;
            text = NextArgument();
            if ((flags & kShort) != 0)
            {
                // Letters of one or two bytes
                if (text == 0)
                    text = Load32(kNullText);
                uint32_t at = text;
                for (length = 0; length < most && Load8(at) != 0; ++length, ++at)
                    if (Call(ctx, base, isleadbyte, uint32_t(Load8(at))) != 0)
                        ++at;
            }
            else
            {
                if (text == 0)
                    text = Load32(kNullWideText);
                isWide = true;
                uint32_t end = text;
                while (most-- != 0 && Load16(end) != 0)
                    end += 2;
                length = int32_t(end - text) >> 1;
            }
            break;
        }
        // How many letters were written so far goes into the argument
        case 'n':
        {
            const uint32_t to = NextArgument();
            if (Call(ctx, base, crt_get_printf_count_output) == 0)
                return Fail();
            if ((flags & kShort) != 0)
                Store16(to, Load32(writtenAt));
            else
                Store32(to, Load32(writtenAt));
            printsNothing = true;
            break;
        }
        // A number with a fraction. The library's own functions make its text; very long ones get memory for it
        case 'A':
        case 'E':
        case 'G':
        case 'a':
        case 'e':
        case 'f':
        case 'g':
        {
            uint32_t type = letter;
            if (letter < 'a')
            {
                type += 32;
                isBig = 1;
            }
            flags |= kSigned;
            text = buffer;
            uint32_t bytes = kBufferBytes;
            if (precision < 0)
                precision = 6;
            else if (precision == 0)
                precision = type == 'g' ? 1 : 0;
            else if (precision = std::min(precision, kBufferBytes); precision > kMostPrecision)
            {
                const uint32_t needed = uint32_t(precision) + 349;
                heap = Call(ctx, base, crt_malloc, needed);
                if (heap != 0)
                {
                    text = heap;
                    bytes = needed;
                }
                else
                    precision = kMostPrecision;
            }
            NextArgument();
            Store64(fraction, Load64(arguments - 8));
            CallIndirect(ctx, base, Load32(kFractionFunctions + 24), fraction, text, bytes, type, uint32_t(precision), isBig, kLibraryLanguage);
            if ((flags & kOther) != 0 && precision == 0)
                CallIndirect(ctx, base, Load32(kFractionFunctions + 36), text, kLibraryLanguage);  // always with a point
            if (type == 'g' && (flags & kOther) == 0)
                CallIndirect(ctx, base, Load32(kFractionFunctions + 32), text, kLibraryLanguage);  // no zeros at the end
            if (Load8(text) == '-')
            {
                flags |= kNegative;
                ++text;
            }
            length = TextLength();
            break;
        }
        // Whole numbers: with a sign, without one, in hexadecimal digits, in octal ones
        case 'd':
        case 'i':
            flags |= kSigned;
            radix = 10;
            break;
        case 'u':
            radix = 10;
            break;
        case 'p':
        case 'X':
        case 'x':
            if (letter == 'p')
                precision = 8;
            radix = 16;
            hexLetters = letter == 'x' ? 'a' - '9' - 1 : 'A' - '9' - 1;
            if ((flags & kOther) != 0)
            {
                Store16(prefix + 2, hexLetters + 81);  // 'x' or 'X'
                Store16(prefix, '0');
                prefixLetters = 2;
            }
            break;
        case 'o':
            radix = 8;
            if ((flags & kOther) != 0)
                flags |= kOctalZero;
            break;
        default:
            break;
        }
        if (radix != 0)
        {
            const uint32_t low = NextArgument();
            const bool isLong = (flags & (k64Bits | kLongLong)) != 0, isSigned = (flags & kSigned) != 0;
            // A short or an ordinary number is made 64 bits long, with or without its sign
            uint64_t number = Load64(arguments - 8);
            if (!isLong && (flags & kShort) != 0)
                number = isSigned ? uint64_t(int64_t(int16_t(low))) : low & 0xFFFF;
            else if (!isLong)
                number = isSigned ? uint64_t(int64_t(int32_t(low))) : low;
            if (isSigned && int64_t(number) < 0)
            {
                number = 0 - number;
                flags |= kNegative;
            }
            if (!isLong)
                number &= 0xFFFFFFFF;
            if (precision < 0)
                precision = 1;
            else
            {
                flags &= ~uint32_t(kZeros);
                precision = std::min(precision, kBufferBytes);
            }
            if (number == 0)
                prefixLetters = 0;
            // The digits, from the last one
            const uint32_t end = buffer + kBufferBytes;
            text = end;
            while (precision-- > 0 || number != 0)
            {
                const uint32_t digit = uint32_t(number % radix) + '0';
                number /= radix;
                Store8(--text, digit > '9' ? digit + hexLetters : digit);
            }
            length = int32_t(end - text);
            if ((flags & kOctalZero) != 0 && (length == 0 || Load8(text) != '0'))
            {
                Store8(--text, '0');
                ++length;
            }
        }

        // Write it: spaces, the sign or "0x", zeros, the letters, spaces
        if (!printsNothing)
        {
            if ((flags & kSigned) != 0 && (flags & (kNegative | kPlus | kSpace)) != 0)
            {
                Store16(prefix, (flags & kNegative) != 0 ? '-' : (flags & kPlus) != 0 ? '+' : ' ');
                prefixLetters = 1;
            }
            const int32_t padding = int32_t(uint32_t(width) - uint32_t(length) - prefixLetters);
            if ((flags & (kLeft | kZeros)) == 0)
                Pad(' ', padding);
            WriteAll(prefix, int32_t(prefixLetters));
            if ((flags & kZeros) != 0 && (flags & kLeft) == 0)
                Pad('0', padding);
            bool isDone = true;
            if (!isWide && length > 0)
            {
                uint32_t from = text;
                for (int32_t left = length; left > 0; --left)
                {
                    const int32_t bytes = ToWide(letterAt, from);
                    if (bytes <= 0)
                    {
                        Store32(writtenAt, kNone);
                        break;
                    }
                    Write(Load16(letterAt));
                    from += uint32_t(bytes);
                }
            }
            else
                isDone = WriteAll(text, length);
            if (isDone && Written() >= 0 && (flags & kLeft) != 0)
                Pad(' ', padding);
        }
        if (heap != 0)
        {
            Call(ctx, base, game_free, heap);
            heap = 0;
        }
    }
    if (state != kPlain && state != kType)
        return Fail();
    return Load32(writtenAt);
})

// Reads the next character or command of a text that is drawn.
//   In:  r3 what draws it {.., +4 bits, .., +16 how it is lined up}; r4 the state {which character is next, +4 the characters, 32 bits
//        each, +8 what was read, +12 what was read before, +16 the character, +20 the one before, +24 and +28 a number and the last one,
//        .., +48 the color, +64 and +68 the font and the last one, +72 1 if the line may end before this character}
// (name unconfirmed)
H3_REPLACE_INT(82189D60, text_read_next, {
    enum { kIsEnd = 0, kIsNewLine = 1, kIsTab = 2, kIsFont = 3, kIsLinedUp = 4, kIsNumber = 5, kIsColor = 6, kIsLetter = 7 };
    // Commands: a number, a color, how the text is lined up, the font, the last number, white, the last font
    enum { kNumber = 0xE300, kColor = 0xE301, kLineUp = 0xE400, kLineUpToo = 0xE401, kLineUpLast = 0xE404, kFont = 0xE405,
          kFontLast = 0xE407,
           kNumberBack = 0xE408, kWhite = 0xE409, kFontBack = 0xE40A };
    constexpr uint32_t kNumberPart = 0xA100, kColorPart = 0xB100, kNumbers = 11, kWhiteColor = 0x8203AC90;
    const uint32_t drawer = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t text = Load32(state + 4);
    uint32_t letter = 0, next = 0;
    // The next character; the end of a line in the usual way isn't used here
    do
    {
        next = Load32(state);
        letter = Load32(text + next * 4);
        Store32(state, ++next);
    } while (letter == '\n');
    const auto Part = [&](uint32_t i) { return Load32(text + (next + i) * 4); };
    const auto ChooseFont = [&](uint32_t font) {
        const uint32_t last = Load32(state + 64);
        Store32(state + 64, font);
        Store32(state + 68, last);
    };

    uint32_t what = kIsLetter;
    // Is it a command or a letter?
    if (letter == 0)
        what = kIsEnd;
    else if (letter == '\r')
        what = kIsNewLine;
    else if (letter == '\t')
        what = kIsTab;
    else if (letter == kNumber && (Part(0) & 0xFF00) == kNumberPart && (Part(0) & 0xFF) < kNumbers)
    {
        const uint32_t number = Part(0) & 0xFF, last = Load32(state + 24);
        Store32(state + 24, number);
        Store32(state + 28, last);
        Store32(state, next + 1);
        what = kIsNumber;
    }
    else if (letter == kColor && (Part(0) & 0xFF00) == kColorPart && (Part(1) & 0xFF00) == kColorPart &&
             (Part(2) & 0xFF00) == kColorPart && (Part(3) & 0xFF00) == kColorPart)
    {
        // Four parts: how solid, red, green, blue
        const uint32_t color = Part(0) << 24 | (Part(1) & 0xFF) << 16 | (Part(2) & 0xFF) << 8 | (Part(3) & 0xFF);
        Call(ctx, base, pixel32_to_real_argb, color, state + 48);
        Store32(state, Load32(state) + 4);
        what = kIsColor;
    }
    else if (letter >= kLineUp && letter <= kLineUpLast)
    {
        Store32(drawer + 16, letter == kLineUp ? kNone : letter == kLineUpToo ? 1 : letter == kLineUpToo + 1 ? 0 : letter - kLineUpToo);
        what = kIsLinedUp;
    }
    else if (letter >= kFont && letter <= kFontLast)
    {
        ChooseFont(letter - kFont);
        what = kIsFont;
    }
    else if (letter == kNumberBack)
    {
        Store32(state + 24, Load32(state + 28));
        what = kIsNumber;
    }
    else if (letter == kWhite)
    {
        Copy(state + 48, kWhiteColor, 16);
        what = kIsColor;
    }
    else if (letter == kFontBack)
    {
        Store32(state + 64, Load32(state + 68));
        what = kIsFont;
    }
    // May the line end before this letter?
    if (what == kIsLetter)
    {
        const bool breaksLines = (Load32(drawer + 4) & 1) != 0;
        if (breaksLines)
            Call(ctx, base, text_can_break_between, Load32(state + 16), letter);
        else
            ctx.r3.u64 = 0;
        Store8(state + 72, ctx.r3.u8);  // this is also what is returned; nobody uses it
    }
    // Move everything on: what was the current one becomes the last one
    const uint32_t before = Load32(state + 12);
    Store32(state + 20, before == kIsLetter ? Load32(state + 16) : 0);
    const uint32_t last = Load32(state + 8);
    Store32(state + 8, what);
    Store32(state + 16, letter);
    Store32(state + 12, last);
    return ctx.r3.u32;
})

// Is the picture of a letter there? If not, it is asked for.
//   In:  r4 where the pictures are; r5 the font; r6 the letter
//   Out: r3 = 1 if it is there, otherwise what asking for it gave
// (name unconfirmed)
H3_REPLACE_INT(8218A118, font_letter_prepare, {
    constexpr uint32_t kMostFonts = 16;
    const uint32_t pictures = ctx.r4.u32, font = ctx.r5.u32, letter = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kLetterStore) == 0)
        return 0;
    // The number of the font and the letter together are the key under which the picture is kept
    const uint32_t fonts = Load32(kFontHeader), number = fonts != 0 && font < kMostFonts ? Load32(fonts + (font + 50) * 4) : kNone;
    const uint32_t key = number != kNone ? number << 16 | (letter & 0xFFFF) : kNone;
    if (Call(ctx, base, resource_table_find, pictures, key) != kNone)
        return 1;
    // It isn't there: ask for it
    return CallMethod(ctx, base, pictures, 16, font, letter);
})

// Finds where a line of text ends, and how wide it becomes.
//   In:  r3 where to put it {the width, +4 which character is the first of the next line}; r4 what draws it; r5 the pictures of the
//        letters; r6 the state of reading; r7 the edges {.., +4 the right one}; f1 the size
//   Out: r3 = the address from r3
// (name unconfirmed)
H3_REPLACE_INT(8218ACA0, text_find_line_end, {
    enum { kIsNewLine = 1, kIsFont = 3, kIsColor = 6, kIsLetter = 7 };
    const uint32_t out = ctx.r3.u32, drawer = ctx.r4.u32, pictures = ctx.r5.u32, state = ctx.r6.u32, edges = ctx.r7.u32;
    const float size = float(ctx.f1.f64);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t pictureAt = frame.Address(0);
    float width = 0.0f, widthAtBreak = 0.0f;
    uint32_t end = 0, letters = 0;
    int32_t lastBreak = 0;
    for (bool isDone = false; !isDone;)
    {
        bool isBroken = false;
        // One character or command after the other
        Call(ctx, base, text_read_next, drawer, state);
        const uint32_t what = Load32(state + 8);
        if (what == kIsLetter)
        {
            Store32(pictureAt, 0);
            const uint32_t get = Load32(Load32(drawer) + 20);
            if (True(CallIndirect(ctx, base, get, drawer, pictures, Load32(drawer + 8), Load32(state + 16), pictureAt)))
            {
                // How wide this letter is, with the correction for the one before it
                const uint32_t pair = Call(ctx, base, font_get_pair_correction, Load32(drawer + 12), Load32(state + 20),
                    Load32(state + 16));
                const uint32_t picture = Load32(pictureAt);
                const float closer = float(int16_t(pair)) * size, own = float(Short(picture)) * size;
                const float more = float(Short(picture + 8)) * size;
                // The line may end here: remember this place
                if (Load8(state + 72) != 0)
                {
                    lastBreak = int32_t(end);
                    widthAtBreak = width;
                }
                const float right = float(Real(drawer + 152)) + own + more + closer + width;
                if (right < float(Real(edges + 4)) || letters == 0)
                {
                    width = own + more + closer + width;
                    ++letters;
                }
                else if ((Load32(drawer + 4) & 1) != 0)
                {
                    // It doesn't fit: the line ends at the last place where it may
                    if (lastBreak > 0)
                    {
                        const uint32_t letter = Load32(Load32(state + 4) + uint32_t(lastBreak) * 4);
                        Store32(state + 8, kIsNewLine);
                        width = widthAtBreak;
                        end = uint32_t(lastBreak);
                        if (True(Call(ctx, base, character_is_space, letter)))
                            ++end;
                        isBroken = true;
                    }
                    isDone = true;
                }
            }
        }
        // The end of the text, a new line or a tab ends it, too
        else if (int32_t(what) < kIsFont || int32_t(what) > kIsColor)
            isDone = true;
        if (!isBroken)
            end = Load32(state);
    }
    StoreFloat(out, width);
    Store32(out + 4, end);
    return out;
})

// Finds the picture of a letter.
//   In:  r4, r5 and r6 where the pictures are, the font and the letter; r7 where to put it
// (name unconfirmed)
H3_REPLACE_INT(8218AEA0, font_picture_find, {
    return Call(ctx, base, resource_table_get, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, 0u, ctx.r7.u32, 0u);
})

// How much closer do two letters stand to each other than usual?
//   In:  r3 the font {.., +44 where its pairs begin, +48 how many, +52 for each letter the first one, .., the pairs {letter, how much}}
//        r4 the first letter; r5 the second one
//   Out: r3 = the correction
// (name unconfirmed)
H3_REPLACE_INT(8218AF38, font_get_pair_correction, {
    constexpr uint32_t kLast = 255;
    const uint32_t font = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    if (first == 0 || second == 0 || first > kLast || second > kLast)
        return 0;
    const uint32_t pairs = font + Load32(font + 44);
    // The pairs of a letter end where those of the next letter begin
    const int32_t end = first < kLast ? int32_t(Load8(font + first + 53)) : int32_t(Load32(font + 48));
    // They are in the order of the second letter
    for (int32_t i = Load8(font + first + 52); i < end; ++i)
    {
        const uint32_t pair = pairs + uint32_t(i) * 2, letter = Load8(pair);
        if (letter == second)
            return uint32_t(Byte(pair + 1));
        if (letter > second)
            return 0;
    }
    return 0;
})

// Draws a line of text, or only measures it.
//   In:  r3 what draws it {its functions, +4 bits, +8 the font, .., +60 and +64 the size, .., +104 and +136 edges, .., +152 where it is
//        now}; r4 the pictures of the letters; r5 the state of reading; r6 which character is the first one after the line
// (name unconfirmed)
H3_REPLACE_INT(8218AFD0, text_draw_line, {
    enum { kIsLetter = 7 };
    constexpr uint32_t kOnlyMeasures = 4, kFirstIcon = 0xE000, kIcons = 6400, kFirstColored = 0xE112, kColored = 33;
    const uint32_t drawer = ctx.r3.u32, pictures = ctx.r4.u32, state = ctx.r5.u32, end = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t pictureAt = frame.Address(32), color = frame.Address(96);
    const auto Get = [&](uint32_t offset) { return float(Real(drawer + offset)); };
    const float product = Get(60) * Get(64), scale = product > 1.0f ? 1.0f : product;
    // The two pairs of edges together
    float left = -32768.0f, right = 32767.0f, top = -32768.0f, bottom = 32767.0f;
    for (const uint32_t at : {104u, 136u})
    {
        if (Get(at) > left)
            left = Get(at);
        if (Get(at + 4) < right)
            right = Get(at + 4);
        if (Get(at + 8) > top)
            top = Get(at + 8);
        if (Get(at + 12) < bottom)
            bottom = Get(at + 12);
    }
    // Nothing can be seen
    if (!(left < right) || !(top < bottom))
        return ctx.r3.u32;
    while (int32_t(Load32(state)) < int32_t(end))
    {
        Store32(pictureAt, 0);
        Call(ctx, base, text_read_next, drawer, state);
        uint32_t letter = Load32(state + 16);
        if (letter == 0)
            break;
        if (Load32(state + 8) != kIsLetter || letter < 32 ||
            !True(CallMethod(ctx, base, drawer, 20, pictures, Load32(drawer + 8), letter, pictureAt)))
            continue;
        letter = Load32(state + 16);  // read again, as the original does
        const uint32_t picture = Load32(pictureAt);
        const float sizeY = Get(64), sizeX = Get(60);
        float wide = float(Short(picture + 4)), high = float(Short(picture + 6)), cutLeft = 0.0f, cutTop = 0.0f;
        const uint32_t pair = Call(ctx, base, font_get_pair_correction, Load32(drawer + 12), Load32(state + 20), letter);
        const float closer = float(int16_t(pair)) * sizeX * sizeY, more = float(Short(picture + 8)) * sizeX * sizeY;
        // Where the letter goes: behind the last one, and with its lower edge on the line
        float x = Get(152) + more + closer, y = -std::fma(float(Short(picture + 10)) * sizeX, sizeY, -Get(156));
        // Cut off what is outside the edges
        if ((x + wide) * scale > right)
            wide = right - x;
        if (x < left)
        {
            cutLeft = left - x;
            x = left;
            wide = wide - cutLeft;
        }
        if ((y + high) * scale > bottom)
            high = bottom - y;
        if (y < top)
        {
            cutTop = top - y;
            y = top;
            high = high - cutTop;
        }
        if (wide > 0.0f && high > 0.0f)
        {
            if (Bit(Load32(drawer + 4), kOnlyMeasures))
            {
                // The box around all letters {+120 left, right, top, bottom}
                const float size = sizeX * sizeY, letterRight = std::fma(size, wide, x) + 1.0f;
                const float letterBottom = std::fma(size, high, y) + 1.0f;
                if (x < Get(120))
                    StoreFloat(drawer + 120, x);
                if (y < Get(128))
                    StoreFloat(drawer + 128, y);
                if (letterRight > Get(124))
                    StoreFloat(drawer + 124, letterRight);
                if (letterBottom > Get(132))
                    StoreFloat(drawer + 132, letterBottom);
            }
            else
            {
                for (uint32_t i = 0; i < 16; i += 4)
                    StoreFloat(color + i, float(Real(state + 32 + i)) * float(Real(state + 48 + i)));
                uint32_t own = Call(ctx, base, real_argb_color_to_pixel32, color);
                const uint32_t shadow = Call(ctx, base, real_argb_color_to_pixel32, drawer + 44);
                // Icons keep their own colors, except some
                const uint32_t shown = Load32(state + 16);
                if (shown - kFirstColored >= kColored && shown - kFirstIcon < kIcons)
                    own |= 0x00FFFFFF;
                ctx.f1.f64 = x;
                ctx.f2.f64 = y;
                ctx.f3.f64 = cutLeft;
                ctx.f4.f64 = cutTop;
                ctx.f5.f64 = wide;
                ctx.f6.f64 = high;
                CallMethod(ctx, base, drawer, 24, pictures, Load32(drawer + 8), letter, own, shadow);
            }
        }
        // The next letter goes behind it
        StoreFloat(drawer + 152, std::fma(float(Short(Load32(pictureAt))) * Get(60), Get(64), Get(152)) + more + closer);
    }
    return ctx.r3.u32;
})

// Draws the parts of a player's display that belong to a game: five texts with colors, four counters and four icons.
//   In:  r3 those parts {4 icons of 36 bytes, +144 5 texts of 232 bytes, +1304 4 counters of 224 bytes}; r4 which view
// (name unconfirmed)
H3_REPLACE_INT(8218D498, hud_draw_game_parts, {
    constexpr uint32_t kColors = kDisplayNow + 172, kSizes = kDisplayNow + 144, kSideSize = kDisplayNow + 140;
    constexpr uint32_t kFirstColor = 2, kCounterColor = 22, kTextColors = 19;  // in a table of colors
    enum { kTextStyle = 2, kIconStyle = 11, kIconAnchor = 31, kCounterAnchor = 25, kIsCampaign = 1 };
    const uint32_t parts = ctx.r3.u32, view = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 19584);
    // Places on the stack for how each kind of part is drawn, and for its corners
    const uint32_t matrix = frame.Address(48), numbers = frame.Address(160), counterStyle = frame.Address(192);
    const uint32_t textStyle = frame.Address(352), iconStyle = frame.Address(512), icon = frame.Address(672);
    const uint32_t text = frame.Address(6912), counter = frame.Address(13152);
    // {.., +8 the first color, +24 the second one, .., +108 how much is shown, .., +132 how visible}
    constexpr uint32_t kColorA = 8, kColorB = 24, kShown = 108, kVisible = 132, kPieceEnd = 44;
    const uint32_t entry = Load32(Load32(kDisplaySettings) + 4) + Call(ctx, base, output_user_find_state_entry, view) * kColorsBytes;
    Store32(text + kPieceEnd, kNone);

    // Texts and icons stand at the side of the view
    const auto PlaceAtSide = [&] {
        Call(ctx, base, output_user_find_state_entry, view);
        WriteSideMatrix(matrix, float(Real(Load32(kSizes) + 56)) * float(Real(kSideSize)));
    };
    const auto Draw = [&](uint32_t style, uint32_t piece) {
        if (True(Call(ctx, base, visor_part_prepare, style, 0u)))
            Call(ctx, base, visor_piece_draw, piece, matrix, 0u, 0u);
    };

    // The five texts
    for (uint32_t i = 0; i < 5; ++i)
    {
        // {1 if it is used, 1 if it is visible, .., +20 and +24 ..}, with its text 192 bytes before
        const uint32_t part = parts + 336 + i * 232;
        if (Load8(part + 1) == 0 || Load8(part) == 0)
            continue;
        ctx.f1.f64 = float(Real(part + 32)) + 1.0f;
        if (!True(Call(ctx, base, interface_text_measure, text, part - 192, 6u, 1u, 0u, 0u)))
            continue;
        const uint32_t sizes = Load32(kSizes);
        const float lineSize = float(Real(sizes + 88)), size = float(Real(sizes + 84));
        PlaceAtSide();
        Call(ctx, base, chud_draw_state_initialize, textStyle, uint32_t(kTextStyle));
        const uint32_t table = Load32(kColors);
        Call(ctx, base, pixel32_to_real_rgba_color, DisplayColor(int32_t(table), kFirstColor), textStyle + kColorA);
        const uint32_t color = Call(ctx, base, hud_get_color, Load32(kDisplaySettings), table, Load32(part + 36) + kTextColors);
        Call(ctx, base, pixel32_to_real_rgba_color, color, textStyle + kColorB);
        StoreFloat(textStyle + kShown, float(Real(part + 32)));
        StoreFloat(textStyle + kVisible, float(Real(part + 24)) * float(Real(textStyle + kVisible)));
        PlacePiece(text, 0.0f, 0.5f, float(Real(part + 28)) * size, 0.0f, (float(Real(part + 20)) + 0.5f) * lineSize);
        Draw(textStyle, text);
    }

    Store32(counter + kPieceEnd, kNone);
    // The four counters
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t part = parts + 1304 + i * 224;
        if (Load8(part + 208) == 0 || Load8(part + 200) == 0)
            continue;
        ctx.f1.f64 = Real(part + 212);
        if (!True(Call(ctx, base, interface_text_measure, counter, part, 6u, 1u, 0u, 0u)))
            continue;
        const float size = float(Real(Load32(kSizes) + 80));
        Call(ctx, base, display_get_anchor_matrix, view, 0u, i + kCounterAnchor, matrix);
        Call(ctx, base, chud_draw_state_initialize, counterStyle, uint32_t(kTextStyle));
        // The two colors as fractions: red, green, blue, how solid
        const int32_t table = int32_t(Load32(kColors));
        const auto StoreColor = [](uint32_t to, uint32_t color) {
            for (uint32_t j = 0; j < 4; ++j)
                StoreFloat(to + j * 4, float(color >> (j == 3 ? 24 : 16 - j * 8) & 0xFF) * float(Real(kNumberToUnit)));
        };
        StoreColor(counterStyle + kColorA, DisplayColor(table, kFirstColor));
        StoreColor(counterStyle + kColorB, DisplayColor(table, kCounterColor));
        StoreFloat(counterStyle + kShown, float(Real(part + 220)));
        StoreFloat(counterStyle + kVisible, float(Real(part + 216)) * float(Real(counterStyle + kVisible)));
        // The first one ends at its place, the second one begins there, the others stand in the middle
        PlacePiece(counter, i == 0 ? 1.0f : i == 1 ? 0.0f : 0.5f, 0.0f, size, 0.0f, 0.0f);
        Draw(counterStyle, counter);
    }

    Store32(icon + kPieceEnd, kNone);
    uint32_t which = entry;  // stays what it was for the last icon when there is no list
    for (uint32_t i = 0; i < 4; ++i)
    {
        // {1 if it is used, +4 which icon, .., +12 since when, +16 1 if it is visible, .., +28 where, +32 how visible}
        const uint32_t part = parts + i * 36;
        if (Load8(part) == 0 || Load8(part + 16) == 0)
            continue;
        const uint32_t game = TlsSlot(ctx, kGame), wanted = Load32(part + 4);
        uint32_t moves = 0;
        if (Load32(game + 16) == kIsCampaign)
        {
            const uint32_t settings = Load32(kDisplaySettings);
            if (const uint32_t icons = Load32(settings + 88); icons != kNone)
                which = uint32_t(std::min(std::max(int32_t(wanted), 0), int32_t(Load32(TagData(icons) + 84))));
            moves = Load32(Load32(kDisplaySettings) + 104);
        }
        else
        {
            const uint32_t own = Load32(Load32(kDisplaySettings) + 4) + Call(ctx, base, output_user_find_state_entry, view) * kColorsBytes;
            bool isKnown = false;
            if (Load32(own + 376) != kNone)
            {
                const int32_t count = int32_t(Load32(own + 380));
                const uint32_t list = Load32(own + 384);
                for (int32_t j = 0; j < count && !isKnown; ++j)
                    if (Load32(list + uint32_t(j) * 4) == wanted)
                    {
                        which = uint32_t(j);
                        isKnown = true;
                    }
            }
            moves = Load32(entry + 404);
            if (!isKnown)
                continue;
        }
        const bool isCampaign = Load32(game + 16) == kIsCampaign;
        const uint32_t sizesAt = isCampaign ? Load32(kDisplaySettings) + 108 : Load32(kSizes) + 72;
        const float size = float(Real(sizesAt)), lineSize = float(Real(sizesAt + 4));
        Call(ctx, base, hud_prepare_full_picture, view, which, icon);
        Call(ctx, base, chud_draw_state_initialize, iconStyle, uint32_t(kIconStyle));
        StoreFloat(iconStyle + kVisible, float(Real(part + 32)) * float(Real(iconStyle + kVisible)));
        PlacePiece(icon, 0.5f, 0.5f, size, (float(Real(part + 28)) + 0.5f) * lineSize, lineSize * -0.5f);
        if (Load32(game + 16) == kIsCampaign)
        {
            Call(ctx, base, display_get_anchor_matrix, view, 0u, uint32_t(kIconAnchor), matrix);
            StoreFloat(icon + 20, float(Real(Load32(kDisplaySettings) + 116)) + float(Real(icon + 20)));
            StoreFloat(icon + 24, float(Real(Load32(kDisplaySettings) + 120)) + float(Real(icon + 24)));
        }
        else
            PlaceAtSide();
        if (moves != kNone)
        {
            // It moves and becomes visible with the time since it came
            StoreFloat(numbers + 4, 1.0f);
            StoreFloat(numbers, 0.0f);
            const uint32_t time = TlsSlot(ctx, kGameTime);
            const int32_t thousandths = int32_t((Load32(time + 12) - Load32(part + 12)) * 1000) / Short(time + 4);
            ctx.f1.f64 = float(thousandths);
            Call(ctx, base, chud_animation_apply, 0u, TagData(moves), matrix, icon, numbers);
            StoreFloat(iconStyle + kVisible, float(Real(numbers + 4)) * float(Real(iconStyle + kVisible)));
        }
        Draw(iconStyle, icon);
    }
    return ctx.r3.u32;
})

// Writes the numbers of an effect that disturbs the display onto the screen, when that is asked for.
//   In:  r3 the effect {.., +88 where it comes from, .., +144 how much, .., +156 the power, .., +184 23 numbers}; r4 which view
// (name unconfirmed)
H3_REPLACE_INT(8218E438, hud_draw_effect_numbers, {
    constexpr uint32_t kIsAskedFor = 0x828C48D9, kCameraBytes = 968, kTextBytes = 2048, kDrawerFunctions = 0x820010B0;
    constexpr uint32_t kPowerText = 0x8204DD9C, kDistanceText = 0x8204DDB0, kBlendText = 0x8204DDD0, kNoiseText = 0x8204DDE8;
    const uint32_t effect = ctx.r3.u32, view = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4480);
    const uint32_t more = frame.Address(0), box = frame.Address(224), direction = frame.Address(240), text = frame.Address(256);
    const uint32_t drawer = frame.Address(2304);
    const float power = float(Real(effect + 156));
    if (!(power > 0.0f) || Load8(kIsAskedFor) == 0)
        return ctx.r3.u32;
    // How far it is from the camera, and how much the camera looks at it
    const uint32_t camera = TlsSlot(ctx, tls::kObservers) + view * kCameraBytes + 272;
    float place[3];
    float forward[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        place[i] = float(Real(camera + i * 4));
        forward[i] = float(Real(camera + 40 + i * 4));
        StoreFloat(direction + i * 4, float(Real(effect + 88 + i * 4)) - place[i]);
    }
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, direction);
    const auto Towards = [&](uint32_t i) { return float(Real(direction + i * 4)); };
    const float cosine = std::fma(forward[0], Towards(0), std::fma(forward[2], Towards(2), forward[1] * Towards(1)));
    const float x = float(Real(effect + 88)) - place[0], y = float(Real(effect + 92)) - place[1], z = float(Real(effect + 96)) - place[2];
    const float distance = std::sqrt(std::fma(x, x, std::fma(z, z, y * y))), facing = cosine < 0.0f ? 0.0f : cosine;

    // Where the text goes on the screen: {top, left, bottom, right}
    Store16(box + 2, 100);
    Store16(box, 150);
    Store16(box + 6, 1000);
    Store16(box + 4, 1000);
    Store8(text, 0);
    const auto AsNumber = [](double value) { return Whole{std::bit_cast<uint64_t>(value)}; };
    const auto Noise = [&](uint32_t i) { return AsNumber(Real(effect + 184 + i * 4)); };
    Call(ctx, base, csnzappendf, text, kTextBytes, kPowerText, AsNumber(power));
    Call(ctx, base, csnzappendf, text, kTextBytes, kDistanceText, AsNumber(distance), AsNumber(facing));
    Call(ctx, base, csnzappendf, text, kTextBytes, kBlendText, AsNumber(Real(effect + 144)));
    // Five of the numbers go in registers, the others on the stack
    for (uint32_t i = 5; i < 24; ++i)
        Store64(more + (i - 5) * 8, std::bit_cast<uint64_t>(Real(effect + 184 + i * 4)));
    Call(ctx, base, csnzappendf, text, kTextBytes, kNoiseText, Noise(0), Noise(1), Noise(2), Noise(3), Noise(4));

    // Draw it with a drawer for the screen
    Call(ctx, base, render_object_list_constructor, drawer);
    Call(ctx, base, font_lock_holder_create, direction);
    Call(ctx, base, scissor_set_rectangle, drawer, box);
    Call(ctx, base, text_draw_utf8, drawer, direction, text);
    Store32(direction, kDrawerFunctions);
    Call(ctx, base, font_lock_release, direction + 4);
    return ctx.r3.u32;
})

// Deletes all entries of a list whose loading is over, one after the other, each with the lock taken again.
//   In:  r3 where the list's address is
// (name unconfirmed)
H3_REPLACE_INT(8218E918, loaded_entries_remove, {
    constexpr uint32_t kLock = 20;
    const uint32_t listAt = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t iterator = frame.Address(4);  // {the list, +4 which entry, +8 its place}
    for (bool isRemoved = true; isRemoved;)
    {
        isRemoved = false;
        // From here on, no other thread may change it
        Call(ctx, base, lock_take, kLock);
        Store32(iterator + 8, kNone);
        Store32(iterator + 4, kNone);
        Store32(iterator, Load32(listAt));
        // An entry {.., +4 0 when nobody uses it, +8 its state, +12 what was loaded}
        uint32_t entry = Call(ctx, base, data_iterator_next, iterator);
        while (entry != 0 && (Load32(entry + 4) != 0 || Load32(entry + 8) == 1))
            entry = Call(ctx, base, data_iterator_next, iterator);
        if (entry != 0)
        {
            const uint32_t loaded = entry + 12;
            Call(ctx, base, dynamic_picture_give_back, loaded);
            // From here on, no other thread may change it
            Call(ctx, base, lock_take, kLock);
            if (const uint32_t memory = Load32(loaded + 72); memory != 0)
            {
                Call(ctx, base, menu_memory_free, memory);
                Store32(loaded + 72, 0);
            }
            Store8(loaded + 60, 0);
            ReleaseLock(ctx, base, kLock);
            const uint32_t which = Load32(iterator + 4);
            Call(ctx, base, datum_delete, Load32(listAt), which);
            isRemoved = true;
        }
        ReleaseLock(ctx, base, kLock);
    }
    return ctx.r3.u32;
})

// Draws the list of things on a player's display that stand behind the others.
//   In:  r3 which view
// (name unconfirmed)
H3_REPLACE_INT(8218EAB8, hud_draw_back_list, {
    constexpr uint32_t kBackList = 5508;
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    if (!True(Call(ctx, base, player_display_is_shown, view)) || Load32(kDisplaySettings) == 0 || view >= kViews)
        return ctx.r3.u32;
    ctx.f1.f64 = 1.0;
    if (True(Call(ctx, base, screen_layer_prepare, view, 0u, 0u, 1u)))
        DrawHudList(ctx, base, view, kBackList);
    return ctx.r3.u32;
})

// Does a menu take the place of a player's display?
//   In:  r3 which controller
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8218EBA8, menu_hides_display, {
    const uint32_t controller = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // A page that covers everything, or one of the two lists of the players' points
    const uint32_t user = Call(ctx, base, controller_get_output_user, controller),
        page = Call(ctx, base, menu_page_find_for_controller, controller);
    const bool isCovered = page != 0 && !True(CallMethod(ctx, base, page, 188));
    const uint32_t isMenu = Call(ctx, base, menu_is_open_for_user, menu::kScoreboardHalf, user),
        isOther = Call(ctx, base, menu_is_open_for_user, menu::kScoreboard, user);
    return ((isMenu | isOther) & 0xFF) | (isCovered ? 1 : 0);
})

// Is a menu open for a user, while the game goes on?
//   In:  r3 which menu; r4 the user
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8218EC50, menu_is_open_for_user, {
    constexpr uint32_t kMenuKind = 3, kAnyUser = 255;
    const uint32_t menu = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (True(Call(ctx, base, game_may_pause)))
        return 0;
    // An entry {.., +8 the kind, +12 which menu}
    const uint32_t entryAt = frame.Address(0);
    Store32(entryAt, 0);
    while (True(Call(ctx, base, menu_messages_find, kNone, kAnyUser, user, entryAt)))
        if (const uint32_t entry = Load32(entryAt); Load32(entry + 8) == kMenuKind && Load32(entry + 12) == menu)
            return 1;
    return 0;
})
