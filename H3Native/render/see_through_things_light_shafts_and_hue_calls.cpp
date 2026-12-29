// The step of a view that draws all see-through things from the back to the front; the light shafts, which compare the camera with the one
// before; trails and flat pictures that are put on the list; and turning colors by a matrix: hue, saturation, contrast and brightness

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "render/pile_of_views.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(820F76E0, effects_draw);
H3_GAME_FUNCTION(82140778, screen_get_split);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82153D28, render_state_push);
H3_GAME_FUNCTION(82156D30, visible_shape_test_ball);
H3_GAME_FUNCTION(821634D0, see_through_list_add);
H3_GAME_FUNCTION(821638F8, draw_list_add_collected_objects);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(8216D528, stencil_choose_way);
H3_GAME_FUNCTION(8216F008, device_set_blend_color);
H3_GAME_FUNCTION(8216F0A8, device_set_blend_control);
H3_GAME_FUNCTION(821702A8, first_person_models_add);
H3_GAME_FUNCTION(82170730, camera_prepare_drawing);
H3_GAME_FUNCTION(82170C98, object_set_ambient_light);
H3_GAME_FUNCTION(82170DE8, stencil_set_marks);
H3_GAME_FUNCTION(82172E70, render_state_pop);
H3_GAME_FUNCTION(82172F50, render_object_stack_pop);
H3_GAME_FUNCTION(82175948, shader_set_known_value);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(82178860, shader_set_first_switch);
H3_GAME_FUNCTION(82179480, device_set_bones);
H3_GAME_FUNCTION(821798D0, scene_draw_solid);
H3_GAME_FUNCTION(8217A188, device_set_pixel_constants);
H3_GAME_FUNCTION(8217F7C8, view_draw_see_through_models);
H3_GAME_FUNCTION(8217F810, see_through_things_draw);
H3_GAME_FUNCTION(8217F900, surface_is_used);
H3_GAME_FUNCTION(8217FDD0, render_fade_start);
H3_GAME_FUNCTION(8217FE30, draw_list_sort);
H3_GAME_FUNCTION(82180890, trail_piece_submit);
H3_GAME_FUNCTION(82180F18, drifting_fog_draw);
H3_GAME_FUNCTION(82184E60, color_get_hue_matrix);
H3_GAME_FUNCTION(8218F2D8, device_begin_pieces_setting);
H3_GAME_FUNCTION(8218F778, device_update_pieces);
H3_GAME_FUNCTION(82196118, device_set_mixing);
H3_GAME_FUNCTION(822B6760, light_volume_update_profiles);
H3_GAME_FUNCTION(8244C9C8, matrix4x4_inverse);
H3_GAME_FUNCTION(824595B0, light_shafts_draw);
H3_GAME_FUNCTION(8245F680, particle_emitter_draw);
H3_GAME_FUNCTION(82469E98, level_part_draw);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace vars = h3::native::vars;  // this file has its own kLevelState, so the names that it needs are taken one by one
    using vars::kBlendWay, vars::kCameraNow, vars::kDrawingDepth, vars::kDrawnOnTop, vars::kDrawnViews, vars::kDrawnWindow,
        vars::kDrawsGrassNow, vars::kFrameState, vars::kKeepsBlending, vars::kKeepsStates, vars::kObjectListDepth, vars::kOnTopPicture,
        vars::kParticleCamera, vars::kParticlesUseDepth, vars::kScenario, vars::kTargetsAreSplit, vars::kTransparentCount,
        vars::kTransparentCounts, vars::kTransparentThingCount, vars::kViewNotes;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using h3::native::render::PopView;
    using h3::native::render::PushView;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into

    float AsFloat(uint32_t bits) { return std::bit_cast<float>(bits); }
    uint32_t ShiftLeft(uint32_t value, uint32_t by) { return (by & 63) > 31 ? 0 : value << (by & 63); }

    // While this exists, numbers that are nearly 0 count as 0, as in the console's vector unit
    class TinyNumbersAreZero
    {
    public:
        explicit TinyNumbersAreZero(PPCContext& ctx) : m_ctx(ctx) { ctx.fpscr.enableFlushMode(); }
        ~TinyNumbersAreZero() { m_ctx.fpscr.disableFlushMode(); }
        TinyNumbersAreZero(const TinyNumbersAreZero&) = delete;
        TinyNumbersAreZero& operator=(const TinyNumbersAreZero&) = delete;

    private:
        PPCContext& m_ctx;
    };

    // 4 rows with 4 numbers each
    using Matrix = std::array<std::array<float, 4>, 4>;
    // Each number of the result: a row of the first times a column of the second. They are added one after the other, the last product first
    Matrix Multiply(const Matrix& a, const Matrix& b)
    {
        Matrix result;
        for (uint32_t i = 0; i < 4; ++i)
            for (uint32_t k = 0; k < 4; ++k)
                result[i][k] = (((0.0f + a[i][3] * b[3][k]) + a[i][2] * b[2][k]) + a[i][1] * b[1][k]) + a[i][0] * b[0][k];
        return result;
    }

    // Keeps how many parts of objects are on the list now, so that a view in between can add its own (see render_object_stack_pop)
    constexpr uint32_t kSavedCount = 0x3C00C, kSavedParts = 0x3C010, kSavedOthers = 0x3C028, kParts = 16384,
                       kOthers = 0x3C004;
    void SaveObjectParts(const PPCContext& ctx)
    {
        const uint32_t list = TlsSlot(ctx, tls::kRenderObject), last = Load32(list + kSavedCount) + 1;
        Store32(list + kSavedCount, last);
        Store32(list + kSavedParts + last * 4, Load32(list + kParts));
        Store32(list + kSavedOthers + last * 4, Load32(list + kOthers));
    }

    // Chooses how colors are mixed, if that is another way than now
    void SetMixing(PPCContext& ctx, uint8_t* base, uint32_t way)
    {
        if (Load32(kBlendWay) == way)
            return;
        const uint32_t device = Load32(kDevice);
        Store32(kBlendWay, way);
        Call(ctx, base, device_set_mixing, device, way);
    }
    // Is this player's view one through the eyes of a character? (Nobody: no)
    bool LooksThroughOwnEyes(const PPCContext& ctx, uint32_t player)
    {
        return player != h3::native::objects::call_helpers::kNone && Load32(TlsSlot(ctx, tls::kDirectors) + player * 12 + 1412) == 0;
    }
    Matrix LoadMatrix(uint32_t from)
    {
        Matrix matrix;
        for (uint32_t i = 0; i < 16; ++i)
            matrix[i / 4][i % 4] = AsFloat(Load32(from + i * 4));
        return matrix;
    }
    void StoreMatrix(uint32_t to, const Matrix& matrix)
    {
        for (uint32_t i = 0; i < 16; ++i)
            Store32((to & ~15u) + i * 4, std::bit_cast<uint32_t>(matrix[i / 4][i % 4]));
    }
    // Does a thing that is meant only for some players show in this view? Way 1: only for the player it belongs to; 2: for all others
    bool ShowsFor(uint32_t way, int32_t owners, uint32_t eyes)
    {
        const bool isOwn = (uint32_t(owners) & ShiftLeft(1, eyes)) != 0;
        return way == 1 ? isOwn : way == 2 ? !isOwn : true;
    }
}

