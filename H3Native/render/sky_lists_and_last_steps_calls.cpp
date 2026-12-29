// Drawing: the list of the player's own hands and weapons, the settings of a shader, lists of commands that were made before, corners in the order of
// a
// list, the bright glow around lights, the last steps of the picture, sorting what is see-through, and texts on the screen.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "render/device_changes.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(82082370, text_format_values);  // puts numbers and words into a text, as vsnprintf does
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(8212B7D0, vectors_are_perpendicular_units);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(82149590, object_get_light);
H3_GAME_FUNCTION(82149720, object_get_render_state);
H3_GAME_FUNCTION(8214C5C8, device_set_draw_area);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8215A908, object_render_state_quantize);
H3_GAME_FUNCTION(8215AD58, render_model_count_permutation_nodes);
H3_GAME_FUNCTION(8215ADD8, render_heap_allocate);
H3_GAME_FUNCTION(8215AE48, model_bones_for_drawing);
H3_GAME_FUNCTION(82165998, object_submit_lens_flares);
H3_GAME_FUNCTION(82167268, view_set_shape);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(8216CA48, shader_set_atmosphere);
H3_GAME_FUNCTION(8216DC58, device_set_low_precision_blend_all);
H3_GAME_FUNCTION(8216EC10, picture_clear);
H3_GAME_FUNCTION(8216FD28, rasterizer_set_alpha_to_coverage);
H3_GAME_FUNCTION(8216FF90, device_choose_bitmap);
H3_GAME_FUNCTION(821706B0, draw_entry_clear);
H3_GAME_FUNCTION(82171F30, material_set_pictures_and_numbers);
H3_GAME_FUNCTION(82172570, device_run_list);
H3_GAME_FUNCTION(82174BF0, material_choose_drawn_picture);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(82179550, device_set_loop_constants);
H3_GAME_FUNCTION(8217BD18, screen_choose_colors);
H3_GAME_FUNCTION(8217C5B8, object_get_known_light);
H3_GAME_FUNCTION(8217C6B0, projected_light_describe);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(82180130, see_through_list_sort);
H3_GAME_FUNCTION(82180618, shader_constants_reset_fog);
H3_GAME_FUNCTION(82184910, device_forget_choices);
H3_GAME_FUNCTION(821849E8, shader_set_color_matrix);
H3_GAME_FUNCTION(82185600, screen_combine_pictures);
H3_GAME_FUNCTION(82185D90, screen_step_draw);
H3_GAME_FUNCTION(82186130, picture_finish_with_all_effects);
H3_GAME_FUNCTION(8218CB60, screen_mark_find_place);
H3_GAME_FUNCTION(8218CF40, display_part_color);
H3_GAME_FUNCTION(8218D280, display_part_second_color);
H3_GAME_FUNCTION(8218FBB0, picture_draw_with_shader);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(82205AF8, vector3d_is_finite);
H3_GAME_FUNCTION(8244A788, length_across_ground);
H3_GAME_FUNCTION(82456368, picture_blur);
H3_GAME_FUNCTION(82456778, picture_make_glow);
H3_GAME_FUNCTION(8245D798, object_tree_get_extents);
H3_GAME_FUNCTION(8245D8D8, box_is_in_view);
H3_GAME_FUNCTION(82463558, box_side_of_plane);
H3_GAME_FUNCTION(8249B908, axes_from_planar_offset);
H3_GAME_FUNCTION(8249CEC8, visor_part_prepare);
H3_GAME_FUNCTION(8249DE08, interface_text_measure);
H3_GAME_FUNCTION(8249ED78, visor_piece_draw);
H3_GAME_FUNCTION(8249F130, pixel32_to_real_rgba_color);
H3_GAME_FUNCTION(8249F1B8, chud_draw_state_initialize);
H3_GAME_FUNCTION(824A0668, navpoint_picture_prepare);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
PPC_EXTERN_FUNC(sub_825A3C80);
PPC_EXTERN_FUNC(sub_825AA768);
PPC_EXTERN_FUNC(sub_825AA870);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::render;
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
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;


    // The usual pictures (white, black, noise, ..), or 0
    uint32_t UsualPictures()
    {
        const uint32_t tag = Load32(Load32(kGameGlobalsTag) + 1272);
        return tag == kNone ? 0 : TagData(tag);
    }

    // Four numbers for a shader. The device keeps them and marks them as changed
    void SetRow(uint32_t offset, uint64_t changed, double a, double b, double c, double d)
    {
        const uint32_t device = Load32(kDevice);
        const double row[] = {a, b, c, d};
        for (uint32_t i = 0; i < 4; ++i)
            StoreFloat(device + offset + i * 4, row[i]);
        Store64(device + 8, Load64(device + 8) | changed);
    }
    constexpr uint64_t kRows60 = uint64_t(1) << 63, kRows64 = uint64_t(1) << 62;  // which rows have changed: four for each bit

}

// Puts what players see of themselves (up to two weapons, the hands and the body) on the lists of what is drawn. first_person_get_models
// has collected these models.
//   In:  r3 the view; r4 the player's character, whose light they get
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821702A8, first_person_models_add, {
    // {the player's character, +4 how many, +8 for each one {its model, +4 the object, .., +12 where its bones are, ..}}
    constexpr uint32_t kModelSize = 3340;
    constexpr uint32_t kListed = kRenderObjects + 12296, kListedSize = 88;
    constexpr uint32_t kBeginsSize = 18;
    constexpr uint32_t kBoneSize = 48, kBonesHead = 68, kLightSize = 536;
    constexpr uint32_t kFarAway = 0x82000994;  // 10000
    const uint32_t view = ctx.r3.u32, lit = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t found = Call(ctx, base, object_try_and_get_and_verify_type, Load32(kFirstPersonModels), kNone);
    // Does the character still exist, and is there anything to see?
    if (found == 0 || int32_t(Load32(kFirstPersonModels + 4)) <= 0)
        return found;
    // They are one group. If not all of them fit on the lists, take everything back
    const uint32_t groupsAt = kRenderObjects + 2, listedAt = kRenderObjects + 12294, listedBefore = Load16(listedAt), number = Load16(groupsAt);
    bool fits = number < Load16(kRenderObjects);
    if (fits)
    {
        Store16(groupsAt, number + 1);
        const uint32_t group = kRenderObjects + 4 + number * 16;
        Store16(group + 2, kNone);
        Store16(group, Load16(group) | 15);
        const double distance = Real(kFarAway);
        uint32_t added = 0;
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kFirstPersonModels + 4)); ++i)
        {
            const uint32_t seen = kFirstPersonModels + 8 + i * kModelSize, model = TagData(Load32(seen));
            // Glowing lights: for all but the last one
            const auto IsLast = [&] { return int32_t(i) >= int32_t(Load32(kFirstPersonModels + 4) - 1); };
            if (!IsLast())
                Call(ctx, base, object_submit_lens_flares, view, Load32(seen + 4));
            // (nothing to draw in this model)
            if (int32_t(Load32(model + 104)) <= 0)
                continue;
            uint32_t place = kNone;
            if (const uint32_t next = Load16(listedAt); next < Load16(kRenderObjects + 12292))
            {
                Store16(listedAt, next + 1);
                place = next;
            }
            const uint32_t out = kListed + place * kListedSize, flagsAt = out + 84, data = Data(ctx, Load32(seen + 4));
            const uint32_t modelTag = Load32(TagData(Load32(data)) + 64);
            const bool isSpecial = modelTag != kNone && (Load32(TagData(modelTag) + 232) & 2) != 0;
            Call(ctx, base, draw_entry_clear, out);
            const uint32_t object = Load32(seen + 4), tag = Load32(seen);
            // Fill in its entry: the object, the model, and bits for how it is drawn
            Store32(out + 76, object);
            Store32(out + 4, tag);
            Store32(out, Load32(model + 12));
            const auto SetFlag = [&](uint32_t bit, bool isSet) { Store8(flagsAt, (Load8(flagsAt) & ~bit) | (isSet ? bit : 0)); };
            SetFlag(1, true);
            SetFlag(2, Load32(data + 232) != kNone);
            SetFlag(4, isSpecial);
            SetFlag(8, false);
            SetFlag(16, true);
            SetFlag(32, !IsLast());
            // Always the first version of each part
            for (uint32_t j = 0; int32_t(j) < int32_t(Load32(model + 12)); ++j)
                Store8(out + 13 + j, Load16(Load32(Load32(model + 16) + j * 16 + 8) + 4));
            const uint32_t detail = uint32_t(Short(out + 62));
            // Work out where its bones are, in memory of this picture
            const uint32_t bones = Call(ctx, base, render_model_count_permutation_nodes, tag, detail, out + 13) & 0xFF;
            Store8(out + 12, bones);
            const uint32_t memory = Call(ctx, base, render_heap_allocate, 0u, 1u, bones != 0 ? bones * kBoneSize + kBonesHead : 0);
            Store32(out + 8, memory);
            if (memory == kNone)
                fits = false;
            else
            {
                const uint32_t to = (memory & 0x80000000) != 0 ? 0 : kRenderHeap + 12 + (memory & 0x0FFFFFFF);
                Call(ctx, base, model_bones_for_drawing, object, tag, seen + 12, out + 13, detail, 1u, uint32_t(Load8(out + 12)), to);
            }
            // Its light is kept, if there is a place for it
            const uint32_t link = Call(ctx, base, object_get_render_state, Load32(seen + 4));
            Store32(out + 72, link == kNone ? 0 : TlsElement(ctx, tls::kObjectRenderStates, link, 1228) + 568);
            if (Load32(out + 72) != 0)
            {
                ctx.f1.f64 = distance;
                const uint32_t light = Call(ctx, base, object_get_light, lit);
                Call(ctx, base, memory_copy, Load32(out + 72) + 16, light, kLightSize);
                if (Load32(out + 72) != 0)
                    Call(ctx, base, object_render_state_quantize, Load32(out + 76), out);
            }
            ++added;
        }
        // How many the group has
        Store16(group + 8, added);
        for (uint32_t i = 10; i < 13; ++i)
            Store8(group + i, 255);
        Store32(group + 4, Load16(kRenderListBegins + 2 + Load32(kRenderListLevel) * kBeginsSize));
    }
    if (!fits)
    {
        Store16(groupsAt, number);
        Store16(listedAt, listedBefore);
    }
    return ctx.r3.u32;
})

