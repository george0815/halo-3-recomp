// The stores for beams of light that the graphics chip moves, the pictures of a texture that a script shows, the curve for the
// brightness of the screen, and what the graphics chip is given.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82086D80, texture_describe_flat);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(8216A248, game_ldexp);  // ldexp
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(8220E770, system_task_cancel);
H3_GAME_FUNCTION(822A6E60, picture_head_make);
H3_GAME_FUNCTION(82447C70, table2d_get_element);
H3_GAME_FUNCTION(8245ED90, buffer_open_for_writing);
H3_GAME_FUNCTION(8245EEE0, texture_view_make_square_target);
H3_GAME_FUNCTION(8245EF68, picture_make_empty_texture);
H3_GAME_FUNCTION(8245F0F0, texture_get_size);
H3_GAME_FUNCTION(82460210, effect_shader_find);
H3_GAME_FUNCTION(82463840, effect_tables_choose_a);
H3_GAME_FUNCTION(82463ED8, light_volume_gpu_tables_make);
H3_GAME_FUNCTION(82464600, effect_tables_choose_b);
H3_GAME_FUNCTION(82465420, beam_gpu_tables_make);
H3_GAME_FUNCTION(82465618, beam_constants_find);
H3_GAME_FUNCTION(824678E0, rasterizer_memory_make);
H3_GAME_FUNCTION(82467F88, texture_views_make_targets);
H3_GAME_FUNCTION(824684D8, texture_memory_get);
H3_GAME_FUNCTION(82468548, device_make_texture);
H3_GAME_FUNCTION(8246A1D8, render_objects_memory_make);
H3_GAME_FUNCTION(82589CA0, XPhysicalAllocEx);
H3_GAME_FUNCTION(8258C298, RtlAllocateHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259E548, memory_page_size_at);
H3_GAME_FUNCTION(825A3550, D3DDevice_CreatePixelShader);
H3_GAME_FUNCTION(825A3660, D3DDevice_CreateVertexShader);
H3_GAME_FUNCTION(825A42E0, texture_unlock_memory);
H3_GAME_FUNCTION(825A4C60, D3DDevice_CreateSurface);
H3_GAME_FUNCTION(825A76E8, D3DDevice_CreateVertexBuffer);
H3_GAME_FUNCTION(825A92F0, D3DDevice_CreateQueryTiled);
H3_GAME_FUNCTION(825F2468, XGOffsetResourceAddress);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    namespace vars = h3::native::vars;
    using vars::kBeamConstants, vars::kBeamUpdateEntry, vars::kDrawStatePart, vars::kDrawStatePlaces, vars::kGameGlobalsTag,
        vars::kGraphicsDevice, vars::kGraphicsDeviceMade, vars::kMappingStatePart, vars::kMappingStatePlaces, vars::kTextPicture,
        vars::kViewTextureList, vars::kViewTextureNumbers, vars::kViewTextureThird, vars::kViewTextures, vars::kVisibilityIsDone,
        vars::kVisibilityTests;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kBeamConstantNeeds = 0x82024BA0;
    constexpr uint32_t kBeamConstantNames = 0x82024BAC;
    constexpr uint32_t kLightConstantNeeds = 0x82024BD0;
    constexpr uint32_t kLightConstantNames = 0x82024BDC;
    constexpr uint32_t kBaseFunctions = 0x8203E204;
    constexpr uint32_t kPageStoreFunctions = 0x8204410C;
    constexpr uint32_t kBeamShaderNumber = 0x827BF690;
    constexpr uint32_t kBeamWay = 0x827BF6FC;
    constexpr uint32_t kBeamShader = 0x827BF700;
    constexpr uint32_t kViewTexturePicture = 0x827BF7A4;  // the finished picture as a texture
    // The models that the player sees of their own character (see first_person_models_add)
    constexpr uint32_t kModelCount = 0x82825FB4;
    constexpr uint32_t kModels = 0x82825FB8;
    constexpr uint32_t kViewSurfaceColor = 0x8288E344;  // in the chip's own memory: the picture, 8 bits for each color
    constexpr uint32_t kViewSurfaceLight = 0x8288E348;  // in the chip's own memory: the picture with 10 bits for each color, for bright light
    constexpr uint32_t kViewSurfaceColorToo = 0x8288E34C;  // a second one that is made the same way as the first
    constexpr uint32_t kViewSurfaceDepth = 0x8288E350;  // in the chip's own memory: how far away each dot is
    constexpr uint32_t kTextureViewsUsed = 0x828C4858;  // one bit for each kind

    // Finds for each of seven constants of a shader the place where it goes.
    //   constants: {the shader's list, .., +12 (byte) 1 if any is needed, +16 for each one: two words that say where it goes, +8 (byte) it is needed}
    //   list: the constants that the shader has {how many, +4 for each one: its name and the word behind it}
    //   names, needs: the names of the seven, and whether each must be there
    void FindConstants(uint32_t constants, uint32_t list, uint32_t names, uint32_t needs)
    {
        constexpr uint32_t kCount = 7;
        Store32(constants, list);
        for (uint32_t i = 0; i < kCount; ++i)
        {
            const uint32_t entry = constants + 16 + i * 12, name = Load32(names + i * 4);
            for (uint32_t k = 0; int32_t(k) < int32_t(Load32(list)); ++k)
            {
                if (const uint32_t found = Load32(list + 4) + k * 8; Load32(found) == name)
                {
                    Copy(entry, found, 8);
                    break;
                }
            }
            const uint32_t isNeeded = Load8(needs + i);
            Store8(entry + 8, isNeeded);
            Store8(constants + 12, Load8(constants + 12) != 0 || isNeeded != 0 ? 1 : 0);
        }
    }
}

// Gives back the part of the memory that a saved game keeps for the list of the beams of light that the graphics chip moves.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(82463DF8, light_volume_gpu_disconnect_memory, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kLightVolumeGpu + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(part + 4));
})

