// Drawing: the glow of lights on objects, clearing the picture, the player's display, how the stencil (a number for each point of the picture that
// says where may be drawn) is used, a rectangle over the whole picture, and the light and the size of models.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(820807A0, game_is_playback);  // game_globals_option_304_active
H3_GAME_FUNCTION(820E4140, object_get_function_value);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(821171B0, object_get_marker_point);
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(8215A430, view_object_is_own);
H3_GAME_FUNCTION(82168A20, device_set_stencil_enable);
H3_GAME_FUNCTION(82168F38, device_clear_with_rectangle);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(8216ECD0, device_clear_parts);
H3_GAME_FUNCTION(8216ED90, device_set_hi_stencil_bit_2);
H3_GAME_FUNCTION(8216FA20, device_set_stencil_function);
H3_GAME_FUNCTION(8216FA40, device_set_stencil_reference);
H3_GAME_FUNCTION(8216FA58, device_set_stencil_depth_fail_operation);
H3_GAME_FUNCTION(8216FA80, device_set_stencil_pass_operation);
H3_GAME_FUNCTION(8216FAA0, device_set_stencil_fail_operation);
H3_GAME_FUNCTION(8216FAC8, device_set_stencil_read_mask);
H3_GAME_FUNCTION(8216FAE0, device_set_stencil_write_mask);
H3_GAME_FUNCTION(8216FAF8, device_set_hi_stencil_bit_3);
H3_GAME_FUNCTION(821799D0, shader_set_ambient_light_or_test);
H3_GAME_FUNCTION(8217A270, device_set_light_vectors);
H3_GAME_FUNCTION(8217ECE0, device_set_hi_stencil_reference);
H3_GAME_FUNCTION(8217ECF8, device_set_hi_stencil_bit_5);
H3_GAME_FUNCTION(82335BC0, hanging_thing_begin_effect);
H3_GAME_FUNCTION(8245AA78, lens_flare_submit);
H3_GAME_FUNCTION(82469FE0, first_person_models_get_markers);
H3_GAME_FUNCTION(8249B6D0, camera_shows_own_unit);
H3_GAME_FUNCTION(8249C320, chud_picture_widget_draw);
H3_GAME_FUNCTION(8249DD28, chud_text_widget_draw);  // gui_model_render_node
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A8160, device_reset_drawing_modes_helper);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
}

