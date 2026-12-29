// Drawing: mixing the light of two places, the size of textures in memory, the lists of things that are partly see-through, the picture
// of one player, clearing the picture, and grass.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game_function.h"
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

H3_GAME_FUNCTION(82086FF0, format_get_element_sizes);
H3_GAME_FUNCTION(82087708, texture_align_dimensions);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209BB88, level_find_leaf_of_point);  // finds the leaf of the level's BSPs that a place is in
H3_GAME_FUNCTION(8209E788, structure_bsp_leaf_get_cluster_reference);
H3_GAME_FUNCTION(821274C8, packed_entry_byte);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(82134E68, output_user_find_state_flag_entry);
H3_GAME_FUNCTION(821478D8, device_get_constant_room);
H3_GAME_FUNCTION(8214C5C8, device_set_draw_area);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214CEC0, vertex_buffer_use);
H3_GAME_FUNCTION(8214CF40, device_set_vertex_buffer);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(8214EAB8, device_draw_vertices);
H3_GAME_FUNCTION(82153830, matrix4x3_from_current_view);
H3_GAME_FUNCTION(82153B90, view_get_detail_scale);
H3_GAME_FUNCTION(82156C38, windows_test_ball);
H3_GAME_FUNCTION(8215BE20, brightness_mix);
H3_GAME_FUNCTION(8215EB80, geometry_get_vertex_buffer);
H3_GAME_FUNCTION(8215F6E8, normal_decode_scaled);
H3_GAME_FUNCTION(82160D08, resource_get_kind);
H3_GAME_FUNCTION(82161260, texture_get_dimensions);
H3_GAME_FUNCTION(82163258, shorts_sort);
H3_GAME_FUNCTION(82163490, render_method_is_blended);
H3_GAME_FUNCTION(821634D0, see_through_list_add);
H3_GAME_FUNCTION(821641F8, draw_list_add_see_through_part);
H3_GAME_FUNCTION(821644B8, render_object_part_add);
H3_GAME_FUNCTION(82167268, view_set_shape);
H3_GAME_FUNCTION(82167510, screen_effect_constants_set);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167D18, layer_prepare);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82167F60, device_set_high_precision_blend_all);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168C18, device_set_blend_operation);
H3_GAME_FUNCTION(82168C98, device_set_source_blend);
H3_GAME_FUNCTION(82168D18, device_set_destination_blend);
H3_GAME_FUNCTION(821695C8, device_clear);
H3_GAME_FUNCTION(8216B908, real_from_half);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216D528, stencil_choose_way);
H3_GAME_FUNCTION(8216F8C0, decorator_wind_send);
H3_GAME_FUNCTION(8216FB18, render_set_palette_light);
H3_GAME_FUNCTION(8216FD28, rasterizer_set_alpha_to_coverage);
H3_GAME_FUNCTION(8216FEB8, shader_set_model_size);
H3_GAME_FUNCTION(8216FF90, device_choose_bitmap);
H3_GAME_FUNCTION(82170020, render_globals_reset);
H3_GAME_FUNCTION(8218CB60, screen_mark_find_place);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(8219F058, sha1_make);  // sha1(data, bytes, ..., digest out)
H3_GAME_FUNCTION(8220ECA0, shader_set_constants);
H3_GAME_FUNCTION(8244F448, vector3d_approach);
H3_GAME_FUNCTION(82468F70, object_definition_get_shield_impact_override);
H3_GAME_FUNCTION(8249B610, projection_get_point);
H3_GAME_FUNCTION(8257ED30, grass_wind_update);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(825A31F0, D3D_SetShaderConstantB);
PPC_EXTERN_FUNC(sub_825A4458);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(82169B30, device_send_depth_settings);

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

    // Is there anything to draw for a part of a model or of the level? {+0 which material, .., +12 kind (5: nothing)}
    bool IsDrawn(uint32_t part, uint32_t materials)
    {
        constexpr uint32_t kNothing = 5, kMaterialSize = 36;
        const int32_t material = Short(part);
        return Load8(part + 12) != kNothing && material != -1 && Load32(materials + uint32_t(material) * kMaterialSize + 12) != kNone;
    }
    // Is what lies behind this material to be seen through it? The answer is in what the material is made of
    bool HasBlending(uint32_t shaderTag) { return Load32(Load32(TagData(shaderTag) + 44) + 104) != 0; }

    // A bit in a row of words. No row at all means that all bits are set
    bool BitIsSet(uint32_t words, uint32_t which)
    {
        return words == 0 || (Load32(words + (which >> 5) * 4) >> (which & 31) & 1) != 0;
    }
}

// Reads a 20-byte code from somewhere and compares it with the one that is wanted.
//   In:  r3 to r5 passed on: where from; r6 the wanted one; r7 where to put a copy of it, or 0
//   Out: r3 = 1 if they are the same, else 0
// (name unconfirmed)
H3_REPLACE_INT(82141D58, code_read_and_compare, {
    constexpr uint32_t kCodeSize = 20;
    const uint32_t wanted = ctx.r6.u32, copyTo = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t code = frame.Address(0);
    // Begin with zeros, so that a code that can't be made never fits
    for (uint32_t i = 0; i < kCodeSize; i += 4)
        Store32(code + i, 0);
    bool isSame = true;
    // Make the code of the data ("SHA-1", a kind of fingerprint)
    if (!True(Call(ctx, base, sha1_make, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, code)))
        isSame = false;
    for (uint32_t i = 0; i < kCodeSize && isSame; ++i)
        isSame = Load8(code + i) == Load8(wanted + i);
    // The caller gets the code that was read, also when it is another one
    if (copyTo != 0)
        Call(ctx, base, memory_copy, copyTo, code, kCodeSize);
    return isSame ? 1 : 0;
})

// Moves the light on something a step nearer to the light that it should have. The colors of the light and its strength are moved apart, so
// that it doesn't become darker on the way.
//   In:  r3 the light (is changed) {+12, +156 and +300 nine numbers each for red, green and blue: how much light comes from where, .., +468
//        the main direction, +480 its color, +492 its strength}; r4 the wanted one; f1 how far, 0 to 1
//   Out: r3 = 1 if they are almost the same now
// (name unconfirmed)
H3_REPLACE_INT(8215B500, light_approach, {
    constexpr uint32_t kColors = 3, kNumbers = 9, kFirst = 12, kColorSize = 144;
    constexpr uint32_t kDirection = 468, kMainColor = 480, kStrength = 492;
    constexpr uint32_t kShortest = 0x82033B94, kAlmostTheSame = 0x82022838;  // 0.00001; 0.05
    // The original doesn't round everywhere at the same point. One bit for each number, the first one lowest: set: the product with the
    // rest of the way is rounded, clear: the one with the way itself is
    constexpr uint32_t kRoundsRest[kColors] = {0b101010101, 0b100010001, 0b101010101};
    const uint32_t light = ctx.r3.u32, wanted = ctx.r4.u32;
    const double way = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const double one = Real(kOne), rest = Single(one - way);

    // How long are nine numbers together, as a direction with nine sides? Never 0, because it is divided by that
    const auto Length = [&](uint32_t numbers) {
        double sum = Single(Real(numbers + 4) * Real(numbers + 4));
        for (uint32_t i = 0; i < kNumbers; ++i)
            if (i != 1)
                sum = Single(Real(numbers + i * 4) * Real(numbers + i * 4) + sum);
        const double length = Single(std::sqrt(sum));
        return length > Real(kShortest) ? length : Real(kShortest);
    };
    double nowLength[kColors], wantedLength[kColors], newLength[kColors];
    for (uint32_t color = 0; color < kColors; ++color)
    {
        nowLength[color] = Length(light + kFirst + color * kColorSize);
        wantedLength[color] = Length(wanted + kFirst + color * kColorSize);
    }
    for (uint32_t color = 0; color < kColors; ++color)
    {
        ctx.f1.f64 = nowLength[color];
        ctx.f2.f64 = wantedLength[color];
        ctx.f3.f64 = way;
        Call(ctx, base, brightness_mix);
        newLength[color] = ctx.f1.f64;
    }
    // Mix one number of both
    const auto Mix = [&](double now, double then, bool roundsRest) {
        return roundsRest ? Single(then * way + Single(now * rest)) : Single(now * rest + Single(then * way));
    };
    for (uint32_t color = 0; color < kColors; ++color)
    {
        const double nowShare = Single(one / nowLength[color]), wantedShare = Single(one / wantedLength[color]);
        for (uint32_t i = 0; i < kNumbers; ++i)
        {
            const uint32_t offset = kFirst + color * kColorSize + i * 4;
            const double now = Single(nowShare * Real(light + offset)), then = Single(wantedShare * Real(wanted + offset));
            StoreFloat(light + offset, Single(Mix(now, then, (kRoundsRest[color] >> i & 1) != 0) * newLength[color]));
        }
    }
    StoreFloat(light + kStrength, Mix(Real(light + kStrength), Real(wanted + kStrength), true));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(light + kMainColor + i, Mix(Real(light + kMainColor + i), Real(wanted + kMainColor + i), false));
    ctx.f1.f64 = way;
    Call(ctx, base, vector3d_approach, light + kDirection, wanted + kDirection);

    // How much is left to do, in all numbers together, compared with how strong the wanted light is?
    double difference = 0;
    const auto Add = [&](uint32_t offset) {
        difference = Single(difference + std::fabs(Single(Real(light + offset) - Real(wanted + offset))));
    };
    for (uint32_t i = 0; i < kNumbers; ++i)
        for (uint32_t color = 0; color < kColors; ++color)
            Add(kFirst + color * kColorSize + i * 4);
    for (uint32_t i = 0; i < 12; i += 4)
        Add(kMainColor + i);
    for (uint32_t i = 0; i < 12; i += 4)
        Add(kDirection + i);
    const double strength = Single(Single(wantedLength[2] + wantedLength[1]) + wantedLength[0]);
    return difference < Single(strength * Real(kAlmostTheSame)) ? 1 : 0;
})