// Connects the list of the rows of beams of light that the graphics chip moves with the memory that a saved game keeps.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82463E18, light_volume_gpu_rows_connect_memory, {
    constexpr uint32_t kGameStateConnectTls564 = 0x82463828;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kLightVolumeGpuRows, kGameStateConnectTls564);
})

// Gives back the part of the memory that a saved game keeps for the list of the rows of beams of light that the graphics chip moves.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(82463EB8, light_volume_gpu_rows_disconnect_memory, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kLightVolumeGpuRows + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(part + 4));
})

// Takes a piece of the memory for drawing for the tables of the beams of light that the graphics chip moves.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//        r7 alignment: it begins at a multiple of this power of two
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82463ED8, light_volume_gpu_tables_make, {
    constexpr uint32_t kEffectTablesChooseA = 0x82463840;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32, alignment = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t piece = Call(ctx, base, shared_buffer_add_part, kDrawBlock.pieces, name, secondName, bytes, alignment, kEffectTablesChooseA, 0u,
        0u);
    // Let the tables be used from now on
    Call(ctx, base, effect_tables_choose_a, PlaceOfPiece(ctx, kDrawBlock, piece));
    NotePiece(ctx, owner, piece);
    return PlaceOfPiece(ctx, kDrawBlock, piece);
})

// Makes the part of the memory that a saved game keeps for the tables of the beams of light that the graphics chip moves, without a
// name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(82463F60, light_volume_gpu_tables_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, light_volume_gpu_tables_make, part, kind, kPlace, size, 0u);
})

// Empties the part of the memory that a saved game keeps for tables of effects that the graphics chip moves.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(82463F78, effect_gpu_tables_clear_memory, {
    const uint32_t part = ctx.r3.u32;
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(part + 4));
})

// Finds for each of the seven constants of the shader for beams of light the place where it goes.
//   In:  r3 constants: +0 the list of the shader, +12 whether any is needed; the places go to +16
//        r4 list: the constants that the shader has, with their names
// (name unconfirmed)
H3_REPLACE_INT(824640E0, light_volume_constants_find, {
    FindConstants(ctx.r3.u32, ctx.r4.u32, kLightConstantNames, kLightConstantNeeds);
    return ctx.r3.u32;
})

// Finds the shader with which the graphics chip draws the beams of weapons, and where its constants go.
// (name unconfirmed)
H3_REPLACE_INT(82464AE0, beam_shaders_find, {
    GuestFrame frame(ctx, base, 16);
    // The game's globals name the tag with all shaders of the renderer, 32 bytes for each
    const uint32_t rasterizerTag = Load32(Load32(kGameGlobalsTag) + 1272);
    const uint32_t rasterizerData = rasterizerTag != kNone ? TagData(rasterizerTag) : 0;
    const uint32_t shaders = Load32(rasterizerData + 60);
    const uint32_t shaderNumber = Load32(kBeamShaderNumber);
    const uint32_t shaderOffset = shaderNumber << 5;
    const uint32_t shaderEntry = shaderOffset + shaders;
    Store32(kBeamUpdateEntry, shaderEntry);
    const uint32_t element = Call(ctx, base, table2d_get_element, TagData(Load32(shaderEntry + 12)), Load32(kBeamWay), 0u);
    const uint32_t constants = element == 0 ? 0 : element + 40;
    // Where each constant goes
    Call(ctx, base, beam_constants_find, kBeamConstants, constants);
    Call(ctx, base, effect_shader_find, kBeamShader);
    return kBeamShader;
})

// Connects the list of the beams of weapons that the graphics chip moves with the memory that a saved game keeps.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(824652A0, beam_gpu_connect_memory, {
    constexpr uint32_t kGameStateConnectBeamGpu = 0x824645D0;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kBeamGpu, kGameStateConnectBeamGpu);
})

// Gives back the part of the memory that a saved game keeps for the list of the beams of weapons that the graphics chip moves.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(82465340, beam_gpu_disconnect_memory, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kBeamGpu + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(part + 4));
})

// Connects the list of the rows of beams of weapons that the graphics chip moves with the memory that a saved game keeps.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82465360, beam_gpu_rows_connect_memory, {
    constexpr uint32_t kGameStateConnectTls568 = 0x824645E8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kBeamGpuRows, kGameStateConnectTls568);
})

// Gives back the part of the memory that a saved game keeps for the list of the rows of beams of weapons that the graphics chip moves.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(82465400, beam_gpu_rows_disconnect_memory, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kBeamGpuRows + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(part + 4));
})

// Takes a piece of the memory for drawing for the tables of the beams of weapons that the graphics chip moves.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//        r7 alignment: it begins at a multiple of this power of two
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82465420, beam_gpu_tables_make, {
    constexpr uint32_t kEffectTablesChooseB = 0x82464600;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32, alignment = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t piece = Call(ctx, base, shared_buffer_add_part, kDrawBlock.pieces, name, secondName, bytes, alignment, kEffectTablesChooseB, 0u,
        0u);
    // Let the tables be used from now on
    Call(ctx, base, effect_tables_choose_b, PlaceOfPiece(ctx, kDrawBlock, piece));
    NotePiece(ctx, owner, piece);
    return PlaceOfPiece(ctx, kDrawBlock, piece);
})

// Makes the part of the memory that a saved game keeps for the tables of the beams of weapons that the graphics chip moves, without a
// name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(824654A8, beam_gpu_tables_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, beam_gpu_tables_make, part, kind, kPlace, size, 0u);
})

// Finds for each of the seven constants of the shader for beams of weapons the place where it goes.
//   In:  r3 constants: +0 the list of the shader, +12 whether any is needed; the places go to +16
//        r4 list: the constants that the shader has, with their names
// (name unconfirmed)
H3_REPLACE_INT(82465618, beam_constants_find, {
    FindConstants(ctx.r3.u32, ctx.r4.u32, kBeamConstantNames, kBeamConstantNeeds);
    return ctx.r3.u32;
})