// Draws all that one can see through: effects, glass, water splashes and so on, over the finished picture of the solid things. Not for a
// player who looks through a scope or similar.
//   In:  r3 the view {+4 camera, .., +1704 its view for this step, .., +3040 the lights, .., +10688 which player}; r4 (byte) 1: only what
//        is drawn without the effects and without the picture behind it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217F490, view_draw_see_through_things, {
    constexpr uint32_t kStateSize = 108, kCameraSize = 136;
    enum { kSceneLight = 1, kSceneDirections = 2, kSceneDepth = 3, kLight = 45, kGrassMixing = 12 };
    const uint32_t view = ctx.r3.u32, own = view + 1704, lights = view + 3040, state = Load32(view + 10688);
    const bool isSimple = True(ctx.r4.u32);
    if (state != kNone && Short(TlsSlot(ctx, tls::kPlayerControlGlobals) + state * kStateSize + 1002) != -1)
        return view;
    GuestFrame frame(ctx, base, 192 - 80);
    Call(ctx, base, depth_target_choose, surfaces::kDepthStencil);
    Call(ctx, base, rasterizer_set_depth_mode, 0u);
    Call(ctx, base, device_set_bones, lights + 4232, Load32(lights + 4148));

    // Keep what is set now: a mark, the lists of what is drawn, and the cameras
    const uint32_t count = Load32(kObjectListDepth) + 1, mark = Load32(kTransparentThingCount) & 0xFFFF;
    Store32(kObjectListDepth, count);
    Store16(kTransparentCounts + count * 2, mark);
    Store16(kTransparentCount, mark);
    Call(ctx, base, render_state_push);
    SaveObjectParts(ctx);
    Store32(view + 2364, view + 4);
    Call(ctx, base, memory_copy, view + 2036, view + 332, kCameraSize);
    Call(ctx, base, memory_copy, view + 1708, view + 4, kCameraSize);
    PushView(ctx, base, own);

    // Collect the parts. The player's own character, if one looks through its eyes, comes first
    if (!isSimple)
    {
        Call(ctx, base, shader_set_known_value, uint32_t(kSceneLight));
        Call(ctx, base, shader_set_known_value, uint32_t(kSceneDirections));
    }
    Call(ctx, base, camera_prepare_drawing, own, 1u);
    const uint32_t player = Load32(view + 10688);
    if (LooksThroughOwnEyes(ctx, player))
    {
        const uint32_t character = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (player + 50) * 4);
        if (character != kNone)
            Call(ctx, base, first_person_models_add, player, character);
    }
    Call(ctx, base, draw_list_add_collected_objects, 9u);
    if (isSimple)
    {
        // The effects, and then everything that was put on the list, sorted by its distance
        Call(ctx, base, effects_draw, Load32(view + 10688), 3u);
        Call(ctx, base, shader_set_first_switch, 0u);
        Call(ctx, base, shader_set_known_value, uint32_t(kSceneDepth));
        Call(ctx, base, shader_set_known_value, uint32_t(kLight));
        Call(ctx, base, render_fade_start, view + 52);
        Call(ctx, base, draw_list_sort);
        Call(ctx, base, see_through_things_draw, 1u);
    }
    else
    {
        // The models, mixed with what is there already
        Call(ctx, base, shader_set_first_switch, 1u);
        if (Load8(kDrawsGrassNow) != 0)
        {
            if (Load32(kBlendWay) != kGrassMixing)
            {
                const uint32_t device = Load32(kDevice);
                Store32(kBlendWay, kGrassMixing);
                Call(ctx, base, device_set_blend_color, device, kNone);
                Call(ctx, base, device_set_blend_control, Load32(kDevice), 0u, 0x000E0001u);
            }
            Store8(kKeepsBlending, 1);
        }
        Call(ctx, base, view_draw_see_through_models, own);
        if (Load8(kDrawsGrassNow) != 0)
        {
            Store8(kKeepsBlending, 0);
            SetMixing(ctx, base, 0);
        }
    }

    // Back to how it was
    PopView(ctx, base);
    Call(ctx, base, render_state_pop);
    Call(ctx, base, render_object_stack_pop);
    const uint32_t last = Load32(kObjectListDepth), before = Load16(kTransparentCounts + last * 2);
    Store32(kObjectListDepth, last - 1);
    Store32(kTransparentThingCount, before);
    Store16(kTransparentCount, before);
    // The shaders may use the plain colors again, if there is a picture of them
    const uint32_t hasColors = Call(ctx, base, surface_is_used, surfaces::kAlbedo);
    return Call(ctx, base, shader_set_first_switch, hasColors);
})

