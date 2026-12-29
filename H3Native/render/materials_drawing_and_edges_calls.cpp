// Drawing with materials: numbers that change with the time, which part of a model is drawn, which programs run on the graphics chip, what light an
// object gets, how things are mixed with the picture. Also the rectangle on the screen that a box covers.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"

#include <cstdint>

H3_GAME_FUNCTION(820EA558, tag_function_evaluate);
H3_GAME_FUNCTION(820EAA18, function_interpolate_linear);
H3_GAME_FUNCTION(82116B10, color_function_evaluate);
H3_GAME_FUNCTION(82149720, object_get_render_state);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214CAA8, device_set_render_target_entrance);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214CEC0, vertex_buffer_use);
H3_GAME_FUNCTION(8214D200, drawing_kind_get_number);
H3_GAME_FUNCTION(8214D2D0, device_set_vertex_declaration);
H3_GAME_FUNCTION(8214D2E8, device_set_vertex_shader);
H3_GAME_FUNCTION(8214D5B0, device_set_pixel_shader);
H3_GAME_FUNCTION(82152D40, texture_camera_get);
H3_GAME_FUNCTION(8215EB80, geometry_get_vertex_buffer);
H3_GAME_FUNCTION(8215EC70, geometry_get_index_buffer);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(8216FD28, rasterizer_set_alpha_to_coverage);
H3_GAME_FUNCTION(82170958, device_reset_drawing_modes);
H3_GAME_FUNCTION(82172FA8, material_number_get_value);
H3_GAME_FUNCTION(821732D8, device_set_texture_from);
H3_GAME_FUNCTION(82174830, material_choose);
H3_GAME_FUNCTION(82174A28, material_get_vertex_program);
H3_GAME_FUNCTION(82174AC0, shader_find_part);
H3_GAME_FUNCTION(82174D38, draw_listed_corners);
H3_GAME_FUNCTION(82177190, device_set_separate_alpha_blend);
H3_GAME_FUNCTION(82177870, device_copy_to_texture);
H3_GAME_FUNCTION(82178708, global_slot_mask_claim);
H3_GAME_FUNCTION(821799D0, shader_set_ambient_light_or_test);
H3_GAME_FUNCTION(8217A270, device_set_light_vectors);
H3_GAME_FUNCTION(8217A670, game_time_get_seconds);
H3_GAME_FUNCTION(8217A830, halves_to_reals);
H3_GAME_FUNCTION(8217C5B8, object_get_known_light);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);  // texture_set_from_draw_state
H3_GAME_FUNCTION(82242BA8, interpolator_find);
H3_GAME_FUNCTION(82242D10, interpolator_shape_fraction);
H3_GAME_FUNCTION(82242E90, interpolator_get_current_value);
H3_GAME_FUNCTION(8245C1F0, menu_character_set_light);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A4F38, device_set_alpha_mixing);
H3_GAME_FUNCTION(825A4FA8, device_set_new_alpha_factor);
H3_GAME_FUNCTION(825A5018, device_set_old_alpha_factor);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    // Calls a function that changes a setting of the graphics chip
    void SetOnDevice(PPCContext& ctx, uint8_t* base, PPCFunc& function, uint32_t value)
    {
        Call(ctx, base, function, Load32(kGraphicsDevice), value);
    }

    // The buffer that has the light at the corners of a piece of the level; number: its place in the level's light data
    uint32_t LightAtCorners(uint32_t lights, uint32_t number) { return Load32(Load32(lights + 260) + number * 16 + 12); }
}