// Notes an area of the level that is shown with a color (to test the level), up to 64 of them.
//   In:  r3 kindOfArea
//        r4 color: four numbers
//        r5 frameOfArea: where it lies: 52 bytes
//   Out: r3 = its entry, or 0 if there are too many
// (name unconfirmed)
H3_REPLACE_INT(82467080, shown_area_add, {
    const uint32_t kindOfArea = ctx.r3.u32, color = ctx.r4.u32, frameOfArea = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t areaCount = Load32(TlsSlot(ctx, tls::kImplicitGeometry));
    // No room for more
    if (int32_t(areaCount) >= 64)
        return 0;
    Store32(TlsSlot(ctx, tls::kImplicitGeometry), areaCount + 1);
    // The next free entry
    const uint32_t areaOffset = areaCount * 92;
    const uint32_t areaEntry = areaOffset + TlsSlot(ctx, tls::kImplicitGeometry);
    // An entry {+8 what kind, +12 the color: red, green, blue and how solid, +28 where it lies}
    Store32(areaEntry + 8, kindOfArea);
    Store32(areaEntry + 12, Load32(color));
    Store32(areaEntry + 16, Load32(color + 4));
    Store32(areaEntry + 20, Load32(color + 8));
    Store32(areaEntry + 24, Load32(color + 12));
    Call(ctx, base, memory_copy, areaEntry + 28, frameOfArea, 52u);
    return areaEntry + 4;
})

// Fills in the corners of a band in a circle: 64 steps with two corners each: {sine, cosine, side, how far around, side}.
//   In:  r3 first: only given back
// (name unconfirmed)
H3_REPLACE_INT(824677E0, circle_corners_make, {
    constexpr uint32_t kTwoPi = 0x820249C8, kOneOf63 = 0x82058768;
    const uint32_t first = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const double perStep = Real(kOneOf63), fullTurn = Real(kTwoPi), one = Real(kOne), zero = Real(kZero);
    uint32_t corner = TlsSlot(ctx, tls::kImplicitGeometry) + 5892;
    for (uint32_t step = 0; step < 64; ++step)
    {
        // How far around is this step, as a part of the whole circle and as an angle? Its sine and cosine give the place on the circle
        const double share = Single(ToReal(step) * perStep), angle = Single(share * fullTurn);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        const double sine = ctx.f1.f64;
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = ctx.f1.f64;
        // Two corners there: the inner one (0) and the outer one (1)
        for (uint32_t side = 0; side < 2; ++side)
        {
            const double sideShare = side != 0 ? one : zero;
            StoreFloat(corner, Single(sine));
            StoreFloat(corner + 4, Single(cosine));
            StoreFloat(corner + 8, sideShare);
            StoreFloat(corner + 12, share);
            StoreFloat(corner + 16, sideShare);
            corner = corner + 20;
        }
    }
    return first;
})

// Makes the part of the memory that a saved game keeps for what the drawing needs to remember.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(824678E0, rasterizer_memory_make, {
    constexpr uint32_t kGameStateSetRasterizer = 0x82467070;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kImplicitGeometry, kGameStateSetRasterizer);
})

// Makes the part of the memory that a saved game keeps for what the drawing needs to remember, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(82467980, rasterizer_memory_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, rasterizer_memory_make, part, kind, kPlace, size);
})

// Gives back the part of the memory that a saved game keeps for what the drawing needs to remember.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(82467998, rasterizer_memory_clear, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t partNumber = Load32(part + 4);
    Store32(tls::kImplicitGeometry + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, partNumber);
})

// Forgets all pictures that are drawn into a texture, and makes the textures for them.
// (name unconfirmed)
H3_REPLACE_INT(82467D98, texture_views_reset, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t views = Load32(kViewTextureList);
    Store8(views + 41, 1);
    Call(ctx, base, piece_store_reset, views);
    // Empty this part
    FillWords(kViewTextureNumbers, kNone, 6);
    return Call(ctx, base, texture_views_make_targets);
})

// Notes a picture that is drawn into a texture, such as what a camera of the level shows on a screen.
//   In:  r3 kindOfView: each kind can be there once, except 4
//        r7 owner
//   Out: r3 = the number of its entry, or -1
// (name unconfirmed)
H3_REPLACE_INT(82467DF0, texture_view_add, {
    const uint32_t kindOfView = ctx.r3.u32, owner = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t usedKinds = Load32(kTextureViewsUsed);
    // Is there one of this kind already?
    if (!(kindOfView == 4 || (ShiftBit(kindOfView) & usedKinds) == 0))
        return kNone;
    const uint32_t views = Load32(kViewTextureList);
    Store32(kTextureViewsUsed, ShiftBit(kindOfView) | usedKinds);
    const uint32_t viewNumber = Call(ctx, base, datum_new, views);
    Store32(kViewTextureNumbers + (kindOfView << 2), viewNumber);
    // Its textures and the surfaces into which it is drawn
    if (viewNumber == kNone)
        return viewNumber;
    const uint32_t entries = Load32(views + 68);
    const uint32_t entryOffset = uint32_t(uint16_t(viewNumber)) * 40;
    const uint32_t entry = entryOffset + entries;
    Store32(entry + 8, kindOfView);
    Store32(entry + 4, owner);
    // (the sizes aren't used)
    Call(ctx, base, texture_get_size, kViewTexturePicture, 0u, frame.Address(4), frame.Address(0));
    Call(ctx, base, texture_get_size, kViewTextureThird, 0u, frame.Address(4), frame.Address(0));
    Call(ctx, base, texture_get_size, kViewTextures, 0u, frame.Address(4), frame.Address(0));
    // The entry: {.., +4 owner, +8 kind, +12 to +20 the textures, +24 to +36 the surfaces}
    Store32(entry + 12, Load32(kViewTextures));
    Store32(entry + 16, Load32(kViewTexturePicture));
    Store32(entry + 20, Load32(kViewTextureThird));
    Store32(entry + 36, Load32(kViewSurfaceDepth));
    Store32(entry + 28, Load32(kViewSurfaceColorToo));
    Store32(entry + 32, Load32(kViewSurfaceLight));
    Store32(entry + 24, Load32(kViewSurfaceColor));
    return viewNumber;
})