// Works out what is known about one point of a triangle of the level: its place, which way it faces, and the light that was calculated for
// it when the level was made.
//   In:  r4 the triangle {three places, +36 three points in its pictures, +60 three directions, .., +96 the numbers of its corners};
//        f1 and f2 how far towards the second and the third corner; r7 kept with the answer; r8 for each corner of the level where it is
//        in the picture of the light, or 0; r9 for each corner the light itself, packed, or 0; on the stack: how many bytes of that each
//        corner has, which light the whole piece has (or -1), where to put the answer, the tables of these lights or 0
//   Out: the answer {.., +12 place, +24 point in its pictures, +32 the same for the light, +40 direction, .., +72 27 numbers of light,
//        +180 four numbers for each of three colors, +228 the main direction, +240 f1 and f2, +248 r7, +252 the corners again}
//        r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8215F128, triangle_get_point, {
    constexpr uint32_t kCorners = 3, kMostVectors = 5, kPieceLights = 27;
    const uint32_t triangle = ctx.r4.u32, lightPlaces = ctx.r8.u32, packed = ctx.r9.u32, stack = ctx.r1.u32;
    const double second = ctx.f1.f64, third = ctx.f2.f64;
    const uint32_t bytesOfCorner = Load32(stack + 84), pieceLight = Load32(stack + 92), out = Load32(stack + 108);
    const uint32_t lights = Load32(stack + 124), kept = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    // The point lies between the corners: first + (second corner - first) * f1 + (third corner - first) * f2. In two orders, because of
    // how it is rounded
    const auto Between = [&](uint32_t a, uint32_t b, uint32_t c) {
        const double from = Real(a), last = Single(Single(Real(c) - from) * third);
        return Single(Single(Single(Real(b) - from) * second + last) + from);
    };
    const auto BetweenLast = [&](uint32_t a, uint32_t b, uint32_t c) {
        const double from = Real(a), first = Single(Single(Real(b) - from) * second);
        return Single(Single(Single(Real(c) - from) * third + first) + from);
    };

    StoreFloat(out + 32, Real(kZero));
    Store32(out + 248, kept);
    StoreFloat(out + 36, Real(kZero));
    if (lightPlaces != 0)
    {
        // Two numbers for each corner, 0 to 65535 for 0 to 1
        const uint32_t places = out + 312;
        for (uint32_t i = 0; i < kCorners; ++i)
        {
            const uint32_t from = lightPlaces + Load32(triangle + 96 + i * 4) * 4;
            StoreFloat(places + i * 8, Single(Single(double(Load16(from))) * Real(kRandomToUnit)));
            StoreFloat(places + i * 8 + 4, Single(Single(double(Load16(from + 2))) * Real(kRandomToUnit)));
        }
        StoreFloat(out + 32, BetweenLast(places, places + 8, places + 16));
        StoreFloat(out + 36, Between(places + 4, places + 12, places + 20));
    }
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(out + 12 + i, Between(triangle + i, triangle + 12 + i, triangle + 24 + i));
    for (uint32_t i = 0; i < 8; i += 4)
        StoreFloat(out + 24 + i, Between(triangle + 36 + i, triangle + 44 + i, triangle + 52 + i));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(out + 40 + i, Between(triangle + 60 + i, triangle + 72 + i, triangle + 84 + i));

    if (packed != 0)
    {
        // Unpack the light of the three corners: up to five directions with a length, 4 bytes for each
        const uint32_t vectors = frame.Address(16), words = bytesOfCorner >> 2;
        const uint32_t cornerSize = kMostVectors * 12;
        for (uint32_t i = 0; i < kCorners; ++i)
        {
            const uint32_t from = packed + Load32(triangle + 96 + i * 4) * words * 4;
            for (uint32_t j = 0; int32_t(j) < int32_t(words); ++j)
            {
                // The lower three bytes are stored the other way round
                const uint32_t word = Load32(from + j * 4);
                const uint32_t turned = (word & 0xFF000000) | (word & 0xFF) << 16 | (word & 0xFF00) | (word >> 16 & 0xFF);
                Call(ctx, base, normal_decode_scaled, turned, vectors + i * cornerSize + j * 12);
            }
        }
        // The first one is the main direction
        const uint32_t b = vectors + cornerSize, c = b + cornerSize;
        for (const uint32_t i : {8, 4, 0})
            StoreFloat(out + 228 + i, Between(vectors + i, b + i, c + i));
        for (uint32_t j = 0; j < 4; ++j)
            for (const uint32_t i : {2, 1, 0})
            {
                const uint32_t offset = 12 + j * 12 + i * 4;
                StoreFloat(out + 180 + i * 16 + j * 4, BetweenLast(vectors + offset, b + offset, c + offset));
            }
    }
    if (lights != 0 && pieceLight != kNone)
    {
        // The light of the whole piece, 72 bytes each: numbers with 16 bits
        const uint32_t numbers = Load32(lights + 296) + pieceLight * 72 + 16;
        for (uint32_t i = 0; i < kPieceLights; ++i)
        {
            Call(ctx, base, real_from_half, uint32_t(Load16(numbers + i * 2)));
            StoreFloat(out + 72 + i * 4, ctx.f1.f64);
        }
    }
    // Keep the corners, too
    Copy(out + 252, triangle, 36);
    Copy(out + 288, triangle + 36, 24);
    StoreFloat(out + 240, second);
    StoreFloat(out + 244, third);
    return ctx.r3.u32;
})

// Finds where one picture of a texture is in memory. A texture has smaller copies of itself for things far away; each of them is half as
// wide as the one before. The last ones share one block of memory.
//   In:  r3 the texture as the graphics chip knows it {.., +28 to +48 its settings}; r4 which picture of several; r5 which copy (0: the full
//        size); r6 to r10 and three more on the stack: where to put the answers
//   Out: r6 bytes of one line; r7 of one picture; r8 of all; r9 where it begins inside of the shared block; r10 width; on the stack: height,
//        depth, and the address; r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82161398, texture_locate_image, {
    constexpr uint32_t kBitsPerPoint = 0x82001EE9;  // for each format, every other byte
    constexpr uint32_t kPage = 4095, kSmallest = 16, kDeep = 2, kFlat = 1;
    constexpr uint32_t kFormatMask = 63, kSharesSmallOnes = 0x800, kIsPacked = 0x400;
    const uint32_t texture = ctx.r3.u32, picture = ctx.r4.u32, copy = ctx.r5.u32, stack = ctx.r1.u32;
    const uint32_t lineOut = ctx.r6.u32, pictureOut = ctx.r7.u32, allOut = ctx.r8.u32, insideOut = ctx.r9.u32, widthOut = ctx.r10.u32;
    const uint32_t first = Load32(texture + 28), formatWord = Load32(texture + 32), more = Load32(texture + 40);
    const uint32_t copies = Load32(texture + 48);
    GuestFrame frame(ctx, base, 208);
    // Sizes as they are in memory, and as they are seen
    const uint32_t depthInMemory = frame.Address(16), heightInMemory = frame.Address(20), widthInMemory = frame.Address(28);
    const uint32_t depthAt = frame.Address(24), widthAt = frame.Address(32), heightAt = frame.Address(36);
    const uint32_t insideAt = frame.Address(40), blockWidthAt = frame.Address(44);
    const uint32_t kind = copies >> 9 & 3, format = formatWord & kFormatMask, bits = Load8(kBitsPerPoint + format * 2);
    const uint32_t isTiled = first >> 31, border = more >> 31;
    Store32(insideAt, 0);
    Call(ctx, base, resource_get_kind, texture);  // its type; the original asks for it here too, but doesn't use it
    Call(ctx, base, texture_get_dimensions, texture, widthAt, heightAt, depthAt);
    const uint32_t width = Load32(widthAt), height = Load32(heightAt);

    // The next power of 2: how often 2 is multiplied by itself, and a border counts as one step more
    const auto PowerFor = [&](uint32_t size) { return uint32_t(32 - std::countl_zero(size - 1)) + border; };
    const auto PowerOf2 = [](uint32_t power) { return (power & 63) > 31 ? 0u : 1u << (power & 63); };
    const uint32_t innerWidth = width - border * 2, innerHeight = height - border * 2;
    uint32_t wide = PowerOf2(PowerFor(innerWidth)), high = PowerOf2(PowerFor(innerHeight)), deep = 1;
    if (kind == kDeep)
        deep = PowerOf2(PowerFor(Load32(depthAt) - border * 2));
    // Is even the full size so small that it is in the shared block?
    const bool allShared = (wide <= kSmallest || high <= kSmallest) && (copies & kSharesSmallOnes) != 0;
    uint32_t address = (copy != 0 && !allShared ? copies : formatWord) & ~kPage;
    uint32_t line = 0;

    const auto RoundSizes = [&](uint32_t w, uint32_t h, uint32_t d) {
        Store32(widthInMemory, w);
        Store32(heightInMemory, h);
        Store32(depthInMemory, d);
        Call(ctx, base, texture_align_dimensions, widthInMemory, heightInMemory, depthInMemory, bits, format, kind, isTiled);
    };
    if (copy == 0 && !allShared)
    {
        // The full size
        RoundSizes(width, height, Load32(depthAt));
        const bool isPlain = isTiled == 0 && (formatWord & kIsPacked) == 0 && (copies & kSharesSmallOnes) == 0 && kind == kFlat
                             && (Load32(texture + 44) & 0x3C0) == 0 && border == 0;
        if (isPlain)
        {
            // Only whole blocks of points, but no more room than needed
            Call(ctx, base, format_get_element_sizes, format, blockWidthAt, heightInMemory);
            const uint32_t blockHeight = Load32(heightInMemory);
            high = (blockHeight + height - 1) & ~(blockHeight - 1);
        }
        else
        {
            high = Load32(heightInMemory);
            deep = Load32(depthInMemory);
        }
        line = kind == 0 ? Load32(widthInMemory) * bits >> 3 : (first >> 22 & 0x1FF) * bits * 4 & 0x1FFFFFFC;
    }
    else
    {
        // How large this copy is
        const auto Halved = [&](uint32_t size) { return std::max(ShiftRight(size, copy), 1u) + border * 2; };
        Store32(widthAt, Halved(innerWidth));
        Store32(heightAt, Halved(innerHeight));
        Store32(depthAt, kind == kDeep ? Halved(Load32(depthAt) - border * 2) : 1);
        // Some textures are made of several pictures: six for the sides of a cube, for example
        constexpr uint32_t kCube = 18, kCubes = 19;
        uint32_t pictures = 1;
        if (const uint32_t type = Call(ctx, base, resource_get_kind, texture); type == kCube || type == kCubes)
        {
            const uint32_t step = 1u << (formatWord >> 9 & 2);
            pictures = ((Load32(texture + 36) >> 26) + step) & ~(step - 1);
        }
        // Go over all the copies before it, to find where it begins
        const uint32_t plus = allShared ? 1 : 0;
        int32_t widthPower = 31 - std::countl_zero(wide) + int32_t(plus), heightPower = 31 - std::countl_zero(high) + int32_t(plus);
        int32_t depthPower = 31 - std::countl_zero(deep) + int32_t(plus);
        const auto Lower = [](int32_t& power) {
            if (power != 0)
                --power;
        };
        line = Load32(blockWidthAt);
        for (int32_t left = int32_t(allShared ? copy : copy - 1); left >= 0; --left)
        {
            Lower(widthPower);
            Lower(heightPower);
            Lower(depthPower);
            const uint32_t w = PowerOf2(uint32_t(widthPower)), h = PowerOf2(uint32_t(heightPower)), d = PowerOf2(uint32_t(depthPower));
            RoundSizes(w, h, d);
            line = Load32(widthInMemory) * bits >> 3;
            high = Load32(heightInMemory);
            if ((w <= kSmallest || h <= kSmallest) && (copies & kSharesSmallOnes) != 0)
            {
                // From here on they share one block. The two last values have no register
                Store32(frame.Address(4), insideAt);
                Store32(frame.Address(12), blockWidthAt);
                const uint32_t inside = Call(ctx, base, sub_825A4458, uint32_t(left), w, h, d, line, line * high, format, widthInMemory);
                deep = Load32(depthInMemory);
                Store32(insideAt, inside);
                address += inside;
                break;
            }
            deep = Load32(depthInMemory);
            if (left > 0)
            {
                const uint32_t size = kind == kDeep ? (line * deep * high + kPage) & ~kPage : ((line * high + kPage) & ~kPage) * deep;
                address += size * pictures;
            }
        }
    }

    // Each picture begins at a new page of memory, 4096 bytes. The layers of a deep texture don't
    const uint32_t onePicture = line * high, inPages = (onePicture + kPage) & ~kPage;
    Store32(Load32(stack + 100), inPages * picture + address);
    Store32(lineOut, line);
    if (kind == kDeep)
    {
        Store32(pictureOut, onePicture);
        Store32(allOut, (onePicture * deep + kPage) & ~kPage);
    }
    else
    {
        Store32(pictureOut, inPages);
        Store32(allOut, inPages * deep);
    }
    Store32(widthOut, Load32(widthAt));
    Store32(Load32(stack + 84), Load32(heightAt));
    Store32(Load32(stack + 92), Load32(depthAt));
    Store32(insideOut, Load32(insideAt));
    return ctx.r3.u32;
})

