// Larger functions for things that are drawn: antennas, the sizes of textures, flares around lights, the pictures of materials, particles,
// the player's display, and the pose in which the level's maker has placed an object.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sine of f1
H3_GAME_FUNCTION(82081428, math_cosine);  // cosine of f1
H3_GAME_FUNCTION(82086FF0, format_get_element_sizes);
H3_GAME_FUNCTION(82087708, texture_align_dimensions);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820EAA18, function_interpolate_linear);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(82107DD8, matrix4x3_multiply_by_pose);  // puts a bone's own turn and place onto those of its parent
H3_GAME_FUNCTION(8210ECF8, skinning_matrices_set);
H3_GAME_FUNCTION(82141A08, page_store_allocate);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(82160D08, resource_get_kind);
H3_GAME_FUNCTION(82161260, texture_get_dimensions);
H3_GAME_FUNCTION(82167268, view_set_shape);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167CC8, texture_set_edge_mode);
H3_GAME_FUNCTION(821722F0, material_set_game_values);
H3_GAME_FUNCTION(82172FA8, material_number_get_value);
H3_GAME_FUNCTION(82173228, device_set_bitmap);
H3_GAME_FUNCTION(82173350, material_update_changing_numbers);
H3_GAME_FUNCTION(82185AC8, light_flares_any_active);
H3_GAME_FUNCTION(8218B9C8, camera_get_angles_to_screen_place);
H3_GAME_FUNCTION(8218CB60, screen_mark_find_place);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(8222D3A0, particle_vertex_buffer_get);
H3_GAME_FUNCTION(8222D3F0, particle_state_buffer_get);
H3_GAME_FUNCTION(82231550, mark_piece_lay_on_surface);
H3_GAME_FUNCTION(82231A40, draw_group_make_bundles);
H3_GAME_FUNCTION(82231C70, mark_piece_write_corners);
H3_GAME_FUNCTION(8223CDD8, small_thing_move);
H3_GAME_FUNCTION(8249BA60, display_get_anchor_matrix);
H3_GAME_FUNCTION(8249C6E8, chud_piece_animate);
H3_GAME_FUNCTION(8249CC80, chud_widget_prepare_render_data);  // widget_prepare_text
H3_GAME_FUNCTION(8249CEC8, visor_part_prepare);
H3_GAME_FUNCTION(8249D7A8, screen_make_grid);
H3_GAME_FUNCTION(8249DAD8, chud_bitmap_widget_prepare);  // widget_prepare_picture
H3_GAME_FUNCTION(8249ED78, visor_piece_draw);
H3_GAME_FUNCTION(8249F1B8, chud_draw_state_initialize);
H3_GAME_FUNCTION(82319108, scenario_object_find_by_id);
H3_GAME_FUNCTION(8231E6B0, object_update_sphere_and_place);
H3_GAME_FUNCTION(823672A0, packet_colors_set);
H3_GAME_FUNCTION(82367B00, marked_place_follow);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // The processor's shift: by 32 and more gives 0
    uint32_t ShiftLeft(uint32_t value, uint32_t by) { return (by & 63) > 31 ? 0 : value << (by & 63); }

    // Sets how one of the chip's textures is smoothed, unless it is like that already
    void SetFilter(PPCContext& ctx, uint8_t* base, uint32_t sampler, uint32_t mode)
    {
        if (Load32(kSamplerSettings + sampler * 4) == mode)
            return;
        const uint32_t device = Load32(kDevice);
        Store32(kSamplerSettings + sampler * 4, mode);
        Call(ctx, base, texture_set_filter_mode, device, sampler, mode, mode);
    }

    // Puts four numbers into the device's copy of a shader's constants, and notes that they have changed: one bit for each group of
    // four rows, from the highest bit on
    void SetRow(uint32_t first, uint32_t changedAt, uint32_t row, uint32_t numbers)
    {
        const uint32_t device = Load32(kDevice);
        Copy(device + first + row * 16, numbers, 16);
        Store64(device + changedAt, Load64(device + changedAt) | uint64_t(1) << (63 - row / 4));
    }
    constexpr uint32_t kCornerRows = 1920, kPointRows = 6016;  // where the rows of both kinds of shaders are in the device
}

