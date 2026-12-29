// Mathematics with matrices of 4 rows and 4 columns, the size of a vertex, and the drawing of a spotlight with its shadow.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8214E7F0, vertex_shader_set_rows);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82152328, device_set_camera);
H3_GAME_FUNCTION(82152520, matrix4x4_multiply_matrix4x3);
H3_GAME_FUNCTION(82163450, render_state_stack_pop);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82167F60, device_set_high_precision_blend_all);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168C18, device_set_blend_operation);
H3_GAME_FUNCTION(82168C98, device_set_source_blend);
H3_GAME_FUNCTION(82168D18, device_set_destination_blend);
H3_GAME_FUNCTION(8216BEE8, matrix4x4_transpose);
H3_GAME_FUNCTION(8216BFE0, matrix4x4_invert);
H3_GAME_FUNCTION(82172F50, render_object_stack_pop);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(8217EAF8, shadow_map_begin);
H3_GAME_FUNCTION(8217EC20, shadow_map_draw_list);
H3_GAME_FUNCTION(8220ECA0, shader_set_constants);
H3_GAME_FUNCTION(82449000, device_set_three_targets);
H3_GAME_FUNCTION(82449910, see_through_parts_sort_and_draw);
H3_GAME_FUNCTION(824499B0, shadow_parts_sort_and_draw);
H3_GAME_FUNCTION(8245C4C0, spotlight_view_make);
H3_GAME_FUNCTION(8245D018, spotlight_view_set_sides);
H3_GAME_FUNCTION(8245D708, light_choose_shader_constants);
H3_GAME_FUNCTION(824695D0, lit_pieces_draw);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(825A5420, D3D_SetRenderState6bit);
H3_GAME_FUNCTION(825A6730, D3DDevice_SetClipPlane);
H3_GAME_FUNCTION(825A8160, device_reset_drawing_modes_helper);
PPC_EXTERN_FUNC(sub_825B3710);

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
    using Matrix = float[4][4];  // rows, then columns

    float AsFloat(uint32_t bits) { return std::bit_cast<float>(bits); }
    // Two registers hold one row of a matrix
    void LoadRow(float* row, uint64_t first, uint64_t second)
    {
        row[0] = AsFloat(uint32_t(first >> 32));
        row[1] = AsFloat(uint32_t(first));
        row[2] = AsFloat(uint32_t(second >> 32));
        row[3] = AsFloat(uint32_t(second));
    }

    // a * b - c, turned around, as the console's vector unit works it out: c - a * b
    float Difference(float c, float a, float b) { return -(a * b - c); }
    // The sum of four products; the last ones are added first
    float Sum(const float* a, const float* b)
    {
        return (a[3] * b[3] + a[2] * b[2]) + (a[1] * b[1] + a[0] * b[0]);
    }
}

// Works out the determinant of a matrix with 4 rows and 4 columns: 0 if nothing can undo what the matrix does.
//   In:  r3 to r10 the matrix itself
//   Out: v1 = the determinant, four times; r3 = as it was
// (name unconfirmed)
H3_REPLACE_INT(8244CBD0, matrix4x4_determinant, {
    Matrix m;
    LoadRow(m[0], ctx.r3.u64, ctx.r4.u64);
    LoadRow(m[1], ctx.r5.u64, ctx.r6.u64);
    LoadRow(m[2], ctx.r7.u64, ctx.r8.u64);
    LoadRow(m[3], ctx.r9.u64, ctx.r10.u64);
    ctx.fpscr.enableFlushMode();  // as the console's vector unit does: numbers that are nearly 0 become 0
    // From the last two rows, columns a and b
    const auto Two = [&](uint32_t a, uint32_t b) { return Difference(m[2][a] * m[3][b], m[2][b], m[3][a]); };
    // From the last three rows, columns a, b and c
    const auto Three = [&](uint32_t a, uint32_t b, uint32_t c) {
        return m[1][a] * Two(b, c) + Difference(m[1][c] * Two(a, b), m[1][b], Two(a, c));
    };
    const float firstRow[4] = { m[0][0], -m[0][1], m[0][2], -m[0][3] };
    const float others[4] = { Three(1, 2, 3), Three(0, 2, 3), Three(0, 1, 3), Three(0, 1, 2) };
    const float determinant = Sum(firstRow, others);
    for (float& lane : ctx.v1.f32)
        lane = determinant;
    return ctx.r3.u32;
})