// Collects the parts of the level and of its fixed things that are partly see-through, such as windows. They must be drawn last, from the
// back to the front, so each one also goes on the list that is sorted for that.
//   In:  r3 (byte) 1: put them on the sorted list, too
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82162958, see_through_parts_collect, {
    // The lists of what is seen, which view_collect_fixed_things makes: groups of things with the same shape, the things, and the rooms
    constexpr uint32_t kGroupCount = kRenderObjects + 91146, kGroups = kRenderObjects + 91148, kGroupSize = 12;
    constexpr uint32_t kThings = kRenderObjects + 103440, kThingSize = 16, kRoomCount = kRenderObjects + 121874, kRooms = kRenderObjects + 121876,
        kRoomSize = 16;
    constexpr uint32_t kDrawnWhole = 4, kHasBits = 8;  // bits of their entries: all of it is drawn; it is known which pieces are drawn
    constexpr uint32_t kBeginsSize = 18;
    // The lists that this function fills, and for the first one a second list with the order
    constexpr uint32_t kLoadedLevels = kDrawingSteps + 68;
    constexpr uint32_t kLevelParts = kLoadedLevels + 64, kLevelPartSize = 12, kMostLevelParts = 512, kLevelPartCount = kLevelParts + 6144;
    constexpr uint32_t kThingParts = kLevelPartCount + 4, kThingPartSize = 16, kMostThingParts = 1536;
    constexpr uint32_t kThingPartCount = kThingParts + 24576;
    constexpr uint32_t kOrderCount = kSortedParts + 1032;
    constexpr uint32_t kBlends = 4, kBitsOfView = 3;                                            // bits of the new entries
    constexpr uint32_t kDrawLevelPart = 0x8218F2C8, kDrawThingPart = 0x82182688, kCompareGroups = 0x82449890;  // functions
    constexpr uint32_t kForward = 0x8203AACC, kMostGroups = 1024;
    constexpr uint32_t kMaterials = 196, kMaterialCount = 192, kDefinitions = 436;  // in the tag of a part of the level ("sbsp")
    constexpr uint32_t kMeshSize = 76, kPartSize = 16, kPlaceSize = 48, kNoPlace = 0xFFFF;
    const uint32_t isSorted = ctx.r3.u32 & 0xFF;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2352);
    const uint32_t point = frame.Address(0), plane = frame.Address(16);
    const uint32_t groups = frame.Address(48), groupsLeft = groups + 2056, order = groups + 2060;
    const uint32_t begins = kRenderListBegins + Load32(kRenderListLevel) * kBeginsSize;
    const double zero = Real(kZero);
    // The tag of one part of the level, 108 bytes each in the scenario
    const auto Level = [&](int32_t part) {
        return TagData(Load32(Load32(Load32(kScenario) + 24) + uint32_t(part) * 108 + 12));
    };
    const auto Shader = [](uint32_t materials, uint32_t part) { return Load32(materials + uint32_t(Short(part)) * 36 + 12); };

    // Puts a part on the sorted list. Its place counts, and for a flat one also which way it faces
    const auto Sort = [&](double radius, uint32_t shader, uint32_t draw, uint32_t number) {
        ctx.f1.f64 = zero;
        ctx.f2.f64 = radius;
        Call(ctx, base, see_through_list_add, point, plane, 0u, uint32_t(Load8(TagData(shader) + 54)), draw, 0u, number);
    };
    // A part without a place of its own faces forward
    const auto FaceForward = [&] {
        Copy(plane, kForward, 12);
        StoreFloat(plane + 12, zero);
    };

    // The rooms: one mesh each, and its parts have different shaders. room: {bits, +2 (byte) part of the level, +3 (byte) room, .., +8 the mesh,
    // .., +12 a bit for each part}
    const auto CollectRoom = [&](uint32_t room) {
        const int32_t levelPart = Byte(room + 2);
        const uint32_t level = Level(levelPart);
        if (int32_t(Load32(level + kMaterialCount)) <= 0 || (Load16(room) & kHasBits) == 0)
            return;
        const uint32_t loaded = Load32(kLoadedLevels + uint32_t(levelPart) * 4), materials = Load32(level + kMaterials);
        const uint32_t mesh = Load32(loaded + 8) + Load16(room + 8) * kMeshSize;
        for (uint32_t j = 0; int32_t(j) < int32_t(Load32(mesh)); ++j)
        {
            const uint32_t part = Load32(mesh + 4) + j * kPartSize, count = Load32(kLevelPartCount);
            // Only parts that can be seen now, and as long as there is room in the list
            if (!BitIsSet(Load32(room + 12), j) || !IsDrawn(part, materials) || count >= kMostLevelParts)
                continue;
            const uint32_t shader = Shader(materials, part), added = kLevelParts + count * kLevelPartSize;
            // Note it: which level, room and mesh, and which part. What only has holes needs no sorting
            const bool blends = HasBlending(shader);
            Store16(added + 8, j);
            Store32(added, blends ? kBlends : Load16(room) & kBitsOfView);
            Store16(added + 6, Load16(room + 8));
            Store8(added + 4, Load8(room + 2));
            Store8(added + 5, Load8(room + 3));
            if (isSorted != 0 && blends)
            {
                // Its own place, if the level has one for it. The highest bit of the number doesn't count
                double radius = zero;
                FaceForward();
                Copy(point, kZeroVector, 12);
                if (const uint32_t own = Load16(part + 2); own != kNoPlace)
                {
                    // {where it faces, 16 bytes, +16 the middle, +28 the radius, ..}
                    const uint32_t from = Load32(loaded + 32) + (own & 0x7FFF) * kPlaceSize;
                    radius = Real(from + 28);
                    Copy(point, from + 16, 12);
                    Copy(plane, from, 16);
                }
                Sort(radius, shader, kDrawLevelPart, Load32(kLevelPartCount));
            }
            // It also stands in the list with the order, at its own place until that is sorted
            const uint32_t number = Load32(kLevelPartCount);
            Store16(kSortedParts + number * 2, number);
            Store16(kOrderCount, std::max<int32_t>(Load16(kOrderCount), int32_t(number + 1)));
            Store32(kLevelPartCount, number + 1);
        }
    };

    // Turns and moves the place of a part, and the plane in which it lies, with the thing that it belongs to. matrix: how the thing stands {scale,
    // +4 forward, +16 left, +28 up, +40 place}; from: as above. Gives the radius
    const auto MoveWithThing = [&](uint32_t matrix, uint32_t from) {
        const uint32_t place = matrix + 40;
        const double scale = Real(matrix), nx = Real(from), ny = Real(from + 4), nz = Real(from + 8);
        const double x = Single(scale * Real(from + 16)), y = Single(scale * Real(from + 20));
        const double z = Single(scale * Real(from + 24)), distance = Real(from + 12);
        const double radius = Real(from + 28);
        double normal[3];
        for (uint32_t axis = 0; axis < 3; ++axis)
        {
            const double forward = Real(matrix + 4 + axis * 4), left = Real(matrix + 16 + axis * 4);
            const double up = Real(matrix + 28 + axis * 4);
            const double sum = Single(left * y + Single(up * z + Single(forward * x)));
            StoreFloat(point + axis * 4, Single(sum + Real(place + axis * 4)));
            // The three sums of the direction aren't rounded in the same order
            if (axis == 0)
                normal[axis] = Single(up * nz + Single(forward * nx + Single(left * ny)));
            else if (axis == 1)
                normal[axis] = Single(up * nz + Single(left * ny + Single(forward * nx)));
            else
                normal[axis] = Single(left * ny + Single(forward * nx + Single(up * nz)));
        }
        for (uint32_t axis = 0; axis < 3; ++axis)
            StoreFloat(plane + axis * 4, normal[axis]);
        // How far the plane is from the middle of the world now
        double sum = Single(Real(place + 4) * normal[1]);
        sum = Single(Real(place + 8) * normal[2] + sum);
        sum = Single(scale * distance + sum);
        StoreFloat(plane + 12, Single(Real(place) * normal[0] + sum));
        return radius;
    };

    // One part of a mesh, for one of the things that have this shape. thing: {bits, +2 which thing, +4 of which part of the level, .., +8 (byte) how
    // much it has faded, .., +12 a bit for each part}
    const auto AddThingPart = [&](uint32_t thing, uint32_t group, uint32_t part, uint32_t index, uint32_t shader, uint32_t loaded) {
        const uint32_t flags = Load16(thing), number = Load32(kThingPartCount);
        if (!BitIsSet(Load32(thing + 12), index) || (flags & (kHasBits | kDrawnWhole)) == 0 || number >= kMostThingParts)
            return;
        const uint32_t added = kThingParts + number * kThingPartSize;
        const bool blends = True(Call(ctx, base, render_method_is_blended, shader));
        Store16(added + 10, index);
        Store32(added, blends ? kBlends : flags & kBitsOfView);
        Store16(added + 4, Load16(thing + 4));
        Store16(added + 8, Load16(group + 10));
        Store8(added + 12, Load8(thing + 8));
        Store16(added + 6, Load16(thing + 2));
        if (isSorted != 0 && blends)
        {
            const uint32_t matrix = Load32(Level(Byte(group)) + kDefinitions) + Load16(thing + 2) * 120u;
            double radius = zero;
            FaceForward();
            // Without a place of its own it counts from the thing's place
            if (const int32_t own = Short(part + 2); own == -1)
                Copy(point, matrix + 40, 12);
            else
                radius = MoveWithThing(matrix, Load32(loaded + 32) + uint32_t(own) * kPlaceSize);
            Sort(radius, shader, kDrawThingPart, Load32(kThingPartCount));
        }
        // One more in the list
        Store32(kThingPartCount, Load32(kThingPartCount) + 1);
    };
    // All things with the same shape: {(byte) part of the level, .., +6 its first thing on the list, +8 how many, +10 the mesh}
    const auto CollectGroup = [&](uint32_t group) {
        const int32_t levelPart = Byte(group);
        const uint32_t level = Level(levelPart);
        if (int32_t(Load32(level + kMaterialCount)) <= 0)
            return;
        const uint32_t loaded = Load32(kLoadedLevels + uint32_t(levelPart) * 4), materials = Load32(level + kMaterials);
        const uint32_t mesh = Load32(loaded + 8) + Load16(group + 10) * kMeshSize;
        const uint32_t firstThing = Load16(group + 6), endOfThings = firstThing + Load16(group + 8);
        for (uint32_t j = 0; int32_t(j) < int32_t(Load32(mesh)); ++j)
        {
            const uint32_t part = Load32(mesh + 4) + j * kPartSize;
            if (!IsDrawn(part, materials))
                continue;
            const uint32_t shader = Shader(materials, part);
            for (uint32_t k = firstThing; k < endOfThings; ++k)
                AddThingPart(kThings + k * kThingSize, group, part, j, shader, loaded);
        }
    };

    for (int32_t i = Load16(begins + 8); i < Load16(kRoomCount); ++i)
        CollectRoom(kRooms + uint32_t(i) * kRoomSize);

    // The groups of things are sorted first (one alone needs no sorting)
    const uint32_t firstGroup = Load16(begins + 4), count = (Load16(kGroupCount) - firstGroup) & 0xFFFF;
    Store32(order, 0);
    for (uint32_t i = 0; i < count && i < kMostGroups; ++i)
        Store16(groups + i * 2, firstGroup + i);
    Store16(groupsLeft, count);
    if (count >= 2)
        Call(ctx, base, shorts_sort, groups, count, kCompareGroups, Load32(order));
    for (uint32_t i = 0; i < Load16(groupsLeft); ++i)
        CollectGroup(kGroups + Load16(groups + i * 2) * kGroupSize);
    return ctx.r3.u32;
})

