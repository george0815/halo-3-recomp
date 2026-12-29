// Larger functions for drawing: the first pass over the scene, how the air changes colors in the distance, which version of an object's
// model is drawn, small models on the screen, and the answers of the graphics chip about what can be seen. And one for AI characters that
// drive a vehicle.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <utility>

H3_GAME_FUNCTION(82098C90, game_pow);  // pow: f1 to the power of f2
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp of f1
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(8211AD78, actor_choose_position);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(82149590, object_get_light);
H3_GAME_FUNCTION(8214C310, device_set_shader_threads);
H3_GAME_FUNCTION(8214D200, drawing_kind_get_number);
H3_GAME_FUNCTION(8214D2D0, device_set_vertex_declaration);
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(82153830, matrix4x3_from_current_view);
H3_GAME_FUNCTION(8215A898, object_get_drawn_details);
H3_GAME_FUNCTION(8215A908, object_render_state_quantize);
H3_GAME_FUNCTION(8215ABE8, object_get_render_model_and_nodes);
H3_GAME_FUNCTION(8215ACE8, object_get_drawing_cache);
H3_GAME_FUNCTION(8215AD58, render_model_count_permutation_nodes);
H3_GAME_FUNCTION(8215ADD8, render_heap_allocate);
H3_GAME_FUNCTION(8215AE48, model_bones_for_drawing);
H3_GAME_FUNCTION(8215BEB0, object_note_colors);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167CC8, texture_set_edge_mode);
H3_GAME_FUNCTION(82167F60, device_set_high_precision_blend_all);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(8216D238, surface_get_size_at_68);  // how high the picture is
H3_GAME_FUNCTION(8216D278, surface_get_size_at_72);  // how wide the picture is
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216DC58, device_set_low_precision_blend_all);
H3_GAME_FUNCTION(8216DF18, device_draw_whole_picture);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(8216F008, device_set_blend_color);
H3_GAME_FUNCTION(8216F0A8, device_set_blend_control);
H3_GAME_FUNCTION(82175FB0, view_draw_nested);
H3_GAME_FUNCTION(82176D70, decals_draw);  // renderer_draw_depth_pass
H3_GAME_FUNCTION(82179140, light_targets_begin);
H3_GAME_FUNCTION(82179480, device_set_bones);
H3_GAME_FUNCTION(821798D0, scene_draw_solid);
H3_GAME_FUNCTION(8217A188, device_set_pixel_constants);
H3_GAME_FUNCTION(8217A778, parts_draw_lit);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);  // texture_set_from_draw_state
H3_GAME_FUNCTION(82180980, particle_system_draw);
H3_GAME_FUNCTION(82184910, device_forget_choices);
H3_GAME_FUNCTION(82191118, screen_clear_stripes);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(82196118, device_set_mixing);
H3_GAME_FUNCTION(8220ECA0, shader_set_constants);
H3_GAME_FUNCTION(822FFBB8, object_get_lod_permutations);
H3_GAME_FUNCTION(822FFDC0, object_choose_permutations);
H3_GAME_FUNCTION(82373DF0, object_set_team_for_all);
H3_GAME_FUNCTION(8244CC78, range_mask_mark);
H3_GAME_FUNCTION(8249EC38, chud_widget_get_matrix);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
PPC_EXTERN_FUNC(sub_825A85B0);  // makes a depth of the chip (24 bits) to a normal number
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Numbers that the graphics chip wrote have their bytes the other way round
    uint32_t LoadFromChip(uint32_t address) { return __builtin_bswap32(Load32(address)); }
}