// Gets everything ready for drawing with one material, and then lets the chip take a list of commands that was made before.
//   In:  r4 the list {.., +8 its commands, +12 bits: 0 to 7 how many rows of numbers, 8 to 20 the first of them, 21 and 22 what else};
//        r5 the mesh; r6 the material {.., +44 how it is made, +52 bits, +56 a color}; r7 the object {.., +44 bits, +47 which kind of
//        light}; r8 what to draw: 8 the light itself
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82171968, material_draw_list, {
    constexpr uint32_t kRows = kShaderRecords + 0x1B000, kRowPlaces = kShaderRecords + 0x2B000, kSimpleLight = kShaderRecords + 0x47028;
    constexpr uint32_t kLightKinds = 0x8204AEE0;
    constexpr uint32_t kUsualVertices = 0x8273A160;
    constexpr uint32_t kLight = 8, kUsual = 0xFFFFFFFE;
    const uint32_t list = ctx.r4.u32, mesh = ctx.r5.u32, material = ctx.r6.u32, object = ctx.r7.u32, what = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    uint32_t way = what;
    // The light itself is drawn differently for each kind of light
    if (what == kLight)
    {
        if ((Load8(object + 44) & 1) == 0)
            way = Load8(kSimpleLight) != 0 ? 5 : Load32(kLightKinds + Load8(object + 47) * 4);
        else
            way = 14;
    }
    const uint32_t making = Load32(material + 44);
    if (way != 1)
    {
        // The color of the light
        const uint32_t bits = Load16(material + 52);
        if ((bits & 2) == 0)
        {
            if ((bits & 1) == 0)
            {
                if (Load32(kAirNow) != kUsual)
                {
                    Store32(kAirNow, kUsual);
                    Call(ctx, base, shader_set_atmosphere, kAirSettings, 1u, 1u);
                }
            }
            else
                Call(ctx, base, shader_constants_reset_fog);
        }
        else
            Call(ctx, base, screen_choose_colors, Load32(material + 56));
    }
    if ((Load32(list + 12) & 0x00200000) != 0)
        Call(ctx, base, material_set_pictures_and_numbers, mesh, material, way, 0u, 1u);

    // Rows of numbers that the list needs. Places from 256 on are for the pixel shader, the others for the vertex shader
    for (uint32_t i = 0; i < (Load32(list + 12) & 0xFF); ++i)
    {
        const uint32_t row = (Load32(list + 12) >> 8 & 0x1FFF) + i, place = Load32(kRowPlaces + row * 4);
        const bool isPixel = int32_t(place) >= 256;
        // Copy the row into the device, and note that these four rows have changed
        const uint32_t number = isPixel ? place - 256 : place, device = Load32(kDevice), group = device + (isPixel ? 8 : 0);
        for (uint32_t j = 0; j < 16; j += 4)
            StoreFloat(device + (isPixel ? 6016 : 1920) + number * 16 + j, Real(kRows + row * 16 + j));
        const uint32_t bit = number >> 2 & 127;
        Store64(group, Load64(group) | (bit > 63 ? 0 : uint64_t(1) << 63 >> bit));
    }

    // How the material is made says which textures and switches this way of drawing needs: {.., +40 for each way its row, .., +52 the rows
    // {.., 16 bits each: the lowest 10 the first of its things, the rest how many}, .., +64 the things, 4 bytes each}
    const auto Way = [&](uint32_t recipe) { return Load32(recipe + 52) + (Load16(Load32(recipe + 40) + what * 2) & 1023) * 28; };
    const auto Count = [](uint32_t at) { return uint32_t(Load16(at)) >> 10; };
    if ((Load32(list + 12) & 0x00400000) != 0)
    {
        const uint32_t recipe = TagData(Load32(making + 12)), textures = Load32(making + 20), things = Load32(recipe + 64);
        // The textures
        const uint32_t row = Way(recipe), texture = frame.Address(0), picture = frame.Address(8);
        for (uint32_t i = 0; i < Count(row); ++i)
        {
            const uint32_t thing = things + ((Load16(row) & 1023) + i) * 4, used = textures + Load8(thing + 2) * 24;
            const uint32_t kind = Load8(used + 20);
            if (kind == 0)
                continue;
            // From 20 on they are for the vertex shader
            const uint32_t slot = Load16(thing) + ((Load8(thing + 3) & 1) != 0 ? 20 : 0);
            Store32(kChosenPictures + slot * 4, kNone);
            // Some are made while the game runs, such as the picture so far
            if (True(Call(ctx, base, material_choose_drawn_picture, 0u, slot, uint32_t(Load8(used + 20)))))
                continue;
            if (const uint32_t bitmap = Load32(used + 12); bitmap != kNone)
            {
                const int32_t wanted = Load16(used + 16), last = int32_t(Load32(TagData(bitmap) + 96) - 1);
                Call(ctx, base, device_choose_bitmap, slot, bitmap, uint32_t(std::min(wanted, last)));
            }
            else
            {
                const uint32_t usual = Load32(UsualPictures() + 4);
                Store32(texture, kNone);
                Call(ctx, base, bitmap_get_image_texture, Load32(usual + 16), 0u, texture, picture, 0u);
                Call(ctx, base, device_choose_texture, slot, texture);
            }
        }
    }
    const uint32_t recipe = TagData(Load32(making + 12)), switches = Load32(making + 52), numbers = Load32(making + 44);
    // The switches of the shader (true or false)
    const uint32_t things = Load32(recipe + 64), row = Way(recipe), isOn = frame.Address(4), loop = frame.Address(16);
    for (uint32_t i = 0; i < Count(row + 12); ++i)
    {
        const uint32_t thing = things + ((Load16(row + 12) & 1023) + i) * 4;
        Store32(isOn, (ShiftBit(Load8(thing + 2)) & switches) != 0 ? 1 : 0);
        Call(ctx, base, device_set_bool_constants, Load32(kDevice), uint32_t(Load16(thing)), isOn, 1u);
    }
    for (uint32_t i = 0; i < Count(row + 10); ++i)
    {
        // How often the shader repeats something {how often, from, step, ..}
        const uint32_t thing = things + ((Load16(row + 10) & 1023) + i) * 4, repeats = Load32(numbers + Load8(thing + 2) * 4);
        Store32(loop + 4, 0);
        Store32(loop + 8, 1);
        Store32(loop + 12, 0);
        Store32(loop, repeats);
        Call(ctx, base, device_set_loop_constants, Load32(kDevice), uint32_t(Load16(thing)), loop, 1u);
    }

    // Holes in leaves and fences are made smoother by covering only a part of each point
    const bool isMeasured = (Load32(making + 108) & 2) != 0;
    if (isMeasured)
        Call(ctx, base, rasterizer_set_alpha_to_coverage, 1u);
    Call(ctx, base, device_run_list, Load32(kDevice), Load32(list + 8), 0x3FFFFFFFu);
    if (Load8(kRecordsCommands) == 0)
    {
        // The list has changed the chip's settings. What the game knows about them isn't true any more
        Store32(kStencilWay + 12, 13);
        Store32(kStencilWay + 8, 5);
        Store32(kStencilWay + 4, 8);
        Store32(kStencilWay, 17);
        Call(ctx, base, large_memset, kChosenPictures, 0u, 104u);
        Copy(kLastMaterial, kUsualVertices, 16);
    }
    else
        Store8(kMustForgetPictures, 1);
    if ((Load32(making + 108) & 2) != 0)
        Call(ctx, base, rasterizer_set_alpha_to_coverage, 0u);
    return ctx.r3.u32;
})