// Draws the models of the step of see-through things in two passes, each with its own limits for how near and far one sees.
//   In:  r3 the view of this step; r4 which player (only passed on)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217F7C8, view_draw_see_through_models, {
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96 - 80);
    Call(ctx, base, scene_draw_solid, 256u);
    Call(ctx, base, camera_prepare_drawing, view, 0u);
    return Call(ctx, base, scene_draw_solid, 512u);
})

// Puts the level's sky-high flat picture (such as a layer of dust or clouds in front of the camera) on the list of see-through things: a
// plane that always faces the camera, at a distance that the level's data give.
//   In:  r3 the view {.., +332 the camera: place, +12 where it looks}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217F970, view_submit_drifting_fog, {
    constexpr uint32_t kReference = 1756, kDraw = 0x82180EB0;
    constexpr uint32_t kDistance = 44, kKind = 48, kMinusOne = 0x82032938, kUsualKind = 2;
    const uint32_t view = ctx.r3.u32, camera = view + 332;
    // (switched off)
    if (Load8(TlsSlot(ctx, tls::kRasterizerGameStates) + 1) == 0)
        return view;
    // Does the level have such a picture?
    const uint32_t tag = Load32(Load32(kScenario) + kReference);
    if (tag == kNone)
        return view;
    const uint32_t settings = TagData(tag);
    if (camera == 0 || settings == 0)
        return view;
    GuestFrame frame(ctx, base, 128 - 80);
    // The place in front of the camera, and the plane there that faces it {direction, distance}
    const uint32_t place = frame.Address(0), plane = frame.Address(16);
    const double distance = Real(settings + kDistance), minusOne = Real(kMinusOne);
    std::array<double, 3> middle, facing;
    for (uint32_t i = 0; i < 3; ++i)
    {
        const double looks = Real(camera + 12 + i * 4);
        middle[i] = Single(Real(camera + i * 4) + Single(looks * distance));
        facing[i] = Single(looks * minusOne);
        StoreFloat(place + i * 4, middle[i]);
        StoreFloat(plane + i * 4, facing[i]);
    }
    StoreFloat(plane + 12, Single(facing[0] * middle[0] + Single(facing[2] * middle[2] + Single(facing[1] * middle[1]))));
    // How it is mixed with what is behind it; 2 if nothing is given
    const uint32_t kind = Load8(settings + kKind);
    ctx.f1.f64 = Real(kZero);
    ctx.f2.f64 = distance;
    return Call(ctx, base, see_through_list_add, place, plane, 0u, kind != 0 ? kind : kUsualKind, kDraw, view, 0u);
})

