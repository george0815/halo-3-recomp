// Functions that write texts on the screen line by line, ask the graphics chip what can be seen, choose light for tests, and load and
// store the state of a game.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <bit>
#include <cstdint>
#include <cstring>

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820FA848, sound_release_permutation);
H3_GAME_FUNCTION(8213B1A8, sound_end);
H3_GAME_FUNCTION(82145528, particle_system_get_particle);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(82156D30, visible_shape_test_ball);
H3_GAME_FUNCTION(821624A0, sh_eval_directional_light);
H3_GAME_FUNCTION(821634D0, see_through_list_add);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(8216D1C0, renderer_draws_in_pieces);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(82179F40, shader_set_ambient_light);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(82180D90, light_get_position);
H3_GAME_FUNCTION(82183848, three_number_table_find);
H3_GAME_FUNCTION(82183AB8, device_question_step);
H3_GAME_FUNCTION(82189688, font_get);
H3_GAME_FUNCTION(82189CA0, text_drawing_initialize);
H3_GAME_FUNCTION(8218ACA0, text_find_line_end);
H3_GAME_FUNCTION(8218AFD0, text_draw_line);
H3_GAME_FUNCTION(8218F138, device_begin_question);
H3_GAME_FUNCTION(8218F208, device_end_question);
H3_GAME_FUNCTION(8218FDB8, picture_draw_part);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(82199360, game_change_structure_bsps);
H3_GAME_FUNCTION(8219A060, level_choice_equal);
H3_GAME_FUNCTION(8219BB40, delayed_work_run_all);
H3_GAME_FUNCTION(8219BDA0, saved_game_is_valid);
H3_GAME_FUNCTION(8219BE58, saved_game_prepare);
H3_GAME_FUNCTION(8219C018, saved_game_matches);
H3_GAME_FUNCTION(8219C0D0, saved_game_check_code);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219F058, sha1_make);
H3_GAME_FUNCTION(821A76D8, sound_channel_reset);
H3_GAME_FUNCTION(821B7828, game_options_make_map_valid);
H3_GAME_FUNCTION(821D6948, game_memory_before_loading);
H3_GAME_FUNCTION(821D6A58, game_state_loaded_tell_all);
H3_GAME_FUNCTION(821E23C8, film_set_cameras_after_jump);
H3_GAME_FUNCTION(821EBEE8, data_unpack);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(8227F6C0, film_store_first_state);
H3_GAME_FUNCTION(82335CD0, object_tell_hanging_things);
H3_GAME_FUNCTION(82366800, vehicle_throttle_speed_get);
H3_GAME_FUNCTION(82468200, small_point_table_insert);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(825A6780, D3DDevice_SetSurfaces);
PPC_EXTERN_FUNC(sub_825A6518);  // D3D_GetRenderTarget
PPC_EXTERN_FUNC(sub_825A6560);  // D3D_GetDepthStencilSurface
H3_GAME_FUNCTION(825A7618, D3DResource_Release);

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
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Takes the pictures that are drawn into away and chooses them again, which makes the graphics chip write them out. Only needed while the
// picture is drawn in several pieces.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216DCB0, renderer_rechoose_targets, {
    uint32_t result = Call(ctx, base, renderer_draws_in_pieces);
    if (!True(result))
        return result;
    GuestFrame frame(ctx, base, 48);
    const uint32_t surfaces = frame.Address(0);  // the depths, then the four pictures
    Store32(surfaces, Call(ctx, base, sub_825A6560, Load32(kDevice)));
    for (uint32_t i = 0; i < 4; ++i)
        Store32(surfaces + 4 + i * 4, Call(ctx, base, sub_825A6518, Load32(kDevice), i));
    Call(ctx, base, D3DDevice_SetSurfaces, Load32(kDevice), surfaces, 1u);
    // Asking for them counted one more user of each. Take that back
    for (uint32_t i = 0; i < 5; ++i)
    {
        result = Load32(surfaces + i * 4);
        if (result != 0)
            result = Call(ctx, base, D3DResource_Release, result);
    }
    return result;
})

// Does sub_82335CD0 for all parts of the list that belong to the present step and have a certain setting.
//   In:  r3 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82172C48, render_parts_do_marked, {
    constexpr uint32_t kStepSize = 18;
    constexpr uint32_t kCount = kRenderObjects + 12294, kParts = kRenderObjects + 12296, kPartSize = 88, kMarked = 2;
    const uint32_t passedOn = ctx.r3.u32;
    uint32_t result = passedOn;
    // From where the present step begins to the end of the list
    for (uint32_t i = Load16(kRenderListBegins + 2 + Load32(kRenderListLevel) * kStepSize); int32_t(i) < int32_t(Load16(kCount)); ++i)
    {
        const uint32_t part = kParts + i * kPartSize;
        if ((Load8(part + 84) & kMarked) != 0)
            result = Call(ctx, base, object_tell_hanging_things, Load32(part + 76), passedOn);
    }
    return result;
})