// Lets the graphics chip take a list of commands that was made before.
//   In:  r3 the device; r4 the list {when it was used last, .., +8 the same as a number, .., +24 five groups of bits: which settings it
//        needs from the device, +64 five: which it leaves alone, .., +108 what it does, +112 who waits for it, +116 its pieces, +120 a
//        note}; r5 which pieces of the picture it is for
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82172570, device_run_list, {
    constexpr uint32_t kCallPieces = 0xC0013F00, kSetArea = 0xC0006300, kSetVisible = 0xC0006100;  // commands
    constexpr uint32_t kNotesUse = 0x80, kIsTraced = 0x20;                                          // bits of the device
    constexpr uint32_t kIsCopied = 0x20, kChangesPieces = 0x40, kMayNote = 0x800;                   // bits of a list
    constexpr uint64_t kAreaBits = uint64_t(7) << 46;
    const uint32_t device = ctx.r3.u32, list = ctx.r4.u32, pieces = ctx.r5.u32, placeAt = device + 48;
    GuestFrame frame(ctx, base, 144);
    // Only what the list needs is sent now
    DeviceChanges changes = AllChanges(device);
    changes.vertexRows &= Load64(list + 24);
    changes.pixelRows &= Load64(list + 32);
    changes.settings &= Load64(list + 40);
    changes.textures &= Load64(list + 48);
    changes.rest &= Load64(list + 56);
    const uint32_t recorded = Load32(device + 13500);  // the list that is being made now, if there is one
    SendChanges(ctx, base, device, changes);

    uint32_t at = CommandPlace(ctx, base, device);
    const uint32_t bits = Load32(list + 108);
    const bool changesPieces = (bits & kChangesPieces) != 0;
    if (changesPieces && (Load8(device + 10940) & kNotesUse) == 0)
        at = PutWords(at, {kSetArea, pieces});
    uint32_t leftover = at, how = Load32(device + 12708), note = 0;
    const bool isNoted = NotesVisible(device) && (bits & kMayNote) != 0;
    if (isNoted)
    {
        how = 1;
        ctx.r3.u64 = device + 13232;
        note = TakeNote(ctx, base, device, at);
        leftover = ctx.r3.u32;
        at = PutWords(at, {kSetPieces, kAllPieces});
    }
    // Makes room for more commands, if there isn't enough
    const auto NextPlace = [&] {
        Store32(placeAt, at);
        const bool isFull = at > Load32(device + 56);
        at = CommandPlace(ctx, base, device);
        return isFull;
    };
    if ((bits & kIsCopied) == 0)
    {
        // Only tell the chip where they are {the next one, +4 how many, +8 for each one its length and place}
        uint32_t piece = Load32(list + 116);
        do
        {
            for (uint32_t i = 1;; ++i)
            {
                const uint32_t one = piece + i * 8;
                at = PutWords(at, {how | kCallPieces, Load32(one + 4), Load32(one) & 0x00FFFFFF});
                if (i == Load32(piece + 4))
                    break;
                NextPlace();
                leftover = at;
            }
            piece = Load32(piece);
            if (piece != 0)
            {
                NextPlace();
                leftover = at;
            }
        } while (piece != 0);
    }
    else
    {
        // Copy its pieces {the next one, +4 how long, +8 the commands}
        Store32(placeAt, at);
        if (at != Load32(device + 14912) - 4)
            Call(ctx, base, device_begin_command_part, device);
        uint32_t piece = Load32(list + 116);
        do
        {
            Call(ctx, base, sub_825A3C80, device, piece + 8, Load32(piece + 4));
            piece = Load32(piece);
        } while (piece != 0);
        leftover = ctx.r3.u32;
        at = Load32(placeAt);
        if (NextPlace())
            leftover = at;
    }
    if (isNoted)
        at = PutNoteEnd(at, note);
    if (changesPieces)
        at = PutWords(at, {kSetPieces, Load32(device + 12700), kSetVisible, Load32(device + 12704)});
    Store32(placeAt, at);

    // Note that the list is in use, because its memory must not be used for anything else before the chip is ready with it
    const uint32_t deviceBits = Load8(device + 10940);
    ctx.r3.u64 = leftover;
    if ((deviceBits & kNotesUse) == 0)
    {
        if (const uint32_t noteOfList = Load32(list + 120);
            noteOfList != 0 && (deviceBits & kIsTraced) != 0 && Load32(list + 8) != Load32(device + 10908))
        {
            constexpr uint32_t kLists = 13332;  // {.., +8 the next free place, +12 the end}
            uint32_t place = Load32(device + kLists + 8);
            if (place + 4 > Load32(device + kLists + 12))
                place = Call(ctx, base, sub_825A3B00, device + kLists);
            Store32(place, noteOfList);
            Store32(device + kLists + 8, place + 4);
        }
        const uint32_t now = Load32(device + 10908), waiting = Load32(list + 112);
        ctx.r3.u64 = now;
        Store32(list + 8, now);
        if (waiting != 0)
            Call(ctx, base, sub_825AA768, now, waiting, pieces);
    }
    else
    {
        // A list in a list
        const bool isInUse = (Load32(device + 10912) & Load32(list)) != 0;
        Store32(recorded + 108, Load32(recorded + 108) | kIsCopied | (bits & kChangesPieces));
        if (isInUse || Load32(list + 112) != 0)
        {
            uint32_t use = Load32(device + 13508);
            if (use >= Load32(device + 13512))
                use = Call(ctx, base, sub_825AA870, device);
            // The highest bit is whatever was on the stack, as in the original
            const uint32_t words = frame.Address(0);
            Store32(words + 4, kNone);
            Store32(words, (Load32(words) & 0x80000000) | list >> 2);
            Copy(use, words, 8);
            Store32(device + 13508, use + 8);
            ctx.r3.u64 = use;
        }
    }

    // What the list has changed must be sent again later
    const uint64_t kept = Load64(list + 96);
    if ((kept & kAreaBits) != kAreaBits)
    {
        // Two numbers with 15 bits in each word
        const auto Low = [](uint32_t word) { return uint32_t(int32_t(word << 17) >> 17); };
        const auto High = [](uint32_t word) { return uint32_t(int32_t(word << 1) >> 17); };
        const uint32_t corner = Load32(device + 10436), otherCorner = Load32(device + 10440);
        Call(ctx, base, device_set_draw_area, device, Low(corner), High(corner), Low(otherCorner), High(otherCorner));
    }
    Store64(device + 32, ~kept);
    for (uint32_t i = 0; i < 32; i += 8)
        Store64(device + i, ~Load64(list + 64 + i));
    return ctx.r3.u32;
})