// Draws one see-through part of the level, from the list that is sorted by distance.
//   In:  r3 the part {.., +4 (byte) its number for the stencil, +8 the state of its light}; r4 which one of the list of parts
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82180598, see_through_part_draw, {
    constexpr uint32_t kPartSize = 28;
    const uint32_t part = ctx.r3.u32, index = ctx.r4.u32, parts = TlsSlot(ctx, tls::kRenderObject);
    GuestFrame frame(ctx, base, 112 - 80);
    Call(ctx, base, object_set_ambient_light, Load32(part + 8), 0u, 5u);
    Call(ctx, base, stencil_set_marks, Load8(part + 4), 0u, 1u, 0u);
    const uint32_t leftover = Call(ctx, base, level_part_draw, parts + kParts + 4 + index * kPartSize, 8u, 4u, 0u);
    // The usual way to use the stencil again
    return Load8(kKeepsStates) != 0 ? leftover : Call(ctx, base, stencil_choose_way, 0u);
})

// Puts all pieces of a trail (the stripe behind something that flies) on the list of see-through things, if this player may see it.
//   In:  r3 the trail {.., +20 its first part, .., +26 (byte) for whom, +27 (byte) bits: whose it is}; r4 whose eyes one looks through, or
//        -1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821807B0, trail_submit, {
    constexpr uint32_t kPartSize = 44, kPieceSize = 52;
    const uint32_t trail = ctx.r3.u32;
    // This player may not see it, such as the one who fired, in their own view
    if (!ShowsFor(Load8(trail + 26), Byte(trail + 27), ctx.r4.u32))
        return trail;
    GuestFrame frame(ctx, base, 128 - 80);
    // A trail consists of parts, and each part of pieces
    for (uint32_t handle = Load32(trail + 20); handle != kNone;)
    {
        const uint32_t part = TlsElement(ctx, tls::kLightVolumes, handle, kPartSize);
        for (uint32_t inner = Load32(part + 12); inner != kNone;)
        {
            const uint32_t piece = TlsElement(ctx, tls::kLightVolumesSecond, inner, kPieceSize);
            Call(ctx, base, trail_piece_submit, piece);
            inner = Load32(piece + 4);
        }
        handle = Load32(part + 4);
    }
    return ctx.r3.u32;
})

// Puts one piece of a trail on the list of see-through things, if it can be seen.
//   In:  r3 the piece {.., +12 which kind of the trail's, +16 the part it belongs to, .., +24 its size}
//   Out: r3 = 1 if it is on the list, or 0
// (name unconfirmed)
H3_REPLACE_INT(82180890, trail_piece_submit, {
    constexpr uint32_t kVisible = kViewNotes + 0x30E70, kPlanes = 160, kDraw = 0x821820C0;
    constexpr uint32_t kSize = 44, kKindSize = 380;
    const uint32_t piece = ctx.r3.u32, planes = Load32(kVisible) + kPlanes;
    // The part that it belongs to; it also has the place
    const auto Part = [&]() { return TlsElement(ctx, tls::kLightVolumes, Load32(piece + 16), kSize); };
    const uint32_t place = Part() + 20;
    GuestFrame frame(ctx, base, 128 - 80);
    ctx.f1.f64 = Real(piece + 24);
    const uint32_t seen = Call(ctx, base, visible_shape_test_ball, planes, place);
    // It is outside of what the camera sees
    if (seen == 0)
        return 0;
    // How it is sorted is in the data of its kind
    const uint32_t kind = Load32(piece + 12), trail = TlsElement(ctx, tls::kLightVolumeSystems, Load32(Part() + 8), kSize);
    const uint32_t kinds = Load32(TagData(Load32(trail + 16)) + 4);
    ctx.f1.f64 = Real(kZero);
    ctx.f2.f64 = Real(kZero);
    return Call(ctx, base, see_through_list_add, place, 0u, kind, Load8(kinds + kind * kKindSize + 58), kDraw, piece, kNone);
})