// Finds a part of a shader's definition that has a certain job. The shader itself may have another choice than usual; if there is none at
// all, a common definition is asked.
//   In:  r3 {.., +12 the shader's tag, +16 how many choices, +20 those (2 bytes each), .., +44 what it belongs to {.., +12 tag}}; r4 which
//        job
//   Out: r3 = its address (80 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(82174AC0, shader_find_part, {
    constexpr uint32_t kPartSize = 80;
    const uint32_t shader = ctx.r3.u32, job = ctx.r4.u32;
    const uint32_t definition = TagOf(Load32(TagOf(Load32(shader + 12)) + 64)), entry = Load32(definition + 4) + job * 16;
    uint32_t part = Load32(entry + 12);
    if (Load32(entry) != 0)
    {
        // One of several, by one of the choices that were made
        const uint32_t options = Load32(entry + 4);  // {.., +2 (2 bytes) which choice it depends on, .., +8 the parts}
        const int32_t which = Short(options + 2);
        const int32_t choice = which >= 0 && which < int32_t(Load32(shader + 16)) ? Short(Load32(shader + 20) + uint32_t(which) * 2) : -1;
        part = Load32(Load32(options + 8) + uint32_t(choice) * 4);
    }
    if (part != kNone)
        return Load32(definition + 20) + part * kPartSize;

    const uint32_t common = TagOf(Load32(TagOf(Load32(Load32(shader + 44) + 12)) + 28));
    if (int32_t(job) >= int32_t(Load32(common + 4)))
        return 0;
    const uint32_t known = Load32(common + 8) + job * 2;  // {(byte) which part, (byte) is there one}
    if (Load8(known + 1) == 0)
        return 0;
    return Load32(common + 24) + uint32_t(Load8(known)) * kPartSize;
})

// Gives the graphics chip the light that comes from all sides. For tests, a number in memory can choose another light than the real one:
// from one side, from two or three sides at once, or one of five that are fixed.
//   In:  r3, r4 and r5 the red, green and blue light, 9 fractions each ("spherical harmonics"); f1 how strong
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821799D0, shader_set_ambient_light_or_test, {
    constexpr uint32_t kFixedLights = 0x82730E88;  // three colors of 144 bytes each
    constexpr uint32_t kMinusOne = 0x82032938, kSlanted = 0x820012C4, kMinusSlanted = 0x82058844;
    constexpr uint32_t kSides = 12, kTests = 17, kLightSize = 36;
    // Where the light comes from for the first twelve tests: x, y and z
    static constexpr uint32_t kDirections[kSides][3] = {
        { kOne, kZero, kZero },
        { kMinusOne, kZero, kZero },
        { kZero, kOne, kZero },
        { kZero, kMinusOne, kZero },
        { kZero, kZero, kOne },
        { kZero, kZero, kMinusOne },
        { kSlanted, kSlanted, kZero },
        { kMinusSlanted, kMinusSlanted, kZero },
        { kSlanted, kZero, kSlanted },
        { kMinusSlanted, kZero, kMinusSlanted },
        { kZero, kSlanted, kSlanted },
        { kZero, kMinusSlanted, kMinusSlanted },
    };
    const uint32_t test = Load32(kAmbientLightTest), red = ctx.r3.u32, green = ctx.r4.u32, blue = ctx.r5.u32;
    const double strength = ctx.f1.f64;
    GuestFrame frame(ctx, base, 224);
    const uint32_t direction = frame.Address(0), first = frame.Address(16), second = frame.Address(80), third = frame.Address(144);
    const auto Set = [&](uint32_t redAt, uint32_t greenAt, uint32_t blueAt) {
        ctx.f1.f64 = strength;
        return Call(ctx, base, shader_set_ambient_light, redAt, greenAt, blueAt);
    };
    // The real light. It is copied, because the next function changes it
    if (test == 0)
    {
        Copy(third, red, kLightSize);
        Copy(second, green, kLightSize);
        Copy(first, blue, kLightSize);
        return Set(third, second, first);
    }
    // (no such test)
    if (test > kTests)
        return red;
    // One of the five that are fixed
    if (test > kSides)
    {
        const uint32_t fixed = kFixedLights + (test - kSides - 1) * 432;
        return Set(fixed, fixed + 144, fixed + 288);
    }
    for (uint32_t k = 0; k < 3; ++k)
        Copy(direction + k * 4, kDirections[test - 1][k], 4);
    // White light: as much of each color
    ctx.f1.f64 = ctx.f2.f64 = ctx.f3.f64 = Real(kOne);
    ctx.r8.u64 = first;
    ctx.r9.u64 = second;
    ctx.r10.u64 = third;
    Call(ctx, base, sh_eval_directional_light, 3u, direction);
    return Set(first, second, third);
})