// Draws the shine around the lights near to the middle of the picture (up to four of them at once), over the whole screen.
//   In:  r3 the lights {112 bytes each: .., +16 their place on the screen, .., +56 when it ends, .., +68 how wide, +72 how bright, +76 and
//        +80 color, +84 how strong, +88 to +96 more numbers for the shader}; r4 the view
//   Out: r3 = 1 if there was something to draw, else 0
// (name unconfirmed)
H3_REPLACE_INT(824A02D8, light_flares_draw, {
    constexpr uint32_t kFarLeft = 0x82058AFC, kMargin = 0x82000B88;       // -200, 200
    constexpr uint32_t kViewAngle = 0x8202B210, kSmallPart = 0x82022518;  // 1.25, 0.3
    constexpr uint32_t kLights = 4, kLightSize = 112, kFirstRow = 34;
    const uint32_t lights = ctx.r3.u32, view = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6768);
    if (!True(Call(ctx, base, light_flares_any_active, lights, view)) || Load8(kDrawsScreenFlashes) == 0)
        return 0;
    const uint32_t numbers = frame.Address(0), more = frame.Address(16), place = frame.Address(32), angles = frame.Address(48);
    const uint32_t sizes = frame.Address(64), matrix = frame.Address(80), shape = frame.Address(144), state = frame.Address(256);
    const uint32_t piece = frame.Address(416);  // what visor_piece_draw needs {place, .., +44 texture, .., +84 corners}
    Store32(piece + 44, kNone);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    Call(ctx, base, chud_draw_state_initialize, state, 6u);
    Call(ctx, base, display_get_anchor_matrix, view, 0u, 0u, matrix);

    // One rectangle, a little larger than the screen. (The places of f1 and f2 among the whole numbers stay empty)
    StoreFloat(place, Real(kFarLeft));
    StoreFloat(place + 8, Real(kFarLeft));
    StoreFloat(place + 4, Single(Real(kDisplayNow + 136) + Real(kMargin)));
    StoreFloat(place + 12, Single(Real(kDisplayNow + 140) + Real(kMargin)));
    ctx.f1.f64 = ctx.f2.f64 = Real(kOne);
    Call(ctx, base, screen_make_grid, place, place, place, piece, 0u, 0u, 0u);
    StoreFloat(piece + 12, Real(kOne));
    StoreFloat(piece + 16, Real(kOne));
    Store32(piece + 44, kNone);
    for (uint32_t at : { 0, 4, 8, 20, 24, 28, 32, 36, 40 })
        StoreFloat(piece + at, Real(kZero));

    // Two rows of numbers for each light. The shader does all lights in one go; those that have ended get zeros
    for (uint32_t i = 0; i < kLights; ++i)
    {
        const uint32_t light = lights + i * kLightSize;
        if (int32_t(Load32(light + 56)) > int32_t(Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12)))
        {
            // Where is it on the screen?
            Call(ctx, base, view_set_shape, shape);
            ctx.f1.f64 = Real(kViewAngle);
            Call(ctx, base, screen_mark_find_place, light);
            Copy(place, light + 16, 8);
            Call(ctx, base, camera_get_angles_to_screen_place, shape, place, angles, angles + 4);
            const double wide = Real(kDisplayNow + 136), high = Real(kDisplayNow + 140), strength = Real(light + 72), rest = Real(light + 84);
            StoreFloat(numbers, Single(wide * Real(angles)));
            StoreFloat(numbers + 4, Single((1.0 - Real(angles + 4)) * high));
            StoreFloat(numbers + 8, Single(Real(light + 68) * wide));
            StoreFloat(numbers + 12, Single(Single(Real(light + 80) * strength) * rest));
            StoreFloat(more, Real(light + 88));
            StoreFloat(more + 4, Real(light + 92));
            StoreFloat(more + 8, Real(light + 96));
            StoreFloat(more + 12, Single(Single(Real(light + 76) * strength) * rest));
        }
        else
            for (uint32_t at = 0; at < 32; at += 4)
                StoreFloat(numbers + at, Real(kZero));
        SetRow(kPointRows, 8, kFirstRow + i * 2, more);
        SetRow(kPointRows, 8, kFirstRow + i * 2 + 1, numbers);
    }
    // Parts of the screen's size: a half and 0.3
    StoreFloat(sizes, Single(Real(kDisplayNow + 136) * Real(kHalf)));
    StoreFloat(sizes + 4, Single(Real(kDisplayNow + 140) * Real(kHalf)));
    StoreFloat(sizes + 8, Single(Real(kDisplayNow + 136) * Real(kSmallPart)));
    StoreFloat(sizes + 12, Single(Real(kDisplayNow + 140) * Real(kSmallPart)));
    SetRow(kPointRows, 8, 42, sizes);
    if (!True(Call(ctx, base, visor_part_prepare, state, 0u)))
        return 0;
    Call(ctx, base, visor_piece_draw, piece, matrix, 0u, 0u);
    return 1;
})