// Draws the fog that drifts through the level in patches (see view_submit_drifting_fog), with the lights of the view.
//   In:  r3 the view {.., +4 the camera, .., +140 its matrices, .., +696 the settings of the fog, .., +3040 the lights}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82180EB0, view_draw_drifting_fog, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t view = ctx.r3.u32, camera = view + 4, matrices = view + 140, lights = view + 3040;
    GuestFrame frame(ctx, base, 112 - 80);
    ctx.f1.f64 = Real(camera + 92);  // how near one sees
    // One more value than fits into the registers
    Store32(frame.Address(4), matrices + 120);
    ctx.r9.u64 = matrices;
    Call(ctx, base, drifting_fog_draw, view + 696, camera, camera + 12, camera + 24, camera + 48, camera + 48);
    return Call(ctx, base, device_set_bones, lights + 4232, Load32(lights + 4148));
})

// Draws one piece of a trail from the list that is sorted by distance.
//   In:  r3 the piece
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821820C0, trail_piece_draw, {
    return Call(ctx, base, light_volume_update_profiles, ctx.r3.u32);
})

// Draws particles from the list that is sorted by distance.
//   In:  r3 the emitter
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82182710, particles_draw_from_list, {
    return Call(ctx, base, particle_emitter_draw, ctx.r3.u32);
})
// Draws the light shafts (rays of the sun through trees or dust) for a view. They are mixed with those of the picture before: that works
// only if the camera has moved little since then. Keeps the camera for the next picture.
//   In:  r3 the view {+4 the camera, .., +52 where on the screen, .., +140 matrices, .., +1548 the camera of the picture before, +1588 and
//        +1640 its matrices}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82182A38, view_draw_light_shafts, {
    constexpr uint32_t kMostPlayers = 0x827374F8;
    constexpr uint32_t kHalfReal = 0x82022DC0, kFar = 0x82024264, kPicture = 13;
    constexpr uint32_t kPlaceBefore = 1548, kForwardBefore = 1560, kUpBefore = 1572, kToWorldBefore = 1588, kFlatBefore = 1640;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t view = ctx.r3.u32, camera = view + 4, matrices = view + 140, area = view + 52;
    GuestFrame frame(ctx, base, 592 - 80);
    const uint32_t split = frame.Address(352);
    Call(ctx, base, screen_get_split, split);

    // Is it worth the time? Not in cutscenes, unless the level asks for it, and not with too many players on one screen
    bool usesBefore = false;
    if (Load8(kDrawsGrassNow) != 0)
    {
        const uint32_t cutscene = TlsSlot(ctx, tls::kCinematics);
        const bool isWanted = (cutscene == 0 || Load8(cutscene + 5) == 0) || Load8(TlsSlot(ctx, tls::kRasterizerGameStates) + 4) != 0;
        usesBefore = isWanted && Load8(kFrameState + 20) == 0 && int32_t(Load32(split)) <= int32_t(Load32(kMostPlayers));
    }
    // Is the picture before still similar enough?
    if (usesBefore)
    {
        // Has the camera turned by more than 60 degrees, or jumped to another place?
        const auto Alike = [&](uint32_t before, uint32_t now) {
            const double sum = Single(Real(before + 8) * Real(now + 8) + Single(Real(before + 4) * Real(now + 4)));
            return Single(Real(before) * Real(now) + sum);
        };
        const double half = Real(kHalfReal);
        if (Alike(view + kForwardBefore, camera + 12) < half || Alike(view + kUpBefore, camera + 24) < half)
        {
            usesBefore = false;
        }
        else
        {
            const double x = Single(Real(view + kPlaceBefore) - Real(camera)), y = Single(Real(view + kPlaceBefore + 4) - Real(camera + 4));
            const double z = Single(Real(view + kPlaceBefore + 8) - Real(camera + 8));
            const double distance = Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x)))));
            if (distance > Real(kFar))
                usesBefore = false;
        }
    }

    // Without anything drawn on top and without the picture before there is nothing to draw
    if (Load8(kDrawnOnTop) != 0 || usesBefore)
    {
        if (Load32(kOnTopPicture) != kNone && !usesBefore)
            Call(ctx, base, device_begin_pieces_setting, Load32(kDevice), Load32(kOnTopPicture));
        // The way from the world to the screen, now and in the picture before
        const auto GetAll = [&](uint32_t toCamera, uint32_t flat) {
            Matrix place;
            for (uint32_t i = 0; i < 4; ++i)
            {
                for (uint32_t k = 0; k < 3; ++k)
                    place[i][k] = AsFloat(Load32(toCamera + 4 + i * 12 + k * 4));
                place[i][3] = AsFloat(Load32(i < 3 ? kZero : kOne));
            }
            TinyNumbersAreZero tinyNumbersAreZero(ctx);
            return Multiply(place, LoadMatrix(flat));
        };
        const uint32_t now = frame.Address(224), before = frame.Address(288), back = frame.Address(160), onStack = frame.Address(0);
        StoreMatrix(now, GetAll(matrices, matrices + 120));
        StoreMatrix(before, GetAll(view + kToWorldBefore, view + kFlatBefore));
        // And from the screen back to the world. A matrix is given in registers; its last 16 bytes are on the stack
        const auto PassMatrix = [&](PPCRegister& a, PPCRegister& b, PPCRegister& c, PPCRegister& d, PPCRegister& e, PPCRegister& f) {
            a.u64 = ppc::Load64(now);
            b.u64 = ppc::Load64(now + 8);
            c.u64 = ppc::Load64(now + 16);
            d.u64 = ppc::Load64(now + 24);
            e.u64 = ppc::Load64(now + 32);
            f.u64 = ppc::Load64(now + 40);
        };
        Copy(onStack, now + 48, 16);
        PassMatrix(ctx.r5, ctx.r6, ctx.r7, ctx.r8, ctx.r9, ctx.r10);
        Call(ctx, base, matrix4x4_inverse, back, split);
        // Copy the picture as it is now, and draw the shafts from it
        Store8(kTargetsAreSplit, 0);
        Call(ctx, base, surface_copy_to_memory, kPicture, 0u, area, uint32_t(Short(area + 2)), uint32_t(Short(area)));
        Call(ctx, base, depth_target_choose, 0u);

        Copy(onStack + 80, back, 64);
        Store8(onStack + 151, usesBefore ? 1 : 0);
        Copy(onStack + 16, before, 64);
        PassMatrix(ctx.r4, ctx.r5, ctx.r6, ctx.r7, ctx.r8, ctx.r9);
        ctx.r10.u64 = ppc::Load64(now + 48);
        Store64(onStack + 8, ppc::Load64(now + 56));
        Call(ctx, base, light_shafts_draw, area);
        ctx.f2.f64 = Real(kOne);
        ctx.f1.f64 = Real(kZero);
        Call(ctx, base, render_set_view_part, kDrawnWindow);
        Store8(kDrawnOnTop, 0);
        if (Load32(kOnTopPicture) != kNone && !usesBefore)
            Call(ctx, base, device_update_pieces, Load32(kDevice));
    }

    // For the next picture
    // Keep the camera and its matrices
    Call(ctx, base, memory_copy_fast, view + kFlatBefore, matrices + 120, 64u);
    const uint32_t leftover = Call(ctx, base, memory_copy_fast, view + kToWorldBefore, matrices, 52u);
    Copy(view + kForwardBefore, camera + 12, 12);
    Copy(view + kUpBefore, camera + 24, 12);
    Copy(view + kPlaceBefore, camera, 12);
    return leftover;
})