// Works out a number of a material that changes: with the time, with a value that a script changes, or with a function of the object it belongs to.
//   In:  r3 passed on; r4 the number {.., +4 what it depends on (a name), +8 a second one, +12 how many seconds until it begins again, +16 the
//        function {.., +12 its data {(byte) kind, ..}}}
//   Out: f1 = the number
// (name unconfirmed)
H3_REPLACE_FLOAT(82172FA8, material_number_get_value, {
    // Names: "unique_id", and "scenario_interpolator1" to 4, values that scripts change
    constexpr uint32_t kByObject = 692, kFirstOfScripts = 693, kLastOfScripts = 696;
    constexpr uint32_t kConstant = 3;
    const uint32_t passedOn = ctx.r3.u32, number = ctx.r4.u32;
    const uint32_t input = Load32(number + 4), second = Load32(number + 8);
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    const bool isScripted = input >= kFirstOfScripts && input <= kLastOfScripts;
    double where = 0, between = Real(kZero);

    const uint32_t ask = Load32(kShaderAskFunction);
    if (ask != 0 && (input != 0 || second != 0) && input != kByObject && !isScripted)
    {
        // What is drawn now has functions with these names
        const auto Ask = [&](uint32_t name) {
            CallIndirect(ctx, base, Load32(kShaderAskFunction), Load32(kShaderObjectNow), name, passedOn);
            return ctx.f1.f64;
        };
        where = Ask(input);
        between = Ask(Load32(number + 8));
    }
    else
    {
        const double perSecond = Single(Real(kOne) / Real(number + 12));
        const auto Seconds = [&] {
            Call(ctx, base, game_time_get_seconds);
            return ctx.f1.f64;
        };
        where = Single(Seconds() * perSecond);
        if (input == kByObject)
        {
            // Each object begins at another time
            const double seconds = Seconds();
            where = Single(Single(seconds + double(float(int32_t(Load32(kShaderObjectNow))))) * perSecond);
        }
        else if (isScripted)
        {
            // The level says which four these are, 36 bytes each
            const uint32_t level = Load32(kScenario), index = input - kFirstOfScripts;
            const uint32_t name = int32_t(Load32(level + 1664)) > int32_t(index) ? Load32(Load32(level + 1668) + index * 36) : 0;
            const uint32_t value = Call(ctx, base, interpolator_find, name, 0u);
            if (value != 0 && (Load8(value + 28) & 1) != 0)
            {
                Call(ctx, base, interpolator_get_current_value, name, 1u);
                where = ctx.f1.f64;
            }
            else
            {
                const uint32_t handle = frame.Address(0);
                Store32(handle, kNone);
                where = between;
                if (const uint32_t found = Call(ctx, base, interpolator_find, name, handle); found != 0)
                {
                    ctx.f1.f64 = Real(found + 4);
                    Call(ctx, base, interpolator_shape_fraction, Load32(handle));
                    where = ctx.f1.f64;
                }
            }
        }
        // Again and again from 0 to 1
        if (!isScripted && Load8(Load32(number + 28)) != kConstant)
            where = Single(where - double(ppc::Fctidz(where)));
    }
    ctx.f1.f64 = where;
    ctx.f2.f64 = between;
    Call(ctx, base, tag_function_evaluate, number + 16);
    return ctx.f1.f64;
})

// Works out all numbers of a material that change, and puts them where the shader's numbers are collected.
//   In:  r3 passed on; r4 the shader's numbers, four fractions for each place; r5 list of the places that were changed {(short) place, (short) kind};
//        r6 how many (short); r7 (short) which part of the list in r8: the lower 10 bits its begin, the upper 6 how many; r8 {.., +4 list
//        {(short) kind, (byte) which number, (byte) place}}; r9 {.., +4 the numbers, 36 bytes each}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82173350, material_update_changing_numbers, {
    // What a number is
    enum : uint32_t { kValue = 0, kColor = 1, kScale = 2, kScaleX = 3, kScaleY = 4, kMoveX = 5, kMoveY = 6, kPicture = 7, kAlpha = 8 };
    constexpr uint32_t kNumberSize = 36;
    const uint32_t passedOn = ctx.r3.u32, places = ctx.r4.u32, changed = ctx.r5.u32, changedCount = ctx.r6.u32, range = ctx.r7.u32;
    const uint32_t list = ctx.r8.u32, numbers = ctx.r9.u32;
    GuestFrame frame(ctx, base, 112);
    // (The list says which numbers of the material change, and into which place of the shader each one goes)
    uint32_t bits = Load16(range);
    Store16(changedCount, 0);
    for (uint32_t i = 0; i < bits >> 10; ++i)
    {
        const uint32_t entry = Load32(list + 4) + ((bits & 0x3FF) + i) * 4;
        const uint32_t number = Load32(numbers + 4) + Load8(entry + 2) * kNumberSize;
        const auto Place = [&] { return places + Load8(entry + 3) * 16; };
        Call(ctx, base, material_number_get_value, passedOn, number);  // f1 = where on its curve
        const uint32_t what = Load32(number);
        // A color: three numbers at once
        if (what == kColor)
        {
            const uint32_t color = frame.Address(0);
            Call(ctx, base, color_function_evaluate, number + 16, 0u, color);
            const double red = Real(color), green = Real(color + 4), blue = Real(color + 8);
            StoreFloat(Place(), red);
            StoreFloat(Place() + 4, green);
            StoreFloat(Place() + 8, blue);
        }
        else
        {
            // All others are one number; where it goes depends on what it means
            Call(ctx, base, function_interpolate_linear, number + 16);
            const double value = ctx.f1.f64;
            switch (what)
            {
            case kScale:
                StoreFloat(Place() + 4, value);
                StoreFloat(Place(), value);
                break;
            case kValue:
            case kScaleX:
                StoreFloat(Place(), value);
                break;
            case kScaleY:
                StoreFloat(Place() + 4, value);
                break;
            case kMoveX:
                StoreFloat(Place() + 8, value);
                break;
            case kMoveY:
            case kAlpha:
                StoreFloat(Place() + 12, value);
                break;
            default:
                break;
            }
        }

        // Notes the place, if it isn't on the list yet
        const uint32_t kind = Load16(entry), place = Load8(entry + 3);
        const int32_t count = Short(changedCount);
        bool isNoted = false;
        for (int32_t k = 0; k < count && !isNoted; ++k)
            isNoted = Load16(changed + uint32_t(k) * 4) == place && Load16(changed + uint32_t(k) * 4 + 2) == kind;
        if (!isNoted)
        {
            const uint32_t note = changed + uint32_t(count) * 4;
            Store16(changedCount, uint32_t(count + 1) & 0xFFFF);
            Store16(note, place);
            Store16(note + 2, kind);
        }
        bits = Load16(range);
    }
    return ctx.r3.u32;
})