// The first pass over the scene: solid things, with what light needs to know about them (color, direction), and the depth of each point.
// The passes after it add the light.
//   In:  r3 the view {.., +668 and +672 how bright, .., +3040 the bones of the player's own hands, .., +10676 and +10688 lists of the view}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82178D90, view_draw_first_pass, {
    constexpr uint32_t kGammaBase = 0x82001258;   // 2, with 64 bits
    const uint32_t view = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t numbers = frame.Address(0);
    Call(ctx, base, matrix4x3_from_current_view, frame.Address(16));

    // Where to draw to: one or two pictures. (The places of f1 to f3 among the whole numbers stay empty)
    const uint32_t twoTargets = Load8(kRenderSettings) != 0 || Load8(kScreenshotIsTaken) != 0 ? 1 : 0;
    ctx.f1.f64 = Real(view + 668);
    ctx.f2.f64 = Real(view + 672);
    ctx.f3.f64 = Real(kBrightnessExponents);
    Call(ctx, base, light_targets_begin, 0u, 0u, twoTargets, 0u, 1u);
    if (const uint32_t sky = TlsSlot(ctx, tls::kCinematics); sky != 0 && Load8(sky + 5) != 0)
        Call(ctx, base, screen_clear_stripes, twoTargets);
    Call(ctx, base, device_set_bones, view + 3040 + 4232, Load32(view + 3040 + 4148));
    Call(ctx, base, device_set_low_precision_blend_all);

    // The chip has 128 threads: how many of them for corners, and how many for points
    if (Load32(kShaderThreadMode) != 2)
    {
        const uint32_t device = Load32(kDevice), corners = Load32(kShaderThreadsWanted), points = 128 - corners;
        Store32(kShaderThreads, corners);
        Store32(kShaderThreads + 4, points);
        Call(ctx, base, device_set_shader_threads, device, 0u, corners, points);
        Store32(kShaderThreadMode, 2);
    }

    // Particles that are solid
    const uint32_t camera = Load32(view + 10688);
    Call(ctx, base, rasterizer_set_depth_mode, 0u);
    for (int32_t i = 0; i < int32_t(Load32(kParticlesToDraw + 2560)); ++i)
    {
        const uint32_t system = kParticlesToDraw + uint32_t(i) * 8;
        Call(ctx, base, particle_system_draw, TlsElement(ctx, tls::kParticleSystems, Load32(system), 88), camera, uint32_t(Load8(system + 4)), 0u);
    }

    // All other solid things. The chip has to be told most of its numbers again
    const uint32_t device = Load32(kDevice);
    const uint64_t changed = Load64(device);
    Store8(kInFirstPass, 1);
    Store64(device, changed & 0xF00000000000007F);
    const auto SetBlend = [&](uint32_t mode, uint32_t isOn) {
        const uint32_t to = Load32(kDevice);
        Store32(kBlendWay, mode);
        Call(ctx, base, device_set_mixing, to, isOn);
    };
    const auto Passes = [] { return int32_t(Load32(kDepthRender)); };
    if (Passes() <= 0)
    {
        if (Load8(kDrawsGrassNow) != 0)
        {
            if (Load32(kBlendWay) != 11)
            {
                const uint32_t to = Load32(kDevice);
                Store32(kBlendWay, 11);
                Call(ctx, base, device_set_blend_color, to, 0u);
                Call(ctx, base, device_set_blend_control, Load32(kDevice), 0u, 0x000E0001u);
            }
            Store8(kKeepsBlending, 1);
        }
        Call(ctx, base, scene_draw_solid, 1u);
        Call(ctx, base, parts_draw_lit);
        Call(ctx, base, view_draw_nested, 1u, Load32(view + 10676));
        if (Load8(kDrawsGrassNow) != 0)
        {
            Store8(kKeepsBlending, 0);
            if (Load32(kBlendWay) != 0)
                SetBlend(0, 0);
        }
    }
    if (Passes() != 0)
    {
        // Smooth edges: make one picture of the samples
        Call(ctx, base, device_forget_choices, 0u);
        if (Passes() < 0 && Load32(kBlendWay) != 1)
            SetBlend(1, 1);
        const int32_t passes = Passes(), samples = passes < 0 ? -passes : passes;
        if (True(Call(ctx, base, device_choose_own_shader, samples == 1 ? 54u : 59u, 7u, 0u, 0u)))
        {
            Call(ctx, base, texture_choose_surface, 0u, 3u);
            Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
            Call(ctx, base, texture_set_edge_mode, 0u, 1u);
            // The colors were stored with exponents: 2 to the power of each of them
            const double two = h3::GuestRef<double>(kGammaBase);
            for (uint32_t i = 0; i < 3; ++i)
            {
                ctx.f1.f64 = two;
                ctx.f2.f64 = Real(kBrightnessExponents + 4 + i * 4);
                Call(ctx, base, game_pow);
                StoreFloat(numbers + i * 4, Single(ctx.f1.f64));
            }
            StoreFloat(numbers + 12, Real(kOne));
            Call(ctx, base, shader_set_constants, 2u, 1u, numbers);
            const uint32_t width = Call(ctx, base, surface_get_size_at_72, 3u);
            const uint32_t height = Call(ctx, base, surface_get_size_at_68, 3u);
            Call(ctx, base, device_draw_whole_picture, height, width);
        }
        if (Load32(kBlendWay) != 0)
            SetBlend(0, 0);
    }
    Call(ctx, base, range_mask_mark, 16u, 212u);
    Store8(kInFirstPass, 0);
    // The depth of all that comes later
    Call(ctx, base, decals_draw, 1u);
    return Call(ctx, base, device_set_high_precision_blend_all);
})