// How many bytes a vertex needs, by the list of what it is made of.
//   In:  r3 which lists (0, 1, or others), r4 which one of them
//   Out: r3 = the bytes
// (name unconfirmed)
H3_REPLACE_INT(8245A828, vertex_get_size, {
    // Each list has room for 64 parts {+0 (2 bytes) 255: the end, +4 how the numbers are written}
    constexpr uint32_t kListSize = 768, kPartSize = 12;
    constexpr uint32_t kEnd = 255;
    const uint32_t lists = ctx.r3.u32 == 0 ? kVertexLayouts : ctx.r3.u32 == 1 ? kVertexLayoutsSecond : kVertexLayoutsThird;
    uint32_t bytes = 0;
    for (uint32_t part = lists + ctx.r4.u32 * kListSize; Load16(part) != kEnd; part += kPartSize)
    {
        // The graphics chip's own codes: they say how many numbers there are, of which kind, and in which order they come
        switch (Load32(part + 4))
        {
        // Four numbers of 1 byte, two of 2 bytes, three packed ones, or one fraction
        case 0x182886: case 0x1A2086: case 0x1A2186: case 0x1A2286:
        case 0x2A2090: case 0x2A2091: case 0x2A2187: case 0x2A2190: case 0x2A2191: case 0x2A2287: case 0x2A2290: case 0x2A2291:
        case 0x2A2390: case 0x2A2391: case 0x2C2059: case 0x2C2159: case 0x2C2359: case 0x2C235F: case 0x2C83A4: bytes += 4; break;
        // Four numbers of 2 bytes, or two fractions
        case 0x1A205A: case 0x1A215A: case 0x1A235A: case 0x1A2360: case 0x2C23A5: bytes += 8; break;
        case 0x2A23B9: bytes += 12; break;  // three fractions
        case 0x1A23A6: bytes += 16; break;  // four fractions
        default: break;
        }
    }
    return bytes;
})