// Puts something see-through on the list of what is sorted by its distance and drawn from the back to the front. For a flat thing it also
// works out how much of the picture it covers, and nine points on it.
//   In:  r3 its place; r4 its plane {direction, distance}, or 0; f1 how much nearer it counts; f2 its radius; r6 which kind; r7 the
//        function that draws it; r8 and r9 for that function
//   Out: r3 = 1, or 0 if the list is full
// (name unconfirmed)
H3_REPLACE_INT(821634D0, see_through_list_add, {
    constexpr uint32_t kOrderCount = kTransparentOrder + 2056;
    constexpr uint32_t kEntrySize = 164, kMostEntries = 1024;
    constexpr uint32_t kPoints = 0x82024C00, kPointCount = 9;  // where on the flat thing the points are, two numbers each
    constexpr uint32_t kNotParallel = 0x820265BC;             // 0.9
    const uint32_t place = ctx.r3.u32, plane = ctx.r4.u32, kind = ctx.r6.u32, draw = ctx.r7.u32, first = ctx.r8.u32, second = ctx.r9.u32;
    const double nearer = ctx.f1.f64, radius = ctx.f2.f64;
    const uint32_t number = Load32(kTransparentThingCount), entry = kTransparentThings + number * kEntrySize;
    if (int32_t(number) >= int32_t(kMostEntries))
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t across = frame.Address(0), down = frame.Address(16), camera = frame.Address(32);
    Store16(kTransparentOrder + number * 2, number);
    if (int32_t(Load16(kOrderCount)) <= int32_t(number + 1))
        Store16(kOrderCount, number + 1);

    // A plane only counts with a direction and a size
    bool isFlat = false;
    if (plane != 0 && radius > Real(kAlmostNothing))
    {
        double square = Single(Real(plane + 4) * Real(plane + 4));
        square = Single(Real(plane) * Real(plane) + square);
        square = Single(Real(plane + 8) * Real(plane + 8) + square);
        isFlat = Single(std::sqrt(square)) > Real(kHalf);
    }
    Store8(entry, isFlat ? 1 : 0);
    Call(ctx, base, matrix4x3_from_current_view, camera);
    const uint32_t forward = camera + 4, left = camera + 16, up = camera + 28, cameraPlace = camera + 40;
    const double zero = Real(kZero);
    if (Load8(entry) == 0)
        StoreFloat(entry + 148, zero);
    else
    {
        const double x = Real(plane), y = Real(plane + 4), z = Real(plane + 8);
        // Let it face away from the camera: is the camera behind it?
        const uint32_t faces = entry + 20;
        double side = Single(y * Real(cameraPlace + 4));
        side = Single(x * Real(cameraPlace) + side);
        side = Single(z * Real(cameraPlace + 8) + side);
        side = Single(side - Real(plane + 12));
        if (side < zero)
        {
            for (uint32_t i = 0; i < 16; i += 4)
                StoreFloat(faces + i, -Real(plane + i));
        }
        else
            Copy(faces, plane, 16);

        // The nearer it is, and the more it faces the camera, the more it covers
        const uint32_t direction = down;
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(direction + i, Single(Real(place + i) - Real(cameraPlace + i)));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, direction);
        const double distance = ctx.f1.f64;
        double turned = Single(Real(faces + 8) * Real(forward + 8));
        turned = Single(Real(faces + 4) * Real(forward + 4) + turned);
        turned = -Single(Real(faces) * Real(forward) + turned);
        turned = ClampToUnit(turned);
        StoreFloat(entry + 148, Single(Single(Single(radius * radius) * turned) / distance));

        // Two directions along it, square to each other. Begin with one of the camera's that isn't the plane's own
        double alike = Single(y * Real(up + 4));
        alike = Single(x * Real(up) + alike);
        alike = Single(z * Real(up + 8) + alike);
        const uint32_t with = std::fabs(alike) < Real(kNotParallel) ? up : left;
        const double ax = Real(with), ay = Real(with + 4), az = Real(with + 8);
        const double sx = Single(z * ay - Single(y * az)), sy = Single(x * az - Single(z * ax)), sz = Single(y * ax - Single(x * ay));
        StoreFloat(across + 8, sz);
        StoreFloat(across + 4, sy);
        StoreFloat(across, sx);
        StoreFloat(down + 8, Single(x * sy - Single(y * sx)));
        StoreFloat(down, Single(y * sz - Single(z * sy)));
        StoreFloat(down + 4, Single(z * sx - Single(x * sz)));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, across);
        Call(ctx, base, vector3d_normalize, down);
        for (uint32_t i = 0; i < kPointCount; ++i)
        {
            const double u = Single(Real(kPoints + i * 8) * radius), v = Single(Real(kPoints + i * 8 + 4) * radius);
            for (uint32_t j = 0; j < 12; j += 4)
            {
                const uint32_t to = entry + 40 + i * 12 + j;
                StoreFloat(to, Single(Single(Real(across + j) * u) + Real(place + j)));
                StoreFloat(to, Single(Real(to) + Single(Real(down + j) * v)));
            }
        }
    }

    Store32(kTransparentThingCount, number + 1);
    Copy(entry + 8, place, 12);
    // How far it is from the camera, straight ahead
    double depth = Single(Single(Real(place + 8) - Real(cameraPlace + 8)) * Real(forward + 8));
    depth = Single(Single(Real(place + 4) - Real(cameraPlace + 4)) * Real(forward + 4) + depth);
    depth = -Single(Single(Real(place) - Real(cameraPlace)) * Real(forward) + depth);
    Store32(entry + 36, kind);
    Store32(entry + 152, draw);
    Store32(entry + 156, first);
    Store32(entry + 160, second);
    StoreFloat(entry + 4, Single(depth - nearer));
    return 1;
})