// Makes the textures and the surfaces for pictures that are drawn into a texture, 384 dots wide and high.
// (name unconfirmed)
H3_REPLACE_INT(82467F88, texture_views_make_targets, {
    constexpr uint32_t kTilesHigh = 0x82058830, kTilesWide = 0x82058838, kDepthMemory = 0x82832F34;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // The fast memory in the graphics chip is divided into tiles, 80 samples wide and 16 high. How many tiles does the picture need?
    ctx.f1.f64 = std::bit_cast<double>(Load64(kTilesWide));
    Call(ctx, base, game_ceil);
    const double tilesWide = ctx.f1.f64;
    ctx.f1.f64 = std::bit_cast<double>(Load64(kTilesHigh));
    Call(ctx, base, game_ceil);
    const double tilesHigh = ctx.f1.f64;
    Store32(frame.Address(12), 0);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(16), 0);
    Store32(frame.Address(20), ToWhole(Single(Single(tilesHigh) * Single(tilesWide))));
    // The texture for the picture
    const uint32_t result1 = Call(ctx, base, device_make_texture, 384u, 384u, 1u, 0u, 0x18280186u, 1u, frame.Address(16));
    const uint32_t texture = int32_t(result1) >= 0 ? Load32(frame.Address(16)) : 0;
    Store32(kViewTexturePicture, texture);
    Store8(frame.Address(7), 1);
    Store32(kViewTextures, texture);
    Store32(frame.Address(12), Load32(Load32(Load32(kDepthMemory) + 4) + 32) & 0xFFFFF000);
    // Another way to read the same memory
    const uint32_t textureAt = Call(ctx, base, texture_view_make_square_target, frame.Address(16), 0u, 0u, 0u, 0x1A200187u);
    const uint32_t lightTexture = Load32(textureAt);
    Store32(frame.Address(24), 0);
    Store32(frame.Address(32), 0);
    Store32(frame.Address(28), 0);
    Store32(kViewTextureThird, lightTexture);
    // Four surfaces
    const uint32_t depthSurface = Call(ctx, base, D3DDevice_CreateSurface, 384u, 384u, 0x1A220197u, 2u, frame.Address(24));
    const uint32_t tileCount = Load32(frame.Address(20));
    Store32(kViewSurfaceDepth, depthSurface);
    // Where a surface begins in the chip's memory: one behind the other, counted in tiles
    Store32(frame.Address(24), tileCount);
    Store32(frame.Address(28), kNone);
    const uint32_t colorSurfaceToo = Call(ctx, base, D3DDevice_CreateSurface, 384u, 384u, 0x18287F86u, 2u, frame.Address(24));
    Store32(kViewSurfaceColorToo, colorSurfaceToo);
    const uint32_t colorSurface = Call(ctx, base, D3DDevice_CreateSurface, 384u, 384u, 0x18287F86u, 2u, frame.Address(24));
    Store32(kViewSurfaceColor, colorSurface);
    Store32(frame.Address(24), tileCount << 1);
    const uint32_t lightSurface = Call(ctx, base, D3DDevice_CreateSurface, 384u, 384u, 0x1A200187u, 2u, frame.Address(24));
    Store32(kViewSurfaceLight, lightSurface);
    return lightSurface;
})

// Makes the questions with which the graphics chip tells how many dots of something can be seen: 256 in each group.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82468158, visibility_tests_make, {
    // kVisibilityTests lies in the middle of the first group {how many are used, .., +20 the questions, 32 bytes each, .., +8196 and +8708 two
    // lists of 256 numbers with 16 bits}
    constexpr uint32_t kGroupBytes = 9220, kGroups = 4, kFirstGroup = kVisibilityTests - 8708, kTestBytes = 32, kTests = 256;
    constexpr uint32_t kCountsDots = 9, kHowPictureIsSplit = 6;
    GuestFrame frame(ctx, base, 64);
    for (uint32_t i = 0; i < kGroups; ++i)
    {
        const uint32_t group = kFirstGroup + i * kGroupBytes;
        Store32(group, 0);
        Call(ctx, base, memory_fill, group + 8196, 0u, kTests * 2);
        Call(ctx, base, memory_fill, group + 8708, 0xFFFFu, kTests * 2);
        for (uint32_t test = 0; test < kTests; ++test)
            Store32(group + 20 + test * kTestBytes,
                    Call(ctx, base, D3DDevice_CreateQueryTiled, Load32(kGraphicsDevice), kCountsDots, kHowPictureIsSplit));
    }
    Store8(kVisibilityIsDone, 0);
    return ctx.r3.u32;
})

// Tells the graphics chip about a kind of corner.
//   In:  r3 layout
//        r7 layoutAt: goes here
//   Out: r3 = 0, or a number of an error if there isn't enough memory
// (name unconfirmed)
H3_REPLACE_INT(82468338, device_make_corner_layout, {
    const uint32_t layout = ctx.r3.u32, layoutAt = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    // Only if there is a device
    if (Load32(kGraphicsDeviceMade) == 0)
        return 0;
    const uint32_t made = Call(ctx, base, D3DDevice_CreateVertexBuffer, layout, 0u);
    Store32(layoutAt, made);
    if (made != 0)
        return 0;
    return 0x8007000E;
})