// Asks if the graphics chip has answered a question already, and gives the answer. Such as: how many points of this thing were visible?
//   In:  r3 the question {the device, +4 which kind, .., +20 bits: 128 answered, .., +24 its number, or 0, +28 where the chip writes (one
//        for each piece of the picture), .., +148 how many}; r4 where to put the answer; r5 how many bytes that has
//   Out: r3 = 1: not yet (or not possible any more), 0: the answer is there
// (name unconfirmed)
H3_REPLACE_INT(82183230, device_question_get_answer, {
    constexpr uint32_t kIsDone = 8, kCount = 9, kPicture = 10;     // kinds: done yet?, how many points, size and place of the picture
    constexpr uint32_t kNotWritten = uint32_t(-275);              // what is there until the chip has written
    const uint32_t question = ctx.r3.u32, answer = ctx.r4.u32, size = ctx.r5.u32;
    const uint32_t device = Load32(question), kind = Load32(question + 4), number = Load32(question + 24);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // The chip works on commands in order, and each group of them has a number. +10908: the newest, +10896: where the last finished one is
    const auto IsPending = [&] {
        const uint32_t done = Load32(Load32(device + 10896)), newest = Load32(device + 10908);
        return newest - number < newest - done;
    };
    // If its commands weren't even sent, send them now
    const auto Send = [&] {
        if (number == Load32(device + 10908))
            Call(ctx, base, device_begin_command_part, device);
    };
    const auto StoreAnswer = [&](uint32_t first, uint32_t last) {
        Store32(answer, first);
        if (size < 16)
            return;
        Store32(answer + 4, 0);
        Store32(answer + 8, 0);
        Store32(answer + 12, last);
    };
    // The memory in which the chip writes: the processor sees it at another address
    const auto WrittenAt = [&](uint32_t which) { return ChipPlace(Load32(question + 28 + which * 4)) + 0xC0000000; };
    const bool isLost = (Load8(device + 10941) & 2) != 0;  // the chip was reset

    if (kind == kCount)
    {
        if (number != 0 && IsPending())
        {
            Send();
            StoreAnswer(1, 1);
            return 1;
        }
        StoreAnswer(0, 0);
        const uint32_t pieces = Load32(question + 148);
        uint32_t lastA = 0, lastB = 0;
        for (uint32_t i = 0; i < pieces; ++i)
        {
            // What was counted before (from +32 on) and after it (from +0 on). Two halves of the chip count for themselves
            const uint32_t counts = WrittenAt(i);
            lastB = Load32(counts + 20);
            lastA = Load32(counts + 16);
            const auto Add = [&](uint32_t to, uint32_t at) {
                Store32(answer + to, Load32(answer + to) - LoadFromChip(counts + at + 32) - LoadFromChip(counts + at + 36) +
                                         LoadFromChip(counts + at) + LoadFromChip(counts + at + 4));
            };
            Add(0, 16);
            if (size < 16)
                continue;
            Add(4, 8);
            Add(8, 24);
            Add(12, 0);
        }
        if (isLost)
        {
            lastA = lastB = 0;
            Store32(answer, 1);
        }
        if (lastA == kNotWritten && lastB == kNotWritten)
        {
            StoreAnswer(1, 1);
            return 1;
        }
        Store8(question + 20, Load8(question + 20) | 0x80);
        return 0;
    }
    if (kind == kPicture)
    {
        if (isLost)
        {
            Call(ctx, base, memory_fill, answer, 0u, 24u);
            return 0;
        }
        if (IsPending())
        {
            Send();
            return 1;
        }
        // The rectangle in which something was drawn, counted in blocks of 8 points; and the nearest and farthest depth
        const uint32_t from = WrittenAt(0);
        const uint32_t left = Load16(from), right = Load16(from + 2) + 1, top = Load16(from + 4), bottom = Load16(from + 6) + 1;
        Store32(answer, left * 8);
        Store32(answer + 4, right * 8);
        Store32(answer + 8, top * 8);
        Store32(answer + 12, bottom * 8);
        const uint32_t nearest = Load16(from + 8);
        if ((Load16(device + 10376) & 1) == 1)
        {
            // Depths with an exponent
            const uint32_t rest = frame.Address(0);
            Call(ctx, base, sub_825A85B0, nearest << 21, answer + 16, rest);
            Call(ctx, base, sub_825A85B0, uint32_t(Load16(from + 10) + 1) << 21, answer + 20, rest);
        }
        else
        {
            const uint32_t farthest = Load16(from + 10) + 1;
            StoreFloat(answer + 16, ToReal(nearest << 13));
            StoreFloat(answer + 20, ToReal(farthest << 13));
        }
        return 0;
    }
    if (kind != kIsDone)
        return 0;
    Store32(answer, 1);
    if (IsPending())
    {
        Send();
        return 1;
    }
    return 0;
})