// Draws a part of a model that has one material.
//   In:  r3 the model's data; r4 the mesh {.., +16 its smallest pieces {(short) begin, (short) length}, .., +24 to +30 (shorts) buffers with the
//        corners, +40 (short) their order, +44 (byte) bits, +46 and +47 (bytes) kind of corners}; r5 the part {(short) material, .., +4 (short)
//        begin, +6 (short) length, +8 (short) first of the smallest pieces, +10 (short) how many}; r6 way of drawing; r7 0, or a bit for each piece
//        that is drawn r8 the model's materials, 36 bytes each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82174580, mesh_part_draw, {
    enum : uint32_t { kUsual = 8, kWithoutShadow = 5, kOther = 14 };  // ways of drawing
    constexpr uint32_t kNoBuffer = 0xFFFF, kMaterialSize = 36, kWays = 0x8204AEE0;
    constexpr uint32_t kIsOther = 0x1, kDrawsBothSides = 0x2;
    const uint32_t models = ctx.r3.u32, mesh = ctx.r4.u32, part = ctx.r5.u32, pieces = ctx.r7.u32, materials = ctx.r8.u32;
    uint32_t way = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    // The order in which the corners are read
    const uint32_t order = Call(ctx, base, geometry_get_index_buffer, models, uint32_t(Load16(mesh + 40)));

    // The corners: always one buffer, and up to two with more about each corner
    const auto GetBuffer = [&](uint32_t number) { return Call(ctx, base, geometry_get_vertex_buffer, models, number); };
    const auto Use = [&](uint32_t buffer) { Call(ctx, base, vertex_buffer_use, buffer); };
    Use(GetBuffer(Load16(mesh + 24)));
    uint32_t second = Load16(mesh + 28);
    if (second == kNoBuffer)
        second = Load16(mesh + 26);
    if (second != kNoBuffer)
    {
        if (const uint32_t buffer = GetBuffer(second); buffer != 0)
            Use(buffer);
    }
    if (const uint32_t third = Load16(mesh + 30); third != kNoBuffer)
        Use(GetBuffer(third));

    // How the light gets there is chosen for each thing: as its tag wants it, or the simple way when a switch says so
    const uint32_t kind = Load8(mesh + 47);
    if (way == kUsual)
    {
        if ((Load8(mesh + 44) & kIsOther) == 0)
        {
            const uint32_t switches = TlsSlot(ctx, tls::kCinematics);
            const bool isSwitched = (switches != 0 && Load8(switches + 5) != 0) || Load8(TlsSlot(ctx, tls::kPlayersGlobals) + 216) != 0;
            way = !isSwitched && (Load32(kGraphicsChoices) >> 1 & 1) != 0 ? uint32_t(kWithoutShadow) : Load32(kWays + kind * 4);
        }
        else
            way = kOther;
    }
    // The material's programs, pictures and numbers
    const uint32_t materialTag = Load32(materials + uint32_t(Short(part)) * kMaterialSize + 12), material = TagData(materialTag);
    if (!True(Call(ctx, base, material_choose, materialTag, material, uint32_t(Load8(mesh + 46)), kind, way, 0u)))
        return ctx.r3.u32;
    // Edges that let light through get a smoother border
    const bool changesSides = (Load32(Load32(material + 44) + 108) & kDrawsBothSides) != 0;
    if (changesSides)
        Call(ctx, base, rasterizer_set_alpha_to_coverage, 1u);

    const auto Draw = [&](uint32_t begin, uint32_t length) { Call(ctx, base, draw_listed_corners, order, 0u, 0u, begin, length); };
    if (pieces == 0)
        Draw(Load16(part + 4), Load16(part + 6));
    else
    {
        // Pieces that follow each other are drawn together
        uint32_t begin = kNone, end = 0;
        for (int32_t i = 0; i < Short(part + 10); ++i)
        {
            // This one isn't seen
            if ((Load32(pieces + (uint32_t(i) >> 5) * 4) & 1u << (i & 31)) == 0)
                continue;
            const uint32_t piece = Load32(mesh + 16) + uint32_t(Short(part + 8) + i) * 8;
            const uint32_t pieceBegin = Load16(piece), pieceEnd = pieceBegin + Load16(piece + 2);
            if (begin == kNone)
                begin = pieceBegin;
            else if (pieceBegin != end)
            {
                Draw(begin, end - begin);
                begin = pieceBegin;
            }
            end = pieceEnd;
        }
        // The last ones
        if (begin != kNone)
            Draw(begin, end - begin);
    }
    if (changesSides)
        Call(ctx, base, rasterizer_set_alpha_to_coverage, 0u);
    return ctx.r3.u32;
})