// Draws the light of a spotlight onto what it shines on: first the map of its shadow, if it throws one, and then the light.
//   In:  r3 the view of the light {+0 its functions, +4 the camera, +140 the matrix, +664, +668, +672 what is drawn into, +4052, ..},
//        r4 (2 bytes) the light, r6 {+0 not 0: throws a shadow, .., +12, +20, +44 where, +60 where to}, f1 how strong it is
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8245CB08, spotlight_view_draw, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kShadowSize = 0x8273A258, kMostViews = 3;
    const uint32_t view = ctx.r3.u32, visible = ctx.r6.u32;
    const double strength = ctx.f1.f64;
    GuestFrame frame(ctx, base, 288);
    const uint32_t light = Load32(TlsSlot(ctx, tls::kLights) + 68) + (ctx.r4.u32 & 0xFFFF) * 228;
    const uint32_t definition = TagData(Load32(light + 4)), size = Load32(kShadowSize);
    const uint32_t hasView = Call(ctx, base, spotlight_view_make, view, light + 124, visible, size, size);
    if (!True(hasView))
        return hasView;

    // Save the settings, and how many parts there are to draw
    const uint32_t parts = TlsSlot(ctx, tls::kRenderObject), depth = Load32(kDrawingSteps + 30860) + 1;
    Store32(kDrawingSteps + 30860, depth);
    Store32(kDrawingSteps + 30864 + depth * 4, Load32(kDrawingSteps + 6276));
    Store32(kDrawingSteps + 30888 + Load32(kDrawingSteps + 30860) * 4, Load32(kDrawingSteps + 30856));
    const uint32_t partsDepth = parts + 0x3C00C, saved = Load32(partsDepth) + 1;
    Store32(partsDepth, saved);
    Store32(parts + (saved + 61444) * 4, Load32(parts + 16384));
    Store32(parts + (Load32(partsDepth) + 61450) * 4, Load32(parts + 0x3C004));
    // The functions of a view: +4 choose it, +12 collect what it shows
    const auto Choose = [&](uint32_t which) { CallMethod(ctx, base, which, 4); };
    const auto DrawIntoView = [&] {
        Call(ctx, base, device_set_three_targets, Load32(view + 664), Load32(view + 668), Load32(view + 672));
    };
    CallMethod(ctx, base, view, 12);
    Call(ctx, base, device_reset_drawing_modes_helper, Load32(kDevice), 1u);

    const bool hasShadow = (Load32(definition) & 2) != 0 && int16_t(Load32(visible)) != 0;
    if (hasShadow)
    {
        // Draw how far away everything is from the light
        if (const int32_t used = int32_t(Load32(kDrawingDepth)); used < int32_t(kMostViews))
        {
            Store32(kDrawingDepth, uint32_t(used + 1));
            Store32(kDrawnViews + uint32_t(used + 1) * 4, view);
            Choose(view);
        }
        Call(ctx, base, device_set_camera, view + 4, view + 140);
        const uint32_t mapSize = Load32(kShadowSize);
        Call(ctx, base, shadow_map_begin, 1u, mapSize, mapSize);
        Call(ctx, base, shadow_map_draw_list, 4u);
        Call(ctx, base, shadow_parts_sort_and_draw, 4u);
        Call(ctx, base, surface_copy_to_memory, 2u, 4u, 0u, 0u, 0u);
        DrawIntoView();
        // Back to the view before this one
        const int32_t left = int32_t(Load32(kDrawingDepth)) - 1;
        Store32(kDrawingDepth, uint32_t(left));
        if (left >= 0)
            Choose(Load32(kDrawnViews + uint32_t(left) * 4));
    }
    else
        DrawIntoView();

    // The light is added to what is there already
    Call(ctx, base, device_reset_drawing_modes_helper, Load32(kDevice), 1u);
    DrawIntoView();
    if (Load32(kBlendWay) != 1)
    {
        const uint32_t device = Load32(kDevice);
        Store32(kBlendWay, 1);
        Call(ctx, base, device_set_blend_enable, device, 1u);
        Call(ctx, base, device_set_blend_operation, device, 0u);
        Call(ctx, base, device_set_source_blend, device, 1u);
        Call(ctx, base, device_set_destination_blend, device, 1u);
    }
    Call(ctx, base, rasterizer_set_depth_mode, 5u);
    ctx.f1.f64 = LoadFloat(kZero);
    ctx.f2.f64 = LoadFloat(kOne);
    Call(ctx, base, render_set_view_part, kDrawnWindow);
    Call(ctx, base, device_set_rectangle, kDrawnArea);

    // Where the light is, where it shines to, and its color
    const uint32_t color = frame.Address(64);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(color + i * 4, LoadFloat(light + 204 + i * 4) * strength);
    const uint32_t from = visible + 44, to = visible + 60;
    Store32(frame.Address(8), Load32(to + 8));
    ctx.f1.f64 = LoadFloat(definition + 112);
    ctx.f2.f64 = LoadFloat(visible + 20);
    ctx.f3.f64 = LoadFloat(visible + 12);
    ctx.f4.f64 = LoadFloat(definition + 116);
    ctx.f5.f64 = LoadFloat(definition + 120);
    Call(ctx, base, light_choose_shader_constants, view, Whole{ Load64(from) }, Whole{ uint64_t(Load32(from + 8)) << 32 },
        Whole{ Load64(color) }, Whole{ uint64_t(Load32(color + 8)) << 32 }, 0u, 0u, Whole{ Load64(to) });
    Call(ctx, base, spotlight_view_set_sides, view);

    // The numbers for the shaders: the matrix from the world to the picture that the light shines ..
    const uint32_t matrix = frame.Address(112);
    Call(ctx, base, matrix4x4_multiply_matrix4x3, view + 140, view + 4052, matrix);
    Call(ctx, base, vertex_shader_set_rows, 240u, 4u, matrix);
    Call(ctx, base, shader_set_constants, 1u, 1u, matrix + 32);
    // .. the direction to the light, and how large one point of the shadow is ..
    const uint32_t direction = frame.Address(80);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(direction + i * 4, -LoadFloat(light + 164 + i * 4));
    Call(ctx, base, vector3d_normalize, direction);
    const double wide = Single(LoadFloat(view + 4120) / ToReal(Load32(view + 4136)));
    const double high = Single(LoadFloat(view + 4124) / ToReal(Load32(view + 4140)));
    const double near = LoadFloat(view + 4128), length = Single(LoadFloat(view + 4132) - near);
    const double diagonal = Single(std::sqrt(Single(high * high + Single(wide * wide))));
    const double depths = Load8(view + 4116) != 0 ? double(LoadFloat(kOne)) : near;
    StoreFloat(direction + 12, Single(Single(Single(diagonal * LoadFloat(kHalf)) / length) / depths));
    Call(ctx, base, shader_set_constants, 2u, 1u, direction);
    // .. and how the light gets weaker
    const uint32_t fading = frame.Address(96);
    StoreFloat(fading, LoadFloat(kOne));
    StoreFloat(fading + 4, LoadFloat(kOne));
    StoreFloat(fading + 8, LoadFloat(light + 216));
    StoreFloat(fading + 12, LoadFloat(light + 220));
    Call(ctx, base, shader_set_constants, 5u, 1u, fading);
    Store32(kLightKindNow, Load32(definition + 108));
    const uint32_t switches = frame.Address(48);
    Store32(switches, hasShadow ? 1 : 0);
    Call(ctx, base, device_set_bool_constants, Load32(kDevice), 13u, switches, 1u);

    // Draw everything that the light reaches once more
    const auto Way = [&] {
        const uint32_t filter = TlsSlot(ctx, tls::kCinematics);
        return filter != 0 && Load8(filter + 5) != 0 ? 17u : 9u;
    };
    Call(ctx, base, see_through_parts_sort_and_draw, Way());
    Call(ctx, base, lit_pieces_draw, Way());

    // Back to the settings before
    Call(ctx, base, D3D_SetRenderState6bit, Load32(kDevice), 0u);
    Store32(kLightKindNow, kNone);
    Call(ctx, base, render_state_stack_pop);
    Call(ctx, base, render_object_stack_pop);
    return Call(ctx, base, device_set_high_precision_blend_all);
})