// Gives an object the pose that the level's maker has stored for it, such as a dead soldier who leans at a wall.
//   In:  r3 the object
//   Out: r3 = 1 if there is one, else 0
// (name unconfirmed)
H3_REPLACE_INT(823191F0, object_apply_placed_pose, {
    constexpr uint32_t kTurnUnit = 0x8203E1CC, kPlaceUnit = 0x82058C20;  // 1/32767; 15/32767: places reach from -15 to 15
    constexpr uint32_t kNodeSize = 96, kPoseSize = 32, kMatrixSize = 52;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    // Only things that the level itself brought along (+155: 0 and 1 come from the level), and that aren't attached to something
    if (Load32(data + 16) != kNone || ((1u << (uint32_t(Byte(data + 155)) & 31)) & 3) == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t placed = Call(ctx, base, scenario_object_find_by_id, data + 148, Load32(kScenario), frame.Address(0));
    if (placed == 0 || Load32(placed + 36) == 0)
        return 0;
    // From the object's tag to its model, and from there to the list of the model's bones
    const uint32_t model = Load32(TagData(Load32(data)) + 64);
    if (model == kNone)
        return 0;
    const uint32_t boneTag = Load32(TagData(model) + 12);
    if (boneTag == kNone)
        return 0;
    // {+0 (short) bones, +8 bits: which bones are turned, then which are moved, +20 the numbers (short)}
    const uint32_t pose = Load32(placed + 40), bones = TagData(boneTag);
    if (Short(pose) == 0 || uint32_t(Short(pose)) != Load32(bones + 48))
        return 0;

    // The object's bones: as matrices, and (if it has them) as turn, place and scale
    const uint32_t bits = Load32(pose + 8), matrices = data + uint32_t(Short(data + 316));
    int32_t count = int32_t(uint32_t(Short(data + 314)) / kMatrixSize);
    uint32_t poses;
    if (Load16(Data(ctx, object) + 312) == 0xFFFF)
        poses = Call(ctx, base, skinning_matrices_set, bones, count);
    else
    {
        count = int32_t(uint32_t(Short(data + 310)) / kPoseSize);
        poses = data + uint32_t(Short(data + 312));
    }
    uint32_t next = 0;  // the next number of the stored pose
    const auto IsSet = [&](int32_t bit) { return (Load8(bits + uint32_t(bit >> 3)) & 1u << (bit & 7)) != 0; };
    const auto Unpack = [&](uint32_t to, uint32_t numbers, uint32_t unit) {
        const uint32_t from = Load32(pose + 20) + next;
        next += numbers * 2;
        for (uint32_t n = 0; n < numbers; ++n)
            StoreFloat(to + n * 4, Single(double(Short(from + n * 2)) * Real(unit)));
    };
    for (int32_t i = 0; i < count; ++i)
    {
        // As in the model at first, then what is stored: a turn (four numbers) and a place (three)
        const uint32_t to = poses + uint32_t(i) * kPoseSize, usual = Load32(bones + 52) + uint32_t(i) * kNodeSize;
        StoreFloat(to + 28, Real(kOne));
        Copy(to, usual + 24, 16);
        Copy(to + 16, usual + 12, 12);
        if (IsSet(i))
            Unpack(to, 4, kTurnUnit);
        if (IsSet(Short(pose) + i))
            Unpack(to + 16, 3, kPlaceUnit);
    }

    // Now the matrices: the first bone from the object's own place, all others from the bone that they hang on
    if (int32_t(Load32(bones + 48)) > 0)
    {
        const uint32_t world = frame.Address(64);
        Call(ctx, base, object_get_world_matrix, object, world);
        Call(ctx, base, matrix4x3_multiply_by_pose, world, poses, matrices);
        for (int32_t i = 1; i < int32_t(Load32(bones + 48)); ++i)
        {
            const uint32_t parent = uint32_t(Short(Load32(bones + 52) + uint32_t(i) * kNodeSize + 4));
            Call(ctx, base, matrix4x3_multiply_by_pose, matrices + parent * kMatrixSize, poses + uint32_t(i) * kPoseSize,
                 matrices + uint32_t(i) * kMatrixSize);
        }
    }
    Call(ctx, base, object_update_sphere_and_place, object);
    return 1;
})

// Tells the graphics chip the pictures and numbers of a material, for one way to draw it.
//   In:  r3 what is drawn; r4 the material {.., +44 its tag}, or 0; r5 which way to draw it; r6 (byte) 1: also if it was switched off;
//        r7 (byte) 1: its pictures, too
//   Out: r3 = 1 when that was done, 0 when the material isn't drawn in this way
// (name unconfirmed)
H3_REPLACE_INT(82171F30, material_set_pictures_and_numbers, {
    const uint32_t drawn = ctx.r3.u32, material = ctx.r4.u32, way = ctx.r5.u32, pictures = ctx.r7.u32;
    if ((Load8(kShaderObjectIsKnown) == 0 && !True(ctx.r6.u32)) || material == 0)
        return 0;
    const uint32_t tag = Load32(material + 44);
    if ((Load32(TagData(Load32(tag + 12)) + 32) & ShiftLeft(1, way)) == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1408);
    Call(ctx, base, material_set_game_values, material, way, 0u, pictures);
    if (int32_t(way) >= int32_t(Load32(tag + 56)))
        return 1;
    // Three lists for this way {6 bits how many, 10 bits the first one}: pictures, numbers for corners, numbers for points
    const uint32_t lists = Load32(tag + 72) + (Load16(Load32(tag + 60) + way * 2) & 0x3FF) * 6;
    const uint32_t cell = frame.Address(0);
    for (int32_t i = 0; i < int32_t(Load16(lists) >> 10); ++i)
    {
        // {+0 the chip's place for it, +2 which function moves it, +3 which picture}
        const uint32_t entry = Load32(tag + 84) + ((Load16(lists) & 0x3FF) + uint32_t(i)) * 4;
        const uint32_t function = Load32(tag + 96) + Load8(entry + 2) * 36, picture = Load32(tag + 20) + Load8(entry + 3) * 24;
        // A picture can have several images, like a film. Which one is it now?
        Call(ctx, base, material_number_get_value, drawn, function);
        ctx.f2.f64 = ToReal(Load32(TagData(Load32(picture + 12)) + 96));
        Call(ctx, base, function_interpolate_linear, function + 16);
        Call(ctx, base, game_fmod);
        ctx.f1.f64 = Single(ctx.f1.f64);
        Call(ctx, base, game_floor);
        Store32(cell, ToWhole(Single(Single(ctx.f1.f64) + Real(kHalf))));
        if (True(pictures))
        {
            const uint32_t edges = Load8(picture + 18), sideways = edges & 15;
            Call(ctx, base, device_set_texture_clamp, uint32_t(Load16(entry)), sideways, edges >> 4, sideways);
            Call(ctx, base, texture_set_edge_mode, uint32_t(Load16(entry)), uint32_t(Load8(picture + 19)));
        }
        const uint32_t sampler = Load16(entry), image = Load32(cell), device = Load32(kDevice);
        Store32(kChosenPictures + sampler * 4, kNone);
        Call(ctx, base, device_set_bitmap, device, 0u, uint32_t(Load16(entry)), Load32(picture + 12), image);
    }
    if ((Load16(lists + 2) >> 10) == 0 && (Load16(lists + 4) >> 10) == 0)
        return 1;

    // The numbers: work out all of them, then copy each to its row
    const uint32_t from = frame.Address(16), values = frame.Address(272);  // {(short) which value, (short) which row}
    Store16(cell, 0);
    Call(ctx, base, memory_copy, values, Load32(tag + 32), Load32(tag + 28) * 16);
    const auto SetRows = [&](uint32_t list, uint32_t first, uint32_t changedAt) {
        Call(ctx, base, material_update_changing_numbers, drawn, values, from, cell, list, tag + 80, tag + 92);
        const int32_t count = Short(cell);
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t pair = from + uint32_t(i) * 4;
            SetRow(first, changedAt, uint32_t(Short(pair + 2)), values + uint32_t(Short(pair)) * 16);
        }
    };
    SetRows(lists + 2, kCornerRows, 0);
    SetRows(lists + 4, kPointRows, 8);
    return 1;
})