// Lets the graphics chip draw corners in the order of a list of their numbers.
//   In:  r3 the device; r4 what the corners form; r5 is added to each number; r6 where in the list to begin; r7 how many
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82174DD8, device_draw_listed_vertices, {
    constexpr uint32_t kShapes = 0x82001D00;  // for each shape {corners of one piece, +4 how many the next piece shares with it}
    constexpr uint32_t kSetFirst = 8450, kDrawListed = 0xC0032201;  // commands
    constexpr uint32_t kMostAtOnce = 65535, kAreLarge = 0x800;      // the numbers have 32 bits instead of 16
    const uint32_t device = ctx.r3.u32, shape = ctx.r4.u32, added = ctx.r5.u32;
    uint32_t first = ctx.r6.u32, count = ctx.r7.u32;
    GuestFrame frame(ctx, base, 160);
    SendAllChanges(ctx, base, device);
    const uint32_t order = Load32(device + 12428);  // {bits, .., +24 where the list is}
    while (true)
    {
        // At most 65535 corners at once, as in device_draw_vertices
        uint32_t at = CommandPlace(ctx, base, device);
        const uint32_t leftover = NotesVisible(device) ? kWriteAddress : at + 4;
        at = PutWords(at, {kSetFirst, added});
        const uint32_t now = count > kMostAtOnce ? (kMostAtOnce / Load32(kShapes + shape * 8) & ~1u) * Load32(kShapes + shape * 8) : count;
        const uint32_t kind = Load32(order), numbers = Load32(order + 24), bytesInWord = kind << 1 & 0xC0000000;
        const bool areLarge = (kind & 0x80000000) != 0;
        const uint32_t place = numbers + first * (areLarge ? 4 : 2);
        const uint32_t size = (areLarge ? now * 2 & 0x00FFFFFF : now & 0x00FFFFFF) | bytesInWord;
        const uint32_t draw = now << 16 | (shape & 63) | (areLarge ? kAreLarge : 0);
        at = PutDrawCommand(ctx, base, device, at, {kDrawListed, SkipWord(device), draw, ChipPlace(place), size});
        Store32(device + 48, at);
        const uint32_t left = count - now;
        if (left == 0)
            return leftover;
        const uint32_t shared = Load32(kShapes + shape * 8 + 4);
        count = shared + left;
        first += now - shared;
    }
})

// Makes the glow around bright things again from a smaller picture, for one player's part of the screen: it finds the largest part with the
// shape of the display in the middle, and blurs that.
//   In:  r4 the player's part {top, left, bottom, right, 16 bits each}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82177218, glow_draw_part, {
    // 1.801, 1.799, 1.8, and 9 / 16 or so
    constexpr uint32_t kWider = 0x82058A38, kNarrower = 0x82058A34, kWideShare = 0x82024B48, kHighShare = 0x82058A30;
    constexpr uint32_t kWide = 0x82058A2C, kHigh = 0x82058A28, kHalfWide = 0x82058A24;        // 288, 160, 144
    constexpr uint32_t kToWide = 0x82058A20, kToHigh = 0x82058A1C;                            // 1/320, 1/192
    constexpr uint32_t kThreshold = 0x82033574, kRange = 0x820336F0;                          // 500, 1000
    constexpr uint32_t kBlock = 32;  // the chip copies pictures in blocks of 32 points
    if ((Load32(kDrawListBits) & 1) == 0)
        return ctx.r3.u32;
    const uint32_t part = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t box = frame.Address(24), borders = frame.Address(96), view = Load32(kViewNow);
    const double half = Real(kHalf);
    const int32_t wide = Short(part + 6) - Short(part + 2), high = Short(part + 4) - Short(part);
    const double shape = Single(Single(double(wide)) / Single(double(high)));
    const auto ViewNumber = [&](uint32_t offset) { return Single(double(Short(view + offset))); };
    const auto Whole32 = [](double value) { return int32_t(ppc::Fctiwz(value)); };
    // Half as large, around the middle of the view
    const double middleX = Single(Single(Single(double(Short(view + 66) - Short(view + 62))) * half + ViewNumber(62)) - ViewNumber(54));
    const double middleY = Single(Single(Single(double(Short(view + 64) - Short(view + 60))) * half + ViewNumber(60)) - ViewNumber(52));
    const double quarterWide = Single(double(wide / 4)), quarterHigh = Single(double(high / 4));
    int16_t left = int16_t(Whole32(Single(middleX - quarterWide))), right = int16_t(Whole32(Single(quarterWide + middleX)));
    int16_t top = int16_t(Whole32(Single(middleY - quarterHigh))), bottom = int16_t(Whole32(Single(quarterHigh + middleY)));
    const auto Rounded = [&](int32_t value, uint32_t factor) {
        ctx.f1.f64 = Single(Single(double(value)) * Real(factor) + half);
        Call(ctx, base, game_floor);
        return Whole32(Single(ctx.f1.f64));
    };
    if (shape > Real(kWider))
    {
        // Too wide: leave some out at both sides
        const int32_t tooMuch = (right - left) - Rounded(bottom - top, kWideShare);
        left = int16_t(left + tooMuch / 2);
        right = int16_t(right - tooMuch / 2);
    }
    else if (shape < Real(kNarrower))
    {
        const int32_t tooMuch = (bottom - top) - Rounded(right - left, kHighShare);
        top = int16_t(top + tooMuch / 2);
        bottom = int16_t(bottom - tooMuch / 2);
    }

    // With several players the pictures are smaller
    uint32_t target = 5;
    double x0 = Real(kZero), x1 = Real(kWide), y0 = Real(kZero), y1 = Real(kHigh);
    const uint32_t players = Load32(kTargetsShare);
    if (players == 0 || players == 1 || players == 3)
    {
        left = int16_t(left / 2);
        right = int16_t(right / 2);
    }
    if (players == 0)
    {
        top = int16_t(top / 2);
        bottom = int16_t(bottom / 2);
    }
    if (players == 1 || players == 3)
        x1 = Real(kHalfWide);
    if (players == 3)
        target = 6;

    // Begin and end with whole blocks, and remember how much farther out that is
    const auto Down = [](int16_t& value, double& from, double& to) {
        if (const int32_t rest = value & (kBlock - 1); rest != 0)
        {
            value = int16_t(value - rest);
            from = Single(double(rest));
            to = Single(from + to);
        }
    };
    const auto Up = [](int16_t& value) {
        if (const int32_t rest = value & (kBlock - 1); rest != 0)
            value = int16_t(value - rest + int32_t(kBlock));
    };
    Down(left, x0, x1);
    Up(right);
    Down(top, y0, y1);
    Up(bottom);
    Store16(box, uint32_t(top));
    Store16(box + 2, uint32_t(left));
    Store16(box + 4, uint32_t(bottom));
    Store16(box + 6, uint32_t(right));

    Call(ctx, base, render_target_choose, 0u, 0u);
    Call(ctx, base, render_target_choose, 1u, 0u);
    Call(ctx, base, depth_target_choose, target);
    Call(ctx, base, surface_copy_to_memory, 53u, 4u, box, 0u, 0u);
    Call(ctx, base, depth_target_choose, 0u);
    Call(ctx, base, device_forget_choices, 0u);
    Call(ctx, base, texture_choose_surface, 1u, 54u);
    StoreFloat(borders, Single(x0 * Real(kToWide)));
    StoreFloat(borders + 4, Single(x1 * Real(kToWide)));
    StoreFloat(borders + 8, Single(y0 * Real(kToHigh)));
    StoreFloat(borders + 12, Single(y1 * Real(kToHigh)));
    Call(ctx, base, depth_target_choose, 0u);
    // One more value has no register
    Store32(frame.Address(12), borders);
    ctx.f1.f64 = ctx.f3.f64 = Real(kThreshold);
    ctx.f2.f64 = Real(kRange);
    ctx.f4.f64 = Real(kOne);
    Call(ctx, base, screen_step_draw, 60u, 53u, 55u, 1u, 1u);
    return Call(ctx, base, surface_copy_to_memory, 55u, 0u, 0u, 0u, 0u);
})