// Makes a program for the color of dots.
//   In:  r3 program
//        r4 programAt: goes here
//   Out: r3 = 0, or a number of an error if there isn't enough memory
// (name unconfirmed)
H3_REPLACE_INT(824683C8, device_make_pixel_program, {
    const uint32_t program = ctx.r3.u32, programAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Only if there is a device
    if (Load32(kGraphicsDeviceMade) == 0)
        return 0;
    const uint32_t made = Call(ctx, base, D3DDevice_CreateVertexShader, program);
    Store32(programAt, made);
    if (made != 0)
        return 0;
    return 0x8007000E;
})

// Makes a program for corners.
//   In:  r3 program
//        r4 programAt: goes here
//   Out: r3 = 0, or a number of an error if there isn't enough memory
// (name unconfirmed)
H3_REPLACE_INT(82468450, device_make_corner_program, {
    const uint32_t program = ctx.r3.u32, programAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Only if there is a device
    if (Load32(kGraphicsDeviceMade) == 0)
        return 0;
    const uint32_t made = Call(ctx, base, D3DDevice_CreatePixelShader, program);
    Store32(programAt, made);
    if (made != 0)
        return 0;
    return 0x8007000E;
})

// Gets memory for a texture, in pages of the size that suits it.
//   In:  r3 size: how many bytes
// (name unconfirmed)
H3_REPLACE_INT(824684D8, texture_memory_get, {
    const uint32_t size = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t pageSize = Call(ctx, base, memory_page_size_at, 0u);
    uint32_t pageFlags = 0;
    // Small, middle or large pages
    switch (pageSize)
    {
    case 0x10000:
        pageFlags = 0x20000000;
        break;
    case 0x1000000:
        pageFlags = 0x80000000;
        break;
    case 0x1000:
        break;
    default:
        break;
    }
    // 1028: it can be written, and the writes are collected before they go to the memory
    return Call(ctx, base, XPhysicalAllocEx, size, kNone, pageFlags, 1028u);
})

// Makes a flat texture and gets its memory, or puts it into memory that is there.
//   In:  r3 width; r4 height; r5 pictureCount: the picture and all smaller copies of it; r6 usage; r7 format: the graphics chip's number for
//        the kind of picture; r9 textureAt: the texture goes here
//        r1 + 84 pixels: 0, or the pixels; r1 + 92 wishes: bit 0: the pixels are in memory that the chip can read, so use them where they are;
//        bit 1: but in the wished way
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82468548, device_make_texture, {
    const uint32_t width = ctx.r3.u32, height = ctx.r4.u32, pictureCount = ctx.r5.u32, usage = ctx.r6.u32, format = ctx.r7.u32,
        textureAt = ctx.r9.u32;
    const uint32_t pixels = Load32(ctx.r1.u32 + 84), wishes = Load32(ctx.r1.u32 + 92);
    constexpr uint32_t kUsesPixels = 1, kKeepsUsage = 2, kUsageOfPixels = 4, kTextureBytes = 52;
    GuestFrame frame(ctx, base, 128);
    const bool usesPixels = (wishes & kUsesPixels) != 0;
    const uint32_t usageNow = usesPixels && (wishes & kKeepsUsage) == 0 ? kUsageOfPixels : usage;
    // Its description (the four last arguments: no bytes in a row, where to put it, and nowhere for the sizes)
    const uint32_t texture = Call(ctx, base, RtlAllocateHeap, Call(ctx, base, library_global_get), 0u, kTextureBytes);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(12), texture);
    const uint32_t bytes = Call(ctx, base, texture_describe_flat, width, height, pictureCount, usageNow, format, 0u, 0u, kNone);
    if (bytes == 0)
        return 0;
    // Its memory
    const uint32_t memory = usesPixels ? pixels : Call(ctx, base, texture_memory_get, bytes);
    if (memory == 0)
        return 0;
    Call(ctx, base, XGOffsetResourceAddress, texture, memory);
    if (!usesPixels && pixels != 0)
        Call(ctx, base, memory_copy, memory, pixels, bytes);
    Store32(textureAt, texture);
    return 0;
})

// Makes a surface into which can be drawn.
//   In:  r3 width
//        r4 height
//        r5 kindOfPicture
//        r6 samples
//        r9 surfaceAt: goes here
//        r10 settings
//   Out: r3 = 0, or a number of an error if there isn't enough memory
// (name unconfirmed)
H3_REPLACE_INT(82468750, device_make_surface, {
    const uint32_t width = ctx.r3.u32, height = ctx.r4.u32, kindOfPicture = ctx.r5.u32, samples = ctx.r6.u32, surfaceAt = ctx.r9.u32;
    const uint32_t settings = ctx.r10.u32;
    GuestFrame frame(ctx, base, 16);
    // Only if there is a graphics device
    if (Load32(kGraphicsDeviceMade) == 0)
        return 0;
    const uint32_t made = Call(ctx, base, D3DDevice_CreateSurface, width, height, kindOfPicture, samples, settings);
    Store32(surfaceAt, made);
    // 0x8007000E is the system's number for "not enough memory"
    if (made != 0)
        return 0;
    return 0x8007000E;
})

// Gives a point of the simplest curve for brightness: a power of the share.
//   In:  r3 step
//        r4 stepCount
//        f1 power
//   Out: f1 = how bright it is there, from 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(824687D8, brightness_curve_power, {
    const double power = ctx.f1.f64;
    const uint32_t step = ctx.r3.u32, stepCount = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // How far along the curve is this step, from 0 to 1?
    ctx.f1.f64 = Single(ToReal(step) / ToReal(stepCount));
    ctx.f2.f64 = power;
    Call(ctx, base, game_pow);
    return Single(ctx.f1.f64);
})