// Makes the shapes of a particle system (corners, and in which order they are connected) for the graphics chip, if there is room.
//   In:  r3 the system's part {.., +8 its system, .., +16 and +20 where both go in the stores, +24 and +26 (short) how many, +28 bits};
//        r4 which player's share of the stores; r5 what to draw {16 entries of 96 bytes, +1536 how many}
//   Out: r3 = 1 when they were made, or when there is nothing to make
// (name unconfirmed)
H3_REPLACE_INT(822321C0, particle_part_make_shapes, {
    constexpr uint32_t kCompare = 0x822319C8;
    constexpr uint32_t kGroupSize = 44, kEntrySize = 96, kCornerSize = 32;
    const uint32_t part = ctx.r3.u32, player = ctx.r4.u32, entries = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 47920);
    // The big list of everything that is drawn: +38912 four counts, +40980 itself, +40984 the function that sorts it
    const uint32_t groups = frame.Address(0), list = frame.Address(704);
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(list + 38912 + i, 0);
    Store32(list + 40980, list);
    Store32(list + 40984, kCompare);
    uint32_t isDone = 1;
    const auto Count = [&] { return int32_t(Load32(entries + 1536)); };
    for (int32_t i = 0; i < Count(); ++i)
    {
        const uint32_t group = groups + uint32_t(i) * kGroupSize, entry = entries + uint32_t(i) * kEntrySize;
        Store32(group + 4, entry);
        const uint32_t isOnlyOne = Count() == 1 ? 1 : 0;
        if (!True(Call(ctx, base, mark_piece_lay_on_surface, part, list, group, isOnlyOne)))
        {
            isDone = 0;
            break;
        }
        Call(ctx, base, draw_group_make_bundles, list, group);
    }
    if (isDone == 0 || (Load32(part + 28) & 2) != 0)
        return isDone;

    // How many corners are there, and how many numbers for their order?
    const uint32_t corners = Load32(list + 38920) & 0xFFFF, order = Load32(list + 38924) & 0xFFFF;
    Store16(part + 24, corners);
    Store16(part + 26, order);
    if (corners == 0 || order == 0)
        return 0;
    const auto UsesSecond = [&] { return Load32(TlsElement(ctx, tls::kDecalSystems, Load32(part + 8), 80) + 12) & 1; };
    const uint32_t second = UsesSecond(), used = TlsSlot(ctx, tls::kDecalCounts);
    if (second == 0)
    {
        // Each player may only fill a part of the first store
        const uint32_t limits = Load32(Load32(kEffectLimits) + 4), share = (player & 0xFF) * 16 + 12;
        if (Load32(used + 8) + corners > Load32(Load32(limits + 312) + share) ||
            Load32(used + 12) + order > Load32(Load32(limits + 332) + share))
            return 0;
    }
    // Get room in the stores
    const uint32_t cornersAt = Call(ctx, base, particle_vertex_buffer_get, part);
    const uint32_t cornerBlock = Call(ctx, base, page_store_allocate, Load32(cornersAt + 16), kNone, corners * kCornerSize, 0u);
    const uint32_t orderCount = Load16(part + 26);
    Store32(part + 16, cornerBlock);
    const uint32_t orderAt = Call(ctx, base, particle_state_buffer_get, part);
    const uint32_t orderBlock = Call(ctx, base, page_store_allocate, Load32(orderAt + 16), kNone, orderCount * 2, 0u);
    Store32(part + 20, orderBlock);
    const uint32_t counts = used + second * 16;
    if (Load32(part + 16) != kNone)
        Store32(counts + 8, Load32(counts + 8) + Load16(part + 24));
    if (Load32(part + 20) != kNone)
        Store32(counts + 12, Load32(counts + 12) + Load16(part + 26));
    // No room for one of them: the system isn't drawn this time
    if (Load32(part + 16) == kNone || Load32(part + 20) == kNone)
        return 0;

    // Where both are in memory
    const uint32_t back = UsesSecond() != 0 ? 48 : 0;
    const auto PlaceOf = [&](uint32_t stores, uint32_t block, uint32_t mask) {
        const uint32_t memory = Load32(stores - back + 20), store = Load32(stores - back + 16);
        const uint32_t row = Load32(Load32(store + 112) + 68) + (block & 0xFFFF) * 24;
        return (ShiftLeft(Load32(row + 8), Load32(store + 60)) & mask) + memory;
    };
    const uint32_t cornersTo = PlaceOf(kDecalCornersSecond, Load32(part + 16), ~31u);
    const uint32_t orderTo = PlaceOf(kDecalOrder, Load32(part + 20), ~1u);
    for (int32_t i = 0; i < Count(); ++i)
        if (const uint32_t group = groups + uint32_t(i) * kGroupSize; Load32(group + 32) != 0)
            Call(ctx, base, mark_piece_write_corners, part, cornersTo, orderTo, list, group);
    return isDone;
})