// Puts all parts of an object's model on the list of what is drawn, those that are see-through on the sorted one.
//   In:  r3 the view; r4 the object to draw {+0 how many regions, +4 its model, +8 a number for the shader, +13 which variant of each
//        region, .., +76 the object, +80 passed on}; r5 bits: 1 it may be see-through, 64 passed on; r6 1: also use the sorted list;
//        r7 1: it is seen through its shield, too; r8 which kind of shield
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82163DF0, model_parts_add_sorted, {
    constexpr uint32_t kDrawPart = 0x82180598, kDrawShield = 0x824696B0;    // functions that draw one entry of it
    constexpr uint32_t kTypeIsLit = 0x82024B5C;
    constexpr uint32_t kDecalShader = 0x726D6420;  // 'rmd '
    constexpr uint32_t kMaySort = 1, kIsLit = 16, kIsDecal = 32, kBlends = 4;
    const uint32_t view = ctx.r3.u32, drawn = ctx.r4.u32, isSorted = ctx.r6.u32 & 0xFF, whichShield = ctx.r8.u32;
    const bool hasShield = (ctx.r7.u32 & 0xFF) != 0;
    uint32_t bits = ctx.r5.u32;
    const uint32_t passedToDraw = bits >> 6 & 1;
    GuestFrame frame(ctx, base, 224);
    const uint32_t tag = TagData(Load32(drawn + 4)), geometry = tag + 100, materials = Load32(tag + 76), place = frame.Address(56);
    if (int32_t(Load32(tag + 72)) <= 0)
        return view;  // it has no materials, so there is nothing to see
    const uint32_t object = Data(ctx, Load32(drawn + 76));
    if (Load8(kTypeIsLit + uint32_t(Byte(object + 154))) != 0)
        bits |= kIsLit;
    uint32_t shieldShader = 0;
    if (hasShield)
        shieldShader = Call(ctx, base, object_definition_get_shield_impact_override, Load32(object), whichShield);
    if (int32_t(Load32(drawn)) <= 0)
        return ctx.r3.u32;

    uint32_t seeThrough = Load32(kDrawListData);
    for (uint32_t region = 0; int32_t(region) < int32_t(Load32(drawn)); ++region)
    {
        const uint32_t variant = Load8(drawn + 13 + region);
        if (variant == 255)
            continue;  // this region isn't shown
        const uint32_t mesh = Load32(geometry + 8) + variant * 76;  // {how many parts, +4 where, .., +44 flags}
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(mesh)); ++i)
        {
            const uint32_t part = Load32(mesh + 4) + i * 16;
            if (!IsDrawn(part, materials))
                continue;
            const int32_t material = Short(part);
            const uint32_t shader = Load32(materials + uint32_t(material) * 36 + 12);
            const uint32_t group = uint32_t(Short(Load32(kTagAddresses) + (shader & 0xFFFF) * 8));
            const bool isDecal = Load32(Load32(Load32(kTagTable) + 4) + group * 16) == kDecalShader;
            const bool blends = HasBlending(shader) && !isDecal;
            // Remember if anything of this is see-through
            seeThrough |= Load16(TagData(shader) + 52) >> 2 & 1;
            uint32_t how = blends ? kBlends : bits;
            if (isDecal)
                how = (bits & ~kMaySort) | kIsDecal;
            const uint32_t instance =
                Call(ctx, base, render_object_part_add, view, drawn, Load32(drawn + 80), variant, i, region, uint32_t(material), how);
            if (isSorted == 0 || (bits & kMaySort) == 0 || (!blends && !hasShield))
                continue;
            // The part's own middle, if it has one
            Copy(place, kZeroVector, 12);
            if (const int32_t own = Short(part + 2); own != -1 && (Load8(mesh + 44) & 2) == 0)
                Copy(place, Load32(geometry + 32) + uint32_t(own) * 48 + 16, 12);
            // Three more values have no register
            const auto Sort = [&](uint32_t passedOn, uint32_t kind, uint32_t draw) {
                Store8(frame.Address(7), passedOn);
                Store8(frame.Address(15), kind);
                Store32(frame.Address(20), draw);
                Call(ctx, base, draw_list_add_see_through_part, geometry, mesh, part, region, Load32(drawn + 8), view, instance, place);
            };
            if (blends)
                Sort(passedToDraw, Load8(TagData(shader) + 54), kDrawPart);
            if (hasShield)
            {
                Sort(0, 3, kDrawShield);
                Store32(TlsSlot(ctx, tls::kRenderObject) + instance * 28 + 16412, shieldShader);
            }
        }
    }
    Store32(kDrawListData, seeThrough);
    return ctx.r3.u32;
})