// Prepares the fog that drifts through the level in patches for this view: its settings, moved to where the camera is.
//   In:  r3 the view {.., +332 the camera, .., +9948 a view of its own for this}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821841A0, view_prepare_drifting_fog, {
    constexpr uint32_t kView = 9948;
    const uint32_t view = ctx.r3.u32, camera = view + 332;
    GuestFrame frame(ctx, base, 96 - 80);
    uint32_t leftover = view;
    // Is there any fog, and is it switched on?
    const bool isOn = Load8(TlsSlot(ctx, tls::kRasterizerGameStates) + 1) != 0 && Real(kParticleCamera) > Real(kZero);
    if (isOn)
    {
        // Take the settings, with the place moved to the camera
        Copy(kCameraNow, kParticleCamera, 64);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(kCameraNow + 40 + i, Single(Real(camera + i) + Real(kCameraNow + 40 + i)));
        CallMethod(ctx, base, view + kView, 16);
        leftover = ctx.r3.u32;
    }
    Store8(kParticlesUseDepth, isOn ? 1 : 0);
    return leftover;
})

// Gives the shaders a matrix that changes the colors of a picture: hue (which color), saturation (how much color), contrast, brightness and
// a color to mix in.
//   In:  r3 the change {hue in degrees, saturation, and how much of red, green and blue}; f1, f2 are added to the first two; f3 contrast;
//        r7 three factors for red, green and blue; r8 what is subtracted from the three
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821849E8, shader_set_color_matrix, {
    constexpr uint32_t kFullCircle = 0x82000D88, kFullCircleReal = 0x82000CA8, kLowest = 0x820225D0, kHighest = 0x82022850;
    constexpr uint32_t kOneExactly = 0x82000C88, kShares[3] = {0x82000D90, 0x82000D78, 0x82000D80};  // how bright red, green, blue look
    constexpr uint32_t kFirstRow = 229;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t change = ctx.r3.u32, factors = ctx.r7.u32, less = ctx.r8.u32;
    const double moreSaturation = ctx.f2.f64, contrast = ctx.f3.f64, zero = Real(kZero), one = Real(kOne);
    GuestFrame frame(ctx, base, 400 - 80);
    // The hue as an angle from 0 to 360 degrees
    ctx.f1.f64 = Single(Real(change) + ctx.f1.f64);
    ctx.f2.f64 = ppc::LoadDouble(kFullCircle);
    Call(ctx, base, game_fmod);
    double hue = Single(ctx.f1.f64);
    if (hue < zero)
        hue = Single(hue + Real(kFullCircleReal));
    const auto Limit = [](double value, double least, double most) { return !(value > least) ? least : value >= most ? most : value; };
    const double highest = Real(kHighest), saturation = Limit(Single(Real(change + 4) + moreSaturation), Real(kLowest), highest);

    // Contrast and the three colors: each is stretched, and all are moved so that the middle stays
    const double squared = Single(contrast * contrast), stretch = Single(squared * highest + one);
    Matrix scale = {{{float(one), 0, 0, 0}, {0, float(one), 0, 0}, {0, 0, float(one), 0}, {0, 0, 0, 1}}};
    for (uint32_t i = 0; i < 3; ++i)
    {
        const double amount = Limit(Real(change + 8 + i * 4), zero, one);
        scale[i][i] = float(Single(stretch * Single(Real(factors + i * 4) * amount)));
        scale[3][i] = float(Single(ppc::Neg(Real(less + i * 4)) - squared));
    }
    const uint32_t turn = frame.Address(128);
    ctx.f1.f64 = hue;
    Call(ctx, base, color_get_hue_matrix, ctx.r3.u32, turn);

    // Saturation: between gray, with each color as bright as the eye sees it, and the color itself
    const double gray = ppc::LoadDouble(kOneExactly) - saturation;
    Matrix saturate;
    for (uint32_t i = 0; i < 3; ++i)
    {
        const double share = ppc::LoadDouble(kShares[i]);
        for (uint32_t k = 0; k < 3; ++k)
            saturate[i][k] = float(Single(i == k ? gray * share + saturation : gray * share));
        saturate[i][3] = float(zero);
    }
    saturate[3] = {float(zero), float(zero), float(zero), float(one)};

    // All together. The shaders want it turned around
    const uint32_t rows = frame.Address(192);
    {
        TinyNumbersAreZero tinyNumbersAreZero(ctx);
        const Matrix all = Multiply(Multiply(saturate, scale), LoadMatrix(turn));
        Matrix turned;
        for (uint32_t i = 0; i < 4; ++i)
            for (uint32_t k = 0; k < 4; ++k)
                turned[i][k] = all[k][i];
        StoreMatrix(rows, turned);
    }
    return Call(ctx, base, device_set_pixel_constants, Load32(kDevice), kFirstRow, rows, 3u, Whole{64});
})