// Moves an antenna, such as the one of a warthog: two pieces, of which the second swings behind the first.
//   In:  r3 the antenna {.., +4 (byte) 1: not to move, .., +28 and +56 its two joints {place, +12 speed, +24 (short) for how many ticks},
//        +84 when it was moved, +88 which way it points at its foot}; r4 its tag {.., +32 how it falls, +36 how stiff, .., +60 how long a
//        piece is}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82367740, antenna_update, {
    constexpr uint32_t kTicksPerSecond = 0x82058B50, kMoveFirst = 0x82035544, kMoveSecond = 0x827C6058;
    constexpr uint32_t kUp = 0x8203AAE4, kLeft = 0x8203AAD8;
    const uint32_t antenna = ctx.r3.u32, tag = ctx.r4.u32;
    const uint32_t state = TlsSlot(ctx, tls::kGameGlobals);
    const bool isRunning = state != 0 && Load8(state + 63520) != 0 && Load8(state) == 0 && Load8(state + 1) != 0;
    const bool isNewTick = isRunning && int32_t(Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12)) > int32_t(Load32(antenna + 84));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    const uint32_t where = frame.Address(32), joint = frame.Address(40), way = frame.Address(56), axis = frame.Address(72);
    // `before` has the direction at the foot at first, and then the place of the joint before
    const uint32_t piece = frame.Address(88), before = frame.Address(104), ahead = frame.Address(120);

    // Where is its foot, and which way does it point there?
    uint32_t result = Call(ctx, base, marked_place_follow, antenna, tag, where, piece, before);
    Copy(antenna + 88, before, 12);
    if (Load8(antenna + 4) != 0 || !isNewTick)
        return result;
    double aheadX = Real(ahead), aheadY = Real(ahead + 4), aheadZ = Real(ahead + 8);
    const double zero = Real(kZero), one = Real(kOne);
    Store32(antenna + 84, Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    for (uint32_t i = 0; i < 2; ++i)
    {
        const double stiff = Real(tag + 36);
        const uint32_t to = antenna + (i + 1) * 28;  // {place, +12 speed, +24 ticks}
        Store16(to + 24, uint32_t(Load16(to + 24)) + 1);
        if (i == 0)
        {
            // The first joint is where the vehicle's model says
            Copy(way, before, 12);
            Copy(joint, piece, 12);
        }
        else
        {
            // The second one falls and flies freely ...
            Copy(joint, to, 12);
            if (const uint32_t fall = Load32(tag + 32); fall != kNone)
            {
                Store32(frame.Address(4), 0);  // the ninth value
                ctx.f1.f64 = Real(kMoveFirst);
                ctx.f2.f64 = Real(kMoveSecond);
                Call(ctx, base, small_thing_move, 0u, TagData(fall), where, kNone, joint, to + 12);
            }
            // ... but stays at the right distance from the first, and is pulled to where the first one points
            const double fromX = Single(Real(joint) - Real(before)), fromY = Single(Real(joint + 4) - Real(before + 4));
            const double fromZ = Single(Real(joint + 8) - Real(before + 8)), loose = Single(one - stiff);
            double square = Single(fromY * fromY);
            square = Single(fromZ * fromZ + square);
            square = Single(fromX * fromX + square);
            const double scale = Single(Real(tag + 60) / Single(std::sqrt(square)));
            const auto Mix = [&](uint32_t at, double from, double toAhead) {
                const double mixed = Single(loose * Single(scale * from + Real(before + at)) + Single(toAhead * stiff));
                StoreFloat(joint + at, mixed);
                StoreFloat(way + at, Single(mixed - Real(before + at)));
            };
            Mix(0, fromX, aheadX);
            Mix(4, fromY, aheadY);
            Mix(8, fromZ, aheadZ);
        }

        // Turn "up" towards this piece: around the axis that is at right angles to both. That gives where the next piece should be
        const double x = Real(way), y = Real(way + 4), z = Real(way + 8);
        StoreFloat(axis + 8, Single(y * zero - Single(x * zero)));
        Copy(ahead, kUp, 12);
        StoreFloat(axis, Single(Single(z * zero) - y));
        StoreFloat(axis + 4, Single(x - Single(z * zero)));
        Call(ctx, base, vector3d_normalize, axis);
        if (ctx.f1.f64 == zero)
            Copy(axis, kLeft, 12);
        const double length = Real(tag + 60);
        StoreFloat(piece + 8, length);
        StoreFloat(piece, Single(length * zero));
        StoreFloat(piece + 4, Single(length * zero));
        Call(ctx, base, vector3d_angle_between_any, ahead, way);
        const double angle = ctx.f1.f64;
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        result = Call(ctx, base, vector3d_rotate_about_axis, piece, axis);

        aheadX = Single(Real(piece) + Real(joint));
        aheadY = Single(Real(piece + 4) + Real(joint + 4));
        aheadZ = Single(Real(piece + 8) + Real(joint + 8));
        for (uint32_t at = 0; at < 12; at += 4)
            StoreFloat(to + 12 + at, Single(Single(Real(joint + at) - Real(to + at)) * Real(kTicksPerSecond)));
        Copy(before, joint, 12);
        Copy(to, joint, 12);
    }
    return result;
})