// Works out how the air between the camera and a place changes its color: less of the light arrives, and the air itself shines a little
// (the blue of far mountains).
//   In:  r3 the level's air {on or off, +4 color of the shine, +16 where the sun is, +28 and +32 distance to add, and the most, +36, +40,
//        +44 how much is lost to small particles (red, green, blue), +48.. the same for large ones, +60, +72 how both scatter, +84 how much
//        forwards, +88 height of the ground, +92 and +96 up to which height there are small and large ones}; r4 the place; r5 the camera;
//        f1 distance to add; r7 where to put how much of the light is left (three numbers); r8 where to put the shine (three)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217ED60, air_get_colors, {
    constexpr uint32_t kSameHeight = 0x8203AA78, kTwo = 0x820242D8, kDown = 0x8203AB18;  // 0.001, 2, (0, 0, -1)
    const uint32_t air = ctx.r3.u32, place = ctx.r4.u32, camera = ctx.r5.u32, leftTo = ctx.r7.u32, shineTo = ctx.r8.u32;
    const double toAdd = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    if (Load8(TlsSlot(ctx, tls::kRasterizerGameStates) + 1) == 0 || Load8(air) == 0)
    {
        // No air: nothing is lost, nothing shines
        for (uint32_t i = 0; i < 12; i += 4)
        {
            StoreFloat(leftTo + i, one);
            StoreFloat(shineTo + i, zero);
        }
        return air;
    }
    GuestFrame frame(ctx, base, 144);
    const uint32_t way = frame.Address(0), sun = frame.Address(16);
    const double placeHeight = Real(place + 8), cameraHeight = Real(camera + 8);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(way + i, Single(Real(place + i) - Real(camera + i)));
    uint32_t result = Call(ctx, base, vector3d_normalize, way);
    const double length = ctx.f1.f64;
    Copy(sun, air + 16, 12);
    result = Call(ctx, base, vector3d_normalize_with_fallback, sun, kDown);
    // How straight does the camera look towards the sun? (1: away from it, as both directions are turned round)
    double towards = Single(Real(sun + 8) * Real(way + 8));
    towards = Single(Real(sun + 4) * Real(way + 4) + towards);
    towards = -Single(Real(sun) * Real(way) + towards);
    double distance = Single(Single(Real(air + 28) + length) + toAdd);
    if (!(distance > zero))
        distance = zero;
    if (!(distance < Real(air + 32)))
        distance = Real(air + 32);

    // e to the power of a number
    const auto Exp = [&](double power) {
        ctx.f1.f64 = power;
        Call(ctx, base, game_exp);
        return Single(ctx.f1.f64);
    };
    // The higher, the thinner is the air. How much of it is on the way, compared with the same way on the ground?
    double high = Single(placeHeight - Real(air + 88)), low = Single(cameraHeight - Real(air + 88));
    if (!(high > zero))
        high = zero;
    if (!(low > zero))
        low = zero;
    const double climb = Single(high - low);
    double small, large;  // particles on the way
    if (Single(climb * climb) > Real(kSameHeight))
    {
        const double perHeight = Single(one / climb);
        const double smallHigh = Exp(-Single(high / Real(air + 92))), smallLow = Exp(-Single(low / Real(air + 92)));
        small = -Single(Single(Single(Single(smallHigh - smallLow) * Real(air + 92)) * perHeight) * distance);
        const double largeHigh = Exp(-Single(high / Real(air + 96))), largeLow = Exp(-Single(low / Real(air + 96)));
        large = -Single(Single(Single(Single(largeHigh - largeLow) * perHeight) * Real(air + 96)) * distance);
    }
    else
    {
        small = Single(Exp(-Single(high / Real(air + 92))) * distance);
        large = Single(Exp(-Single(high / Real(air + 96))) * distance);
    }
    // How much light is left, for red, green and blue
    double left[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        left[i] = Exp(-Single(Real(air + 36 + i * 4) * large + Single(Real(air + 48 + i * 4) * small)));
        StoreFloat(leftTo + i * 4, left[i]);
    }

    // The shine. Small particles scatter light to all sides alike, large ones mostly forwards (around the sun)
    const double forwards = Real(air + 84), both = Single(forwards + one);
    const double around = Single(-(Single(forwards * towards) * Real(kTwo) - both));
    const double sides = Single(towards * towards + one), others = -Single(forwards * forwards - one);
    const double root = Single(one / Single(std::sqrt(around)));
    const double ahead = Single(others * Single(Single(root * root) * root));
    double lost[3], shine[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        const double sum = Single(Single(ahead * Real(air + 72 + i * 4)) + Single(Real(air + 60 + i * 4) * sides));
        shine[i] = Single(Real(air + 4 + i * 4) * Single(sum * Single(one - left[i])));
        lost[i] = Single(Real(air + 36 + i * 4) + Real(air + 48 + i * 4));
    }
    double size = Single(lost[1] * lost[1]);
    size = Single(lost[2] * lost[2] + size);
    size = Single(lost[0] * lost[0] + size);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(shineTo + i * 4, size < Real(kAlmostNothing) ? zero : Single(shine[i] / lost[i]));
    return result;
})