// Works out the matrix that changes the hue of colors: red, green and blue are seen as a place in space, which is turned around the line
// from black to white. The plane of all colors that look equally bright stays where it is: for that the space is slanted before the turn,
// and back again afterwards.
//   In:  r4 where to put the matrix (64 bytes); f1 the angle in degrees
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82184E60, color_get_hue_matrix, {
    constexpr uint32_t kTwo = 0x82001258, kThree = 0x82000C68, kMinusOne = 0x82000D48, kOneExactly = 0x82000C88;
    constexpr uint32_t kRed = 0x820254C4, kGreen = 0x820254C8, kBlue = 0x820254CC, kToRadians = 0x82024FD4;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t result = ctx.r4.u32;
    const double angle = ctx.f1.f64;
    GuestFrame frame(ctx, base, 368 - 80);
    const float zero = AsFloat(Load32(kZero)), one = AsFloat(Load32(kOne));
    const auto MultiplyRows = [&](const Matrix& a, const Matrix& b) {
        TinyNumbersAreZero tinyNumbersAreZero(ctx);
        return Multiply(a, b);
    };

    // Two turns that bring the line from black to white onto the third direction: by 45 degrees, and by the angle between a cube's
    // diagonal and its side
    const double rootOfTwo = Single(std::sqrt(ppc::LoadDouble(kTwo))), rootOfThree = Single(std::sqrt(ppc::LoadDouble(kThree)));
    const double cosine = Single(std::sqrt(ppc::LoadDouble(kTwo)) / rootOfThree), sine = Single(ppc::LoadDouble(kMinusOne) / rootOfThree);
    const double half = Single(ppc::LoadDouble(kOneExactly) / rootOfTwo);
    const float c = float(cosine), s = float(sine), minusS = float(ppc::Neg(sine)), h = float(half), minusH = float(ppc::Neg(half));
    const Matrix first = {{{one, zero, zero, zero}, {zero, h, h, zero}, {zero, minusH, h, zero}, {zero, zero, zero, one}}};
    const Matrix second = {{{c, zero, minusS, zero}, {zero, one, zero, zero}, {s, zero, c, zero}, {zero, zero, zero, one}}};
    const Matrix upright = MultiplyRows(first, second);

    // How far to slant it: by where the direction in which colors get brighter ends up
    const double red = Real(kRed), green = Real(kGreen), blue = Real(kBlue);
    const auto At = [&](uint32_t i, uint32_t k) { return double(upright[i][k]); };
    const double x = Single(Single(At(2, 0) * blue + Single(At(1, 0) * green + Single(At(0, 0) * red))) + At(3, 0));
    const double y = Single(Single(At(0, 1) * red + Single(At(1, 1) * green + Single(At(2, 1) * blue))) + At(3, 1));
    const double z = Single(Single(At(0, 2) * red + Single(At(1, 2) * green + Single(At(2, 2) * blue))) + At(3, 2));
    const double perZ = Single(Real(kOne) / z), slantX = Single(x * perZ), slantY = Single(y * perZ);
    const auto Slant = [&](double byX, double byY) {
        return Matrix{{{one, zero, float(byX), zero}, {zero, one, float(byY), zero}, {zero, zero, one, zero}, {zero, zero, zero, one}}};
    };
    const Matrix slanted = MultiplyRows(upright, Slant(slantX, slantY));

    // The turn itself
    const double radians = Single(angle * Real(kToRadians));
    ctx.f1.f64 = radians;
    Call(ctx, base, math_sine);
    const double turnSine = Single(ctx.f1.f64);
    ctx.f1.f64 = radians;
    const uint32_t leftover = Call(ctx, base, math_cosine);
    const float sn = float(turnSine), minusSn = float(ppc::Neg(turnSine)), cs = float(Single(ctx.f1.f64));
    const Matrix turn = {{{cs, sn, zero, zero}, {minusSn, cs, zero, zero}, {zero, zero, one, zero}, {zero, zero, zero, one}}};

    // And all the way back
    const Matrix upright2 = MultiplyRows(MultiplyRows(slanted, turn), Slant(ppc::Neg(slantX), ppc::Neg(slantY)));
    const Matrix secondBack = {{{c, zero, s, zero}, {zero, one, zero, zero}, {minusS, zero, c, zero}, {zero, zero, zero, one}}};
    const Matrix firstBack = {{{one, zero, zero, zero}, {zero, h, minusH, zero}, {zero, h, h, zero}, {zero, zero, zero, one}}};
    StoreMatrix(result, MultiplyRows(MultiplyRows(upright2, secondBack), firstBack));
    return leftover;
})