// Chooses the two small programs that the graphics chip runs for a material: one for each corner and one for each point.
//   In:  r3 the material; r4 which kind of corners; r5 how the corners are stored; r6 which way to draw
//   Out: r3 (bool) there are both
// (name unconfirmed)
H3_REPLACE_INT(82174950, material_choose_programs, {
    constexpr uint32_t kProgram = 76;
    const uint32_t material = ctx.r3.u32, corners = ctx.r4.u32, stored = ctx.r5.u32, way = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    bool hasCornerProgram = false;
    // The program for each corner, and how the corners lie in memory
    if (const uint32_t entry = Call(ctx, base, material_get_vertex_program, material, corners, way); entry != 0)
    {
        const uint32_t program = Load32(entry + kProgram);
        SetOnDevice(ctx, base, device_set_vertex_declaration, Call(ctx, base, drawing_kind_get_number, corners, stored, way));
        hasCornerProgram = program != 0;
        if (hasCornerProgram)
            SetOnDevice(ctx, base, device_set_vertex_shader, program);
    }
    // The program for each point of the picture
    const uint32_t entry = Call(ctx, base, shader_find_part, material, way);
    if (entry == 0)
        return 0;
    SetOnDevice(ctx, base, device_set_pixel_shader, Load32(entry + kProgram));
    return hasCornerProgram;
})

// Lets a material use a picture that the game itself draws: what a camera in the level sees, what is behind the thing, and two others.
//   In:  r3 the device, or 0 for the usual one; r4 the place for the texture; r5 which picture, 1 to 4
//   Out: r3 (bool) there is one
// (name unconfirmed)
H3_REPLACE_INT(82174BF0, material_choose_drawn_picture, {
    enum : uint32_t { kFromCamera = 1, kSurface = 2, kThird = 3, kFourth = 4 };
    constexpr uint32_t kTextureSize = 40;
    constexpr uint32_t kSurfaceNumber = 55;
    const uint32_t device = ctx.r3.u32, place = ctx.r4.u32, which = ctx.r5.u32;
    GuestFrame frame(ctx, base, 464);
    uint32_t picture = 0;
    switch (which)
    {
    case kFromCamera:
        // What a camera in the level sees, but only if there is one
        if (!True(Call(ctx, base, texture_camera_get, 1u, frame.Address(16))))
            return 0;
        Store32(kScreenTextureIsUsed, Load32(kScreenTextureIsUsed) | 1);  // so that this picture is drawn at all
        picture = 1;
        break;
    case kSurface:
        // What has been drawn so far: it was copied before
        if ((Load32(kDrawListBits) & 1) == 0)
            return 0;
        Call(ctx, base, texture_choose_surface, place, kSurfaceNumber);
        return 1;
    case kThird:
        picture = 2;
        break;
    case kFourth:
        picture = 3;
        break;
    default:
        return 0;
    }
    // Pictures that belong to the view
    const uint32_t handle = Load32(kViewTextureNumbers + picture * 4);
    if (handle == kNone)
        return 0;
    const uint32_t texture = Element(Load32(kViewTextureList), handle, kTextureSize);
    if (texture == 0)
        return 0;
    const uint32_t address = frame.Address(0);
    // Give the picture to the chip
    Store32(address, Load32(texture + 12));
    if (device == 0)
        Call(ctx, base, device_choose_texture, place, address);
    else
        Call(ctx, base, device_set_texture_from, device, place, address);
    return 1;
})