// Draws a light's glow, or puts it on the list of what is drawn later, unless something is in front of it.
//   In:  r3 what is drawn {.., +4 (2 bytes) settings: 1 it was drawn, 2 it is hidden, .., +16 its picture, +20 the group, +24 which kind};
//        r4 when: 0 now, else later (2 also notes that there is something on the list)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82180B70, light_glow_draw_or_list, {
    constexpr uint32_t kGroupSize = 96, kSystemSize = 88, kPictureSize = 24;  // slots and sizes
    constexpr uint32_t kEventSize = 68, kEmitterSize = 92, kKindSize = 752;
    constexpr uint32_t kDraw = 0x82182710;     // sub_82182710, which draws one
    constexpr uint32_t kTwentieth = 0x82022838;  // 0.05
    constexpr uint32_t kWasDrawn = 1, kIsHidden = 2, kLast = 2;
    const uint32_t light = ctx.r3.u32, when = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t group = TlsElement(ctx, tls::kParticleLocations, Load32(light + 20), kGroupSize);
    const uint32_t system = TlsElement(ctx, tls::kParticleSystems, Load32(group + 20), kSystemSize);
    const uint32_t event = Load32(TagOf(Load32(system + 12)) + 48) + uint32_t(Load8(system + 16)) * kEventSize;
    const uint32_t emitter = Load32(event + 60) + uint32_t(Load16(system + 10)) * kEmitterSize;
    const uint32_t particle = Call(ctx, base, particle_system_get_particle, system);
    const uint32_t kind = Load32(emitter + 80) + Load32(light + 24) * kKindSize;
    const uint32_t picture = TlsElement(ctx, tls::kParticleGpu, Load32(light + 16), kPictureSize), view = Load32(kViewNotesPlace);
    const uint32_t place = Call(ctx, base, light_get_position, light, frame.Address(8), system, emitter);
    const auto Note = [&](uint32_t bit) { Store16(light + 4, Load16(light + 4) | bit); };

    const bool isAlwaysDrawn = (Load32(group + 4) & 1) != 0 || (Load16(system + 8) & 0x80) != 0 || Load8(kScreenshotIsTaken) != 0;
    if (!isAlwaysDrawn)
    {
        {
            ppc::FlushModeOff flushModeOff(ctx);
            ctx.f1.f64 = Single(Real(kind + 8) + Real(group + 92));  // how large it is
        }
        const uint32_t canBeSeen = Call(ctx, base, visible_shape_test_ball, view + 160, place);
        if (canBeSeen == 0)
        {
            Note(kIsHidden);
            return canBeSeen;
        }
    }
    const uint32_t drawingKind = Load8(particle + 114);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        ctx.f1.f64 = Single(double(Short(emitter + 32)) * Real(kTwentieth));
        if (when != 0)
            ctx.f2.f64 = Real(kZero);  // drawn at once: the drawing function gets what the last call left there
    }
    if (when == kLast)
        Store8(kDrawnOnTop, 1);
    const uint32_t result = when == 0 ? CallIndirect(ctx, base, kDraw, picture, kNone, 0u, drawingKind)
                                      : Call(ctx, base, see_through_list_add, place, 0u, 0u, drawingKind, kDraw, picture, kNone);
    Note(kWasDrawn);
    return result;
})