// Hands the glows ("lens flares") that hang on an object to the renderer, for a view. Then begins the effects that hang on it.
//   In:  r3 view; r4 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82165998, object_submit_lens_flares, {
    // "lens"; how the object notes such a thing; the game's name for the place where the object itself is ("root")
    constexpr uint32_t kLensFlare = 0x6C656E73, kIsLensFlare = 3;
    constexpr uint32_t kMarkers = 16, kMarkerSize = 112, kMatrixSize = 52, kEntrySize = 32, kNoteSize = 8, kPartsPerEntry = 16, kWhite = 0x8203AC94;
    constexpr uint32_t kEffectSize = 12;
    const uint32_t view = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 2032);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, object), definition = TagData(Load32(data));
    // What hangs on it: 8 bytes for each entry {(byte) what it became, or -1, ..}
    const int32_t count = int32_t(uint32_t(Short(data + 322)) >> 3);
    const uint32_t notes = data + uint32_t(Short(data + 324));
    const uint32_t color = frame.Address(40), value = frame.Address(32), isActive = frame.Address(36), markers = frame.Address(64);
    const double zero = Real(kZero);

    for (int32_t i = 0; i < count && i < int32_t(Load32(definition + 188)); ++i)
    {
        if (Load8(notes + uint32_t(i) * kNoteSize) != kIsLensFlare)
            continue;
        // {what kind, .., +12 tag, +16 marker, +20 (short) color, .., +24 and +28 functions of the object that say how bright}
        const uint32_t entry = Load32(definition + 192) + uint32_t(i) * kEntrySize;
        const uint32_t isInHands = Call(ctx, base, view_object_is_own, view, object);
        Copy(color, kWhite, 12);

        // Where it glows. In the hands of the one who looks, the weapon has another place than in the world
        int32_t places = 0;
        if (True(isInHands))
        {
            if (Load32(data + 16) == kNone)
                places = int16_t(Call(ctx, base, first_person_models_get_markers, view, Load32(entry + 16), markers));
        }
        else if (const uint32_t marker = Load32(entry + 16); marker != 0 && marker != names::kRoot)
            places = int16_t(Call(ctx, base, object_markers_get, object, marker, markers, kMarkers, 0u));
        else
        {
            places = 1;
            const uint32_t dataNow = Data(ctx, object);
            Call(ctx, base, memory_copy, markers + 56, dataNow + uint32_t(Short(dataNow + 316)), kMatrixSize);
        }

        // How bright: two functions of the object, multiplied
        double bright = Real(kOne);
        const auto HasFunction = [&](uint32_t name) { return name != 0 && name != kNone; };
        const auto Ask = [&](uint32_t name, uint32_t activeAt) {
            return True(Call(ctx, base, object_get_function_value, object, name, Load32(data), value, activeAt)) ? Real(value) : zero;
        };
        if (const uint32_t name = Load32(entry + 24); HasFunction(name))
            bright = Ask(name, isActive);
        if (const uint32_t name = Load32(entry + 28); HasFunction(name))
            bright = Single(Ask(name, isActive + 1) * bright);
        if (const uint32_t which = uint32_t(Short(entry + 20)); which != 0)
            Call(ctx, base, object_get_marker_point, object, which, color);
        if (!(bright > zero) || Load32(entry) != kLensFlare)
            continue;

        // A marker is {.., +56 scale, +60 direction, .., +96 place}
        for (int32_t part = 0; part < places; ++part)
        {
            const uint32_t marker = markers + uint32_t(part) * kMarkerSize;
            Store32(frame.Address(28), view);
            Store8(frame.Address(23), isInHands);
            ctx.f1.f64 = zero;
            ctx.f2.f64 = bright;
            ctx.f3.f64 = Real(marker + 56);
            const uint32_t number = uint32_t(i * int32_t(kPartsPerEntry) + part) & 0xFFFF;
            Call(ctx, base, lens_flare_submit, Load32(entry + 12), 2u, object, number, marker + 96, marker + 60, color);
        }
    }

    for (uint32_t effect = Load32(Data(ctx, object) + 232); effect != kNone;)
    {
        const uint32_t effectData = TlsElement(ctx, tls::kWidgets, effect, kEffectSize);  // {.., +8 next one}
        Call(ctx, base, hanging_thing_begin_effect, effect);
        effect = Load32(effectData + 8);
    }
    return kNone;  // the end of the list
})

// Clears a part of the picture, or all of what is drawn into now.
//   In:  r3 device {.., +0x2ABC bits, .., +0x3090 four pictures with colors and one with depths, .., +0x31B0 the same as at the begin, .., +0x3374
//        and +0x3378 size}; r4 what to clear; r5 the part {left, top, right, bottom}, or 0; r6 color; r8 and f1 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82168E10, device_clear_part_or_all, {
    enum : uint32_t { kTargets = 0x3090, kUsualTargets = 0x31B0, kTargetCount = 5, kWidth = 0x3374, kHeight = 0x3378 };
    enum : uint32_t { kHasGivenSize = 0x10, kUsualHasGivenSize = 0x20 };  // the picture is drawn in several pieces, so its real size is noted
    const uint32_t device = ctx.r3.u32, what = ctx.r4.u32, color = ctx.r6.u32, stencil = ctx.r8.u32;
    uint32_t part = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // No part was given: all of the picture that is drawn into. Its size is packed into one word
    if (part == 0)
    {
        uint32_t target = Load32(device + kTargets);
        // (only depths are drawn)
        if (target == 0)
            target = Load32(device + kTargets + 16);
        const uint32_t size = Load32(target + 36), bits = Load8(device + 0x2ABC);
        part = frame.Address(0);
        Store32(part, 0);
        Store32(part + 4, 0);
        Store32(part + 8, (size >> 18) + 1);
        Store32(part + 12, (size >> 3 & 0x7FFF) + 1);
        // Are all pictures that are drawn into the same as at the beginning?
        const auto UsesUsualTargets = [&] {
            for (uint32_t i = 0; i < kTargetCount; ++i)
                if (const uint32_t now = Load32(device + kTargets + i * 4); now != 0 && now != Load32(device + kUsualTargets + i * 4))
                    return false;
            return true;
        };
        // Then the size that was noted counts
        if ((bits & kHasGivenSize) != 0 || ((bits & kUsualHasGivenSize) != 0 && UsesUsualTargets()))
        {
            Store32(part + 8, Load32(device + kWidth));
            Store32(part + 12, Load32(device + kHeight));
        }
    }
    return Call(ctx, base, device_clear_with_rectangle, device, what, part, color, 0u, stencil);
})