// Gives a point of a curve for brightness that consists of four straight lines.
//   In:  r3 step
//        r4 stepCount
// (name unconfirmed)
H3_REPLACE_DOUBLE(82468830, brightness_curve_four_lines, {
    // Where each line begins, and how steep it is: from one to the next about twice as steep
    constexpr uint32_t kStart2 = 0x8200137C, kStart3 = 0x820585F0, kStart4 = 0x820585EC;
    constexpr uint32_t kSlope1 = 0x820585F4, kSlope2 = 0x820585E8, kSlope3 = 0x820585E4, kSlope4 = 0x820585E0;
    ppc::FlushModeOff flushModeOff(ctx);
    const double share = Single(ToReal(ctx.r3.u32) / ToReal(ctx.r4.u32));
    const auto Line = [&](uint32_t start, uint32_t slope) { return Single(Single(share - Real(start)) * Real(slope)); };
    const auto Higher = [](double one, double other) { return one > other ? one : other; };
    // The curve is always the highest one of the four
    const double line1 = Single(share * Real(kSlope1)), line2 = Line(kStart2, kSlope2);
    const double line3 = Line(kStart3, kSlope3), line4 = Line(kStart4, kSlope4);
    return Higher(Higher(line1, line2), Higher(line3, line4));
})

// Gives a point of a curve for brightness that is made like a very small number: 3 bits say how large, 7 bits the rest.
//   In:  r3 step
//   Out: f1 = how bright it is there
// (name unconfirmed)
H3_REPLACE_FLOAT(82468908, brightness_curve_small_number, {
    const uint32_t step = ctx.r3.u32;
    constexpr uint32_t kRestUnit = 0x82000934;  // 1/128
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // The texture for the light holds such numbers: 3 bits for the power of two, and 7 bits behind the point. In front of the point is a 1,
    // only the smallest numbers (power 0, which counts like 1) have a 0 there
    const uint32_t power = step >> 7 & 7, rest = step & 0x7F;
    ctx.f1.f64 = Single(ToReal(rest) * Real(kRestUnit) + (power != 0 ? 1.0 : 0.0));
    Call(ctx, base, game_ldexp, step, (power != 0 ? power : 1) - 8);
    return Single(ctx.f1.f64);
})

// Fills the table with which the graphics chip changes the brightness of each color on the screen. Each step of a color has its value (0 to
// 65535) and how far it is to the next step, so that the chip can find what lies between.
//   In:  r3 settings: +0 which curve, +4 its number, +8 how strong, +12 which kind of screen, +16 the brightest and +28 the darkest value
//          of red, green and blue
//        r4 table: filled in here: 128 steps for each of the three colors
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82468C18, brightness_table_fill, {
    constexpr uint32_t k65535 = 0x82000A80, kCurvePower = 0x824687D8, kCurveFourLines = 0x82468830, kCurveSmallNumber = 0x82468908;
    constexpr uint32_t kScreenPowers = 0x8273056C, kScreenLowest = 0x828C4860;  // one for each kind of screen
    constexpr uint32_t kColors = 3, kSteps = 128, kColorSize = kSteps * 4;
    const uint32_t settings = ctx.r3.u32, table = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    // One of three curves
    const uint32_t curveNumber = Load32(settings);
    const uint32_t curve = curveNumber == 0 ? kCurvePower : curveNumber == 1 ? kCurveFourLines : curveNumber == 2 ? kCurveSmallNumber : 0;
    const double strength = Real(settings + 8);
    double brightest[kColors] = {}, darkest[kColors] = {};
    for (uint32_t color = 0; color < kColors; color++)
    {
        brightest[color] = Real(settings + 16 + color * 4);
        darkest[color] = Real(settings + 28 + color * 4);
    }
    // The kind of the screen has a lowest value and a power of its own
    const uint32_t screenKind = Load32(settings + 12);
    const double screenLowest = Real(kScreenLowest + screenKind * 4);
    const double screenPower = Real(kScreenPowers + screenKind * 4);
    const double most = Real(k65535);
    const double zero = Real(kZero), one = Real(kOne);
    for (uint32_t color = 0; color < kColors; color++)
        Store16(table + color * kColorSize, 0);

    uint32_t last = 0;
    for (uint32_t step = 0; step < kSteps; step++)
    {
        // The value of the curve at this step. The curve goes from 0 to 1023
        ctx.f1.f64 = Real(settings + 4);
        CallIndirect(ctx, base, curve, step << 3, 1023u);
        const double point = ctx.f1.f64;
        // Bring it between the darkest and the brightest value of each color, and raise that to the power that the screen needs
        double powers[kColors] = {};
        for (uint32_t color = 0; color < kColors; color++)
        {
            const double low = Single(darkest[color] + screenLowest);
            const double amount = Single(Single(point * Single(brightest[color] - low)) + low);
            ctx.f1.f64 = !(amount > zero) ? zero : amount < one ? amount : one;
            ctx.f2.f64 = Single(one / Single(screenPower * strength));
            last = Call(ctx, base, game_pow);
            powers[color] = ctx.f1.f64;
        }
        for (uint32_t color = 0; color < kColors; color++)
        {
            // As a whole number from 0 to 65535
            const int32_t whole = int32_t(ppc::Fctiwz(Single(Single(powers[color]) * most)));
            const uint32_t value = whole <= 0 ? 0 : whole < 0xFFFF ? uint32_t(whole) : 0xFFFF;
            const uint32_t entry = table + color * kColorSize + step * 4;
            Store16(entry, value);
            // The step before gets to know how far it is to this one
            if (step > 0)
                Store16(entry - 2, value - Load16(entry - 4));
        }
    }
    // From the last step to the full brightness. The game takes the one of red for all three colors
    const uint32_t restOfRed = 0xFFFF - Load16(table + kColorSize - 4);
    for (uint32_t color = 0; color < kColors; color++)
        Store16(table + (color + 1) * kColorSize - 2, restOfRed);
    return last;
})