// Finds out where and how something that belongs to an object stands: a flat picture that is turned towards where the object looks, and in
// front of it.
//   In:  r3 the object; r4 where to put the place {scale, +4 forward, +16 left, +28 up, +40 place, +52 three sizes}, or 0; r5 where to put
//        what is needed to draw it {.., +4, +8, +12, +16 and +20 sizes, .., +88 and +92 its width and height}, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217C170, object_place_flat_picture, {
    constexpr uint32_t kUsualUp = 0x8203AACC, kUsualForward = 0x8203AAE4, kUsualWay = 0x8203AB18;
    constexpr uint32_t kSmallest = 0x82000AAC, kThickness = 0x82000AC4, kTwo = 0x820242D8, kSigns = 0x820585D0;  // 0.0002; 1/180; {-1, 1}
    constexpr uint32_t kNearlyUp = 0x820265BC, kNearlyOne = 0x82000BCC, kMinusOne = 0x82032938;                  // 0.9; 0.995; -1
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    const uint32_t forward = frame.Address(0), up = frame.Address(16), radiusAt = frame.Address(28), way = frame.Address(32);
    const uint32_t place = frame.Address(48), sizeAt = frame.Address(60), middle = frame.Address(64);
    const uint32_t matrix = ctx.r4.u32 != 0 ? ctx.r4.u32 : frame.Address(80), out = ctx.r5.u32 != 0 ? ctx.r5.u32 : frame.Address(144);

    // Which way does it look? If that isn't known or makes no sense, take the usual one
    const uint32_t known = Call(ctx, base, object_get_known_light, object);
    Copy(way, known != 0 ? known : kUsualWay, 12);
    if (!True(Call(ctx, base, vector3d_is_finite, way)))
        Copy(way, kUsualWay, 12);
    const uint32_t data = Data(ctx, object);
    // How large is it, with everything that hangs on it?
    Copy(middle, data + 32, 12);
    const double radius = Real(data + 44) > Real(kSmallest) ? Real(data + 44) : Real(kSmallest);
    StoreFloat(radiusAt, radius);
    StoreFloat(sizeAt, radius);
    Call(ctx, base, object_tree_get_extents, object, middle, way, sizeAt, radiusAt, 1u, 0u);
    Copy(place, middle, 12);
    Copy(forward, way, 12);
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, forward);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    // (it had no length)
    if (ctx.f1.f64 == zero)
        Copy(forward, kUsualForward, 12);

    double x = Real(forward), y = Real(forward + 4), z = Real(forward + 8);
    StoreFloat(out + 8, one);
    StoreFloat(out + 12, Real(kThickness));
    Store32(out, 1);
    // The size of a number without its sign
    const auto Size = [&](double value) { return Real(kSigns + (value < zero ? 0 : 4)) >= 0 ? value : -value; };
    const double sizeX = Size(x), sizeY = Size(y), larger = sizeX > sizeY ? sizeX : sizeY;
    const double none = Single(x * zero), alsoNone = Single(z * zero), size = Real(sizeAt), far = Real(radiusAt);
    StoreFloat(out + 4, Single(size * Real(kTwo)));
    const double length = Single(far * Real(kTwo) + larger);
    StoreFloat(out + 16, length);
    StoreFloat(out + 20, Single(length + far));
    // Begin behind it
    const double placeX = Single(-far * x + Real(middle)), placeY = Single(-far * y + Real(place + 4));
    const double placeZ = Single(z * -far + Real(place + 8));
    StoreFloat(place, placeX);
    StoreFloat(place + 4, placeY);
    StoreFloat(place + 8, placeZ);

    // A direction square to it: with (0, 1, 0), or with (1, 0, 0) if it nearly looks that way itself
    if (std::fabs(Single(Single(none + alsoNone) + y)) < Real(kNearlyUp))
    {
        const double alsoZero = Single(y * zero);
        StoreFloat(up + 4, Single(alsoNone - none));
        StoreFloat(up, Single(alsoZero - z));
        StoreFloat(up + 8, Single(x - alsoZero));
    }
    else
    {
        StoreFloat(up, Single(y * zero - alsoNone));
        StoreFloat(up + 4, Single(z * Real(kMinusOne) - none));
        StoreFloat(up + 8, -Single(y * Real(kMinusOne) - none));
    }
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, up);
    double upX = 0, upY = 0, upZ = 0;
    // Do both directions have a length of 1, and do they stand straight on each other?
    const auto IsUsable = [&] {
        double square = Single(y * y);
        square = Single(z * z + square);
        square = Single(x * x + square);
        if (!(Single(std::sqrt(square)) > Real(kNearlyOne)))
            return false;
        upY = Real(up + 4);
        upZ = Real(up + 8);
        upX = Real(up);
        square = Single(upY * upY);
        square = Single(upZ * upZ + square);
        square = Single(upX * upX + square);
        return Single(std::sqrt(square)) > Real(kNearlyOne) && True(Call(ctx, base, vectors_are_perpendicular_units, forward, up));
    };
    if (!IsUsable())
    {
        Copy(forward, kUsualWay, 12);
        Copy(up, kUsualUp, 12);
        x = Real(forward);
        y = Real(forward + 4);
        z = Real(forward + 8);
        upX = Real(up);
        upY = Real(up + 4);
        upZ = Real(up + 8);
    }
    ctx.f1.f64 = one;
    Call(ctx, base, projected_light_describe, place, place, forward, up, ctx.r7.u32, kNone, out);

    // The place: from the middle of the thing, so half its length further
    StoreFloat(matrix + 52, Single(Real(out + 20) * half));
    StoreFloat(matrix + 56, Single(Real(out + 88) * half));
    StoreFloat(matrix + 60, Single(Real(out + 92) * half));
    // Left is up and forward multiplied as vectors
    Copy(matrix + 4, forward, 12);
    Copy(matrix + 28, up, 12);
    StoreFloat(matrix + 20, Single(upZ * x - Single(z * upX)));
    StoreFloat(matrix + 16, Single(upY * z - Single(upZ * y)));
    StoreFloat(matrix + 24, Single(upX * y - Single(upY * x)));
    const double halfLength = Real(matrix + 52);
    StoreFloat(matrix + 40, Single(Real(matrix + 4) * halfLength + placeX));
    StoreFloat(matrix + 44, Single(Real(matrix + 8) * halfLength + placeY));
    StoreFloat(matrix + 48, Single(Real(matrix + 12) * halfLength + placeZ));
    StoreFloat(matrix, one);
    // Can the camera see any of it?
    return Call(ctx, base, box_is_in_view, matrix);
})