// Draws one thing of the player's display: a picture or a text.
//   In:  r3 which player; r4 what is shown {.., +3 (signed byte) which group of the tag, +4 (signed byte) which of its things: pictures first, then
//        texts} r5 the tag; r6 passed on; f1 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216A978, chud_widget_draw, {
    constexpr uint32_t kGroupSize = 80, kPictureSize = 84, kTextSize = 68, kNotAlwaysInFilms = 2;
    const uint32_t player = ctx.r3.u32, shown = ctx.r4.u32, passedOn = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t definition = TagData(ctx.r5.u32);
    // Which thing of the tag is it?
    const uint32_t group = Load32(definition + 4) + uint32_t(int32_t(int8_t(Load8(shown + 3)))) * kGroupSize;
    const int32_t index = int8_t(Load8(shown + 4)), pictures = int32_t(Load32(group + 56));
    const bool isText = index >= pictures;
    const uint32_t thing =
        isText ? Load32(group + 72) + uint32_t(index - pictures) * kTextSize : Load32(group + 60) + uint32_t(index) * kPictureSize;
    const uint32_t widget = frame.Address(0);
    // Put together what the drawing functions want to know
    Store32(widget, player);
    Store32(widget + 4, shown);
    Store32(widget + 8, definition);
    Store32(widget + 12, group);
    Store32(widget + 16, thing);
    // Some groups are left out in a film when the camera isn't in the player's eyes
    if (True(Call(ctx, base, game_is_playback)) && Load16(group + 4) == kNotAlwaysInFilms
        && !True(Call(ctx, base, camera_shows_own_unit, player))) return ctx.r3.u32;
    return isText ? Call(ctx, base, chud_text_widget_draw, player, widget, passedOn)
        : Call(ctx, base, chud_picture_widget_draw, player, widget, passedOn);
})

// Makes a usual fraction out of one that is packed into 16 bits: {sign, 5 bits exponent, 10 bits digits}.
//   In:  r3 the 16 bits
//   Out: f1 = the fraction
// (name unconfirmed)
H3_REPLACE_FLOAT(8216B908, real_from_half, {
    constexpr uint32_t kDigits = 0x3FF, kFirstDigit = 0x400, kExponents = 31, kInfinite = 0x7F800000, kNotANumber = 0x7FC00000;
    constexpr int32_t kExponentDifference = 127 - 15;
    const uint32_t half = ctx.r3.u32 & 0xFFFF, sign = (half >> 15) << 31;
    int32_t exponent = int32_t(half >> 10 & 0x1F);
    uint32_t digits = half & kDigits;
    const auto AsReal = [](uint32_t bits) { return double(std::bit_cast<float>(bits)); };
    if (exponent == int32_t(kExponents))
        return AsReal(digits == 0 ? sign | kInfinite : sign | kNotANumber | (digits & 1));
    if (exponent == 0)
    {
        if (digits == 0)
            return AsReal(sign);
        // Very small numbers don't begin with the 1 that is left out otherwise; look for it
        exponent = 1;
        for (; (digits & kFirstDigit) == 0; digits <<= 1)
            --exponent;
        digits &= ~kFirstDigit;
    }
    // Put the parts to where a usual number (32 bits) has them
    return AsReal(sign | uint32_t(exponent + kExponentDifference) << 23 | digits << 13);
})