// Prepares the light for a piece of the level, which was worked out when the level was made. It may be known at each corner, once for the whole
// piece, or as a picture.
//   In:  r3 way of drawing: 3 = with this light; r4 part of the level; r5 its light data; r6 its models; r7 the mesh; r8 its part {(short) material}
//        r9 materials, 36 bytes each; r10 the piece {.., +6 (short) its number}; the ninth value: the piece in the level's tag
//   Out: r3 = the way of drawing that fits
// (name unconfirmed)
H3_REPLACE_INT(82175A78, level_piece_prepare_light, {
    enum : uint32_t { kWithPicture = 3, kWithCorners = 4, kWithDirections = 5, kWithBoth = 8 };
    constexpr uint32_t kMaterialSize = 36, kLeaves = 0x726D666C;  // the letters "rmfl": plants
    constexpr uint32_t kFractions = 36, kLightSize = 72;
    const uint32_t wanted = ctx.r3.u32, structure = ctx.r4.u32, lights = ctx.r5.u32, models = ctx.r6.u32, mesh = ctx.r7.u32, part = ctx.r8.u32;
    const uint32_t materials = ctx.r9.u32, piece = ctx.r10.u32, pieceData = Load32(ctx.r1.u32 + 84);
    if (wanted != kWithPicture)
        return wanted;
    GuestFrame frame(ctx, base, 192);
    const auto UseBuffer = [&](uint32_t buffer) { Call(ctx, base, vertex_buffer_use, buffer); };
    uint32_t way = kWithPicture;
    bool usesOther = false;
    // When nothing is known: light as in the menu, from fixed directions
    const auto UseOther = [&] {
        way = kWithDirections;
        usesOther = true;
    };
    if (Load32(kPartLights + structure * 4) == 0 || lights == 0)
        UseOther();
    else
    {
        // {.., +2 (short) at its corners, +4 (short) one for all of it}, each -1 for none
        const uint32_t light = Load32(lights + 284) + Load16(piece + 6) * 8;
        const int32_t atCorners = Short(light + 2), forAll = Short(light + 4);
        // Known at each corner: a buffer with these numbers
        if (atCorners == -1)
        {
            if (forAll >= 0 && forAll < int32_t(Load32(lights + 292)))
            {
                // Packed fractions: {two directions, and from all sides: red, green, blue}
                const uint32_t numbers = frame.Address(0);
                Call(ctx, base, halves_to_reals, numbers, 4u, Load32(lights + 296) + uint32_t(forAll) * kLightSize, 2u, kFractions);
                ctx.f1.f64 = Real(kOne);
                Call(ctx, base, shader_set_ambient_light_or_test, numbers + 32, numbers + 68, numbers + 104);
                Call(ctx, base, device_set_light_vectors, numbers, numbers + 16);
                way = Load16(pieceData + 90) == 2 && Load16(mesh + 30) != 0xFFFF ? kWithBoth : kWithDirections;
            }
            else
            {
                // As a picture: a buffer that says for each corner where on the picture it is
                const int32_t picture = Short(pieceData + 56);
                uint32_t number = kNone;
                if (picture >= 0 && picture < int32_t(Load32(models + 112)))
                    number = uint32_t(Short(Load32(models + 116) + uint32_t(picture) * 16 + 12));
                if (number == kNone)
                    UseOther();
                else
                    UseBuffer(Call(ctx, base, geometry_get_vertex_buffer, models, number));
            }
        }
        else if (const uint32_t number = LightAtCorners(lights, uint32_t(atCorners)); number != kNone)
        {
            const uint32_t buffer = Call(ctx, base, geometry_get_vertex_buffer, lights + 304, number);
            if (buffer == 0 || Load32(buffer + 4) == 0)
                UseOther();
            else
            {
                UseBuffer(buffer);
                way = kWithCorners;
            }
        }
    }
    // Plants need the fixed light, too
    if (Load32(materials + uint32_t(Short(part)) * kMaterialSize) == kLeaves && way == kWithPicture)
        usesOther = true;
    if (usesOther)
        Call(ctx, base, menu_character_set_light);
    return way;
})