// Draws something and asks the graphics chip how much of it can be seen. The answer comes later; the record that is given back has it then.
//   In:  r3 what is asked about; r4 settings: 1 ask how many points are drawn, 2 ask whether anything is, 4 a kind of that; r5 passed on;
//        r6 which of the lists of questions; r7 the function that draws it, which gets r5
//   Out: r3 = the question's number, or -1 when the list is full
// (name unconfirmed)
H3_REPLACE_INT(82183938, visibility_question_ask, {
    constexpr uint32_t kLists = 0x8288E370, kListSize = 9220, kEntrySize = 32;
    constexpr uint32_t kAsked = kLists + 36880, kMostAsked = 63;  // (byte) how many of the second kind were asked in this picture
    constexpr uint32_t kCountPoints = 1, kAnything = 2;
    const uint32_t subject = ctx.r3.u32, settings = ctx.r4.u32, data = ctx.r5.u32, which = ctx.r6.u32, draw = ctx.r7.u32;
    const uint32_t list = kLists + which * kListSize;
    GuestFrame frame(ctx, base, 80);
    // Was the same asked before?
    uint32_t number = Call(ctx, base, three_number_table_find, list, subject, data, which);
    if (number == kNone)
    {
        // It is new
        number = Call(ctx, base, small_point_table_insert, list, subject, data, which);
        if (number == kNone)
            return kNone;
        const uint32_t entry = list + number * kEntrySize;
        Store32(entry + 12, 0);
        Store8(entry + 4, 0);
        Store32(entry + 8, 0);
        Store8(entry + 5, 0);
        Store32(entry + 16, kNone);
    }
    // {(byte) was it asked, .., +8 in which picture, +12 number of the second kind or -1, +16 the chip's question}
    const uint32_t question = list + number * kEntrySize + 4;
    // How many points: once, until the answer is there
    if (Load8(question) == 0 && (settings & kCountPoints) != 0)
    {
        Call(ctx, base, device_question_step, Load32(question + 16), 2u);
        CallIndirect(ctx, base, draw, data);
        Call(ctx, base, device_question_step, Load32(question + 16), 1u);
        Store8(question, 1);
        Store32(question + 8, Load32(kPictureNumber));
    }
    // Whether anything is seen: asked anew in every picture, up to 64 times
    if ((settings & kAnything) == 0)
        return number;
    Store32(question + 12, kNone);
    if (const int32_t asked = Byte(kAsked); asked <= int32_t(kMostAsked))
    {
        Store32(question + 12, uint32_t(asked));
        Store8(kAsked, uint32_t(asked) + 1);
        Call(ctx, base, device_begin_question, Load32(kDevice), uint32_t(asked), ~settings >> 2 & 1);
    }
    CallIndirect(ctx, base, draw, data);
    if (Load32(question + 12) <= kMostAsked)
        Call(ctx, base, device_end_question, Load32(kDevice), 0u);
    return number;
})