// Works out how large one of the smaller copies of a texture is (each has half the size of the one before), and how much memory it needs.
//   In:  r3 the texture's description for the chip {.., +28 the highest bit: in tiles, then how many blocks of 32 points in a row,
//        +32 the kind of its points, .., +40 the highest bit: it has a border, +44, +48 bits 9 and 10: a line, flat, with depth or a cube};
//        r4 which copy, 0 = the full size; r5, r6, r7 where to put how wide, high and deep it is; r8 bytes in a row; r9 bytes in all
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82160E98, texture_get_level_size, {
    constexpr uint32_t kBits = 0x82001EE9;                      // for each kind of points {how many bits, .}
    constexpr uint32_t kFlat = 1, kWithDepth = 2;               // shapes
    constexpr uint32_t kPacked = 0x800;                         // all copies of 16 points and less share one block
    constexpr uint32_t kUsesRow = 4, kRow = 3, kRowToo = 20;  // kinds of the description
    const uint32_t texture = ctx.r3.u32, widthTo = ctx.r5.u32, heightTo = ctx.r6.u32, depthTo = ctx.r7.u32, rowTo = ctx.r8.u32,
                   allTo = ctx.r9.u32;
    uint32_t level = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t highAt = frame.Address(0), deepAt = frame.Address(4), wideAt = frame.Address(8), cell = frame.Address(12);
    const uint32_t points = Load32(texture + 32) & 63, bits = Load8(kBits + points * 2);
    const uint32_t kind = Call(ctx, base, resource_get_kind, texture);
    const uint32_t border = Load32(texture + 40) >> 31, both = border * 2;
    // (The game gives the places for wide, high and deep in this order here)
    uint32_t result = Call(ctx, base, texture_get_dimensions, texture, wideAt, deepAt, cell);
    uint32_t width = Load32(wideAt), height = Load32(deepAt), depth = Load32(cell);
    const uint32_t shape = Load32(texture + 48) >> 9 & 3, isTiled = Load32(texture + 28) >> 31;
    const auto StoreSizes = [&](uint32_t wide, uint32_t high, uint32_t deep) {
        Store32(wideAt, wide);
        Store32(highAt, high);
        Store32(deepAt, deep);
    };
    // Rounds all three up, as the chip needs whole blocks
    const auto Align = [&] { result = Call(ctx, base, texture_align_dimensions, wideAt, highAt, deepAt, bits, points, shape, isTiled); };
    const uint32_t rowBytes = ((Load32(texture + 28) >> 22 & 0x1FF) * bits << 2) & 0x1FFFFFFC;

    uint32_t row;
    if (kind == kUsesRow)
    {
        StoreSizes(width, height, depth);
        row = rowBytes;
        Align();
    }
    else
    {
        const bool isPacked = (Load32(texture + 48) & kPacked) != 0;
        // Smaller copies are made from the next power of 2. (With the exponent of it)
        const auto Exponent = [&](uint32_t size) { return border - uint32_t(std::countl_zero(size - both - 1)) + 32; };
        const uint32_t wide = ShiftLeft(1, Exponent(width)), high = ShiftLeft(1, Exponent(height));
        const uint32_t deep = shape == kWithDepth ? ShiftLeft(1, Exponent(depth)) : 1;
        StoreSizes(wide, high, deep);
        if (level == 0)
        {
            if (!((wide <= 16 || high <= 16) && isPacked))
                StoreSizes(width, height, depth);
            Align();
            if (isTiled == 0 && (Load32(texture + 32) & 0x400) == 0 && !isPacked && shape == kFlat &&
                (Load32(texture + 44) & 0x3C0) == 0 && border == 0)
            {
                // Without tiles and smaller copies the last rows needn't be filled up
                result = Call(ctx, base, format_get_element_sizes, points, wideAt, cell);
                const uint32_t block = Load32(cell);
                Store32(highAt, (block + height - 1) & ~(block - 1));
            }
            row = rowBytes;
        }
        else
        {
            const auto Smaller = [&](uint32_t size) { return std::max(ShiftRight(size, level), 1u); };
            const uint32_t fullWidth = width, fullHeight = height;
            width = Smaller(width - both) + both;
            height = Smaller(height - both) + both;
            depth = shape == kWithDepth ? Smaller(depth - both) + both : 1;
            if (isPacked)
            {
                // The first copy that shares its block: the one whose shorter side has 16 points
                const int32_t shorter = std::min(int32_t(Exponent(fullWidth)), int32_t(Exponent(fullHeight)));
                level = std::min(level, uint32_t(std::max(shorter - 4, 0)));
            }
            StoreSizes(Smaller(wide), Smaller(high), Smaller(deep));
            Align();
            row = Load32(wideAt) * bits >> 3;
        }
    }
    const uint32_t all = row * Load32(highAt);
    Store32(widthTo, width);
    Store32(heightTo, height);
    Store32(depthTo, depth);
    Store32(rowTo, row);
    Store32(allTo, all);
    // Everything but simple textures (and those with depth) fills whole pages of 4 KB
    const bool isSimple = ((Load32(texture + 28) & 0x80000000) == 0 && level <= 1 && (kind == kRow || kind == kRowToo)) ||
                          (Load32(texture + 48) & 0x600) == 0x400;
    if (!isSimple)
        Store32(allTo, (all + 4095) & ~4095u);
    return result;
})