// Chooses how "alpha" (the fourth number of each point of the picture, next to red, green and blue) is mixed with what is there. Nothing happens if
// this way is chosen already.
//   In:  r3 which way: 0 like the colors, 1 to 4 see below
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82177040, alpha_choose_mixing, {
    enum : uint8_t { kNothing = 0, kAll = 1, kLessNewAlpha = 7, kOldAlpha = 10, kFixedAlpha = 14 };  // what something is multiplied with
    constexpr uint32_t kWays = 5, kAdd = 0;
    struct Way
    {
        uint8_t newPart, oldPart;
    };
    static constexpr Way kTable[kWays] = {{}, {kAll, kNothing}, {kAll, kAll}, {kOldAlpha, kNothing}, {kFixedAlpha, kLessNewAlpha}};
    const uint32_t which = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (which == Load32(kAlphaWay))
        return ctx.r3.u32;
    Store32(kAlphaWay, which);
    if (which >= kWays)
        return ctx.r3.u32;
    // Way 0: alpha is mixed as the colors are
    SetOnDevice(ctx, base, device_set_separate_alpha_blend, which != 0);
    if (which == 0)
        return ctx.r3.u32;
    // Otherwise: new alpha times one number, plus old alpha times another
    SetOnDevice(ctx, base, device_set_alpha_mixing, kAdd);
    SetOnDevice(ctx, base, device_set_new_alpha_factor, kTable[which].newPart);
    SetOnDevice(ctx, base, device_set_old_alpha_factor, kTable[which].oldPart);
    return ctx.r3.u32;
})

// Copies what was drawn from the graphics chip's own small memory to a picture in the usual memory, where shaders can read it.
//   In:  r3 which picture; r4 from where: 0 to 3 colors, 4 depths; r5 which part (shorts) {top, left, bottom, right}, or 0 for all; r6 and r7 to
//        which place
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82177748, surface_copy_to_memory, {
    constexpr uint32_t kSurfaceSize = 80, kDepths = 4, kDepthsForChip = 20;
    const uint32_t surface = ctx.r3.u32, from = ctx.r4.u32, part = ctx.r5.u32, x = ctx.r6.u32, y = ctx.r7.u32;
    GuestFrame frame(ctx, base, 144);
    // {the picture that is drawn into, .., +8 where it is copied to, .., +60 the one to copy from, .., +108 how the numbers are changed}
    const uint32_t data = Call(ctx, base, drawing_table_find_entry, kDrawTargets + surface * kSurfaceSize, surface);
    const auto Choose = [&](uint32_t picture) { Call(ctx, base, device_set_render_target_entrance, Load32(kGraphicsDevice), from,
        picture); };
    // Some pictures are drawn into one place and copied from another
    const uint32_t source = Load32(data + 60);
    const bool changes = source != Load32(data);
    if (changes)
        Choose(source);
    // Which numbers, and by how much they are made larger or smaller on the way
    const uint32_t how = Load32(data + 108) << 26 | (from == kDepths ? kDepthsForChip : from);
    uint32_t rectangle = 0;
    // The device wants {left, top, right, bottom} as whole numbers
    if (part != 0)
    {
        rectangle = frame.Address(48);
        Store32(rectangle, uint32_t(Short(part + 2)));
        Store32(rectangle + 4, uint32_t(Short(part)));
        Store32(rectangle + 8, uint32_t(Short(part + 6)));
        Store32(rectangle + 12, uint32_t(Short(part + 4)));
    }
    const uint32_t place = frame.Address(32);
    // Arguments that don't fit into registers: nothing is emptied afterwards
    Store32(frame.Address(20), 0);
    Store32(frame.Address(12), 0);
    Store32(place, x);
    Store32(place + 4, y);
    ctx.f1.f64 = Real(kOne);
    Call(ctx, base, device_copy_to_texture, Load32(kGraphicsDevice), how, rectangle, data + 8, place, 0u, 0u, 0u);
    Call(ctx, base, global_slot_mask_claim, data);
    if (changes)
        Choose(Load32(data));
    return ctx.r3.u32;
})

// Gives the light that falls on an object. What is attached to another object has the light of that one.
//   In:  r3 object
//   Out: r3 = the address of its light, or 0 if there is none yet
// (name unconfirmed)
H3_REPLACE_INT(8217C5B8, object_get_known_light, {
    constexpr uint32_t kRenderStateSize = 1228, kLight = 584;
    const uint32_t object = ctx.r3.u32;
    const auto Holder = [&](uint32_t handle) { return Load32(Data(ctx, handle) + 16); };
    GuestFrame frame(ctx, base, 32);
    // Ask what holds it, or what holds that, up to the last one
    if (Holder(object) != kNone)
    {
        uint32_t last = object;
        for (uint32_t next = Holder(object); next != kNone; next = Holder(next))
            last = next;
        return Call(ctx, base, object_get_known_light, last);
    }
    // Its own: {.., +3 (byte) the light is known, .., +584 the light}
    const uint32_t state = Call(ctx, base, object_get_render_state, object);
    if (state == kNone)
        return 0;
    const uint32_t data = TlsElement(ctx, tls::kObjectRenderStates, state, kRenderStateSize);
    return Load8(data + 3) != 0 ? data + kLight : 0;
})