// Sorts a part of the list of see-through things, so that they can be drawn from the back to the front. Takes the largest flat thing, puts
// everything else in front of it or behind it, and then sorts both of these sides in the same way.
//   In:  r3 the list, 16-bit numbers of things; r4 the first one; r5 the end; r6 the end of the flat ones, which come first; r7 room for
//        four short lists {+0 the chosen one, +2 1024 numbers, +4098 how many, +4100 the same for the second, +4102 and +6150 1024
//        numbers each, with their counts at +8198 and +8200}; r8 passed on; r9 how deep this is
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82180130, see_through_list_sort, {
    constexpr uint32_t kEntrySize = 164, kLowest = 0x82000944;
    constexpr int32_t kInFront = 9, kBehind = -9;  // answers of the called function that leave no doubt
    // The four short lists: {the numbers, how many}
    constexpr uint32_t kFlatBack = 2, kFlatBackCount = 4098, kBack = 2050, kBackCount = 4100;
    constexpr uint32_t kFlatFront = 4102, kFlatFrontCount = 8198, kFront = 6150, kFrontCount = 8200;
    const uint32_t list = ctx.r3.u32, firstWord = ctx.r4.u32, first = firstWord & 0xFFFF, end = ctx.r5.u32 & 0xFFFF;
    const uint32_t endOfFlat = ctx.r6.u32 & 0xFFFF, lists = ctx.r7.u32, depth = ctx.r9.u32;
    // One thing alone, or nothing flat: there is nothing to sort by
    if (((end - first) & 0xFFFF) <= 1 || endOfFlat == first)
        return list;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // Which one covers the most of the picture?
    double most = Real(kLowest);
    uint32_t largest = 0xFFFF;
    for (uint32_t i = first; i < endOfFlat; i = (i + 1) & 0xFFFF)
        if (const double covers = Real(kTransparentThings + Load16(list + i * 2) * kEntrySize + 148); covers > most)
        {
            most = covers;
            largest = i;
        }
    // Empty the short lists. The chosen thing is their first entry
    for (const uint32_t count : {kFlatBackCount, kBackCount, kFlatFrontCount, kFrontCount})
        Store16(lists + count, 0);
    Store16(lists, Load16(list + largest * 2));
    const auto Add = [&](uint32_t to, uint32_t countAt, uint32_t thing) {
        const uint32_t count = Load16(lists + countAt);
        Store16(lists + to + count * 2, thing);
        Store16(lists + countAt, count + 1);
    };

    // The other flat ones. Ask in both directions, because each one may lie on both sides of the other
    const auto IsInFront = [&](uint32_t thing, uint32_t chosen) {
        // (the answer is a number: the further from 0, the surer)
        const int32_t side = int32_t(Call(ctx, base, box_side_of_plane, thing, chosen));
        if (side == kInFront || side == kBehind)
            return side == kInFront;
        const int32_t other = int32_t(Call(ctx, base, box_side_of_plane, chosen, thing));
        if (other == kInFront || other == kBehind)
            return other == kBehind;
        return (side != other ? int32_t(uint32_t(side) - uint32_t(other)) : side) > 0;
    };
    for (uint32_t i = first; i < endOfFlat; i = (i + 1) & 0xFFFF)
    {
        if (i == largest)
            continue;
        const uint32_t chosen = Load16(lists), thing = Load16(list + i * 2);
        if (IsInFront(thing, chosen))
            Add(kFlatFront, kFlatFrontCount, thing);
        else
            Add(kFlatBack, kFlatBackCount, thing);
    }
    // Those that aren't flat: only their middle counts
    const uint32_t plane = kTransparentThings + Load16(lists) * kEntrySize + 20;
    for (uint32_t i = endOfFlat; i < end; i = (i + 1) & 0xFFFF)
    {
        const uint32_t thing = Load16(list + i * 2), place = kTransparentThings + thing * kEntrySize + 8;
        double side = Single(Real(place + 8) * Real(plane + 8));
        side = Single(Real(place + 4) * Real(plane + 4) + side);
        side = Single(Real(place) * Real(plane) + side);
        if (Single(side - Real(plane + 12)) < Real(kZero))
            Add(kBack, kBackCount, thing);
        else
            Add(kFront, kFrontCount, thing);
    }

    // Write them back: what is behind it, the chosen one, what is in front
    uint32_t to = firstWord & 0xFFFF;
    const auto Put = [&](uint32_t thing) {
        Store16(list + to * 2, thing);
        to = (to + 1) & 0xFFFF;
    };
    const auto PutList = [&](uint32_t from, uint32_t countAt) {
        for (uint32_t i = 0; i < Load16(lists + countAt); ++i)
            Put(Load16(lists + from + i * 2));
    };
    PutList(kFlatBack, kFlatBackCount);
    PutList(kBack, kBackCount);
    Put(Load16(lists));
    PutList(kFlatFront, kFlatFrontCount);
    PutList(kFront, kFrontCount);

    // Now both sides
    const uint32_t endOfFlatBack = (Load16(lists + kFlatBackCount) + first) & 0xFFFF;
    const uint32_t endOfBack = (Load16(lists + kBackCount) + endOfFlatBack) & 0xFFFF, front = (endOfBack + 1) & 0xFFFF;
    const uint32_t endOfFlatFront = (Load16(lists + kFlatFrontCount) + front) & 0xFFFF;
    const uint32_t endOfFront = (Load16(lists + kFrontCount) + endOfFlatFront) & 0xFFFF, deeper = (depth + 1) & 0xFFFF;
    if (int32_t(endOfBack - first) > 1)
        Call(ctx, base, see_through_list_sort, list, firstWord, endOfBack, endOfFlatBack, lists, 0u, deeper);
    if (int32_t(endOfFront - front) > 1)
        Call(ctx, base, see_through_list_sort, list, front, endOfFront, endOfFlatFront, lists, 0u, deeper);
    // (only counted)
    Store32(kSortedCount, Load32(kSortedCount) + 1);
    return ctx.r3.u32;
})

namespace
{
}