// Writes a text on the screen, one piece after the other: a piece ends at the end of a line, at a jump to the next column (tab), or at the
// end of the text. If the style asks for it, it goes on where the last text ended.
//   In:  r3 the style {.., +4 settings: 64 go on, +8 which font, +12 that font, .., +20 where in the line: 0 left, 1 right, 2 middle, ..,
//        +60 and +64 how large, +68 (2 bytes) more room between lines, +70 (2 bytes) how many columns, +72 (2 bytes each) where those are,
//        .., +104 where the text goes {left, right, top, bottom}, .., +152 where the next letter goes {x, y}, .., +168 and +170 (2 bytes)
//        how far the first line and the others begin from the left, +172 what is left over for the next text, 76 bytes, +248 column, +250
//        line, +252 and +254 (2 bytes each) more lines}; r4 what draws the letters; r5 the text
//   Out: r3 = 1, or 0 when there is no such font
// (name unconfirmed)
H3_REPLACE_INT(8218A7B0, text_draw_in_columns, {
    constexpr uint32_t kGoOn = 64, kStateSize = 76, kBoxSize = 16;
    constexpr uint32_t kRight = 1, kMiddle = 2;                            // places in the line
    constexpr uint32_t kEnd = 0, kParagraph = 1, kTab = 2, kLine = 3, kFull = 7;  // why a piece ended
    const uint32_t style = ctx.r3.u32, target = ctx.r4.u32, text = ctx.r5.u32;
    const uint32_t box = style + 104, saved = style + 172;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448);
    const uint32_t piece = frame.Address(0), size = frame.Address(16), whole = frame.Address(32), answer = frame.Address(120);
    const uint32_t boxBefore = frame.Address(128), state = frame.Address(144), begin = frame.Address(224);
    int32_t column = 0, line = 0, extra = 0, mostExtra = 0;

    Copy(whole, box, kBoxSize);
    double left;
    // Begin at the left top of its place, or go on where the last text ended
    if ((Load32(style + 4) & kGoOn) == 0)
    {
        left = Real(whole);
        StoreFloat(style + 152, left);
        StoreFloat(style + 156, Real(whole + 8));
        if (!True(Call(ctx, base, text_drawing_initialize, style, Load32(style + 8), text, state)))
            return 0;
    }
    else
    {
        Copy(state, saved, kStateSize);
        left = Real(style + 152);
        StoreFloat(whole, left);
        column = Short(style + 248);
        line = Short(style + 250);
        extra = Short(style + 252);
        mostExtra = Short(style + 254);
        Store32(state, 0);
        Store32(state + 4, text);
        const uint32_t font = Call(ctx, base, font_get, Load32(style + 8));
        Store32(style + 12, font);
        if (font == 0)
            return 0;
    }

    for (;;)
    {
        Copy(piece, whole, kBoxSize);
        // Where does this piece begin? In a column, or at the left with the room that the style asks for
        const uint32_t align = Load32(style + 20);
        const double scale = Real(style + 60), secondScale = Real(style + 64);
        // Turns a number of the font's own units into points on the screen
        const auto Scaled = [&](int32_t units) { return Single(double(units) * scale); };
        const int32_t columns = Short(style + 70);
        const auto ColumnAt = [&](int32_t number) { return Single(Scaled(Short(style + uint32_t(number + 35) * 2)) * secondScale); };
        double start;
        if (columns > 0 && column != 0)
            start = ColumnAt(column);
        else
            start = Single(Scaled(Short(style + (line == 0 ? 168 : 170))) * secondScale + left);
        StoreFloat(piece, start);
        if (columns > 0 && column < columns)
            StoreFloat(piece + 4, ColumnAt(column + 1));

        // The font: {.., +36 how high above the line, +38 and +40 below it and between lines, +42 how far to the left a letter may reach
        // (2 bytes each)}
        uint32_t font = Load32(style + 12);
        StoreFloat(style + 152, Single(Scaled(Short(font + 42)) * secondScale + start));
        const int32_t above = Short(font + 36), lineHeight = Short(font + 40) + Short(font + 38) + Short(style + 68) + above;
        StoreFloat(style + 156, Single(Scaled(lineHeight * (extra + line) + above) * secondScale + Real(piece + 8)));

        // How wide is it, and where does it end?
        Copy(begin, state, kStateSize);
        ctx.f1.f64 = Single(scale * secondScale);
        Store64(size, Load64(Call(ctx, base, text_find_line_end, answer, style, target, state, piece)));
        const uint32_t end = Load32(size + 4);
        Store32(state, end);
        const double from = Real(piece), room = Single(Real(piece + 4) - from), width = Real(size);
        // At the right or in the middle: the width decides where it begins
        if (align == kRight)
        {
            font = Load32(style + 12);
            StoreFloat(style + 152, Single(Single(Single(room + from) - width) - double(Short(font + 42))));
        }
        else if (align == kMiddle)
            StoreFloat(style + 152, Single(Single(room - width) * Real(kHalf) + from));

        if (Real(style + 156) < Real(piece + 12))
        {
            // Draw it, with this piece as the place of the whole text
            Copy(boxBefore, box, kBoxSize);
            Copy(box, piece, kBoxSize);
            Call(ctx, base, text_draw_line, style, target, begin, end);
            Copy(box, boxBefore, kBoxSize);
        }

        // Why did the piece end, and where does the next one go?
        const uint32_t reason = Load32(state + 8);
        switch (reason)
        {
        case kFull:  // the line was full; go on in the next one
            extra = int16_t(extra + 1);
            if (extra > mostExtra)
                mostExtra = extra;
            break;
        case kTab:
            if (column < Short(style + 70))
            {
                column = int16_t(column + 1);
                extra = 0;
            }
            break;
        case kParagraph:
            line = int16_t(mostExtra + line + 1);
            column = 0;
            mostExtra = 0;
            extra = 0;
            break;
        case kLine:
            extra = 0;
            break;
        default:
            break;
        }
        Copy(whole, box, kBoxSize);
        if (reason == kEnd)
            break;
        left = Real(whole);
    }
    // Remember all of it for the next text
    Copy(saved, state, kStateSize);
    Store16(style + 248, uint32_t(column));
    Store16(style + 250, uint32_t(line));
    Store16(style + 252, uint32_t(extra));
    Store16(style + 254, uint32_t(mostExtra));
    return 1;
})