// Finds the rectangle on the screen that the edges of something cover, such as those of a box. What is behind the eye is cut off first.
//   In:  r3 the view {.., +4 a matrix that turns the world into what the eye sees {size, three directions, place}, .., +84 where it looks, .., +268
//        the nearest distance that is seen, .., +320 its place}; r5 the 12 edges, two points each; r10 where to put the rectangle {left, right,
//        bottom, top, farthest, nearest}; f1 is added to the nearest distance
//   Out: r3 (bool) something is in front of the eye
// (name unconfirmed)
H3_REPLACE_INT(8217CD90, edges_get_rectangle_on_screen, {
    constexpr uint32_t kEdges = 12, kNothing = 0x827C5D34, kBehind = 0x82000AA4;  // a rectangle without anything in it; ..
    constexpr uint32_t kLeastDistance = 0x82000AB0, kAccuracy = 0x8273A1C4, kMinusOne = 0x82032938;
    const uint32_t view = ctx.r3.u32, edges = ctx.r5.u32, out = ctx.r10.u32;
    const double more = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    struct Point
    {
        double x, y, z;
    };
    const auto ReadPoint = [](uint32_t from) { return Point{Real(from), Real(from + 4), Real(from + 8)}; };
    Copy(out, kNothing, 24);

    // The plane right in front of the eye: everything on it has this distance along its direction. (The original also prepares a second one, which it
    // never uses)
    const double wanted = Single(Real(view + 268) + more), leastDistance = Real(kLeastDistance);
    const double nearest = wanted < leastDistance ? leastDistance : wanted;
    const Point look = ReadPoint(view + 84), eye = ReadPoint(view + 320), plane{-look.x, -look.y, -look.z};
    const double eyeAlong = Single(eye.x * look.x + Single(eye.y * look.y + Single(eye.z * look.z)));
    const double distance = Single(-eyeAlong + nearest);

    Point points[kEdges * 2];
    bool isInFront[kEdges * 2];
    const double accuracy = Real(kAccuracy);
    for (uint32_t i = 0; i < kEdges * 2; ++i)
    {
        const Point& point = points[i] = ReadPoint(edges + i * 12);
        // The same sum, but the original adds in another order for the first of every six

        double along = 0;
        if (i % 6 == 0)
            along = Single(plane.y * point.y + Single(point.x * plane.x + Single(point.z * plane.z)));
        else
            along = Single(point.z * plane.z + Single(point.x * plane.x + Single(point.y * plane.y)));
        isInFront[i] = Single(along - distance) > accuracy;
    }

    const double zero = Real(kZero), minusOne = Real(kMinusOne), behind = Real(kBehind);
    const auto PointOnScreen = [&](const Point& point) {
        // {size, +4 forward, +16 left, +28 up, +40 place}
        const uint32_t matrix = view + 4;
        const double size = Real(matrix), y = Single(point.y * size), z = Single(size * point.z), x = Single(point.x * size);
        const auto Entry = [&](uint32_t place) { return Real(matrix + place); };
        const double deep = Single(Entry(12) * x + Single(Entry(36) * z + Single(Entry(24) * y)));
        const double up = Single(y * Entry(20) + Single(Entry(8) * x + Single(z * Entry(32))));
        const double across = Single(Entry(4) * x + Single(Entry(28) * z + Single(Entry(16) * y)));
        const double depth = Single(deep + Entry(48));
        const double factor = Single(minusOne / (depth > behind ? behind : depth));  // farther away means smaller
        const double screenX = Single(Single(across + Entry(40)) * factor), screenY = Single(Single(up + Entry(44)) * factor);
        return Point{screenX, screenY, depth};
    };
    const auto Widen = [](uint32_t range, double value) {
        if (Real(range) > value)
            StoreFloat(range, value);
        if (Real(range + 4) < value)
            StoreFloat(range + 4, value);
    };
    bool isSeen = false;
    for (uint32_t edge = 0; edge < kEdges; ++edge)
    {
        Point& first = points[edge * 2];
        Point& second = points[edge * 2 + 1];
        const bool firstIsSeen = isInFront[edge * 2], secondIsSeen = isInFront[edge * 2 + 1];
        if (!firstIsSeen && !secondIsSeen)
            continue;
        if (firstIsSeen != secondIsSeen)
        {
            // It goes through the plane. The end behind it is moved to where it does
            const Point way{Single(second.x - first.x), Single(second.y - first.y), Single(second.z - first.z)};
            const double speed = Single(plane.x * way.x + Single(plane.y * way.y + Single(plane.z * way.z)));
            double share = zero;
            if (speed != zero)
            {
                const double along = Single(plane.y * first.y + Single(plane.x * first.x + Single(plane.z * first.z)));
                share = Single(Single(along - distance) * Single(minusOne / speed));
            }
            const Point cut{Single(share * way.x + first.x), Single(way.y * share + first.y), Single(way.z * share + first.z)};
            (firstIsSeen ? second : first) = cut;
        }
        isSeen = true;
        for (const Point& point : {first, second})
        {
            const Point onScreen = PointOnScreen(point);
            Widen(out, onScreen.x);
            Widen(out + 8, onScreen.y);
            Widen(out + 16, onScreen.z);
        }
    }
    return isSeen;
})