// Finds the markers with a certain name on the models that a player sees of their own character: the hands and the weapons in them. A
// marker is a place on a model where something can be fastened, such as a glowing light.
//   In:  r3 user: which player
//        r4 marker: the marker's name
//        r5 found: filled in here, 112 bytes each, at most 16 {(2 bytes) node, .., +4 where the node is, +56 where the marker is, +108 1}
//   Out: r3 = how many there are
H3_REPLACE_INT(82469FE0, first_person_models_get_markers, {
    const uint32_t user = ctx.r3.u32, marker = ctx.r4.u32, found = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    constexpr uint32_t kModelSize = 3340, kNodeSize = 96, kGroupSize = 16, kMarkerSize = 36, kFoundSize = 112, kMostFound = 16, kPlaceSize = 52;
    const uint32_t nodePlace = frame.Address(64), atRest = frame.Address(128), markerPlace = frame.Address(0);
    uint32_t count = 0;
    // Only if the player looks through the character's eyes
    if (user == kNone || Load32(TlsSlot(ctx, tls::kDirectors) + user * 12 + 1412) != 0)
        return 0;
    const double one = Real(kOne);
    // All models but the last one: {its tag, .., +12 where its nodes are now, 52 bytes each}
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kModelCount) - 1); ++i)
    {
        const uint32_t model = kModels + i * kModelSize, tag = Load32(model);
        if (tag == kNone)
            continue;
        // The model's groups of markers {name, how many, the markers}. Look for the one with this name
        const uint32_t definition = TagData(tag);
        for (uint32_t g = 0; int32_t(g) < int32_t(Load32(definition + 60)); ++g)
        {
            const uint32_t group = Load32(definition + 64) + g * kGroupSize;
            if (Load32(group) != marker)
                continue;
            for (uint32_t k = 0; int32_t(k) < int32_t(Load32(group + 4)) && int32_t(count) < int32_t(kMostFound); ++k)
            {
                // A marker: {.., +2 (byte) its node, .., +4 its place on it, +16 how it is turned}
                const uint32_t at = Load32(group + 8) + k * kMarkerSize, node = Load8(at + 2);
                // How has the node moved from where it is when the model is at rest?
                Call(ctx, base, memory_copy, nodePlace, model + 12 + node * kPlaceSize, kPlaceSize);
                Call(ctx, base, matrix4x3_inverse, Load32(definition + 52) + node * kNodeSize + 40, atRest);
                Call(ctx, base, matrix4x3_multiply, nodePlace, atRest, frame.Address(192));
                // The marker has a turn and a place of its own on the node
                Call(ctx, base, matrix3x3_from_quaternion, markerPlace + 4, at + 16);
                StoreFloat(markerPlace, one);
                Copy(markerPlace + 40, at + 4, 12);
                Call(ctx, base, matrix4x3_multiply, nodePlace, markerPlace, markerPlace);
                const uint32_t entry = found + count * kFoundSize;
                Store16(entry, Load8(at + 2));
                Call(ctx, base, memory_copy, entry + 56, markerPlace, kPlaceSize);
                Call(ctx, base, memory_copy, entry + 4, nodePlace, kPlaceSize);
                StoreFloat(entry + 108, one);
                ++count;
            }
        }
    }
    return Signed16(count);
})

// Makes the part of the memory that a saved game keeps for how objects are drawn.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8246A1D8, render_objects_memory_make, {
    constexpr uint32_t kGameStateSetRenderObject = 0x82468EF0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kDecalBlock, owner, name, secondName, bytes, tls::kRenderObject, kGameStateSetRenderObject);
})

// Makes the part of the memory that a saved game keeps for how objects are drawn, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(8246A278, render_objects_memory_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, render_objects_memory_make, part, kind, kPlace, size);
})

// Gives back the part of the memory that a saved game keeps for how objects are drawn.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(8246A290, render_objects_memory_clear, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t partNumber = Load32(part + 4);
    Store32(tls::kRenderObject + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 4u, partNumber);
})

// Makes a small texture out of a picture that is written in letters: each # is a white dot.
//   In:  r3 picture: +0 whether it is done, +28 width, +32 height, +36 its description, +40 its texture, +44 to +52 its memory, +56 the
//          letters
// (name unconfirmed)
H3_REPLACE_INT(8246A628, letter_picture_make, {
    const uint32_t picture = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kHeadSize = 48, kOwnsItsMemory = 128;
    // Only once, and only if there is a graphics device
    if (Load8(picture) != 0 || Load32(kGraphicsDevice) == 0)
        return picture;
    // The description of a picture: how wide, how high, which kind
    const uint32_t height = Load32(picture + 32), width = Load32(picture + 28);
    const uint32_t newHead = Call(ctx, base, RtlAllocateHeap, Call(ctx, base, library_global_get), 0u, kHeadSize);
    if (newHead != 0)
        Call(ctx, base, picture_head_make, newHead, Signed16(width), Signed16(height), 0u, 2u, 0u, 0u);
    Store32(picture + 36, newHead);
    const auto HasTexture = [&] { return Load32(picture + 40) != 0 && Load32(picture + 40) != kNone; };
    if (newHead != 0)
    {
        const uint32_t textureAt = frame.Address(0);
        Store32(picture + 40, Load32(Call(ctx, base, picture_make_empty_texture, textureAt, newHead)));
        if (HasTexture())
        {
            const uint32_t head = Load32(picture + 36);
            Store32(head + 40, Load32(picture + 40));
            Store16(head + 14, uint32_t(Load16(head + 14)) | kOwnsItsMemory);
            // Write the dots: {+44 how many bytes a line of the texture has, +48 how many dots in a line, +52 how many lines}
            Store32(textureAt, Load32(picture + 40));
            const uint32_t dots = Call(ctx, base, buffer_open_for_writing, textureAt, 0u, picture + 44);
            uint32_t letter = 0;
            for (uint32_t line = 0; int32_t(line) < int32_t(Load32(picture + 52)); ++line)
                for (uint32_t column = 0; int32_t(column) < int32_t(Load32(picture + 48)); ++column, ++letter)
                    Store8(dots + line * Load32(picture + 44) + column, Load8(Load32(picture + 56) + letter) == '#' ? 255 : 0);
            // The graphics chip may use the texture again
            if (HasTexture())
                Call(ctx, base, texture_unlock_memory, Load32(picture + 40));
        }
    }
    // It is done, whether it worked or not
    Store8(picture, 1);
    return ctx.r3.u32;
})