// Draws one small model or picture in front of the game, such as the rings of the visor.
//   In:  r3 what to draw {+0 its place, .., +44 the texture, +48 how it goes on at its edges, .., +68 its color, .., +84 how many corners,
//        +88 the corners (16 bytes each)}; r4 the matrix that it is seen with; r5 1: draw it mirrored to the left, too; r6 1: and up
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8249ED78, visor_piece_draw, {
    constexpr uint32_t kTriangles = 13, kCornerSize = 16, kMinusOne = 0x82032938;
    const uint32_t piece = ctx.r3.u32, camera = ctx.r4.u32;
    const bool alsoLeft = True(ctx.r5.u32), alsoUp = True(ctx.r6.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t sides = frame.Address(0), color = frame.Address(16), texture = frame.Address(32), place = frame.Address(48);
    const uint32_t rows = frame.Address(64), matrix = frame.Address(112);
    const auto Device = [] { return Load32(kDevice); };
    // Puts four numbers into the device's copy of a shader's constants, and notes (one bit) that they have changed
    const auto SetNumbers = [&](uint32_t at, uint32_t from, uint32_t changedAt, uint32_t bit) {
        const uint32_t device = Device();
        Copy(device + at, from, 16);
        Store64(device + changedAt, Load64(device + changedAt) | uint64_t(1) << bit);
    };
    // Where does it stand, as seen from the camera?
    Call(ctx, base, chud_widget_get_matrix, piece, matrix);
    Call(ctx, base, matrix4x3_multiply, camera, matrix, matrix);
    const uint32_t shader = Call(ctx, base, drawing_kind_get_number, kTriangles, 0u, 0u);
    Call(ctx, base, device_set_vertex_declaration, Device(), shader);
    const uint32_t device = Device();
    if (const uint32_t which = Load32(piece + 44); which != 0 && which != kNone)
    {
        Store32(texture, which);
        Call(ctx, base, device_choose_texture, 0u, texture);
        // A mirrored picture must end at its edges, or the sides would show a line where they meet
        const uint32_t edge = alsoLeft || alsoUp ? 1 : Load32(piece + 48);
        Call(ctx, base, device_set_texture_clamp, 0u, edge, edge, edge);
        if (Load32(kSamplerSettings) != 1)
        {
            const uint32_t to = Device();
            Store32(kSamplerSettings, 1);
            Call(ctx, base, texture_set_filter_mode, to, 0u, 1u, 1u);
        }
    }
    // The chip wants the matrix {scale, three directions, place} as three rows of four numbers
    StoreFloat(place + 8, -Real(piece + 8));
    Copy(place + 4, piece + 4, 4);
    Copy(color, piece + 68, 16);
    for (uint32_t row = 0; row < 3; ++row)
        for (uint32_t column = 0; column < 4; ++column)
            Copy(rows + row * 16 + column * 4, matrix + 4 + row * 4 + column * 12, 4);
    Copy(place, piece, 4);
    StoreFloat(place + 12, Real(kZero));
    // Hand all of it to the shaders
    SetNumbers(2224, place, 0, 59);
    Call(ctx, base, device_set_constants, Device(), 20u, rows, 3u, Whole{uint64_t(1) << 58});
    SetNumbers(6528, color, 8, 55);
    for (uint32_t row = 0; row < 3; ++row)
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, rows + row * 16);
    uint32_t result = Call(ctx, base, device_set_pixel_constants, Device(), 50u, rows, 3u, Whole{uint64_t(3) << 50});

    // Once, twice or four times: each mirrored at the middle
    for (uint32_t up = 0; up <= (alsoUp ? 1u : 0u); ++up)
        for (uint32_t side = 0; side <= (alsoLeft ? 1u : 0u); ++side)
        {
            StoreFloat(sides, Real(side == 0 ? kOne : kMinusOne));
            StoreFloat(sides + 4, Real(up == 0 ? kOne : kMinusOne));
            StoreFloat(sides + 8, Real(kZero));
            StoreFloat(sides + 12, Real(kZero));
            SetNumbers(2400, sides, 0, 56);
            SetNumbers(6864, sides, 8, 50);
            result = Call(ctx, base, device_change_block, device, 0u);
            // Draw it, four corners for each piece
            if (const uint32_t corners = Load32(piece + 84); int32_t(corners) > 0)
                result = Call(ctx, base, device_draw_corners_now, device, kTriangles, corners * 4, piece + 88, kCornerSize);
        }
    return result;
})