// Draws one of the renderer's own pictures into another one, with a shader and four numbers for it, such as when the picture is blurred.
//   In:  r3 which shader; r4 which picture; f1 to f4 the numbers; on the stack: +92 and +100 passed on to the drawing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218FBB0, picture_draw_with_shader, {
    constexpr uint32_t kSurfaceSize = 80;
    constexpr uint32_t kShaderNumbers = 6032;                        // in the device: where the numbers for shaders begin that are changed here
    constexpr uint32_t kDoubleOne = 0x82000C88;
    const uint32_t shader = ctx.r3.u32, picture = ctx.r4.u32, stack = ctx.r1.u32;
    const uint32_t sixth = Load32(stack + 92), fifth = Load32(stack + 100);
    const double numbers[] = { ctx.f1.f64, ctx.f2.f64, ctx.f3.f64, ctx.f4.f64 };
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    Call(ctx, base, texture_choose_surface, 0u, picture);
    Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
    if (Load32(kSamplerSettings) != 1)
    {
        Store32(kSamplerSettings, 1);
        Call(ctx, base, texture_set_filter_mode, Load32(kDevice), 0u, 1u, 1u);
    }
    Call(ctx, base, render_target_choose, 0u, 1u);
    if (const uint32_t found = Call(ctx, base, device_choose_own_shader, shader, 7u, 0u, 0u); !True(found))
        return found;

    // The data of a picture: {.., +68 width, +72 height, ..}
    const auto Surface = [&](uint32_t number) { return Call(ctx, base, drawing_table_find_entry, kDrawTargets + number * kSurfaceSize,
        number); };
    const double one = std::bit_cast<double>(Load64(kDoubleOne));
    // How large one point is, if the whole picture is 1
    const auto PointSize = [&](uint32_t points) { return Single(one / double(int32_t(points))); };
    const double width = PointSize(Load32(Surface(picture) + 68)), height = PointSize(Load32(Surface(picture) + 72));
    const uint32_t device = Load32(kDevice), at = device + kShaderNumbers;
    // Tells the device that these numbers have to be sent to the chip
    const auto Mark = [&] { Store64(device + 8, Load64(device + 8) | uint64_t(1) << 63); };
    StoreFloat(at, width);
    StoreFloat(at + 4, height);
    StoreFloat(at + 8, Real(kZero));
    StoreFloat(at + 12, Real(kZero));
    Mark();
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat(at + 16 + i * 4, numbers[i]);
    Mark();
    const uint32_t targetHeight = Load32(Surface(1) + 72), targetWidth = Load32(Surface(1) + 68);
    Call(ctx, base, picture_draw_part, targetWidth, targetHeight, fifth, sixth);
    // The next one that uses this place for textures has to set it again
    const uint32_t nothing = frame.Address(0);
    Store32(nothing, kNone);
    return Call(ctx, base, device_choose_texture, 0u, nothing);
})

// Is a driver doing anything with a vehicle, or does it still move because of that? Each kind has its own controls.
//   In:  r3 the state of its controls; r4 the vehicle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82195998, vehicle_is_controlled, {
    constexpr uint32_t kStick = 496, kSpeed = 684, kNobody = 255;  // in a vehicle's data: {how far a stick is pushed (2)}, how fast it is driven
    const uint32_t controls = ctx.r3.u32, vehicle = ctx.r4.u32, kind = Call(ctx, base, vehicle_get_physics_type, vehicle);
    ppc::FlushModeOff flushModeOff(ctx);
    // Is this control moved out of its middle?
    const auto IsUsed = [&](uint32_t at) { return Real(controls + at) != Real(kZero); };
    // Is it still driven?
    const auto IsDriven = [&] { return Real(Data(ctx, vehicle) + kSpeed) != Real(kZero); };
    // (0 tank, 1 jeep, 2 boat, 3 plane, 4 scout such as the Ghost, 5 fighter such as the Banshee, 6 turret, 7 vtol, 8 chopper, 9 guardian)
    switch (kind)
    {
    case 0:
    {
        if (Load8(controls + 12) != kNobody)
            return 1;
        const uint32_t data = Data(ctx, vehicle);
        const double speed = Real(data + kSpeed), first = Single(Real(data + kStick) * speed), second = Single(Real(data + kStick + 4) * speed);
        return Single(second * second + Single(first * first)) != Real(kZero) ? 1u : 0u;
    }
    case 1:
    case 8:
        if (Load8(controls + 12) != kNobody)
            return 1;
        Call(ctx, base, vehicle_throttle_speed_get, vehicle);
        return ctx.f1.f64 != Real(kZero) ? 1u : 0u;
    case 2:
        return IsUsed(0) || IsUsed(4) || IsUsed(8) || IsDriven() ? 1u : 0u;
    case 3:
        return IsUsed(16) || IsDriven() ? 1u : 0u;
    case 4:
        return IsUsed(8) || IsUsed(16) || IsDriven() ? 1u : 0u;
    case 6:
        return IsUsed(32) || IsUsed(36) || IsUsed(24) || IsDriven() ? 1u : 0u;
    case 7:
        return IsDriven() ? 1u : 0u;
    case 9:
        return IsUsed(4) || IsDriven() ? 1u : 0u;
    default:
        return 0;
    }
})