// Prepares the effects that are drawn over one player's picture (such as a visor or blood): where on the display the picture is, how the
// shaders turn a place on the screen into one in a texture, and which textures they need.
//   In:  r3 which player's part of the screen; f1 passed on to the shaders; r5 (byte) 1: draw one of the player's own layers; r6 (byte)
//        1: the camera's zoom counts
//   Out: r3 = 1, or 0 if there is nothing to draw
// (name unconfirmed)
H3_REPLACE_INT(821665F8, screen_layer_prepare, {
    constexpr uint32_t kPlayerViewSize = 10368;
    constexpr uint32_t kCorner = 0x831DB08C, kOtherSide = 0x831DB084, kMiddle = 0x831DB07C, kSlope = 0x831DB074;
    constexpr uint32_t kEffectPlace = 1, kMaskPlace = 22;  // places for textures
    const uint32_t user = ctx.r3.u32;
    const bool drawsLayer = True(ctx.r5.u32), zooms = True(ctx.r6.u32);
    const uint32_t displays = Load32(kDisplaySettings);
    if (displays == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 512);
    const uint32_t display = Load32(displays + 4) + Call(ctx, base, output_user_find_state_entry, user) * 520;
    if (int32_t(Load32(display + 116)) < 1)
        return 0;
    const uint32_t player = TlsSlot(ctx, tls::kChudUserData) + user * kPlayerViewSize + 3848, view = Load32(kViewNow) + 4;
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    Store32(kDisplayNow + 168, user);
    Store32(kDisplayNow + 172, Call(ctx, base, output_user_find_state_entry, user));
    const uint32_t size = Load32(player + 1832);  // full screen, half, a quarter
    Store32(kDisplayNow + 156, size);
    const uint32_t measures = Call(ctx, base, output_user_find_state_flag_entry, user, size);
    const double passedOn = ctx.f1.f64;  // the functions called so far leave it alone
    Store32(kDisplayNow + 144, measures);
    Store64(kDisplayNow + 148, Load64(measures + 24));
    Store64(kDisplayNow + 128, Load64(view + 56));

    // The borders of the picture {top, left, bottom, right}. Some displays leave a part at each side free
    const uint32_t top = kDisplayNow + 128, leftSide = kDisplayNow + 130, bottom = kDisplayNow + 132, rightSide = kDisplayNow + 134;
    const auto Narrow = [&](uint32_t from, uint32_t to, uint32_t shareAt) {
        const double length = ToReal(Short(to) - Short(from));
        const uint32_t part = ToWhole(Single(Single(length * Real(shareAt)) * half));
        const uint32_t begin = Load16(from) + part, end = Load16(to) - part;
        Store16(from, begin);
        Store16(to, end);
    };
    Narrow(leftSide, rightSide, measures + 48);
    Narrow(top, bottom, measures + 52);

    // What follows are factors for the shaders: places on the display are divided by the size of the whole picture, and multiplied by
    // the size of the one that is wanted
    const auto Number = [](uint32_t at) { return Single(double(Short(at))); };
    const auto Sum = [&](uint32_t a, uint32_t b) { return Single(double(Short(view + a) + Short(view + b))); };
    const auto ViewNumber = [&](uint32_t offset) { return Number(view + offset); };
    const auto Scaled = [](double value, double whole, double wanted) { return Single(Single(value / whole) * wanted); };
    const double wideAll = ViewNumber(74), highAll = ViewNumber(72);  // the whole picture
    const double x0 = ViewNumber(86), y0 = ViewNumber(84), x1 = ViewNumber(90), y1 = ViewNumber(88);
    const double boxLeft = ViewNumber(70), boxTop = ViewNumber(68);
    StoreFloat(kDisplayNow, x0);
    StoreFloat(kDisplayNow + 4, x1);
    StoreFloat(kDisplayNow + 8, y0);
    StoreFloat(kDisplayNow + 12, y1);
    // The same four borders, once for a picture that ends at (x1, y1), and once for the whole one
    const auto StoreBorders = [&](uint32_t to, double wide, double high) {
        StoreFloat(to, Scaled(ViewNumber(78), wideAll, wide));
        StoreFloat(to + 4, Scaled(ViewNumber(82), wideAll, wide));
        StoreFloat(to + 8, Scaled(ViewNumber(76), highAll, high));
        StoreFloat(to + 12, Scaled(ViewNumber(80), highAll, high));
    };
    struct Box
    {
        double left, right, top, bottom;
    };
    const auto PlayerBox = [&](double wide, double high) {
        return Box{Scaled(Sum(50, 64), wideAll, wide), Scaled(Sum(54, 64), wideAll, wide), Scaled(Sum(48, 66), highAll, high),
                   Scaled(Sum(52, 66), highAll, high)};
    };
    const auto StoreBox = [](uint32_t to, const Box& box) {
        StoreFloat(to, box.left);
        StoreFloat(to + 4, box.right);
        StoreFloat(to + 8, box.top);
        StoreFloat(to + 12, box.bottom);
    };
    const double pictureLeft = Number(leftSide), pictureRight = Number(rightSide), pictureTop = Number(top), pictureBottom = Number(bottom);
    const auto PictureBox = [&](double wide, double high) {
        return Box{Scaled(pictureLeft, wideAll, wide), Scaled(pictureRight, wideAll, wide), Scaled(pictureTop, highAll, high),
                   Scaled(pictureBottom, highAll, high)};
    };
    StoreBorders(kDisplayNow + 16, x1, y1);
    const Box playerBox = PlayerBox(x1, y1), playerBoxOfAll = PlayerBox(wideAll, highAll);
    StoreBox(kDisplayNow + 32, playerBox);
    StoreBox(kDisplayNow + 48, PictureBox(x1, y1));
    StoreFloat(kDisplayNow + 64, boxLeft);
    StoreFloat(kDisplayNow + 68, wideAll);
    StoreFloat(kDisplayNow + 72, boxTop);
    StoreFloat(kDisplayNow + 76, highAll);
    StoreBorders(kDisplayNow + 80, wideAll, highAll);
    StoreBox(kDisplayNow + 96, playerBoxOfAll);
    StoreBox(kDisplayNow + 112, PictureBox(wideAll, highAll));
    StoreFloat(kDisplayNow + 136, ToReal(Load32(measures + 16)));
    StoreFloat(kDisplayNow + 140, ToReal(Load32(measures + 20)));
    StoreFloat(kDisplayNow + 160, passedOn);

    const double wideShare = Real(measures + 40), highShare = Real(measures + 44);
    if (wideShare != zero && highShare != zero)
    {
        // The display only uses a part in the middle: move the borders there
        const double sideStart = Single(Single(one - wideShare) * half), topStart = Single(Single(one - highShare) * half);
        const double sideEnd = Single(one - sideStart), topEnd = Single(one - topStart);
        const auto Middle = [&](double wide, double high) {
            return Box{Single(wide * sideStart), Single(sideEnd * wide), Single(high * topStart), Single(topEnd * high)};
        };
        const auto StoreInner = [&](uint32_t to, uint32_t innerTo, const Box& middle, const Box& player_) {
            StoreBox(to, middle);
            StoreFloat(innerTo, player_.left > middle.left ? player_.left : middle.left);
            StoreFloat(innerTo + 8, player_.top > middle.top ? player_.top : middle.top);
            StoreFloat(innerTo + 4, player_.right > middle.right ? middle.right : player_.right);
            StoreFloat(innerTo + 12, player_.bottom > middle.bottom ? middle.bottom : player_.bottom);
        };
        const Box middle = Middle(Single(wideAll - boxLeft), Single(highAll - boxTop));
        StoreInner(kDisplayNow + 16, kDisplayNow + 48, Middle(Single(x1 - x0), Single(y1 - y0)), playerBox);
        StoreInner(kDisplayNow + 80, kDisplayNow + 112, middle, playerBoxOfAll);
        // And keep the picture inside of it. The display's own corner is at (+64, +66)
        const auto StoreWhole = [](uint32_t to, double value) { Store16(to, ToWhole(value)); };
        const double fromLeft = Single(middle.left - ViewNumber(64)), fromTop = Single(middle.top - ViewNumber(66));
        StoreWhole(leftSide, pictureLeft > fromLeft ? pictureLeft : fromLeft);
        StoreWhole(top, pictureTop > fromTop ? pictureTop : fromTop);
        const double toRight = Single(middle.right - ViewNumber(64)), toBottom = Single(middle.bottom - ViewNumber(66));
        StoreWhole(rightSide, pictureRight > toRight ? toRight : pictureRight);
        StoreWhole(bottom, pictureBottom > toBottom ? toBottom : pictureBottom);
    }

    // The shape of the view, once as it is and once with the zoom: how far apart are its sides?
    const uint32_t zoomAt = kDisplayNow + 164, shape = frame.Address(192), zoomed = frame.Address(80);
    StoreFloat(zoomAt, zooms ? zero : Real(player + 1296));
    Call(ctx, base, view_set_shape, shape);
    Call(ctx, base, screen_effect_constants_set, shape);
    if (zooms)
    {
        const auto FindPoint = [&](double across, double down, uint32_t to) {
            ctx.f1.f64 = across;
            ctx.f2.f64 = down;
            Call(ctx, base, projection_get_point, zoomed, ctx.r4.u32, ctx.r5.u32, to);
        };
        StoreFloat(zoomAt, Real(player + 1296));
        Call(ctx, base, view_set_shape, zoomed);
        FindPoint(zero, one, kCorner);
        FindPoint(one, zero, kOtherSide);
        FindPoint(half, one, kMiddle);
        const double shortest = Real(kAlmostNothing);  // never divide by 0
        const auto AtLeast = [&](double value) { return value < shortest ? shortest : value; };
        const double wide = AtLeast(Single(Real(kOtherSide) - Real(kCorner)));
        const double high = AtLeast(Single(Real(kOtherSide + 4) - Real(kCorner + 4)));
        const double slopeAcross = Single(Single(Real(kMiddle) - Real(kCorner)) / wide);
        const double slopeDown = Single(Single(Real(kMiddle + 4) - Real(kCorner + 4)) / high);
        StoreFloat(kSlope, slopeAcross);
        StoreFloat(kDisplayNow + 180, Single(slopeAcross * Real(kDisplayNow + 136)));
        StoreFloat(zoomAt, zero);
        StoreFloat(kSlope + 4, slopeDown);
        StoreFloat(kDisplayNow + 184, Single(slopeDown * Real(kDisplayNow + 140)));
    }

    // The textures: first the effect's own
    const uint32_t texture = frame.Address(8), picture = frame.Address(24);
    const auto SetFilter = [&](uint32_t slot, uint32_t filter) {
        const uint32_t settings = kSamplerSettings + slot * 4;
        if (Load32(settings) == filter)
            return;
        Store32(settings, filter);
        Call(ctx, base, texture_set_filter_mode, Load32(kDevice), slot, filter, filter);
    };
    if (const uint32_t bitmap = Load32(display + 232); bitmap != kNone)
    {
        const uint32_t chosen = frame.Address(56);
        Store32(texture, kNone);
        Call(ctx, base, bitmap_get_image_texture, bitmap, 0u, texture, picture, 0u);
        Store32(chosen, Load32(texture));
        Call(ctx, base, device_choose_texture, kEffectPlace, chosen);
        Call(ctx, base, device_set_texture_clamp, kEffectPlace, 0u, 0u, 0u);
        SetFilter(kEffectPlace, 2);
    }
    if (Load8(player + 1301) != 0)
    {
        // The player's color changes: begin with the old one
        const uint32_t fade = player + 1316;
        Store8(fade, 1);
        Copy(fade + 4, player + 1304, 12);
        ctx.f1.f64 = one;
        Call(ctx, base, screen_mark_find_place, fade);
    }
    if (const uint32_t bitmap = Load32(display + 248); bitmap != kNone)
    {
        const uint32_t chosen = frame.Address(52);
        Store32(texture, kNone);
        Call(ctx, base, bitmap_get_image_texture, bitmap, 0u, texture, picture, 0u);
        Store32(frame.Address(64), Load32(texture));
        Store32(chosen, Load32(texture));
        Call(ctx, base, device_choose_texture, kMaskPlace, chosen);
        SetFilter(kMaskPlace, 1);
        Call(ctx, base, device_set_texture_clamp, kMaskPlace, 0u, 0u, 0u);
        SetFilter(kMaskPlace, 1);
    }

    if (drawsLayer)
        Call(ctx, base, layer_prepare, player + 1360);
    else
    {
        // The usual way of mixing: by how opaque the new color is
        constexpr uint32_t kByOpacity = 3;
        if (Load32(kBlendWay) != kByOpacity)
        {
            const uint32_t device = Load32(kDevice);
            Store32(kBlendWay, kByOpacity);
            Call(ctx, base, device_set_blend_enable, device, 1u);
            Call(ctx, base, device_set_blend_operation, device, 0u);
            Call(ctx, base, device_set_source_blend, device, 6u);
            Call(ctx, base, device_set_destination_blend, device, 7u);
        }
        const uint32_t off = frame.Address(60), alsoOff = frame.Address(48);
        Store32(off, 0);
        Store32(alsoOff, 0);
        Call(ctx, base, D3D_SetShaderConstantB, Load32(kDevice), 7u, off, 1u);
        Call(ctx, base, device_set_bool_constants, Load32(kDevice), 7u, alsoOff, 1u);
    }
    if (zooms)
        Call(ctx, base, shader_set_constants, 33u, 4u, player + 1768);
    Call(ctx, base, device_set_high_precision_blend_all);
    Call(ctx, base, rasterizer_set_depth_mode, 2u);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    return 1;
})