// The behavior "vehicle cover": an AI character that drives a vehicle chooses where to drive to in a fight. When the enemy is in front and
// it drives past at speed, it may also use a special move (a ghost's or banshee's roll) to the side.
//   In:  r3 the character's handle; r4 its state for this {.., +36 1: it has begun already}
//   Out: r3 = 1: go on; 0: there is no place to drive to
// (name from the game's own list of behaviors: "vehicle_cover")
H3_REPLACE_INT(82531930, behavior_vehicle_cover_decide, {
    constexpr uint32_t kQuestionSize = 5924, kNobody = 0x8272D274;
    constexpr uint32_t kUsualRange = 0x82032900, kMostAway = 0x82022BBC, kTen = 0x82022850;       // 20, 15, 10
    constexpr uint32_t kStraight = 0x820265BC, kAhead = 0x8202974C, kMinusOne = 0x82032938;  // 0.9, 0.707 (45 degrees), -1
    constexpr uint32_t kCanRoll = 4;                                                         // how a vehicle moves
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    const bool hasBegun = Load8(state + 36) != 0;
    // Nothing to do if it needs no place now, or if it has begun and is there
    if (Load8(actor + 60) == 0 || (hasBegun && Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1))
        return 1;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6272);
    const uint32_t driving = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(Data(ctx, Load32(actor + 904))));
    if (driving == 0)
        return 0;

    // Which kind of place: at a good distance for this vehicle
    const uint32_t isSure = frame.Address(0), towards = frame.Address(8), taken = frame.Address(20), rating = frame.Address(24);
    const uint32_t forward = frame.Address(32), left = frame.Address(48), place = frame.Address(64), question = frame.Address(208);
    const uint32_t buffer = Call(ctx, base, shared_buffer_take);
    Store32(taken, buffer);
    Call(ctx, base, memory_fill, question, 0u, kQuestionSize);
    const double wanted = Real(driving + 176), range = wanted > Real(kZero) ? wanted : Real(kUsualRange);
    Store8(question + 21, 1);
    Store8(question + 96, 1);
    Store16(question, 7);
    StoreFloat(question + 100, Real(kMostAway));
    StoreFloat(question + 8, Single(range * Real(kHalf)));
    StoreFloat(question + 12, range);
    StoreFloat(question + 16, Single(range + Real(kTen)));
    const uint32_t chosen = Call(ctx, base, actor_choose_position, handle, question, place, rating, buffer, isSure);
    const uint32_t passedOn = Load8(isSure) != 0 ? buffer : 0;
    uint32_t goesOn = 1;
    if (Call(ctx, base, actor_set_firing_position, handle, chosen, place, Load32(rating), passedOn, 1u) == Load32(kNobody))
    {
        Store8(Actor(ctx, handle) + 60, 0);
        goesOn = 0;
    }
    else
    {
        // Is this the moment for the special move, and to which side? (0: no)
        const auto SideToRoll = [&]() -> uint32_t {
            const uint32_t enemy = Load32(actor + 1196);
            if (Load8(state + 36) != 0 || Load16(actor + 908) != 4 || enemy == kNone)
                return 0;
            const uint32_t known = TlsElement(ctx, kProps, enemy, 60);
            const uint32_t at = Call(ctx, base, prop_reference_position, known);
            const int32_t seen = Byte(known + 28);
            if (seen < 1 || seen > 2 || Load8(at + 105) == 0)
                return 0;
            // The vehicle must point at the enemy ...
            Call(ctx, base, object_get_orientation, Load32(actor + 904), forward, left);
            const auto Towards = [&](uint32_t to) {
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(towards + i, Single(Real(to + i) - Real(actor + 856 + i)));
                // Give the direction a length of 1
                Call(ctx, base, vector3d_normalize, towards);
                return ctx.f1.f64;  // how far
            };
            Towards(at + 4);
            const double x = Real(forward), y = Real(forward + 4), z = Real(forward + 8);
            double ahead = Single(x * Real(towards));
            ahead = Single(z * Real(towards + 8) + ahead);
            ahead = Single(y * Real(towards + 4) + ahead);
            if (!(ahead > Real(kStraight)))
                return 0;
            // ... and the new place must be in front, too
            const double distance = Towards(place + 12), wayX = Real(towards), wayY = Real(towards + 4), wayZ = Real(towards + 8);
            ahead = Single(wayY * y);
            ahead = Single(wayZ * z + ahead);
            ahead = Single(wayX * x + ahead);
            if (!(ahead > Real(kAhead)))
                return 0;
            // How far to the side is it? The side is at right angles to forward and `left`
            const double leftX = Real(left), leftY = Real(left + 4), leftZ = Real(left + 8);
            const double sideY = Single(leftZ * x - Single(z * leftX)), sideX = Single(leftY * z - Single(leftZ * y));
            const double sideZ = Single(y * leftX - Single(leftY * x));
            double side = Single(sideY * wayY);
            side = Single(sideZ * wayZ + side);
            side = Single(Single(sideX * wayX + side) * distance);
            return side > Real(kOne) ? 1 : side < Real(kMinusOne) ? 2 : 0;
        };
        if (const uint32_t side = SideToRoll(); side != 0)
        {
            const uint32_t vehicle = Load32(actor + 904);
            if (Call(ctx, base, vehicle_get_physics_type, vehicle) == kCanRoll)
                Call(ctx, base, object_set_team_for_all, Data(ctx, vehicle) + 1112, vehicle, side);
        }
        Store8(state + 36, 1);
    }
    Call(ctx, base, shared_buffer_release, taken);
    return goesOn;
})