// Tells the graphics chip the six sides of the space that a spotlight shines into, so that it draws nothing outside of it.
//   In:  r3 the view of the light {.., +192 how it is turned and where it is, .., +4052 a matrix}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8245D018, spotlight_view_set_sides, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kSides = 0x827C86C8, kDistances = 0x827C8710, kCount = 6, kAllSides = 63;
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 272);
    const uint32_t toScreen = frame.Address(128), toLight = frame.Address(64), turned = frame.Address(0), source = frame.Address(32);
    const uint32_t seen = frame.Address(16), result = frame.Address(48);
    Call(ctx, base, D3D_SetRenderState6bit, Load32(kDevice), kAllSides);
    // Sides are moved with the matrix that is turned around twice: its inverse, with rows and columns exchanged
    Call(ctx, base, memory_copy, toScreen, Load32(kViewNow) + 260, 64u);
    Call(ctx, base, matrix4x4_transpose, toScreen, toScreen);
    Call(ctx, base, matrix4x4_invert, toScreen, 0u, toScreen);
    Call(ctx, base, memory_copy, toLight, view + 4052, 64u);
    Call(ctx, base, matrix4x4_invert, toLight, 0u, toLight);
    Call(ctx, base, matrix4x4_transpose, toLight, toLight);
    Call(ctx, base, matrix4x4_invert, toLight, 0u, toLight);
    const uint32_t place = view + 192;
    for (uint32_t i = 0; i < kCount; ++i)
    {
        // A side is a direction and how far away it is
        Copy(source, kSides + i * 12, 12);
        StoreFloat(source + 12, -LoadFloat(kDistances + i * 4));
        Call(ctx, base, sub_825B3710, turned, source, toLight);

        // From the light into the world ..
        const uint32_t camera = Load32(kViewNow) + 140;
        const double x = LoadFloat(turned), y = LoadFloat(turned + 4), z = LoadFloat(turned + 8), distance = -LoadFloat(turned + 12);
        StoreFloat(turned + 12, distance);
        const auto Turn = [&](uint32_t matrix, double a, double b, double c, uint32_t axis, bool zFirst) {
            const double byA = LoadFloat(matrix + 4 + axis * 4), byB = LoadFloat(matrix + 16 + axis * 4);
            const double byC = LoadFloat(matrix + 28 + axis * 4);
            return zFirst ? Single(byB * b + Single(byA * a + Single(byC * c))) : Single(byA * a + Single(byC * c + Single(byB * b)));
        };
        const double worldX = Turn(place, x, y, z, 0, true), worldY = Turn(place, x, y, z, 1, true);
        const double worldZ = Turn(place, x, y, z, 2, true);
        const double alongPlace = Single(LoadFloat(place + 40) * worldX + Single(LoadFloat(place + 48) * worldZ));
        const double worldDistance =
            Single(LoadFloat(place + 44) * worldY + Single(LoadFloat(place) * distance + alongPlace));

        // .. and from there to the camera
        const double seenX = Turn(camera, worldX, worldY, worldZ, 0, false), seenY = Turn(camera, worldX, worldY, worldZ, 1, false);
        const double seenZ = Turn(camera, worldX, worldY, worldZ, 2, false);
        const double alongCamera = Single(LoadFloat(camera + 48) * seenZ + Single(LoadFloat(camera + 44) * seenY));
        const double seenDistance = Single(LoadFloat(camera) * worldDistance + alongCamera);
        StoreFloat(seen, seenX);
        StoreFloat(seen + 4, seenY);
        StoreFloat(seen + 8, seenZ);
        StoreFloat(seen + 12, -Single(LoadFloat(camera + 40) * seenX + seenDistance));
        Call(ctx, base, sub_825B3710, result, seen, toScreen);
        Call(ctx, base, D3DDevice_SetClipPlane, Load32(kDevice), i, result);
    }
    return ctx.r3.u32;  // whatever the last function left
})