// Lets a text use the whole screen.
//   In:  r3 drawer: +4 the space goes here: top, left, bottom, right
//        r7 colorAt: -1 goes here, or 0
//        r8 shadowAt: -1 goes here, or 0
//        r9 spaceAt: where the space is goes here, or 0
// (name unconfirmed)
H3_REPLACE_INT(8246ADF0, text_drawer_begin_whole_screen, {
    const uint32_t drawer = ctx.r3.u32, colorAt = ctx.r7.u32, shadowAt = ctx.r8.u32, spaceAt = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // How large is the screen, in the units of the text?
    const uint32_t screen = Load32(kTextPicture);
    const uint32_t down = Load32(screen + 4);
    const double scale = Real(screen + 24);
    // The space: +4, +6, +8 and +10, 16 bits each (the original takes the same number for +4 and +8), and +12 and +14 where a text goes on
    Store16(drawer + 6, 0);
    Store16(drawer + 4, ToWhole(Single(ToReal(down) * scale)));
    const double scaleAgain = Real(screen + 24);
    const uint32_t downAgain = Load32(screen + 4);
    Store16(drawer + 8, ToWhole(Single(ToReal(downAgain) * scaleAgain)));
    const double scaleForHeight = Real(screen + 24);
    const uint32_t across = Load32(screen + 8);
    Store16(drawer + 12, 0);
    Store16(drawer + 14, 0);
    Store16(drawer + 10, ToWhole(Single(ToReal(across) * scaleForHeight)));
    // No colors yet
    if (colorAt != 0)
        Store32(colorAt, kNone);
    if (shadowAt != 0)
        Store32(shadowAt, kNone);
    if (spaceAt == 0)
        return 1;
    // Tell the caller where the space stands
    Store32(spaceAt, drawer + 4);
    return 1;
})

// Asks a text for its next letters with its sixth function.
//   In:  r4 text
//        r5 and r6: only handed on
// (name unconfirmed)
H3_REPLACE_INT(8246AEE0, text_drawer_call_slot_5, {
    const uint32_t text = ctx.r4.u32, third = ctx.r5.u32, fourth = ctx.r6.u32;
    return CallMethod(ctx, base, text, 20, third, fourth, 0u, 0u, 0u, 0u);
})

// Works out how many bytes a corner takes from its description.
//   In:  r3 layout: one entry of four bytes for each value {.., +1 (byte) what for: -1 = no more values, -2 = a gap, +2 (byte) what kind of
//          number it is, or how large the gap is, ..}; 13 at most
//   Out: r3 = how many bytes
// (name unconfirmed)
H3_REPLACE_INT(8246AF10, corner_layout_get_size, {
    const uint32_t layout = ctx.r3.u32;
    constexpr uint32_t kMostValues = 13;
    constexpr int32_t kIsEnd = -1, kIsGap = -2;
    // The kinds are the chip's own: one to four real numbers (0 to 3), then small whole numbers that are packed into 4 or 8 bytes
    const auto BytesOf = [](uint32_t kindOfNumber) -> uint32_t {
        switch (kindOfNumber)
        {
        case 0: case 4: case 5: case 6: case 7: case 9: case 11: case 13: case 14: case 15: case 17: return 4;
        case 1: case 8: case 10: case 12: case 16: return 8;
        case 2: return 12;
        default: return 16;
        }
    };
    uint32_t size = 0;
    for (uint32_t i = 0; i < kMostValues; ++i)
    {
        const uint32_t entry = layout + i * 4;
        const int32_t what = Byte(entry + 1);
        if (what == kIsEnd)
            break;
        // A value takes as much as its kind of number, a gap as much as it says itself
        if (what >= 0)
            size += BytesOf(Load8(entry + 2));
        else if (what == kIsGap)
            size += uint32_t(Byte(entry + 2));
    }
    return size & 0xFF;
})

// Takes the three stores with four pages down when the program ends.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8246B0E8, page_stores_destruct, {
    constexpr uint32_t kStores = 3, kStoreBytes = 2408, kFirstStore = 0x8313E5A8;
    constexpr int32_t kWaits = 1, kStops = 3;  // from the first to the second one: its work isn't over yet
    GuestFrame frame(ctx, base, 32);
    // {their functions, .., +6 (2 bytes) the state of the work, ..}
    uint32_t last = 0;
    for (uint32_t i = kStores; i > 0; --i)
    {
        const uint32_t store = kFirstStore + (i - 1) * kStoreBytes;
        const int32_t state = Short(store + 6);
        Store32(store, kBaseFunctions);
        last = store;
        if (state >= kWaits && state <= kStops)
            last = Call(ctx, base, system_task_cancel, store);
    }
    return last;
})

// Sets up a store that has four pages of 512 bytes, all empty.
//   In:  r3 store: filled in here
// (name unconfirmed)
H3_REPLACE_INT(8246B168, page_store_construct, {
    const uint32_t store = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // {+4 its functions, +8 what it does now, +12 the file, +16 the pages, +2064 whose they are, +2068 which are in use}
    Store16(store + 8, 0);
    Store16(store + 10, 0);
    Store32(store + 4, kPageStoreFunctions);
    Store32(store + 12, 0);
    // One page after the other
    for (uint32_t pageNumber = 0; pageNumber < 4; ++pageNumber)
    {
        const uint32_t page = store + 16 + pageNumber * 512;
        // Begin with everything 0
        Call(ctx, base, memory_fill, page, 0u, 512u);
        Store8(store + 2068 + pageNumber, 0);
    }
    Store16(store + 2120, 0);
    Store16(store + 2152, 0);
    return store;
})