// The last steps of a picture: how bright it is, the glow around bright things, and how far away it is sharp.
//   In:  r3 the player's view {.., +12, .., +264 to +280 numbers for the brightness}; r4 the camera {.., +48 the part of the screen, ..,
//        +92 and +96 how near and how far it sees}; r5 settings {.., +4 and +12 two distances each, +20, +24 and +28 brightness, ..};
//        r6 the part of the screen that is used; r7 how far away it is sharp {bits, ..}, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82184298, picture_finish_colors_and_glow, {
    constexpr uint32_t kDarkest = 0x820334A8, kBrightest = 0x82022850;                    // 0.01; 10
    constexpr uint32_t kRed = 0x82000B2C, kGreen = 0x82000B18, kBlue = 0x82000B1C;        // how bright a color looks
    constexpr uint32_t kStrength = 0x82000C3C, kTwo = 0x82001258, kQuarter = 0x82033BC0;  // 0.67; 2 (64 bits); 1/4
    const uint32_t view = ctx.r3.u32, camera = ctx.r4.u32, settings = ctx.r5.u32, part = ctx.r6.u32, sharpness = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t color = frame.Address(48), lightAt = frame.Address(64), otherColor = frame.Address(96);
    const double zero = Real(kZero), one = Real(kOne);
    Call(ctx, base, device_forget_choices, 1u);
    Call(ctx, base, device_set_low_precision_blend_all);
    ctx.f1.f64 = Single(Real(settings + 8) - Real(settings + 4));
    ctx.f2.f64 = Single(Real(settings + 12) - Real(settings + 16));
    ctx.f3.f64 = Real(settings + 20);
    Call(ctx, base, shader_set_color_matrix, TlsSlot(ctx, tls::kHueSaturation), ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, settings + 32, settings + 44);
    double light = Single(Single(Real(settings + 24) + one) - Real(settings + 28));
    if (light > Real(kDarkest))
    {
        if (light >= Real(kBrightest))
            light = Real(kBrightest);
    }
    else
        light = Real(kDarkest);
    const uint32_t device = Load32(kDevice);
    for (uint32_t i = 0; i < 16; i += 4)
    {
        StoreFloat(lightAt + i, light);
        StoreFloat(device + 9728 + i, light);
    }
    Store64(device + 8, Load64(device + 8) | 32);
    const bool isBlurred = Load8(TlsSlot(ctx, tls::kDepthOfField)) != 0 || (sharpness != 0 && (Load32(sharpness) & 1) != 0);
    StoreFloat(color, zero);
    StoreFloat(color + 4, one);
    StoreFloat(color + 8, zero);
    StoreFloat(color + 12, one);
    const uint32_t window = part + 30;
    Call(ctx, base, depth_target_choose, 0u);

    // Most of these functions draw one rectangle: which shader, from which picture to which one
    const auto SetFloats = [&](double a, double b, double c, double d) {
        ctx.f1.f64 = a;
        ctx.f2.f64 = b;
        ctx.f3.f64 = c;
        ctx.f4.f64 = d;
    };
    const auto DrawAll = [&](uint32_t shader, uint32_t from, uint32_t to, uint32_t a, uint32_t b, uint32_t colorAt) {
        Store32(frame.Address(12), colorAt);  // (has no register)
        Store8(kTargetsAreSplit, 0);
        SetFloats(one, one, one, one);
        Call(ctx, base, screen_step_draw, shader, from, to, a, b);
    };
    const auto Resolve = [&](uint32_t to) { Call(ctx, base, surface_copy_to_memory, to, 0u, 0u, 0u, 0u); };

    uint32_t picture = 13;
    if (Load8(kRenderSettings) != 0)
    {
        if (const uint32_t instead = Load32(kRenderSettings + 4); instead != 0)
        {
            // Show only one of the pictures that are needed for this
            picture = instead == 1 ? 13 : 14;
            SetRow(6064, kRows60, zero, zero, zero, one);
            for (const uint32_t row : {6080, 6096, 6112})
                SetRow(row, kRows64, zero, zero, zero, one);
            DrawAll(50, picture, picture, 1, 1, 0);
            Resolve(picture);
        }
        else
        {
            // How bright is the glow? It changes slowly when the player goes from a dark place to a bright one
            const uint32_t state = TlsSlot(ctx, tls::kScriptedExposure);
            const double share = Real(state + 12);
            double power = Single(Single(one - share) * Real(view + 12) + Single(Real(state + 16) * share));
            power = Single(Single(Single(power + Real(state + 8)) + Real(view + 264)) + Real(kExtraExposure));
            ctx.f1.u64 = Load64(kTwo);
            ctx.f2.f64 = Single(power * Real(view + 272));
            Call(ctx, base, game_pow);
            double factor = Single(ctx.f1.f64);
            factor = factor > one ? factor : one;
            const double strength = Single(Single(factor * Real(kRenderSettings + 44)) * Real(kStrength));
            SetRow(6064, kRows60, Real(kRed), Real(kGreen), Real(kBlue), zero);
            // Take the bright parts out of the picture, and make them smaller and soft
            const auto DrawGlow = [&](uint32_t shader, uint32_t from, uint32_t other) {
                Store32(frame.Address(20), color);
                Store8(kTargetsAreSplit, 0);
                SetFloats(Single(Real(view + 276) * strength), Real(view + 280), one, one);
                Call(ctx, base, screen_combine_pictures, shader, from, other, window, 1u, 1u);
            };
            if ((Load32(kRenderSettings + 12) & 2) == 0)
            {
                Call(ctx, base, render_target_choose, 0u, window);
                ctx.f1.f64 = zero;
                Call(ctx, base, picture_clear, 15u, 0u);
            }
            else
                DrawGlow(48, 14, 0);
            if ((Load32(kRenderSettings + 12) & 1) != 0 && (Load32(kGraphicsChoices) & 1) == 0)
            {
                Resolve(window);
                DrawGlow(67, window, 13);
            }
            Resolve(window);
            if (isBlurred)
            {
                DrawAll(51, 13, 50, 2, 1, color);
                Resolve(50);
            }
            Call(ctx, base, device_set_low_precision_blend_all);
            picture = Call(ctx, base, picture_make_glow, window, view, part);
        }
    }

    if (picture != 0)
    {
        // The glow lies over the picture. It has the same four numbers for both
        Store8(kTargetsAreSplit, 0);
        Copy(otherColor, color, 16);
        if (picture != 13)
        {
            StoreFloat(otherColor + 8, zero);
            StoreFloat(otherColor, zero);
            StoreFloat(otherColor + 12, one);
            StoreFloat(otherColor + 4, one);
        }
        const double strength = Real(kRenderSettings + 36);
        Store32(frame.Address(20), color);
        Store32(frame.Address(12), otherColor);
        SetFloats(strength, strength, strength, one);
        return Call(ctx, base, picture_draw_with_shader, Load32(kRenderSettings + 52) != 0 ? 54u : 7u, picture, 1u, 1u, 1u);
    }
    if (isBlurred)
    {
        // Another picture that isn't sharp, for everything that is too near or too far away
        Call(ctx, base, length_across_ground, sharpness);
        const double radius = Single(ctx.f1.f64 * Real(kQuarter));
        ctx.f1.f64 = radius;
        ctx.f2.f64 = radius;
        Call(ctx, base, picture_blur, 50u, 50u);
        Resolve(50);
    }
    uint32_t shader = isBlurred ? 33 : 18;
    if (Load8(kDisplayHasNoise) != 0)
        shader = 74;
    const double limit = Real(view + 280) > Real(kDarkest) ? Real(kDarkest) : Real(view + 280);
    Store32(frame.Address(28), sharpness);
    Store32(frame.Address(20), color);
    Store32(frame.Address(12), camera + 48);
    SetFloats(Single(one / limit), Real(camera + 92), Real(camera + 96), ctx.f4.f64);
    return Call(ctx, base, picture_finish_with_all_effects, shader, 1u, window, ctx.r6.u32, uint32_t(Load8(kRenderSettings + 41)), 0u,
        isBlurred ? 1u : 0u);
})

// Puts numbers and words into a text, as snprintf does. The text always ends inside of its room.
//   In:  r3 where to put it; r4 how much room; r5 the text with places for them; r6 and all others are what goes there
//   Out: r3 the text
// (name unconfirmed)
H3_REPLACE_INT(821858B8, text_print_limited, {
    const uint32_t text = ctx.r3.u32, room = ctx.r4.u32, form = ctx.r5.u32, list = StoreArgumentList(ctx, 3);
    GuestFrame frame(ctx, base, 32);
    Store32(frame.Address(0), list);
    Call(ctx, base, text_format_values, text, room - 1, form, list);
    Store8(text + room - 1, 0);
    return text;
})