// Does a saved state belong to the level that is played now? If not, it tries to load the parts of the level that the state needs.
//   In:  r3 what the state was made with {1, +4 level, +8, +12 which parts, +16, +20, +24}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82199F60, saved_state_fits_level, {
    const uint32_t saved = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t now = frame.Address(0);
    // What is loaded now, in the same form
    Store32(now, 1);
    Store32(now + 4, Load32(kZoneSet));
    Store32(now + 8, Load32(kActiveParts + 8));
    Store32(now + 12, Load32(kActiveParts));
    Store32(now + 16, Load32(kActiveParts + 4));
    Store32(now + 20, Load32(kActiveParts + 12));
    Store32(now + 24, Load32(kActiveParts + 16));
    if (True(Call(ctx, base, level_choice_equal, saved, now)))
        return 1;
    const uint32_t game = TlsSlot(ctx, kGame);
    // Not the same: ask for what the state needs. (The original uses the same memory for this)
    Store32(now + 8, Load32(saved + 8));
    Store32(now + 12, Load32(saved + 20));
    Store32(now, Load32(game + 8));
    Store32(now + 4, Load32(game + 12));
    const uint32_t loaded = Call(ctx, base, game_change_structure_bsps, Load32(saved + 4), Load32(game + 4), Load32(saved + 12),
        Load32(saved + 16), now, Load32(saved + 24));
    return True(loaded) ? 1u : 0u;
})

// Puts a stored state of the game back, such as when a player goes on from the last checkpoint.
//   In:  r3 {.., +4 and +8 passed on, +12 the stored data, .., +20 its size, +24 how it went: 0 good, else what was wrong}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8219C5D0, stored_game_load, {
    constexpr uint32_t kHeaderSize = 0x10000, kMostUnpacked = 0x7E0000;
    constexpr uint32_t kGameRuns = 0xF820, kFilm = 2;                    // in the game's own data
    enum Problem : uint32_t { kNoneYet = 2, kCannotUnpack = 5, kWrongHeader = 6, kWrongOptions = 7, kWrongLevel = 8, kTooSmall = 9 };
    const uint32_t load = ctx.r3.u32, stored = Load32(load + 12);
    GuestFrame frame(ctx, base, 80);
    const uint32_t change = frame.Address(0), unpackedSize = frame.Address(4);
    const auto Fail = [&](uint32_t problem) {
        Store32(load + 24, problem);
        return 0u;
    };
    Store32(load + 24, kNoneYet);
    // Before anything is changed: is it a stored game at all, and one that can be used here?
    if (int32_t(Load32(load + 20)) <= int32_t(kHeaderSize))
        return Fail(kTooSmall);
    if (!True(Call(ctx, base, saved_game_is_valid, stored)))
        return Fail(kWrongHeader);
    Store8(change, 0);
    Call(ctx, base, game_options_make_map_valid, stored + 304);
    if (!True(Call(ctx, base, saved_game_prepare, stored, 1u, 0u, change)))
        return Fail(kWrongOptions);
    // Is it from this level?
    if (!True(Call(ctx, base, saved_game_matches, Load32(kGameStateHeader), stored)))
        return Fail(kWrongLevel);

    Store32(unpackedSize, 0);
    const uint32_t memory = Load32(kGameMemory), number = Load16(TlsSlot(ctx, kGame) + 320);
    Call(ctx, base, game_memory_before_loading, 0u);
    // Unpack it over the memory of the running game. The first 64 KB are the header, which isn't packed
    bool succeeded = True(Call(ctx, base, data_unpack, Load32(load + 12) + kHeaderSize, Load32(load + 20) - kHeaderSize, memory,
        unpackedSize, kMostUnpacked, Load32(load + 8), Load32(load + 4)));
    if (!succeeded)
        Store32(load + 24, kCannotUnpack);
    succeeded = True(Call(ctx, base, saved_game_check_code, 0u, 0u)) && succeeded;

    // A film that is watched has to begin again at this place
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isPlayed = game != 0 && Load8(game + kGameRuns) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    if (isPlayed && True(Call(ctx, base, game_is_playback)) && Load32(game + 16) == kFilm)
        Call(ctx, base, film_store_first_state);
    // This number belongs to the running game and not to the stored one
    Store16(TlsSlot(ctx, kGame) + 320, number);
    Store8(TlsSlot(ctx, kGame) + 322, 0);
    // Tell every part of the game that the memory has changed
    Call(ctx, base, delayed_work_run_all);
    Call(ctx, base, game_state_loaded_tell_all, 0u);
    Call(ctx, base, film_set_cameras_after_jump);
    if (succeeded)
        Store32(load + 24, 0);
    return succeeded ? 1u : 0u;
})