// Chooses how the stencil is used: a number for each point of the picture, with bits that say what was drawn there. The next things are drawn only
// where a test of this number succeeds, and may change it. Nothing happens if this way is chosen already.
//   In:  r3 which way, 0 to 13
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216D528, stencil_choose_way, {
    enum : uint8_t { kEqual = 2, kNotEqual = 5, kAlways = 7 };  // tests: the stencil and the reference, only the bits of readMask
    enum : uint8_t { kKeep = 0, kClear = 1, kReplace = 2 };     // what becomes of the stencil
    constexpr uint32_t kWays = 14, kOff = 0, kDoesNotChangeMask = 1;
    constexpr uint32_t kFirstWithCoarseTest = 2, kNoCoarseA = 9, kNoCoarseB = 10;
    struct Way
    {
        uint8_t test, reference, ifPassed, ifFailed, ifHidden, readMask, writeMask;  // ifHidden: when something nearer is there already
        uint8_t coarseBit3, coarseBit2, coarseReference, coarseBit5;                  // of a second, coarse and faster test
    };
    // The bits: 0x80, 0x40 and 0x20 are used for different things, 0x7F is everything but the highest
    static constexpr Way kTable[kWays] = {
        {},
        {kAlways, 255, kReplace, kKeep, kKeep, 0, 0, 0, 0, 0, 0},
        {kAlways, 64, kClear, kClear, kReplace, 0, 127, 0, 1, 64, 1},
        {kEqual, 64, kKeep, kKeep, kClear, 255, 127, 1, 1, 64, 1},
        {kEqual, 64, kKeep, kKeep, kKeep, 255, 0, 1, 0, 64, 1},
        {kAlways, 64, kKeep, kKeep, kKeep, 255, 0, 1, 0, 64, 1},
        {kEqual, 64, kClear, kKeep, kKeep, 255, 127, 1, 0, 64, 1},
        {kAlways, 64, kReplace, kReplace, kReplace, 0, 127, 0, 1, 64, 1},
        {kAlways, 0, kKeep, kKeep, kKeep, 0, 255, 0, 1, 255, 0},
        {kAlways, 32, kReplace, kKeep, kKeep, 0, 32, 0, 0, 0, 0},
        {kNotEqual, 32, kKeep, kKeep, kKeep, 32, 0, 0, 0, 0, 0},
        {kAlways, 128, kReplace, kKeep, kKeep, 0, 255, 0, 1, 128, 1},
        {kEqual, 128, kReplace, kKeep, kKeep, 255, 0, 1, 0, 128, 1},
        {kEqual, 64, kClear, kKeep, kKeep, 255, 127, 1, 1, 64, 1},
    };
    const uint32_t which = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (which == Load32(kStencilWay))
        return ctx.r3.u32;
    Store32(kStencilWay, which);
    if (which >= kWays)
        return ctx.r3.u32;
    const Way& way = kTable[which];
    const auto Set = [&](PPCFunc& function, uint32_t value) { Call(ctx, base, function, Load32(kGraphicsDevice), value); };
    Set(device_set_stencil_enable, which != kOff);
    if (which != kOff)
    {
        Set(device_set_stencil_function, way.test);
        Set(device_set_stencil_reference, way.reference);
        Set(device_set_stencil_pass_operation, way.ifPassed);
        Set(device_set_stencil_fail_operation, way.ifFailed);
        Set(device_set_stencil_depth_fail_operation, way.ifHidden);
        Set(device_set_stencil_read_mask, way.readMask);
        if (which != kDoesNotChangeMask)
            Set(device_set_stencil_write_mask, way.writeMask);
    }
    Set(device_set_hi_stencil_bit_3, way.coarseBit3);
    Set(device_set_hi_stencil_bit_2, way.coarseBit2);
    if (which >= kFirstWithCoarseTest && which != kNoCoarseA && which != kNoCoarseB)
    {
        Set(device_set_hi_stencil_reference, way.coarseReference);
        Set(device_set_hi_stencil_bit_5, way.coarseBit5);
    }
    return ctx.r3.u32;
})