// Draws the marks that show a player where something is: a picture for each, a line of text with its name, and for one of them a text of
// its own.
//   In:  r3 the marks {20 of 112 bytes, .., +2244 the text of the chosen one, +2280 and +2284 how much of it can be seen, +2288 which one
//        is chosen, +2292 to +2320 the same for another text}; r4 whose
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218C630, screen_marks_draw, {
    constexpr uint32_t kMarkCount = 20, kMarkSize = 112, kTextSize = 128;
    // How a mark is stored
    constexpr uint32_t kBits = 16, kStrength = 20, kText = 24, kColor = 32, kIsUsed = 44, kScale = 52, kFade = 56, kNotHere = 88;
    constexpr uint32_t kSpecial = 100, kLight = 108;
    constexpr uint32_t kNameForm = 0x82001328, kOtherForm = 0x8203E030;
    constexpr uint32_t kDim = 0x82022510, kTextScale = 0x82022B14, kTextPlace = 0x82021734, kEndless = 0x820336F0;  // 0.8; 0.75; 14; 1000
    const uint32_t marks = ctx.r3.u32, user = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 7120);
    const uint32_t layer = Load32(Load32(kDisplaySettings) + 4) + Call(ctx, base, output_user_find_state_entry, user) * 520;
    // This player's display has no marks
    if (Load32(layer + 280) == kNone)
        return ctx.r3.u32;
    const uint32_t clip = frame.Address(48), nameClip = frame.Address(64), color = frame.Address(96), printer = frame.Address(160);
    const uint32_t text = frame.Address(320), camera = frame.Address(576);
    // Where to draw {middle, +8 .., +12 scale, +20 how far moved, +24 turned, .., +52 the borders of what is drawn}
    const uint32_t place = frame.Address(688);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);

    // Puts what was drawn by the printer into the picture, in the mark's own color
    const auto Show = [&](uint32_t mark, uint32_t markColor) {
        Call(ctx, base, pixel32_to_real_rgba_color, markColor, printer + 8);
        StoreFloat(printer + 132, Single(Real(mark + kLight) * Real(mark + kStrength)));
        if (True(Call(ctx, base, visor_part_prepare, printer, 0u)))
            Call(ctx, base, visor_piece_draw, place, color, 0u, 0u);
    };
    // Works out where one of the mark's pictures goes: 1 the first, 0 the second
    const auto FindPlace = [&](uint32_t which, uint32_t picture, double turned, double scale) {
        ctx.f1.f64 = turned;
        ctx.f2.f64 = scale;
        Call(ctx, base, navpoint_picture_prepare, user, which, picture, ctx.r6.u32, ctx.r7.u32, place);
    };
    const auto Measure = [&](uint32_t words, uint32_t clipAt) {
        ctx.f1.f64 = one;  // (takes the place of r7)
        return True(Call(ctx, base, interface_text_measure, place, words, 6u, 0u, ctx.r7.u32, clipAt));
    };
    const auto SetPlace = [&](double x, double y, double scale, double moved, double turned) {
        StoreFloat(place + 8, zero);
        StoreFloat(place + 12, scale);
        StoreFloat(place + 16, scale);
        StoreFloat(place + 20, moved);
        StoreFloat(place + 24, turned);
        for (uint32_t i = 28; i < 44; i += 4)
            StoreFloat(place + i, zero);
        StoreFloat(place, x);
        StoreFloat(place + 4, y);
    };

    for (uint32_t i = 0; i < kMarkCount; ++i)
    {
        const uint32_t mark = marks + i * kMarkSize;
        // (a free place in the list)
        if (Load8(mark + kIsUsed) == 0)
            continue;
        bool isDim = (Load32(mark + kBits) & 1) != 0;
        if (Load32(mark + kSpecial) != kNone && Load16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180) == 1)
            isDim = true;
        // Where on the screen is it, or at which edge if it is outside?
        Call(ctx, base, view_set_shape, camera);
        Store8(mark + kFade, 1);
        Copy(mark + kFade + 4, mark + kColor, 12);
        ctx.f1.f64 = isDim ? Real(kDim) : zero;
        Call(ctx, base, screen_mark_find_place, mark + kFade);
        const double notHere = Real(mark + kNotHere);
        // Only one can be the chosen one, and only one can have the other text
        const bool isChosen = Load32(marks + 2288) == i, hasOther = ToReal(i) == Real(marks + 2320);
        Store32(place + 44, kNone);
        Call(ctx, base, chud_draw_state_initialize, printer, 10u);
        Call(ctx, base, axes_from_planar_offset, mark + kFade, color);
        const double scale = Real(mark + kScale);
        double turned = zero;
        // Its first picture, such as an arrow at the edge
        if (const uint32_t picture = Load32(mark + 4); picture != kNone && (notHere == zero || isDim))
        {
            FindPlace(1, picture, zero, scale);
            turned = -ctx.f1.f64;
            Show(mark, Call(ctx, base, display_part_color, mark));
        }
        // Outside of the screen there is nothing more than that
        if (notHere != zero)
            continue;

        if (hasOther)
        {
            // The other text goes under it, and only a part of its width can be seen
            Call(ctx, base, wide_text_print, text, kTextSize, kOtherForm, marks + 2296);
            StoreFloat(clip, zero);
            StoreFloat(clip + 8, zero);
            StoreFloat(clip + 12, Real(kEndless));
            StoreFloat(clip + 4, Single(Single(Real(marks + 2316) + one) * Real(marks + 2292)));
            if (Measure(text, clip))
            {
                const double right = Single(Real(marks + 2316) * Real(marks + 2292)), left = Real(place + 52), top = Real(place + 60);
                const double high = Single(Real(place + 64) - top);
                StoreFloat(place + 56, right);
                SetPlace(Single(Single(right - left) * zero + left), Single(high + top), Single(scale * Real(kTextScale)),
                         Single(scale * Real(kTextPlace)), zero);
                Show(mark, Call(ctx, base, display_part_second_color, mark));
            }
        }
        // Its name, up to four letters. The chosen one has a text around it
        const uint32_t name = mark + kText;
        if (Load16(name) != 0 || isChosen)
        {
            const auto Hidden = [&] { return Single(Single(one - Real(marks + 2280)) * Real(marks + 2284)); };
            if (isChosen)
            {
                Call(ctx, base, wide_text_print, text, kTextSize, kNameForm, marks + 2244, name);
                StoreFloat(nameClip + 4, Real(kEndless));
                StoreFloat(nameClip + 8, zero);
                StoreFloat(nameClip + 12, Real(kEndless));
                StoreFloat(nameClip, Hidden());
            }
            if (Measure(isChosen ? text : name, isChosen ? nameClip : 0))
            {
                if (isChosen)
                    StoreFloat(place + 52, Hidden());
                const double left = Real(place + 52), top = Real(place + 60), high = Single(Real(place + 64) - top);
                const double wide = Single(Real(place + 56) - left);
                SetPlace(Single(wide * half + left), Single(high + top), scale, zero, turned);
                Show(mark, Call(ctx, base, display_part_second_color, mark));
                turned = -Single(high * scale - turned);
            }
        }
        if (const uint32_t picture = Load32(mark + 8); picture != kNone)
        {
            FindPlace(0, picture, turned, scale);
            Show(mark, Call(ctx, base, display_part_second_color, mark));
        }
    }
    return ctx.r3.u32;
})