// Begins to write the game's settings to a file, if they were changed since the last time. The file has a signature, so that nobody can
// change it.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8219FBD0, stored_settings_write_if_changed, {
    constexpr uint32_t kSize = 0x2C190;            // of the settings
    constexpr uint32_t kSignature = 0x2D008;       // 20 bytes; here begins what is in the file
    constexpr uint32_t kWritten = 0x2D020;         // the settings as they were written last
    constexpr uint32_t kFileSize = 0x2D000, kTask = 0x5A008, kIsDone = 0x5A00C, kIsRunning = 0x5A010;
    constexpr uint32_t kWriteFile = 0x821EF398;    // sub_821EF398: what the task does
    constexpr uint32_t kTaskSize = 288;
    const uint32_t settings = TlsSlot(ctx, tls::kPreferences);
    uint32_t result = ctx.r3.u32;
    if (Load8(settings + 1) == 0 || Load32(settings + kIsDone) == 0)
        return result;
    if (std::memcmp(base + settings + 32, base + settings + kWritten, kSize) != 0)
    {
        GuestFrame frame(ctx, base, 400);
        const uint32_t signature = frame.Address(0), task = frame.Address(32);
        Call(ctx, base, memory_copy, settings + kWritten, settings + 32, kSize);
        result = Call(ctx, base, sha1_make, TlsSlot(ctx, tls::kPreferences) + kWritten, kSize, 1u, signature);
        const uint32_t file = Load32(TlsSlot(ctx, tls::kPreferences) + 4);
        if (file != 0 && file != kNone && True(result))
        {
            const uint32_t now = TlsSlot(ctx, tls::kPreferences);
            Call(ctx, base, memory_copy, now + kSignature, signature, 20u);
            // The task: {file, +4 what to write, +8 how much, .., +24 1, +28 (byte) 1, ..}
            for (uint32_t k = 0; k < kTaskSize; k += 4)
                Store32(task + k, 0);
            Store32(task, file);
            Store32(task + 4, now + kSignature);
            Store32(task + 8, kFileSize);
            Store32(task + 24, 1);
            Store8(task + 28, 1);
            result = Call(ctx, base, file_work_add, 5u, task, 8u, kWriteFile, now + kIsDone, 1u);
            Store32(TlsSlot(ctx, tls::kPreferences) + kTask, result);
            Store8(TlsSlot(ctx, tls::kPreferences) + kIsRunning, 1);
        }
    }
    Store8(TlsSlot(ctx, tls::kPreferences) + 1, 0);
    return result;
})

// Ends all sounds of one class, such as all voices.
//   In:  r3 the class
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A7BD0, sounds_end_of_class, {
    constexpr uint32_t kSoundSize = 192, kWhy = 20;
    const uint32_t wanted = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t handle = Call(ctx, base, data_next_handle, Load32(kPlayedSounds), kNone), result = handle;
    while (handle != kNone)
    {
        const uint32_t sound = Element(Load32(kPlayedSounds), handle, kSoundSize);
        // Is it of this class? The class stands in the sound's tag
        if (Byte(TagOf(Load32(sound + 12)) + 2) == int32_t(wanted))
        {
            // It may use one of the console's voices
            if (const uint32_t voice = Load16(sound + 176); voice != 0xFFFF)
            {
                Call(ctx, base, sound_channel_reset, voice);
                Store16(sound + 176, 0xFFFF);
            }
            Call(ctx, base, sound_release_permutation, sound);
            Call(ctx, base, sound_end, handle, kWhy);
        }
        // The next sound that is in use
        const uint32_t sounds = Load32(kPlayedSounds), index = Call(ctx, base, data_next_index, sounds, (handle + 1) & 0xFFFF);
        result = index;
        if (index == kNone)
            break;
        handle = uint32_t(Load16(Load32(sounds + 68) + Load32(sounds + 36) * index)) << 16 | index;
    }
    return result;
})