// Draws a rectangle over the whole picture. The shaders that are chosen decide what is seen there.
//   In:  r3 width and r4 height of the picture
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216DF18, device_draw_whole_picture, {
    constexpr uint32_t kRectangle = 8, kCorners = 3, kCornerSize = 20, kWhite = 0xFFFFFFFF;  // three corners are enough for a rectangle
    constexpr uint32_t kDrawBothSides = 0, kUsualSides = 2;
    const double width = double(int32_t(ctx.r3.u32)), height = double(int32_t(ctx.r4.u32));
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    // The picture goes from -1 to 1. Half a point is added, so that points of textures and of the picture meet exactly
    const double halfAcross = Single(-1.0 / width), halfDown = Single(1.0 / height), one = Real(kOne), zero = Real(kZero);
    const double left = Single(halfAcross - one), right = Single(halfAcross + one);
    const double top = Single(halfDown + one), bottom = Single(halfDown - one);
    const uint32_t corners = frame.Address(16);
    const auto SetCorner = [&](uint32_t i, double x, double y, double u, double v) {
        const uint32_t corner = corners + i * kCornerSize;
        StoreFloat(corner, x);
        StoreFloat(corner + 4, y);
        StoreFloat(corner + 8, u);
        StoreFloat(corner + 12, v);
        Store32(corner + 16, kWhite);
    };
    // The fourth corner follows from these three
    SetCorner(0, left, top, zero, zero);
    SetCorner(1, right, top, one, zero);
    SetCorner(2, left, bottom, zero, one);
    // Both sides, so that the order of the corners doesn't matter
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), kDrawBothSides);
    Call(ctx, base, device_change_block, Load32(kGraphicsDevice), 0u);
    Call(ctx, base, device_draw_corners_now, Load32(kGraphicsDevice), kRectangle, kCorners, corners, kCornerSize);
    return Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), kUsualSides);
})

// Clears the picture that is drawn into now: colors, depths, stencil.
//   In:  r3 what (bits; 0x20 = the stencil); r4 color; f1 depth
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216EC10, picture_clear, {
    constexpr uint32_t kStencil = 0x20;
    const uint32_t what = ctx.r3.u32, color = ctx.r4.u32;
    double depth = ctx.f1.f64;
    GuestFrame frame(ctx, base, 48);
    ppc::FlushModeOff flushModeOff(ctx);
    const auto Set = [&](PPCFunc& function, uint32_t value) { Call(ctx, base, function, Load32(kGraphicsDevice), value); };
    if ((what & kStencil) != 0)
    {
        // The coarse test of the stencil begins anew, too
        Set(device_set_hi_stencil_bit_3, 0);
        Set(device_set_hi_stencil_bit_2, 1);
        Set(device_set_hi_stencil_reference, 0);
        Set(device_set_hi_stencil_bit_5, 1);
        Set(device_reset_drawing_modes_helper, 0);
    }
    // Depths may be counted the other way round: 1 near, 0 far
    if (Load8(kDepthIsReversed) != 0)
        depth = Single(Real(kOne) - depth);
    ctx.f1.f64 = depth;
    Call(ctx, base, device_clear_parts, Load32(kGraphicsDevice), 0u, 0u, what, color, 0u, 0u);
    Set(device_set_hi_stencil_bit_2, 0);
    return ctx.r3.u32;
})