// Draws a widget of the player's display that is a picture, such as a weapon's sight or a team's emblem.
//   In:  r3 which player; r4 the widget {.., +4 .., +16 its entry in the tag {.., +20 how many, +24 its placement, .., +60 (short) bits}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8249C320, chud_picture_widget_draw, {
    // Bits of the entry: mirrored to the left, and up; with the scope's picture; an emblem of one of four players; its size changes, too
    constexpr uint32_t kAlsoLeft = 1, kAlsoUp = 2, kWithScreen = 8, kEmblems = 0x3C0, kFirstEmblem = 0x40, kScales = 0x400;
    constexpr uint32_t kPlayerSize = 10368, kEmblemsAt = 3848 + 1732;
    const uint32_t player = ctx.r3.u32, widget = ctx.r4.u32;
    uint32_t entry = Load32(widget + 16);
    const uint32_t placement = Load32(entry + 24);
    // Nothing to draw, or the widget is hidden
    if (Load32(entry + 20) == 0 || placement == 0 || (Load8(Load32(widget + 4) + 5) & 1) != 0)
        return player;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6576);
    const uint32_t second = frame.Address(0), first = frame.Address(4), ignored = frame.Address(8);  // textures
    const uint32_t matrix = frame.Address(16), state = frame.Address(80), piece = frame.Address(240);
    Store32(piece + 44, kNone);
    uint32_t result = Call(ctx, base, chud_widget_prepare_render_data, widget, state);
    if (!True(result))
        return result;
    // Where it is on the screen, which picture it shows, and how its animations change both
    Call(ctx, base, display_get_anchor_matrix, player, widget, uint32_t(Load16(placement)), matrix);
    result = Call(ctx, base, chud_bitmap_widget_prepare, widget, piece);
    if (!True(result))
        return result;
    entry = Load32(widget + 16);
    Call(ctx, base, chud_piece_animate, widget, matrix, piece, state);
    // Its size also follows the animation
    if ((Load16(entry + 60) & kScales) != 0)
        StoreFloat(state + 132, Single(Real(state + 132) * Real(state + 20)));
    result = Call(ctx, base, visor_part_prepare, state, 0u);
    if (!True(result))
        return result;

    const uint32_t flags = Load16(entry + 60);
    const auto SetTexture = [&](uint32_t sampler, uint32_t cell, uint32_t filter) {
        Call(ctx, base, device_choose_texture, sampler, cell);
        result = Call(ctx, base, device_set_texture_clamp, sampler, 1u, 1u, 1u);
        SetFilter(ctx, base, sampler, filter);
    };
    bool draws = true;
    if ((flags & kWithScreen) != 0)
    {
        // The game's picture itself goes in as the second texture
        const uint32_t target = Load32(kScreenTexture);
        const uint32_t row = target == kNone ? 0 : Load32(Load32(kViewTextureList) + 68) + (target & 0xFFFF) * 40;
        draws = row != 0;
        // Draw it, mirrored if the tag says so
        if (draws)
        {
            Store32(second, Load32(row + 12));
            SetTexture(1, second, 1);
        }
    }
    const uint32_t display = (flags & kEmblems) != 0 ? Load32(kDisplaySettings) : 0;
    if (display != 0 && Load32(display + 72) != kNone)
    {
        // An emblem {+0 its back, +1 its front, .. colors}: two textures. When several bits are set, the last one counts
        uint32_t emblem = 0;
        for (uint32_t i = 0; i < 4; ++i)
            if ((Load16(entry + 60) & kFirstEmblem << i) != 0)
                emblem = TlsSlot(ctx, tls::kChudUserData) + player * kPlayerSize + kEmblemsAt + i * 8;
        const auto Prepare = [&] {
            if (emblem == 0)
                return false;
            const uint32_t pictures = Load32(display + 72), front = Load8(emblem + 1), back = Load8(emblem);
            Store32(first, kNone);
            Store32(second, kNone);
            const int32_t count = int32_t(Load32(TagData(pictures) + 96));
            const auto Which = [&](uint32_t number) { return count == 0 ? number : uint32_t(int32_t(number) % count); };
            result = Call(ctx, base, bitmap_get_image_texture, pictures, Which(front), first, ignored, 0u);
            if (!True(result))
                return false;
            result = Call(ctx, base, bitmap_get_image_texture, Load32(display + 72), Which(back), second, ignored, 0u);
            if (!True(result))
                return false;
            result = Call(ctx, base, packet_colors_set, emblem);
            return True(result);
        };
        draws = Prepare();
        if (draws)
        {
            SetTexture(0, first, 2);
            SetTexture(1, second, 2);
            Store32(piece + 44, kNone);
        }
    }
    if (draws)
        result = Call(ctx, base, visor_piece_draw, piece, matrix, flags & kAlsoLeft, (flags & kAlsoUp) != 0 ? 1u : 0u);
    if ((flags & kWithScreen) != 0)
    {
        Store32(second, kNone);
        result = Call(ctx, base, device_choose_texture, 1u, second);
    }
    return result;
})