// Prepares an object's model for drawing: how detailed it is from this distance, which version each part has, where its bones are, and
// which light falls on it. Much of it is kept, so that it isn't done again for each view.
//   In:  r3 the object; f1 how far away it is; f2 passed on for the light; r6 which player's view (0 to 3), or more: another one;
//        r7 where to put it {+4 the model, +8 the bones in the heap, or -1, +12 how many, +13 the version of each part, .., +62 how
//        detailed, +64 .., +72 what was kept {.., +8 bones, +12 of which picture, +16 light}}
//   Out: r3 = 1 when there is something to draw
// (name unconfirmed)
H3_REPLACE_INT(8215A4E0, object_prepare_drawing, {
    constexpr uint32_t kLightSize = 536, kBoneSize = 48, kBonesHead = 68;
    constexpr uint32_t kPictureBits = 0x3FFFFFFF;
    const uint32_t object = ctx.r3.u32, view = ctx.r6.u32, out = ctx.r7.u32;
    const double distance = ctx.f1.f64, forLight = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t changedAt = frame.Address(0), nodes = frame.Address(4), nodeCount = frame.Address(8);

    // How detailed was it in this view before?
    int32_t before = 1;  // (a guess, when there is no such view)
    Store8(changedAt, kNone);
    Store32(out + 72, 0);
    // How detailed was it? A small change of the distance shouldn't change it back and forth
    if (view <= 3)
        before = Byte(Call(ctx, base, object_get_drawn_details, object));
    ctx.f1.f64 = distance;
    // (f1: an empty place)
    const uint32_t isVisible = Call(ctx, base, object_get_lod_permutations, object, 0u, view, out, uint32_t(before), changedAt);
    // (too far away, or hidden)
    if (!True(isVisible))
        return isVisible;
    const int32_t detail = Byte(changedAt);
    Store16(out + 62, uint32_t(detail));
    // A weapon in somebody's hand looks different for each kind of body (type 6)
    const uint32_t entry = ObjectEntry(ctx, object), variant = Load8(entry + 3) == 6 ? Load32(Load32(entry + 12) + 360) : kNone;
    Store16(out + 64, variant);
    // The model for this distance, and where the object's nodes are
    Call(ctx, base, object_get_render_model_and_nodes, object, uint32_t(detail), out + 4, nodes, nodeCount);
    if (Load32(out + 4) == kNone)
        return 0;
    // What was kept from an earlier picture or view?
    const uint32_t kept = Call(ctx, base, object_get_drawing_cache, object);
    Store32(out + 72, kept);
    if (kept != 0)
        Call(ctx, base, object_render_state_quantize, object, out);

    // Were its bones worked out for this same picture already, by another view?
    const auto Picture = [] { return Load32(kPictureNumber) & kPictureBits; };
    bool isKept = false;
    if (before != -1 && Short(out + 62) == before)
    {
        if (const uint32_t old = Load32(out + 72); old != 0 && Load32(old + 8) != kNone)
            isKept = Load32(old + 12) == Picture();
    }
    // Which version of each part is shown (a helmet, a broken door)
    uint32_t draws = Call(ctx, base, object_choose_permutations, object, Load32(out + 4), view, out + 62, uint32_t(before), out + 13, out,
        changedAt);
    const uint32_t hasChanged = Load8(changedAt);
    const bool isOtherDetail = detail != Short(out + 62);
    isKept = isKept && hasChanged == 0 && !isOtherDetail;
    if (!True(draws))
        return draws;

    const uint32_t count = Call(ctx, base, render_model_count_permutation_nodes, Load32(out + 4), uint32_t(Short(out + 62)), out + 13);
    Store32(out + 8, kNone);
    Store8(out + 12, count);
    if (isKept)
        Store32(out + 8, Load32(Load32(out + 72) + 8));
    else
    {
        // No: take some memory for them, and note it for the other views
        const uint32_t bytes = int32_t(count) > 0 ? count * kBoneSize + kBonesHead : 0;
        const uint32_t bones = Call(ctx, base, render_heap_allocate, 0u, 1u, bytes);
        Store32(out + 8, bones);
        if (bones == kNone)
            return 0;
        if (const uint32_t old = Load32(out + 72); old != 0 && hasChanged == 0 && !isOtherDetail)
        {
            Store32(old + 12, Picture());
            Store32(Load32(out + 72) + 8, Load32(out + 8));
        }
        const uint32_t place = Load32(out + 8);
        // Work out where all bones are
        const uint32_t to = (place & 0x80000000) != 0 ? 0 : kRenderHeap + 12 + (place & 0x0FFFFFFF);
        Call(ctx, base, model_bones_for_drawing, object, Load32(out + 4), Load32(nodes), out + 13, uint32_t(Short(out + 62)), 0u, count,
            to);
        if (True(draws))
        {
            if (Load32(out + 72) != 0)
            {
                ctx.f1.f64 = forLight;
                // Keep the light that falls on it now, for the next pictures
                const uint32_t light = Call(ctx, base, object_get_light, object);
                Call(ctx, base, memory_copy, Load32(out + 72) + 16, light, kLightSize);
            }
            Call(ctx, base, object_note_colors, object, 0u);
        }
    }
    if (!True(draws))
        return draws;
    // Something else that belongs to it (a cloth or a trail) must know that it was drawn
    const uint32_t link = Load32(TlsSlot(ctx, tls::kObjectRenderData) + (object & 0xFFFF) * 4);
    if (link != kNone)
    {
        if (const uint32_t linked = TlsElement(ctx, tls::kObjectRenderStates, link, 1228); Load32(linked + 8) == object)
            Store32(linked + 16, Load32(kPictureNumber));
    }
    return draws;
})