// Clears a part of the picture: its colors, its depths, or both. The chip does that by drawing one large rectangle.
//   In:  r3 the device; r4 what to clear: bits 0 to 3 one of the four pictures with colors, 16 and 32 the depths; r5 the part {left, top,
//        right, bottom}; r6 the color, or 0; f1 the depth; r8 the number that is stored with the depth
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82168F38, device_clear_with_rectangle, {
    constexpr uint32_t kColorBits = 15, kDepthBits = 48, kUsualColor = 0x82000AF8;
    constexpr uint32_t kSetPieces = 0xC0006000, kReset = 0xC0003B00;                    // commands
    constexpr uint32_t kVertexShader = 0xC01C2B00, kPixelShader = 0xC00A2B00;           // a shader that is part of the commands
    constexpr uint32_t kVertexProgram = 0x82005768 + 40, kVertexProgramSize = 108, kPixelProgram = 0x82005768, kPixelProgramSize = 36;
    const uint32_t device = ctx.r3.u32, part = ctx.r5.u32, stencil = ctx.r8.u32;
    const double depth = ctx.f1.f64;
    uint32_t what = ctx.r4.u32, color = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    if (color == 0)
    {
        color = frame.Address(32);
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(color + i, Real(kUsualColor));
    }
    if (Load32(device + 12448) == 0)
    {
        // There is no picture with depths
        what &= ~kDepthBits;
        if (what == 0)
            return device;
    }
    // Not outside of the part that the device draws in {+12640 left, top, width, height}, nor outside of the one that is allowed now
    const auto Whole32 = [&](uint32_t offset) { return ppc::Fctiwz(Real(device + offset)); };
    const auto Word = [](uint32_t at) { return int32_t(Load32(at)); };
    const int32_t drawLeft = Whole32(12640), drawTop = Whole32(12644);
    int32_t left = std::max(Word(part), drawLeft), top = std::max(Word(part + 4), drawTop);
    int32_t right = std::min(Word(part + 8), int32_t(uint32_t(Whole32(12648)) + uint32_t(drawLeft)));
    int32_t bottom = std::min(Word(part + 12), int32_t(uint32_t(Whole32(12652)) + uint32_t(drawTop)));
    if (Load32(device + 11848) != 0)
    {
        left = std::max(left, Word(device + 12668));
        top = std::max(top, Word(device + 12672));
        right = std::min(right, Word(device + 12676));
        bottom = std::min(bottom, Word(device + 12680));
    }
    if (right <= left || bottom <= top)
        return device;

    // Send what has changed, but not the shaders: they are replaced here anyway
    const uint32_t settingsAt = device + 16, texturesAt = device + 24, restAt = device + 32;
    if (const uint64_t settings = Load64(settingsAt); settings != 0)
    {
        if ((Load64(device + 40) & settings) != 0)
        {
            Call(ctx, base, device_send_depth_settings, device, Whole{settings}, Load32(device + 10560));
            Store64(settingsAt, ctx.r3.u64);
        }
        const auto Send = [&](uint32_t lowest, uint32_t number, uint32_t command, uint32_t values) {
            if (SendChanged(ctx, base, device, Load64(settingsAt), lowest, number, command, values))
                Store64(settingsAt, Load64(settingsAt) & ~(((uint64_t(1) << number) - 1) << lowest));
        };
        Send(0, 12, 8704, 10548);
        Send(12, 5, 8576, 10528);
        Send(42, 16, 8192, 10368);
        Send(21, 21, 8448, 10444);
    }
    if (SendChanged(ctx, base, device, Load64(texturesAt), 34, 21, 8832, 10596))
        Store64(texturesAt, Load64(texturesAt) & ~(uint64_t(0x1FFFFF) << 34));
    if (SendChanged(ctx, base, device, Load64(restAt), 0, 38, 8960, 10680))
        Store64(restAt, Load64(restAt) >> 38 << 38);

    // Two small shaders that only fill
    uint32_t at = CommandPlace(ctx, base, device);
    const auto Put = [&](std::initializer_list<uint32_t> words) {
        for (const uint32_t word : words)
            Store32(at += 4, word);
    };
    const auto PutProgram = [&](uint32_t program, uint32_t size) {
        Call(ctx, base, memory_copy, at + 4, program, size);
        at += size;
    };
    const auto NextPlace = [&] {
        Store32(device + 48, at);
        at = CommandPlace(ctx, base, device);
    };
    Put({kSetPieces, Load32(device + 12700), kReset, 768, kVertexShader, 0, kVertexProgramSize / 4});
    PutProgram(kVertexProgram, kVertexProgramSize);
    NextPlace();
    Put({kPixelShader, 1, kPixelProgramSize / 4});
    PutProgram(kPixelProgram, kPixelProgramSize);
    Put({0x00012180, 0x10010001, 0});
    NextPlace();
    // Settings for filling, each with its number for the chip first; and note that they differ from the device's now
    Put({0x00022100, 0xFFFF, 0, 0, 8851, 0, 0x00022204, 0x10000, 0x10000, 768, 8978, 0xFFFF, 8205, 0});
    constexpr uint64_t kOne64 = 1;
    Store64(settingsAt, Load64(settingsAt) | kOne64 << 41 | kOne64 << 40 | kOne64 << 39 | kOne64 << 44 | 0xE0 | 0x180000);
    Store64(texturesAt, Load64(texturesAt) | kOne64 << 35);
    Store64(restAt, Load64(restAt) | 0x80000);
    Store32(device + 48, at);

    // Fill one of the pictures, and the depths with the first one. The last value has no register
    const auto Fill = [&](uint32_t picture) {
        Store32(frame.Address(12), stencil);
        ctx.f1.f64 = depth;
        Call(ctx, base, device_clear, device, what, picture, uint32_t(left), uint32_t(top), uint32_t(right), uint32_t(bottom), color);
    };
    if ((what & kColorBits) == 0)
        Fill(kNone);
    else
    {
        at = CommandPlace(ctx, base, device);
        Put({8452, 0xFFFF, 8706, 0, 8705, 0x00010001});
        Store32(device + 48, at);
        Store64(settingsAt, Load64(settingsAt) | kOne64 << 37 | 0x600);
        for (uint32_t i = 0; i < 4; ++i)
            if ((what >> i & 1) != 0 && Load32(device + 12432 + i * 4) != 0)
            {
                Fill(i);
                what &= ~kDepthBits;
            }
    }
    // Back to the part of the picture that was set before: two numbers with 15 bits in each word
    const auto Low = [](uint32_t word) { return uint32_t(int32_t(word << 17) >> 17); };
    const auto High = [](uint32_t word) { return uint32_t(int32_t(word << 1) >> 17); };
    const uint32_t corner = Load32(device + 10436), otherCorner = Load32(device + 10440);
    const uint32_t result = Call(ctx, base, device_set_draw_area, device, Low(corner), High(corner), Low(otherCorner), High(otherCorner));
    Store8(device + 10941, Load8(device + 10941) | 4);
    Store64(settingsAt, Load64(settingsAt) | 0x20000);
    return result;
})

// Lets the graphics chip draw corners that the caller is going to write directly into the memory that this function gives.
//   In:  r3 the device; r4 what the corners form; r5 how many; r6 how many bytes each of them has
//   Out: r3 = where to write them, or 0 if there is no room
// (name unconfirmed)
H3_REPLACE_INT(8216E068, device_begin_corners_for_caller, {
    constexpr uint64_t kVertexShader = 0x80000;
    const uint32_t device = ctx.r3.u32, shape = ctx.r4.u32, corners = ctx.r5.u32, cornerSize = ctx.r6.u32;
    const uint32_t words = corners * cornerSize >> 2, sizeAt = device + 12520, texturesAt = device + 24;
    GuestFrame frame(ctx, base, 96);
    // If the size of a corner isn't what the vertex shader was made for, it must be adapted
    const uint32_t before = Load8(sizeAt), size = cornerSize >> 2 & 0xFF;
    Store8(sizeAt, size);
    if (size != Load8(device + 11824) && Load32(device + 12688) != 0)
        Store64(device + 16, Load64(device + 16) | kVertexShader);
    // The first texture place isn't sent: the corners will be there
    Store64(texturesAt, Load64(texturesAt) & ~uint64_t(1));
    SendAllChanges(ctx, base, device);

    Store8(sizeAt, before);
    uint32_t at = CommandPlace(ctx, base, device);
    const uint32_t room = Call(ctx, base, device_get_constant_room, device, words, 16u);
    if (room == 0)
    {
        Store32(device + 48, at);
        return 0;
    }
    // First corner 0; then where the corners are, and how many bytes; the lowest bits say what kind of memory it is
    const uint32_t sizeWord = 0x10000002 | (words << 2 & 0x03FFFFFC);
    for (const uint32_t word : {8450u, 0u, 0x000548BAu, 1u, 0u, 1u, 0u, ChipPlace(room) | 3, sizeWord, 0x00025000u, 0u, 0u, 0u})
        Store32(at += 4, word);
    uint32_t leftover = 0;
    at = PutDraw(ctx, base, device, at, shape, corners, leftover);
    Store64(texturesAt, Load64(texturesAt) | 1);
    Store32(device + 13428, at);
    Store32(device + 13432, room);
    Store32(device + 13440, words);
    return room;
})

namespace
{
    // Rows of numbers for a shader, four in each. Which bit of the device says that they have changed is worked out once {the bit, +8 which
    // of its five groups}
    struct ShaderRows
    {
        uint32_t noteAt;       // where that note is
        uint32_t whenReady;    // the bit of kRowsReady that says it was worked out
        uint64_t changedBit;
        uint32_t group;
        uint32_t numbersAt;    // in the device
    };
    constexpr uint32_t kRowsReady = 0x831DB0E0;