// Begins to draw what is see-through, and calls all functions that were noted for it.
//   In:  r3 (bool) prepares the picture first
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217F810, see_through_things_draw, {
    constexpr uint32_t kNoteSize = 164;
    constexpr uint32_t kColorsWithoutAlpha = 7, kUsualSides = 2;
    const bool prepares = (ctx.r3.u32 & 0xFF) != 0;
    GuestFrame frame(ctx, base, 32);
    // How things are drawn now: what is behind something stays hidden, both sides are seen
    if (Load8(kSkipsHiddenParts) != 0)
        Call(ctx, base, device_reset_drawing_modes);
    if (prepares)
        Call(ctx, base, rasterizer_set_depth_mode, 1u);
    SetOnDevice(ctx, base, device_set_color_write_mask_0, kColorsWithoutAlpha);
    SetOnDevice(ctx, base, D3D_SetRenderState3bit, kUsualSides);
    // Without light from the level: the fixed one of the menu
    if (Load8(kDrawingSteps) == 0)
        Call(ctx, base, menu_character_set_light);
    // Things were noted in lists that lie in one another: only those of the last list, in their order, the farthest first
    const int32_t begin = Load16(kTransparentCounts + Load32(kObjectListDepth) * 2), end = int32_t(Load32(kTransparentThingCount));
    // Some of the functions read stack memory that was never set, where these registers were saved: they need the original's values
    const uint64_t oldR29 = ctx.r29.u64, oldR30 = ctx.r30.u64, oldR31 = ctx.r31.u64;
    for (int32_t i = begin; i < end; ++i)
    {
        const uint32_t orderAt = kTransparentOrder + uint32_t(i) * 2, note = kTransparentThings + Load16(orderAt) * kNoteSize;
        ctx.r29.s64 = int32_t(kTransparentThings);  // (the original's addresses have all of the upper 32 bits set)
        ctx.r30.s64 = int32_t(orderAt);
        ctx.r31.u64 = uint32_t(end - i);
        CallIndirect(ctx, base, Load32(note + 152), Load32(note + 156), Load32(note + 160));
    }
    ctx.r29.u64 = oldR29;
    ctx.r30.u64 = oldR30;
    ctx.r31.u64 = oldR31;
    return ctx.r3.u32;
})

// Finds a lens flare (the glow around a light) that was noted before, by what it belongs to.
//   In:  r3 the table {256 entries of 80 bytes {.., +72 kind, +76 object, +80 which marker, ..}, .., +0x5004 (shorts) how many have each short
//        number, .., +0x5204 (shorts) the short number of each entry}; r4 kind; r5 object; r6 which marker
//   Out: r3 = its number, or -1
// (name unconfirmed)
H3_REPLACE_INT(821806B8, lens_flare_find, {
    constexpr int32_t kEntries = 256, kEntrySize = 80;
    constexpr uint32_t kCounts = 0x5004, kShortNumbers = 0x5204;
    const uint32_t table = ctx.r3.u32, kind = ctx.r4.u32, object = ctx.r5.u32, marker = ctx.r6.u32;
    // The three numbers are mixed into one below 256. The search begins there and goes on to the next entry until all with this number were seen
    const uint32_t mixed = kind * 3307 + marker * 337 + object * 3;
    const int32_t shortNumber = int32_t(int32_t(mixed) < 0 ? 0u - mixed : mixed) % kEntries;
    int32_t left = Short(table + kCounts + uint32_t(shortNumber) * 2);
    int32_t at = shortNumber;
    for (int32_t tries = 0; tries <= kEntries + 1 && left > 0; ++tries, at = (at + 1) % kEntries)
    {
        // Another short number that got this place because its own was taken
        if (Short(table + kShortNumbers + uint32_t(at) * 2) != shortNumber)
            continue;
        --left;
        // Is it really the one? Others can have the same short number
        const uint32_t entry = table + uint32_t(at * kEntrySize);
        if (Load32(entry + 72) == kind && Load32(entry + 76) == object && Load32(entry + 80) == marker)
            return uint32_t(at);
    }
    return kNone;
})