// The corners of models are stored as fractions of the model's size. This tells the shader the size, so that it can find the real places.
//   In:  r3 {.., +4 to +24 begin and end in each of three directions, +28 to +40 the same for the points in its pictures}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216FEB8, shader_set_model_size, {
    constexpr uint32_t kTwo = 0x820242D8, kFirst = 12, kCount = 3;  // places among the shader's numbers, four fractions each
    constexpr uint64_t kChanged = uint64_t(1) << 60;                 // a bit (from the top) for every four places
    const uint32_t size = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t numbers = frame.Address(0);
    const double two = Real(kTwo);
    const auto Begin = [&](uint32_t axis) { return Real(size + 4 + axis * 8); };
    const auto Length = [&](uint32_t axis) { return Single(Real(size + 8 + axis * 8) - Begin(axis)); };
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        StoreFloat(numbers + axis * 4, Single(Length(axis) * two));
        StoreFloat(numbers + 16 + axis * 4, Single(Begin(axis) * two));
    }
    StoreFloat(numbers + 12, Real(kOne));
    StoreFloat(numbers + 28, Real(kZero));
    StoreFloat(numbers + 32, Length(3));
    StoreFloat(numbers + 36, Length(4));
    StoreFloat(numbers + 40, Begin(3));
    StoreFloat(numbers + 44, Begin(4));
    return Call(ctx, base, device_set_constants, Load32(kGraphicsDevice), kFirst, numbers, kCount, h3::native::Whole{kChanged});
})

// Tells the shaders the light that falls on an object from all sides. Some objects are never darker than a certain brightness.
//   In:  r3 render state of the object {.., +512 how bright at least, .., +532 number of its own light, ..}, or 0; r4 what is given back otherwise;
//        r5 for which kind of drawing
//   Out: r3 = 1 it was done, or r4
// (name unconfirmed)
H3_REPLACE_INT(82170C98, object_set_ambient_light, {
    constexpr int32_t kLastUsual = 8, kAlso = 13;
    constexpr uint32_t kLightSize = 708, kFirstLight = 140;
    constexpr uint32_t kRedShare = 0x820254C4, kGreenShare = 0x820254C8, kBlueShare = 0x820254CC, kSmallest = 0x8203AA78;  // how bright each looks
    const uint32_t state = ctx.r3.u32, otherwise = ctx.r4.u32;
    const int32_t kind = ctx.r5.s32;
    GuestFrame frame(ctx, base, 16);
    if ((kind > kLastUsual && kind != kAlso) || state == 0)
        return otherwise;
    ppc::FlushModeOff flushModeOff(ctx);

    // Two objects can share a light; then only the number of it is noted
    uint32_t light = state;
    const uint32_t lights = TlsSlot(ctx, tls::kCinematicLights);
    if (const int32_t number = int32_t(Load32(state + 532)); number >= 0 && number < int32_t(Load32(lights + 132)))
        light = lights + kFirstLight + uint32_t(number) * kLightSize;
    if (light == 0)
        return otherwise;

    // {.., +24 red, +168 green, +312 blue, .., +480 and +492 two directions}. The first four numbers of each are the strongest
    const uint32_t red = light + 24, green = light + 168, blue = light + 312;
    double strength = Real(kOne);
    if (const double least = Real(state + 512); least > Real(kZero) && Load32(kAmbientLightTest) == 0)
    {
        double bright = Real(kZero);
        for (uint32_t i = 0; i < 16; i += 4)
        {
            const double blueLight = Single(std::fabs(Real(blue + i)) * Real(kBlueShare));
            const double withRed = Single(std::fabs(Real(red + i)) * Real(kRedShare) + blueLight);
            bright = Single(Single(std::fabs(Real(green + i)) * Real(kGreenShare) + withRed) + bright);
        }
        const double smallest = Real(kSmallest), factor = Single(least / (bright > smallest ? bright : smallest));
        if (factor > strength)
            strength = factor;
    }
    ctx.f1.f64 = strength;
    Call(ctx, base, shader_set_ambient_light_or_test, red, green, blue);
    Call(ctx, base, device_set_light_vectors, light + 480, light + 492);
    return 1;
})