    // Marks the rows as changed
    void NoteRowsChanged(const ShaderRows& rows)
    {
        const uint32_t group = Load32(kDevice) + Load32(rows.noteAt + 8) * 8;
        Store64(group, Load64(group) | Load64(rows.noteAt));
    }
    void PrepareRows(const ShaderRows& rows)
    {
        const uint32_t ready = Load32(kRowsReady);
        if ((ready & rows.whenReady) != 0)
            return;
        Store32(kRowsReady, ready | rows.whenReady);
        Store64(rows.noteAt, rows.changedBit);
        Store32(rows.noteAt + 8, rows.group);
    }
}

// Draws the grass and other small plants of the rooms that can be seen, as far as they are near enough.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8216F100, grass_draw, {
    constexpr uint32_t kWind = 0x8281DC34;
    constexpr uint32_t kVisible = kViewNotes + 0x30E70;  // where the address of what can be seen is
    constexpr uint32_t kShaders = 0x8204BA94, kShape = 0x827372EC;
    constexpr uint32_t kCornerKinds = 0x82024F38, kCornerSizes = 0x82024F14;  // which kind of corners a list has, and how large they are
    constexpr uint32_t kFadeLength = 0x820226CC, kTwo = 0x820242D8;           // 0.7; 2
    constexpr uint32_t kAllColors = 15, kGrassShader = 9;
    constexpr ShaderRows kFade{0x831DB0A0, 1, 4, 0, 5840}, kWaves{0x831DB0B0, 2, 2, 0, 5904};
    constexpr ShaderRows kColors{0x831DB0C0, 4, uint64_t(1) << 60, 1, 6224}, kPlace{0x831DB0D0, 8, 8, 0, 5760};
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    if (Real(kGraphicsChoices + 8) == zero)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 272);
    const uint32_t cameraCopy = frame.Address(32), levelPartAt = frame.Address(12), wholeAt = frame.Address(0);

    // In which room is the camera? Each part of the level can have settings of its own
    Copy(cameraCopy, Load32(kViewNow) + 332, 12);
    const double cameraX = Real(cameraCopy), cameraY = Real(cameraCopy + 4), cameraZ = Real(cameraCopy + 8);
    int32_t cameraPart = -1;
    if (const uint32_t leaf = Call(ctx, base, level_find_leaf_of_point, cameraCopy, levelPartAt); leaf != kNone)
        cameraPart = int8_t(Call(ctx, base, structure_bsp_leaf_get_cluster_reference, Load32(levelPartAt), leaf) >> 8);
    const uint32_t settingsTag = cameraPart == -1 ? Load32(Load32(kGameGlobalsTag) + 1304)
                                                  : Load32(Load32(Load32(kScenario) + 24) + uint32_t(cameraPart) * 108 + 100);
    const uint32_t settings = settingsTag == kNone ? 0 : TagData(settingsTag);
    if (settings != 0)
        Call(ctx, base, grass_wind_update, settings, kWind);
    Call(ctx, base, rasterizer_set_depth_mode, 0u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), kAllColors);
    Call(ctx, base, decorator_wind_send, settings);
    Call(ctx, base, stencil_choose_way, kGrassShader);
    // No light yet: white, from nowhere
    Store32(kPaletteLightNow, kNone);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        StoreFloat(kPaletteLight + i, one);
        StoreFloat(kPaletteLight + 16 + i, i == 8 ? one : zero);
    }
    StoreFloat(kPaletteLight + 12, zero);
    StoreFloat(kPaletteLight + 28, zero);

    int32_t lastPart = -1, lastRoom = -1;
    const int32_t rooms = Short(Load32(kVisible) + 3376);
    for (int32_t i = 0; i < rooms; i = int16_t(i + 1))
    {
        const uint32_t visible = Load32(kVisible), entry = visible + 3378 + uint32_t(i) * 26;
        const int32_t part = Byte(entry), room = Load8(entry + 1);
        if (part == lastPart && room == lastRoom)
            continue;
        lastPart = part;
        lastRoom = room;
        const uint32_t scenario = Load32(kScenario), level = TagData(Load32(Load32(scenario + 24) + uint32_t(part) * 108 + 12));
        const uint32_t cluster = Load32(level + 184) + uint32_t(room) * 220;
        if (int32_t(Load32(cluster + 172)) > 0)
            if (const uint32_t light = Call(ctx, base, packed_entry_byte, scenario, Load32(kZoneSet), uint32_t(part), uint32_t(room));
                light != kNone)
                Call(ctx, base, render_set_palette_light, light);

        // Its patches of grass {how many plants, +2 which kind, +3 where the corners are, +4, +8 eight numbers for the shader; +20 is
        // also how large it is, and +36 its middle}
        for (uint32_t j = 0; int32_t(j) < int32_t(Load32(cluster + 172)); ++j)
        {
            Call(ctx, base, rasterizer_set_alpha_to_coverage, 1u);
            const uint32_t patch = Load32(cluster + 176) + j * 48, middle = patch + 36;
            const uint32_t kind = Load32(level + 448) + Load8(patch + 2) * 16;
            if (Load16(patch) == 0 || Load32(kind + 12) == kNone)
                continue;
            const uint32_t plant = TagData(Load32(kind + 12));
            if (Load32(plant + 12) == kNone)
                continue;
            // Between two distances it fades out. With a zoom, both are farther away
            Call(ctx, base, view_get_detail_scale);
            const double farther = Single(Real(kGraphicsChoices + 8) / ctx.f1.f64), size = Real(patch + 20);
            const double end = Single(Real(plant + 104) * farther), begin = Single(Real(plant + 100) * farther);
            const double dy = Single(Real(middle + 4) - cameraY), dz = Single(Real(middle + 8) - cameraZ);
            const double dx = Single(Real(middle) - cameraX);
            const double most = Single(Single(one - Real(plant + 108)) * Single(size + end));
            const double distance = Single(std::sqrt(Single(dx * dx + Single(dz * dz + Single(dy * dy)))));
            if (distance > most)
                continue;
            ctx.f1.f64 = size;
            ctx.r7.u64 = wholeAt;
            if (!True(Call(ctx, base, windows_test_ball, visible, uint32_t(i), middle)))
                continue;

            // The numbers for the shaders
            Call(ctx, base, device_choose_own_shader, Load32(kShaders + Load8(plant + 49) * 4), 15u, 0u, 0u);
            PrepareRows(kFade);
            const uint32_t device = Load32(kDevice);
            const auto SendRow = [&](uint32_t to, uint32_t from) {
                for (uint32_t k = 0; k < 16; k += 4)
                    StoreFloat(device + to + k, Real(from + k));
            };
            const double slope = Single(Real(kFadeLength) / Single(begin - end));
            StoreFloat(device + kFade.numbersAt + 8, zero);
            StoreFloat(device + kFade.numbersAt + 12, zero);
            StoreFloat(device + kFade.numbersAt, slope);
            StoreFloat(device + kFade.numbersAt + 4, -Single(slope * begin - one));
            SendRow(kFade.numbersAt + 16, plant + 52);
            NoteRowsChanged(kFade);
            PrepareRows(kWaves);
            SendRow(kWaves.numbersAt, plant + 68);
            NoteRowsChanged(kWaves);
            PrepareRows(kColors);
            SendRow(kColors.numbersAt, plant + 84);
            NoteRowsChanged(kColors);
            // Plants are seen from both sides or only from the front
            Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), (~uint32_t(Load8(plant + 48)) & 1) << 1);

            // The corners of one plant, its picture, and the places of all plants of the patch
            const uint32_t model = TagData(Load32(plant + 12));
            Call(ctx, base, vertex_buffer_use, Call(ctx, base, geometry_get_vertex_buffer, model + 100, 0u));
            ctx.f1.f64 = Real(kTwo);
            Call(ctx, base, shader_set_model_size, Load32(model + 120));
            Call(ctx, base, device_choose_bitmap, 0u, Load32(plant + 44), 0u);
            Call(ctx, base, device_set_texture_clamp, 0u, 0u, 0u, 0u);
            if (Load32(kSamplerSettings) != 2)
            {
                Store32(kSamplerSettings, 2);
                Call(ctx, base, texture_set_filter_mode, Load32(kDevice), 0u, 2u, 2u);
            }
            const uint32_t places = Call(ctx, base, geometry_get_vertex_buffer, level + 456, uint32_t(Load8(patch + 3)));
            const uint32_t list = Load32(kCornerSizes + Load32(kCornerKinds + Load8(places) * 4) * 4);
            // Three of these lists share one word of the chip's settings: divide by 3
            const uint32_t bit = ((95 - list) * 21846 >> 16) + 32;
            const uint64_t changed = (bit & 127) > 63 ? 0 : uint64_t(1) << 63 >> (bit & 127);
            Call(ctx, base, device_set_vertex_buffer, Load32(kDevice), list, Load32(places + 4), Load32(patch + 4),
                uint32_t(Load8(places + 1)), Whole{changed});
            PrepareRows(kPlace);
            const uint32_t deviceNow = Load32(kDevice), corners = Load32(Load32(model + 108) + Load32(model + 28) * 76 + 16);
            for (uint32_t k = 0; k < 32; k += 4)
                StoreFloat(deviceNow + kPlace.numbersAt + k, Real(patch + 8 + k));
            NoteRowsChanged(kPlace);
            const uint32_t cornersOfPlant = Load16(corners + 2);
            for (uint32_t k = 4; k < 16; k += 4)
                StoreFloat(deviceNow + kPlace.numbersAt + 32 + k, zero);
            StoreFloat(deviceNow + kPlace.numbersAt + 32, Single(double(cornersOfPlant)));
            const uint32_t all = cornersOfPlant * Load16(patch);
            Call(ctx, base, device_change_block, Load32(kDevice), 0u);
            Call(ctx, base, device_draw_vertices, Load32(kDevice), Load32(kShape), 0u, all);
        }
    }
    Store8(kShaderObjectIsKnown, 0);
    Call(ctx, base, render_globals_reset);
    Call(ctx, base, rasterizer_set_alpha_to_coverage, 0u);
    return Call(ctx, base, stencil_choose_way, 0u);
})
