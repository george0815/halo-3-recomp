// Functions that set up the graphics device, its render targets and shared tables, the loading picture, the store of letters, and vertex
// layouts.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82086D80, texture_describe_flat);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(82145C50, graphics_resource_lock_all);
H3_GAME_FUNCTION(82145FA0, vertex_buffer_unlock_memory);
H3_GAME_FUNCTION(82147490, renderer_update_display);
H3_GAME_FUNCTION(8214C310, device_set_shader_threads);
H3_GAME_FUNCTION(82160D00, texture_describe_copy);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167F60, device_set_high_precision_blend_all);
H3_GAME_FUNCTION(8216B798, picture_open_for_writing);
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);
H3_GAME_FUNCTION(821D6C70, restricted_region_lock);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(823D3598, number_between_by_position);
H3_GAME_FUNCTION(82404410, web_request_add_upload);
H3_GAME_FUNCTION(8240EA10, position_get_worth_near_players);
H3_GAME_FUNCTION(82447C70, table2d_get_element);
H3_GAME_FUNCTION(82448150, picture_describe);
H3_GAME_FUNCTION(824502D0, target_make);
H3_GAME_FUNCTION(82450768, loading_picture_unpack);
H3_GAME_FUNCTION(82450858, loading_picture_make_texture);
H3_GAME_FUNCTION(82452DD8, loading_ring_fill_lines);
H3_GAME_FUNCTION(82453060, loading_ring_fill_strips);
H3_GAME_FUNCTION(82453178, loading_ring_fill_faces);
H3_GAME_FUNCTION(82453400, loading_picture_make_particles);
H3_GAME_FUNCTION(824541C0, loading_picture_make_spot);
H3_GAME_FUNCTION(824542E0, curve_get_value);
H3_GAME_FUNCTION(82454470, is_special_day_picture);
H3_GAME_FUNCTION(824555F0, letter_forget);
H3_GAME_FUNCTION(82456E20, device_make_memory);
H3_GAME_FUNCTION(8245ED90, buffer_open_for_writing);
H3_GAME_FUNCTION(824684D8, texture_memory_get);
H3_GAME_FUNCTION(82468548, device_make_texture);
H3_GAME_FUNCTION(8246A1D8, render_objects_memory_make);
H3_GAME_FUNCTION(82589D40, XPhysicalFree);
H3_GAME_FUNCTION(8258C298, RtlAllocateHeap);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82590950, game_rand);
H3_GAME_FUNCTION(825A34C8, D3DDevice_CreateVertexDeclaration);
H3_GAME_FUNCTION(825A42E0, texture_unlock_memory);
H3_GAME_FUNCTION(825A4B38, D3DVolumeTexture_LockBox);
H3_GAME_FUNCTION(825A4B40, D3DDevice_CreateTexture);
H3_GAME_FUNCTION(825A7618, D3DResource_Release);
H3_GAME_FUNCTION(825A76E8, D3DDevice_CreateVertexBuffer);
H3_GAME_FUNCTION(825A82F8, Direct3D_CreateDevice);  // D3D_CreateDevice_inner
H3_GAME_FUNCTION(825A8598, D3DDevice_GetDeviceCaps);
H3_GAME_FUNCTION(825A8820, D3DDevice_GetDisplayMode);
PPC_EXTERN_FUNC(sub_825F2190);
H3_GAME_FUNCTION(825F2468, XGOffsetResourceAddress);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace vars = h3::native::vars;  // this file has its own kDrawTargets, kRenderHeap, so the names that it needs are taken one by one
    using vars::kDeviceThread, vars::kDrawTargetSurfaces, vars::kDrawingHasEnded, vars::kEffectTime, vars::kGameGlobalsTag,
        vars::kGraphicsDevice, vars::kGraphicsDeviceMade, vars::kDeviceCaps, vars::kLetterAfter, vars::kLetterBefore,
        vars::kLetterMemory, vars::kLetterPicture, vars::kLetterPlaces, vars::kLetterSizes, vars::kLetterTable, vars::kLetters,
        vars::kNearnessFar, vars::kNearnessFarNumber, vars::kNearnessNear, vars::kNearnessNearNumber, vars::kNearnessRange, vars::kOldestLetter,
        vars::kParticleShaderEntry, vars::kPictureDevice, vars::kPictureNumber, vars::kPieceLayout, vars::kRenderMemory, vars::kScreenRefreshes,
        vars::kShaderThreadMode, vars::kShaderThreads, vars::kTrailShaderEntry, vars::kUsesEmergencyFont, vars::kVertexLayouts,
        vars::kFirstPersonModels;
    namespace surfaces = h3::native::surfaces;  // the pictures into which the game draws
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kFullByte = 0x82000A2C;  // 255: makes a part of 1 a byte
    constexpr uint32_t kPerRandomStep = 0x82000B34;  // 0.000015259022: makes a random number of 16 bits a part of 1
    constexpr uint32_t kShortTime = 0x82022DBC;  // 0.1: a very short time
    constexpr uint32_t kFormatOfUse = 0x82024A0C;  // the format for each use of a corner's part
    constexpr uint32_t kHalfTurn = 0x82024F00;  // 3.1415927: half a turn
    constexpr uint32_t kHalfOf16 = 0x82026480;  // 8.0: the middle of the picture
    constexpr uint32_t kLongestTime = 0x820336F0;  // 1000.0: the time at which the picture is over
    constexpr uint32_t kLayoutEnd = 0x8204B994;  // the entry that ends a layout, 12 bytes
    constexpr uint32_t kSpotRadius = 0x82058770;  // 7.619048: how large the spot of light is
    constexpr uint32_t kPerRadius = 0x82058774;  // 0.13125: 1 divided by the radius
    constexpr uint32_t kLoadingPictures = 0x82738CB8;  // the packed pictures for loading, 20 bytes each
    constexpr uint32_t kRenderHeap = 0x827BBA18;  // what is known about the drawing memory
    constexpr uint32_t kRenderAllocator = 0x827BBABC;  // who hands out memory for drawing
    constexpr uint32_t kNextLetter = 0x827BBAE0;  // where the next letter goes
    constexpr uint32_t kLetterX = 0x827BBAE4;  // where the next letter goes in the picture: to the right
    constexpr uint32_t kLetterY = 0x827BBAE8;  // and down
    constexpr uint32_t kLineHeight = 0x827BBAEC;  // how high the line of letters is
    constexpr uint32_t kLetterTops = 0x827BBF12;  // in which line of the picture each letter is
    constexpr uint32_t kParticleShaderNumber = 0x827BE7D0;  // which shader is used for particles
    constexpr uint32_t kParticlePasses = 0x827BE7D8;  // its passes
    constexpr uint32_t kParticlesReady = 0x827BE7E4;  // 1 = the shader is there
    constexpr uint32_t kParticlePass = 0x827BE7E8;  // the pass that is used
    constexpr uint32_t kParticlesChanged = 0x827BE7F0;  // 1 = it was changed
    constexpr uint32_t kParticleVariant = 0x827BE7F4;  // which variant of the shader
    constexpr uint32_t kTrailShaderNumber = 0x827BE9B8;  // which shader is used for trails
    constexpr uint32_t kTrailPasses = 0x827BE9C0;  // its passes
    constexpr uint32_t kTrailsReady = 0x827BE9CC;  // 1 = the shader is there
    constexpr uint32_t kTrailPass = 0x827BE9D0;  // the pass that is used
    constexpr uint32_t kTrailsChanged = 0x827BE9D8;  // 1 = it was changed
    constexpr uint32_t kTrailVariant = 0x827BE9DC;  // which variant of the shader
    constexpr uint32_t kDrawTargets = 0x828293E8;  // the render targets, 172 bytes each
    constexpr uint32_t kDeviceIsWanted = 0x828C4690;  // 1 = there shall be a graphics device
    constexpr uint32_t kPixelThreads = 0x828C46C4;  // how many shader threads work on pixels
    constexpr uint32_t kTargetCount = 0x828C4714;  // how many render targets there are

    // Finds a shader among those that the settings of the game name, and in it the pass that draws. Each of these is noted at a place of its own.
    //   numberAt, variantAt: which shader, and which variant of it; entryAt: its entry goes here; passesAt: the passes of this variant;
    //   passAt: the pass, 8 bytes
    uint32_t ChooseShader(PPCContext& ctx, uint8_t* base, uint32_t numberAt, uint32_t variantAt, uint32_t entryAt, uint32_t passesAt, uint32_t passAt)
    {
        constexpr uint32_t kDraws = 0x80000;  // a kind of pass
        const uint32_t tag = Load32(Load32(kGameGlobalsTag) + 1272), shaders = tag != kNone ? TagData(tag) : 0;
        const uint32_t entry = Load32(shaders + 60) + Load32(numberAt) * 32;
        Store32(entryAt, entry);
        const uint32_t variant = Call(ctx, base, table2d_get_element, TagData(Load32(entry + 12)), Load32(variantAt), 0u);
        // {how many, +4 the passes, 8 bytes each {its kind, ..}}
        const uint32_t passes = variant != 0 ? variant + 40 : 0;
        Store32(passesAt, passes);
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(passes)); ++i)
            if (const uint32_t pass = Load32(passes + 4) + i * 8; Load32(pass) == kDraws)
            {
                Store64(passAt, Load64(pass));
                break;
            }
        return variant;
    }
}

// Begins a request that sends data to the internet.
//   In:  r3 the request: {.., +6 kind, .., +10 state, .., +16, +24 its numbers, +32 the upload, +36 the data, +40 how many
//          bytes}
//        r4 first: a number to remember
//        r6 kind: its kind
//   Out: r3 = 1 if it was begun
// (name unconfirmed)
H3_REPLACE_INT(82446288, async_request_begin_upload, {
    const uint32_t request = ctx.r3.u32, first = ctx.r4.u32, kind = ctx.r6.u32;
    const uint64_t numbers = ctx.r5.u64;
    GuestFrame frame(ctx, base, 32);
    // Only when nothing runs for this request
    if (Load16(request + 10) != 0)
        return 0;
    const uint32_t size = Load32(request + 40);
    const uint32_t data = Load32(request + 36);
    Store32(request + 16, first);
    Store64(request + 24, numbers);
    Store16(request + 6, kind);
    const uint32_t upload = Call(ctx, base, web_request_add_upload, request, data, size);
    Store32(request + 32, upload);
    // 2: it runs
    if (upload != kNone)
    {
        Store16(request + 10, 2);
        return 1;
    }
    return 0;
})

// Works out how near a player or another thing is, and a number that follows from it.
//   In:  r3 game: the state of the game
//        r4 which: a player from 0 on, or a thing from 16 on
//        r5 view: from where
//        r6 distanceAt: where to put the distance
//        r7 numberAt: where to put the number
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82446D00, input_get_nearness_number, {
    const uint32_t game = ctx.r3.u32, which = ctx.r4.u32, view = ctx.r5.u32, distanceAt = ctx.r6.u32, numberAt = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t world = Load32(game);
    const uint32_t things = Load32(world + 16);
    // Until something is found: 0 for both
    StoreFloat(distanceAt, Real(kZero));
    Store32(numberAt, 0);

    uint32_t object = kNone;
    if (int32_t(which) < 16)
    {
        // From 0 to 15 it is a player: is the player there, and with which unit?
        const uint32_t players = TlsSlot(ctx, tls::kPlayers);
        if (int32_t(which) < 0 || int32_t(which) >= int32_t(Load32(players + 56)))
            return game;
        const uint32_t player = Load32(players + 36) * which + Load32(players + 68);
        if (Load16(player) == 0)
            return game;
        object = Load32(player + 40);
    }
    else
    {
        // From 16 to 31 it is a thing of the map, if that is still there
        const uint32_t thing = (which - 16) * 144 + things;
        if (int32_t(which) >= 32 || Load32(thing + 2708) == kNone)
            return game;
        object = Load32(thing + 2712);
    }
    if (object == kNone)
        return object;

    // The nearer it is, the closer the number is to the one for near things
    const uint32_t place = frame.Address(0);
    Call(ctx, base, object_get_origin, object, place);
    ctx.f1.f64 = Real(kNearnessRange);
    Call(ctx, base, position_get_worth_near_players, place, 0u, view);
    const double distance = ctx.f1.f64;
    StoreFloat(distanceAt, distance);
    ctx.f1.f64 = distance;
    ctx.f2.f64 = Real(kNearnessNear);
    ctx.f3.f64 = Real(kNearnessFar);
    const uint32_t number = Call(ctx, base, number_between_by_position, place, 0u, 0u, Load32(kNearnessNearNumber), Load32(kNearnessFarNumber));
    Store32(numberAt, number);
    return number;
})

// Creates the graphics device, and prepares the memory for drawing.
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(82447FE0, rasterizer_device_create, {
    constexpr uint32_t kDisplayMode = 0x8281DABC;
    GuestFrame frame(ctx, base, 160);
    Store32(kDeviceIsWanted, 1);
    Store32(kScreenRefreshes, 0);
    Call(ctx, base, picture_describe, frame.Address(0));
    // The first device draws the game.
    const uint32_t created = Call(ctx, base, Direct3D_CreateDevice, 0u, 1u, 0u, 0u, frame.Address(0), kGraphicsDevice);
    uint32_t answer = 0;
    if (int32_t(created) >= 0)
    {
        Exchange(base, kDeviceThread, TlsSlot(ctx, tls::kThreadIndex));
        // What the chip can do, and the picture that it shows now: {width, height, how often a second, format}
        Call(ctx, base, D3DDevice_GetDeviceCaps, Load32(kGraphicsDevice), kDeviceCaps);
        Call(ctx, base, D3DDevice_GetDisplayMode, Load32(kGraphicsDevice), 0u, kDisplayMode);
        // From here on others may use it
        Store32(kGraphicsDeviceMade, Load32(kGraphicsDevice));
        Call(ctx, base, device_set_high_precision_blend_all);
        if (Load32(kShaderThreadMode) != 1)
        {
            const uint32_t device = Load32(kGraphicsDevice);
            Store32(kShaderThreads, 48);
            Store32(kPixelThreads, 80);
            // Of the 128 shader threads, 48 are for corners and 80 for pixels.
            Call(ctx, base, device_set_shader_threads, device, 0u, 48u, 80u);
            Store32(kShaderThreadMode, 1);
        }
        answer = 1;
    }
    // The second one is only for writing commands.
    Call(ctx, base, Direct3D_CreateDevice, 0u, 2u, 0u, 8u, 0u, kPictureDevice);
    Call(ctx, base, device_make_memory);
    if (True(answer))
        Store8(kDrawingHasEnded, 0);
    Store32(kPieceLayout, kNone);
    Call(ctx, base, renderer_update_display);
    return answer;
})

// Makes the memory in which the drawing of objects keeps its data.
//   Out: r3 = nothing of use
H3_REPLACE_INT(82449A48, render_objects_initialize, {
    constexpr uint32_t kGlobalsName = 0x8203B204, kStatesName = 0x8204A940, kRenderObjectName = 0x8204BA7C, kHeapFirst = 0x827BBA1C,
        kHeapUnit = 0x827BBA20,
        kHeapMemory = 0x827BBA24, kHeapSize = 0x827BBA28, kHeapLast = 0x827BBA2C, kRenderObjectMemory = 0x827BF7B8, kPoolFirst = 0x8294D774,
            kPoolSecond = 0x8294D778,
        kPoolHeap = 0x8294D77C, kPoolBits = 0x8294D780, kPoolSize = 0x8294D788, kPoolUsed = 0x8294D78C, kPoolPieces = 0x8294D790,
            kPoolLargest = 0x8294D794, kPoolThird = 0x8294D798, kPoolFourth = 0x8294E39C, kPoolAlignment = 0x8294E3A8;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Half a megabyte that is given out in pieces of 32 bytes
    const uint32_t memory = Call(ctx, base, physical_memory_take_piece, 1u, 0u, 0x80000u, 0u);
    Store32(kRenderMemory, memory);
    Store32(kHeapUnit, 32);
    Store32(kRenderHeap, Load32(kRenderHeap) | 1);
    Store32(kHeapMemory, memory);
    Store32(kHeapSize, 0x80000);
    // No piece is given out yet
    Store32(kHeapFirst, kNone);
    Store32(kHeapLast, kNone);
    // A pool stands on top of it, which starts empty, too
    Store32(kPoolAlignment, 4);
    Store32(kPoolHeap, kRenderHeap);
    Store32(kPoolSize, 0x80000);
    Store32(kPoolPieces, 0);
    Store32(kPoolUsed, 0);
    Store32(kPoolThird, 0);
    Store32(kPoolFourth, 0);
    Store32(kPoolLargest, 31);
    Barrier();
    // Several threads use these two numbers, so they are set as a whole
    Exchange(base, kPoolFirst, 0u);
    Barrier();
    Exchange(base, kPoolSecond, 0u);
    Store32(kPoolBits, Load32(kPoolBits) | 1);
    Call(ctx, base, restricted_region_lock, 4u);
    StoreFloat(kEffectTime, Real(kZero));
    Store32(kPictureNumber, 0);
    // What is known about the light of each drawn object: 384 of them, 1,228 bytes each
    const uint32_t objects = Call(ctx, base, data_make, kStatesName, 384u, 1228u, 0u, kRenderAllocator);
    Store32(Load32(ctx.r13.u32) + tls::kObjectRenderStates, objects);
    Store32(kFirstPersonModels, kNone);
    const uint32_t table = Call(ctx, base, render_objects_memory_make, kRenderObjectMemory, kRenderObjectName, kGlobalsName, 0x3C040u);
    Store32(Load32(ctx.r13.u32) + tls::kRenderObject, table);
    return table;
})

// Makes a render target, or several that belong together: levels of blurring, the six sides of a cube, or parts of a picture.
//   In:  r3 target: where to put it: {the 72 bytes of the description, +72 how many, +76 the first one}
//        r4 description: what is wanted: {bits, .., +8 width, +12 height, .., +32, +36 size of the drawing memory, ..}
//        r5 name: its name
//   Out: r3 = below 0 if something went wrong
// (name unconfirmed)
H3_REPLACE_INT(8244FA48, render_target_create, {
    // For each of the six sides of a cube, 152 bytes: {place and size of the texture, .., number}
    constexpr uint32_t kSideWidth = 0x82025500, kSideHeight = 0x82025504, kSideSurfaceWidth = 0x820254F8, kSideSurfaceHeight = 0x820254FC;
    constexpr uint32_t kSideNumber = 0x8202550C, kWholeWidth = 0x82058778, kWholeHeight = 0x8205877C;
    // Bits of the target, and the part of a surface with three kinds of light in one number
    enum { kSizeIsPartOfScreen = 1, kIsCube = 2, kHasSurfaceSize = 4, kIsShared = 8, kRoundsWidth = 0x10, kIsInFourParts = 0x20,
        kStandsBehindOther = 0x40 };
    constexpr uint32_t kSharedFormat = 0x18280186;
    const uint32_t target = ctx.r3.u32, description = ctx.r4.u32, name = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);

    // How many single targets does it need? A cube has six sides; two other bits mean four parts each
    Store32(target + 72, 1);
    Call(ctx, base, memory_copy, target, description, 72u);
    const uint32_t bits = Load32(target);
    if ((bits & kIsCube) != 0)
        Store32(target + 72, 6);
    if ((bits & kIsShared) != 0)
        Store32(target + 72, Load32(target + 72) << 2);
    if ((bits & kIsInFourParts) != 0)
        Store32(target + 72, Load32(target + 72) << 2);
    Store32(target + 76, Load32(kTargetCount) * 172 + kDrawTargets);

    // The description for one single target: the surface is in the drawing memory of the chip, the texture in the usual memory
    const uint32_t single = frame.Address(32);
    const uint32_t surfaceWidthAt = single + 4, surfaceHeightAt = single + 8, widthAt = single + 24, heightAt = single + 28;
    const uint32_t numberAt = single + 48, surfaceAt = single + 52, offsetAt = single + 56;
    Call(ctx, base, memory_fill, single + 4, 0u, 64u);
    const uint32_t count = Load32(target + 72);
    Store8(single, Load8(target + 4));
    Store32(surfaceWidthAt, ToWhole(Real(target + 32)));
    Store32(surfaceHeightAt, ToWhole(Real(target + 36)));
    Store32(single + 12, Load32(target + 40));
    Store8(single + 16, Load8(target + 48));
    Store32(single + 20, Load32(target + 44));
    Store32(widthAt, ToWhole(Real(target + 8)));
    Store32(heightAt, ToWhole(Real(target + 12)));
    Store32(single + 32, Load32(target + 16));
    Store8(single + 36, Load8(target + 24));
    Store32(single + 40, Load32(target + 20));
    Store32(single + 44, Load32(target + 52));
    Store32(numberAt, Load32(target + 28));
    Store32(surfaceAt, Load32(target + 64));
    Store32(offsetAt, 0);
    Store32(single + 60, Load32(target + 56));
    Store32(single + 64, Load32(target + 60));
    if (int32_t(count) <= 0)
        return 0;

    // The size of the screen divided by a number of at least 1, rounded
    const auto PartOfScreen = [&](uint32_t whole, uint32_t dividedBy)
    {
        const double number = Real(dividedBy), one = Real(kOne);
        ctx.f1.f64 = Single(Single(Real(whole) / (number > one ? number : one)) + Real(kHalf));
        Call(ctx, base, game_floor);
        return ToWhole(Single(ctx.f1.f64));
    };
    const auto Halve = [](uint32_t at) { Store32(at, uint32_t(int32_t(Load32(at)) / 2)); };
    const auto Double = [](uint32_t at) { Store32(at, Load32(at) << 1); };
    const auto ThreeQuarters = [](uint32_t at) { Store32(at, uint32_t(int32_t(Load32(at) * 3) / 4)); };

    uint32_t failures = 0;
    uint32_t i = 0;
    do
    {
        // Which quarter, which of the four that share one memory, and which side of the cube is this?
        const uint32_t kinds = Load32(target);
        uint32_t rest = i, quarter = 0, sharer = 0, side = 0;
        if ((kinds & kIsInFourParts) != 0)
        {
            quarter = i - (uint32_t(int32_t(i) / 4) << 2);
            rest = uint32_t(int32_t(i) / 4);
        }
        if ((kinds & kIsShared) != 0)
        {
            sharer = i - (uint32_t(int32_t(i) / 4) << 2);
            rest = uint32_t(int32_t(i) / 4);
        }
        if ((kinds & kIsCube) != 0)
            side = uint32_t(int32_t(rest) % 6);

        if ((kinds & kSizeIsPartOfScreen) != 0)
        {
            Store32(widthAt, PartOfScreen(kWholeWidth, target + 8));
            Store32(heightAt, PartOfScreen(kWholeHeight, target + 12));
            Store32(surfaceWidthAt, PartOfScreen(kWholeWidth, target + 32));
            Store32(surfaceHeightAt, PartOfScreen(kWholeHeight, target + 36));
        }
        // Two targets have quarters of another size: twice as high, and the third one twice as wide, too
        if ((name == surfaces::kDepthStencilMultisample || name == surfaces::kDistortion) && quarter >= 1 && quarter <= 3)
        {
            if (quarter == 2)
            {
                Double(widthAt);
                Double(surfaceWidthAt);
            }
            Double(heightAt);
            Double(surfaceHeightAt);
        }
        // Four quarters: the whole, half as high, half as wide and high, and three quarters as wide and half as high
        if ((kinds & kIsInFourParts) != 0 && quarter >= 1 && quarter <= 3)
        {
            if (quarter == 2)
            {
                Halve(widthAt);
                Halve(surfaceWidthAt);
            }
            else if (quarter == 3)
            {
                ThreeQuarters(widthAt);
                ThreeQuarters(surfaceWidthAt);
            }
            Halve(heightAt);
            Halve(surfaceHeightAt);
        }
        if ((kinds & kIsShared) != 0 && sharer <= 3)
        {
            const uint32_t hasOwnRoom = sharer == 2 ? 0 : 1;
            Store8(single + 36, hasOwnRoom);
            Store8(single + 16, hasOwnRoom);
            Store32(single + 32, kSharedFormat);
            Store32(single + 12, kSharedFormat);
            Store32(single + 40, 0);
            Store32(single + 44, 0);
            Store32(single + 20, 0);
        }
        if ((kinds & kIsCube) != 0)
        {
            const uint32_t sideOffset = side * 152;
            Store32(widthAt, Load32(kSideWidth + sideOffset));
            Store32(heightAt, Load32(kSideHeight + sideOffset));
            Store32(surfaceWidthAt, Load32(((kinds & kHasSurfaceSize) != 0 ? kSideSurfaceWidth : kSideWidth) + sideOffset));
            Store32(surfaceHeightAt, Load32(((kinds & kHasSurfaceSize) != 0 ? kSideSurfaceHeight : kSideHeight) + sideOffset));
            Store32(numberAt, Load32(kSideNumber + sideOffset));
        }
        // The chip wants widths of whole groups of points: 80 without smoothing of edges, 40 with twice as many points
        if ((kinds & kRoundsWidth) != 0)
        {
            const uint32_t smoothing = Load32(numberAt), width = Load32(widthAt);
            switch (smoothing)
            {
            case 0:
            case 1:
                Store32(widthAt, (width + 79) / 80 * 80);
                break;
            case 2:
                Store32(widthAt, (width + 39) / 40 * 40);
                break;
            }
        }
        // It lies at the end of another surface's memory: the difference of both sizes tells where
        if ((kinds & kStandsBehindOther) != 0)
        {
            const uint32_t otherSizeAt = frame.Address(104), ownSizeAt = frame.Address(100);
            Call(ctx, base, texture_describe_copy, Load32(Load32(kDrawTargetSurfaces + Load32(surfaceAt) * 80) + 4), 0u, frame.Address(112));
            const uint32_t format = Load32(frame.Address(128)), height = Load32(frame.Address(120)), width = Load32(frame.Address(116));
            Store32(frame.Address(28), 0);
            Store32(frame.Address(12), 0);
            Store32(frame.Address(20), otherSizeAt);
            Store32(frame.Address(4), 0);
            Store32(otherSizeAt, 0);
            Call(ctx, base, texture_describe_flat, width, height, 1u, 0u, format, 0u, 0u, 0u);
            const uint32_t ownFormat = Load32(single + 12);
            Store32(frame.Address(28), 0);
            Store32(frame.Address(12), 0);
            Store32(frame.Address(4), 0);
            Store32(ownSizeAt, 0);
            Store32(frame.Address(20), ownSizeAt);
            Call(ctx, base, texture_describe_flat, Load32(surfaceWidthAt), Load32(surfaceHeightAt), 1u, 0u, ownFormat, 0u, 0u, 0u);
            Store32(offsetAt, Load32(otherSizeAt) - Load32(ownSizeAt));
        }
        // All but the first share the surface of the first one
        if (int32_t(i) > 0)
        {
            Store32(surfaceAt, name);
            Store32(offsetAt, 0);
        }
        failures |= Call(ctx, base, target_make, i * 172 + Load32(target + 76), single);
        Store32(kTargetCount, Load32(kTargetCount) + 1);
        ++i;
    } while (int32_t(i) < int32_t(Load32(target + 72)));
    return failures;
})

// Gives back all parts of a render target.
//   In:  r3 the target: {.., +72 how many, +76 the first one, 172 bytes each}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82450090, render_target_release_all, {
    const uint32_t target = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    if (int32_t(Load32(target + 72)) <= 0)
        return 0;
    // Go through the parts.
    for (uint32_t index = 0; int32_t(index) < int32_t(Load32(target + 72)); ++index)
    {
        const uint32_t offset = index * 172;
        const uint32_t first = Load32(target + 76);
        const uint32_t part = offset + first;
        const uint32_t texture = Load32(part + 4);
        if (texture != 0)
        {
            // Its own memory goes back first, then what describes it.
            if ((Load32(texture) & 0x100000) == 0)
            {
                if (Load32(part + 116) == 0)
                    Call(ctx, base, XPhysicalFree, Load32(texture + 32) & 0xFFFFF000);
                const uint32_t heap = Call(ctx, base, library_global_get);
                Call(ctx, base, RtlFreeHeap, heap, 0u, texture);
            }
            else
                Call(ctx, base, D3DResource_Release, texture);
            Store32(part + 4, 0);
        }
        const uint32_t second = Load32(part + 60);
        if (second != Load32(part))
        {
            if (second != 0)
                Call(ctx, base, D3DResource_Release, second);
            Store32(part + 60, 0);
        }
        const uint32_t surface = Load32(part);
        // And the surface that belongs to it.
        if (surface != 0)
        {
            Call(ctx, base, D3DResource_Release, surface);
            Store32(part, 0);
        }
    }
    return 0;
})

// Prepares the picture that turns while the game loads: its layouts of corners, pictures, shapes, and the way that its parts move.
//   In:  r3 picture: its state: {memory, +4, +8, +12 three layouts, +16 .. +56 pictures and shapes, .., +60 and +188 32 numbers each: how
//          much of each part is seen, .., +8512 32 parts, 48 bytes each {six numbers for the near end, +24 six for the far end}}
//   Out: r3 = nothing of use
H3_REPLACE_INT(824512C8, loading_picture_initialize, {
    const uint32_t picture = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    constexpr uint32_t kOne16th = 0x82001094, kOneFourth = 0x82033BC0, kFirstNear = 0x8203AA48, kFirstFar = 0x820588EC;
    constexpr uint32_t kPictureSize = 20, kPictureMemory = 0x7A00, kMovingParts = 32, kPartSize = 48, kNumbers = 6;
    // Kinds of numbers for the graphics chip: 2 half fractions, 4 of them, 3 fractions, 2 fractions
    constexpr uint32_t kEntrySize = 12;
    // Makes a layout of two parts. An entry: {stream (255 ends the list), +2 where in the corner, +4 the kind of numbers, +8 how, +9 what it
    // is, +10 which of them}
    const auto MakeLayout = [&](uint32_t entries, uint32_t to, uint32_t firstFormat, uint32_t secondPlace, uint32_t secondFormat,
        uint32_t secondUse) {
        const auto Add = [&](uint32_t number, uint32_t stream, uint32_t place, uint32_t format, uint32_t use) {
            const uint32_t entry = entries + number * kEntrySize;
            Store16(entry, stream);
            Store16(entry + 2, place);
            Store32(entry + 4, format);
            Store8(entry + 8, 0);
            Store8(entry + 9, use);
            Store8(entry + 10, 0);
        };
        Add(0, 0, 0, firstFormat, 0);
        Add(1, 0, secondPlace, secondFormat, secondUse);
        Add(2, 255, 0, kNone, 0);
        Store32(to, 0);
        Store32(to, Call(ctx, base, D3DDevice_CreateVertexDeclaration, entries));
    };
    MakeLayout(frame.Address(32), picture + 4, 0x1A2286, 4, 0x1A2286, 10);
    MakeLayout(frame.Address(80), picture + 8, 0x1A2286, 4, 0x1A23A6, 10);
    MakeLayout(frame.Address(128), picture + 12, 0x2A23B9, 12, 0x2C23A5, 5);

    // Unpack the five pictures and make textures of them
    constexpr uint32_t kPlaces[] = { 24, 20, 48, 52, 56 };
    for (const uint32_t place : kPlaces)
        Store32(picture + place, 0);
    const uint32_t memory = Call(ctx, base, physical_memory_take_piece, 1u, 0u, kPictureMemory, 0u);
    for (uint32_t i = 0; i < std::size(kPlaces); ++i)
        Call(ctx, base, loading_picture_unpack, memory, kLoadingPictures + i * kPictureSize);
    Store32(picture, memory);
    for (uint32_t i = 0; i < std::size(kPlaces); ++i)
        Call(ctx, base, loading_picture_make_texture, Load32(picture), i, picture + kPlaces[i]);

    // Makes a buffer for corners, and gives the place where they can be written
    const auto MakeBuffer = [&](uint32_t at, uint32_t size) {
        Store32(picture + at, 0);
        const uint32_t buffer = Call(ctx, base, D3DDevice_CreateVertexBuffer, size, 0u);
        Store32(picture + at, buffer);
        return Call(ctx, base, graphics_resource_lock_all, buffer, 0u, 0u, 0u);
    };
    const auto CloseBuffer = [&](uint32_t at) { Call(ctx, base, vertex_buffer_unlock_memory, Load32(picture + at)); };
    // The particles: a texture of 64 by 32 by 4 points, and a buffer with their corners
    Store32(picture + 16, 0);
    Store32(picture + 36, 0);
    Store32(picture + 16, Call(ctx, base, D3DDevice_CreateTexture, 64u, 32u, 4u, 1u, 0u, 0x4900002u, 0u, 17u));
    const uint32_t particles = MakeBuffer(36, 0x28000), box = frame.Address(8);
    Call(ctx, base, D3DVolumeTexture_LockBox, Load32(picture + 16), 0u, box, 0u, 0u);
    Call(ctx, base, loading_picture_make_particles, picture, Load32(box + 8), particles, Load32(box), Load32(box + 4));
    Call(ctx, base, texture_unlock_memory, Load32(picture + 16));
    CloseBuffer(36);
    // A small round spot of light
    Store32(picture + 28, 0);
    const uint32_t spot = Call(ctx, base, D3DDevice_CreateTexture, 16u, 16u, 1u, 1u, 0u, 0x4900002u, 0u, 3u), opened = frame.Address(0);
    Store32(picture + 28, spot);
    Call(ctx, base, picture_open_for_writing, spot, 0u, opened, 0u, 0u);
    Call(ctx, base, loading_picture_make_spot, picture, Load32(opened + 4), Load32(opened));
    Call(ctx, base, texture_unlock_memory, Load32(picture + 28));
    // The shapes of the ring: faces, strips and lines
    Call(ctx, base, loading_ring_fill_faces, picture, MakeBuffer(32, 0x13820));
    CloseBuffer(32);
    Call(ctx, base, loading_ring_fill_strips, picture, MakeBuffer(40, 6144));
    CloseBuffer(40);
    Call(ctx, base, loading_ring_fill_lines, picture, MakeBuffer(44, 9936));
    CloseBuffer(44);

    // How the parts move is by chance, and different each time: the random numbers begin with the time
    const uint32_t now = Call(ctx, base, system_milliseconds), seconds = Call(ctx, base, time_get_seconds, 0u);
    uint32_t seed = Call(ctx, base, game_rand) ^ seconds ^ now;
    const double half = Real(kHalf), quarter = Real(kOneFourth), one16th = Real(kOne16th), perRandomStep = Real(kPerRandomStep);
    const auto NextNumber = [&] {
        seed = seed * 0x19660D + 0x3C6EF35F;
        Store64(opened, uint64_t(seed >> 16));
        return Single(Single(Single(double(seed >> 16)) * perRandomStep) * half - quarter);
    };
    for (uint32_t i = 0; i < kMovingParts / 2; ++i)
    {
        // Each part begins where the one before it ends. The second half of them is the way back
        const uint32_t part = picture + 8512 + i * kPartSize, wayBack = picture + 8512 + (kMovingParts - 1 - i) * kPartSize;
        for (uint32_t k = 0; k < kNumbers * 4; k += 4)
        {
            const double byChance = Single(NextNumber() * one16th);
            const double near = i == 0 ? Real(kFirstNear) : Real(part - 24 + k);
            const double far = i == 0 ? Single(byChance + Real(kFirstFar)) : Single(Single(near + byChance) + one16th);
            StoreFloat(part + k, near);
            StoreFloat(part + 24 + k, far);
            StoreFloat(wayBack + 24 + k, near);
            StoreFloat(wayBack + k, far);
        }
    }
    // At the beginning, all parts can be seen completely
    for (uint32_t i = 0; i < kMovingParts; ++i)
    {
        StoreFloat(picture + 60 + i * 4, Real(kOne));
        StoreFloat(picture + 188 + i * 4, Real(kZero));
    }
    StoreFloat(picture + 8508, Real(kZero));
    return seed;
})

// Draws a round spot of light into a picture of 16 by 16 bytes: bright in the middle, soft to the edge.
//   In:  r3 picture: only handed back
//        r4 dots: the picture's memory
//        r5 lineBytes: how many bytes a line has
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824541C0, loading_picture_make_spot, {
    const uint32_t picture = ctx.r3.u32, dots = ctx.r4.u32, lineBytes = ctx.r5.u32;
    constexpr uint32_t kSize = 16;
    constexpr int32_t kBrightest = 255;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    // How far is the middle of a dot from the middle of the picture?
    const auto FromMiddle = [](uint32_t place) { return Single(Real(kHalfOf16) - Single(ToReal(place) + Real(kHalf))); };
    for (uint32_t y = 0; y < kSize; ++y)
    {
        Store64(frame.Address(8), y);
        for (uint32_t x = 0; x < kSize; ++x)
        {
            Store64(frame.Address(16), x);
            const double toX = FromMiddle(x), toY = FromMiddle(y), distance = Single(std::sqrt(Single(toX * toX + Single(toY * toY))));
            // From the middle to the edge it falls like a cosine does over half a turn
            double brightness = Real(kZero);
            if (distance < Real(kSpotRadius))
            {
                ctx.f1.f64 = Single(Single(distance * Real(kPerRadius)) * Real(kHalfTurn));
                Call(ctx, base, math_cosine);
                brightness = Single(Single(Single(ctx.f1.f64) + Real(kOne)) * Real(kHalf));
            }
            const uint32_t number = ToWhole(Single(brightness * Real(kFullByte)));
            Store32(frame.Address(0), number);
            Store8(dots + y * lineBytes + x, uint32_t(std::clamp(int32_t(number), 0, kBrightest)));
        }
    }
    return picture;
})

// Gives the place of the camera for the turning picture at a time, and to where it looks. All of it comes from curves.
//   In:  r3 the curves: {for the place: angle, distance, height; for the point to which it looks: the same; then three numbers}
//        r4 positionAt: where to put the place
//        r5 targetAt: where to put the point to which it looks
//        r8 sixth: where to put a further number
//        r9 seventh: where to put another one
//        f1 time1: the time for the way
//        f2 time2: the time for the other numbers
//   Out: f1 = a number from the last curve
// (name unconfirmed)
H3_REPLACE_DOUBLE(824547B8, loading_picture_get_camera, {
    const double time2 = ctx.f2.f64;
    const double time1 = ctx.f1.f64;
    const uint32_t curves = ctx.r3.u32, positionAt = ctx.r4.u32, targetAt = ctx.r5.u32, sixth = ctx.r8.u32, seventh = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    enum : uint32_t { kAngle = 0, kDistance = 1, kHeight = 2, kLookAngle = 3, kLookDistance = 4, kLookHeight = 5, kLast = 6, kSixth = 7,
        kSeventh = 8 };
    const double half = Real(kHalf);
    // Both times stay between 0 and 1000
    const auto InRange = [](double time) {
        if (!(time > Real(kZero)))
            return Real(kZero);
        return time < Real(kLongestTime) ? time : Real(kLongestTime);
    };
    const double time = InRange(time1), otherTime = InRange(time2);
    const auto Value = [&](uint32_t curve, double at) {
        ctx.f1.f64 = at;
        Call(ctx, base, curve_get_value, Load32(curves + curve * 4));
        return ctx.f1.f64;
    };
    // The place is the middle between a moment before and a moment after, which makes the way smooth
    const double after = Single(time + Real(kShortTime)), before = Single(time - Real(kShortTime));
    const auto Smooth = [&](uint32_t curve) {
        const double valueAfter = Value(curve, after), valueBefore = Value(curve, before);
        return Single(Single(valueAfter + valueBefore) * half);
    };
    // Angle and distance make a point around the middle: x with the cosine, z with the sine. y is up
    const auto StorePoint = [&](uint32_t to, double angle, double distance, double height) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        const double sine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        StoreFloat(to, Single(Single(ctx.f1.f64) * distance));
        StoreFloat(to + 4, height);
        StoreFloat(to + 8, Single(sine * distance));
    };
    const double angle = Smooth(kAngle), usualDistance = Smooth(kDistance), height = Smooth(kHeight);
    // On a special day the camera stays farther away
    const double distance = True(Call(ctx, base, is_special_day_picture)) ? Single(usualDistance + Real(kOne)) : usualDistance;
    StorePoint(positionAt, angle, distance, height);
    // The point to which it looks, in the same way. (For the last curve the original asks the other way round: before, after)
    const double lookAngle = Smooth(kLookAngle), lookDistance = Smooth(kLookDistance);
    const double lookBefore = Value(kLookHeight, before), lookAfter = Value(kLookHeight, after);
    StorePoint(targetAt, lookAngle, lookDistance, Single(Single(lookAfter + lookBefore) * half));
    // And three numbers more, from the other time
    StoreFloat(sixth, Value(kSixth, otherTime));
    StoreFloat(seventh, Value(kSeventh, otherTime));
    return Value(kLast, otherTime);
})

// Puts a letter into the picture with the letters. If there is no more room, the oldest letters give up theirs.
//   In:  r3 store: the letters' state
//        r6 fourth: what the letter is
//        r7 fifth: its pixels
//        r8 letter: its size: {.., +4 width, +6 height}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824550D0, letter_store_add, {
    constexpr uint32_t kLetterLefts = 0x827BBF10;  // how far to the right each letter is in the picture
    constexpr uint32_t kPictureSize = 512, kPlaces = 0x1FF;  // points; places for letters less 1
    const uint32_t store = ctx.r3.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32, letter = ctx.r8.u32;
    GuestFrame frame(ctx, base, 32880);

    // The letters stand in the order in which they came: from the oldest one to the one before "next"; both run around in a ring
    uint32_t oldest = 0, next = 0;
    bool wasForgotten = false;
    const auto ReadRing = [&]
    {
        oldest = Load32(kOldestLetter);
        next = Load32(kNextLetter);
    };
    const auto ForgetOldest = [&]
    {
        if (Load32(kLetters + oldest * 20) != kNone)
        {
            Call(ctx, base, letter_forget, store, oldest);
            ReadRing();
        }
        oldest = (oldest + 1) & kPlaces;
        Store32(kOldestLetter, oldest);
        wasForgotten = true;
    };

    // The letter doesn't fit into this line any more: begin the next one
    uint32_t line = Load32(kLetterY);
    if (int32_t(SignedShort(letter + 4) + Load32(kLetterX)) > int32_t(kPictureSize))
    {
        line += Load32(kLineHeight);
        Store32(kLetterY, line);
        Store32(kLetterX, 1);
        Store32(kLineHeight, 0);
    }
    // It doesn't fit below any more: go back to the top. The letters that were still below that point go
    if (int32_t(SignedShort(letter + 6) + line) > int32_t(kPictureSize))
    {
        Store32(kLetterY, 1);
        Store32(kLetterX, 1);
        Store32(kLineHeight, 0);
        ReadRing();
        while (oldest != next && Short(kLetterTops + oldest * 20) > 0)
            ForgetOldest();
        line = Load32(kLetterY);
    }
    else
        ReadRing();

    // A higher letter makes the line higher: old letters that stand there must go
    const uint32_t height = SignedShort(letter + 6);
    const uint32_t lineHeight = Load32(kLineHeight);
    if (int32_t(height + 1) > int32_t(lineHeight))
    {
        while (oldest != next)
        {
            const uint32_t top = SignedShort(kLetterTops + oldest * 20);
            if (int32_t(top) < int32_t(line + lineHeight) || int32_t(top) >= int32_t(height + line))
                break;
            ForgetOldest();
        }
        Store32(kLineHeight, SignedShort(letter + 6) + 1);
    }
    // All places of the ring are taken: the oldest letter goes
    if (((next + 1) & kPlaces) == oldest)
        ForgetOldest();
    if (Load8(kUsesEmergencyFont) == 0)
        CallMethod(ctx, base, store, 4, fifth, next);

    // Write down what stands at this place
    const uint32_t place = next * 20;
    Store32(kLetters + place, fourth);
    Store32(kLetterPlaces + place, fifth);
    Store32(kLetterSizes + place, letter);
    Store16(kLetterLefts + place, Load32(kLetterX));
    Store16(kLetterTops + place, Load32(kLetterY));
    // And put it at the front of one of the 512 chains by which letters are found: which one follows from its number
    const uint32_t number = Load32(kLetters + place);
    const uint32_t chain = kLetterTable + ((((number >> 16) + number * 59) << 1) & 0x3FE);
    const uint32_t firstOfChain = SignedShort(chain);
    if (firstOfChain != kNone)
        Store16(kLetterBefore + firstOfChain * 20, next);
    Store16(kLetterAfter + place, firstOfChain);
    Store16(kLetterBefore + place, kNone);
    Store16(chain, next);

    // Copy the letter's picture (16 bits for each point) into the big one, which the chip mustn't use meanwhile
    const uint32_t points = frame.Address(16);
    if (True(CallMethod(ctx, base, store, 12, fourth, fifth, letter, points)))
    {
        const uint32_t textureAt = frame.Address(0), lineSizeAt = frame.Address(4);
        Store32(textureAt, kNone);
        Call(ctx, base, device_choose_texture, 0u, textureAt);
        Store32(textureAt, Load32(kLetterPicture));
        const uint32_t memory = Call(ctx, base, buffer_open_for_writing, textureAt, wasForgotten ? 1u : 0u, lineSizeAt);
        if (memory != 0)
        {
            // Empty the place with one point around it, but not outside of the big picture
            const uint32_t left = SignedShort(kLetterLefts + place), top = SignedShort(kLetterTops + place);
            const uint32_t picture = Load32(kLetterMemory), lineSize = Load32(lineSizeAt);
            const int32_t fromX = std::max(int32_t(left) - 1, 0), fromY = std::max(int32_t(top) - 1, 0);
            const int32_t toX = std::min(int32_t(SignedShort(letter + 4) + left) + 1, int32_t(SignedShort(picture + 4)));
            const int32_t toY = std::min(int32_t(SignedShort(letter + 6) + top) + 1, int32_t(SignedShort(picture + 6)));
            for (int32_t y = int16_t(fromY); y < int16_t(toY); ++y)
                for (int32_t x = int16_t(fromX); x < int16_t(toX); ++x)
                    Store16(uint32_t(x) * 2 + uint32_t(y) * lineSize + memory, 0);
            // The points of the letter
            uint32_t point = 0;
            for (uint32_t y = 0; int32_t(y) < Short(letter + 6); ++y)
            {
                const uint32_t to = (SignedShort(kLetterTops + place) + y) * lineSize + (SignedShort(kLetterLefts + place) << 1) + memory;
                for (uint32_t x = 0; int32_t(x) < Short(letter + 4); ++x)
                    Store16(to + x * 2, Load16(points + (point + x) * 2));
                point += SignedShort(letter + 4);
            }
            const uint32_t letterTexture = Load32(kLetterPicture);
            if (letterTexture != 0 && letterTexture != kNone)
                Call(ctx, base, texture_unlock_memory, letterTexture);
        }
    }

    // The next letter goes beside it
    const uint32_t width = SignedShort(letter + 4);
    Store32(kNextLetter, (Load32(kNextLetter) + 1) & kPlaces);
    Store32(kLetterX, width + Load32(kLetterX) + 1);
    return next;
})

// Makes a picture of 384 by 384 into which can be drawn.
//   In:  r3 textureAt: where to put it
//        r7 the format
//   Out: r3 = the place
// (name unconfirmed)
H3_REPLACE_INT(8245EEE0, texture_view_make_square_target, {
    const uint32_t stackArgument92 = Load32(ctx.r1.u32 + 92);
    const uint32_t textureAt = ctx.r3.u32, format = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isWanted = stackArgument92;
    Store32(frame.Address(4), isWanted);
    Store32(frame.Address(16), 0);
    // The kind of memory: 3 if anything is wanted, else 0
    Store32(frame.Address(12), isWanted != 0 ? 3 : 0);
    const uint32_t texture = Call(ctx, base, device_make_texture, 384u, 384u, 1u, 0u, format, 1u, frame.Address(16));
    // Below 0: the texture could not be made
    const uint32_t made = int32_t(texture) >= 0 ? Load32(frame.Address(16)) : 0;
    Store32(textureAt, made);
    return textureAt;
})

// Finds the shader for particles in the settings of the game, and notes the pass that draws them.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82460108, particle_shaders_choose, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t last = ChooseShader(ctx, base, kParticleShaderNumber, kParticleVariant, kParticleShaderEntry, kParticlePasses, kParticlePass);
    const uint32_t wasReady = Load8(kParticlesReady);
    Store8(kParticlesChanged, 0);
    Store8(kParticlesReady, wasReady != 0 ? 1 : 0);
    return last;
})

// Works out how large the corners of a mesh are, and writes down the layout of their parts for the graphics chip.
//   In:  r3 the mesh: {what gives the parts, .., +32 the scale}
//        r4 kind: which kind of layout
//        r5 options: only handed on
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82460BD8, vertex_layout_make, {
    const uint32_t mesh = ctx.r3.u32, kind = ctx.r4.u32, options = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kEntrySize = 12;
    // The parts of a corner, 4 bytes each {what it is for, how it is packed, its name, its number}; 255 ends the list. 17 stands before them
    constexpr uint32_t kParts = 0x82730906, kEndOfParts = 255;
    constexpr uint32_t kSetSize = 0, kGetSize = 8, kGetPacking = 12, kGetFormat = 16;  // functions of what gives a part
    const auto Source = [&] { return Load32(Load32(mesh)); };
    const auto Size = [&](uint32_t of) { return CallMethod(ctx, base, of, kGetSize); };
    // The size of the first part, rounded up, so that the next corner begins at a whole number of parts
    const uint32_t source = Source();
    const uint32_t size = Size(source);
    Size(source);
    const uint32_t alignment = Size(source), target = Source();
    Store32(target + 12, options);
    const uint32_t wholeSize = DivideUnsigned(size + alignment - 1, alignment) * alignment;
    CallMethod(ctx, base, target, kSetSize, wholeSize, 0u);
    const uint32_t usedSize = Size(target), fillSize = wholeSize - usedSize;
    // The scale: the two sizes as fractions
    const uint32_t scale = frame.Address(0), height = Load32(target + 36), width = Load32(target + 32);
    Store64(scale + 8, uint64_t(height));
    StoreFloat(scale, Single(double(width)));
    StoreFloat(scale + 4, Single(double(height)));
    Copy(mesh + 32, scale, 8);

    // The room that is left over is filled with a part of 1, 2, 3 or 4 numbers
    struct Fill { uint32_t format, packing; };
    constexpr Fill kFills[] = { { kNone, 18 }, { 0x2C83A4, 0 }, { 0x2C23A5, 1 }, { 0x2A23B9, 2 } };
    const Fill fill = kFills[std::min(fillSize / 4, 3u)];
    // Note the parts
    const auto Name = [&](uint32_t part) { return Load32(kFormatOfUse + Load32(part + 4) * 4); };
    const uint32_t part = Source();
    Store8(kParts - 1, 17);
    Store8(kParts, Load32(part + 4));
    Store8(kParts + 1, CallMethod(ctx, base, part, kGetPacking));
    Store8(kParts + 2, Name(part));
    Store8(kParts + 3, Load32(part + 8));
    uint32_t partCount = 1;
    if (fillSize != 0)
    {
        const uint32_t second = kParts + 4;
        Store8(second, 0);
        Store8(second + 1, fill.packing);
        Store8(second + 2, 0);
        Store8(second + 3, 15);
        partCount = 2;
    }
    Store8(kParts + partCount * 4, kEndOfParts);

    // A layout is a list of entries {stream, +2 where in the corner, +4 the kind of numbers, +8 how, +9 what it is, +10 which of them}. Go to
    // the end of the one that is there
    const uint32_t layout = kVertexLayouts + kind * 768;
    uint32_t entry = layout;
    while (CompareBytes(entry, kLayoutEnd, kEntrySize) != 0)
        entry += kEntrySize;
    // Has it the parts of this mesh already? (They are the only ones of stream 2 or more)
    if (entry != layout && int32_t(entry - layout) > 0 && Load16(entry - kEntrySize) >= 2)
        return ctx.r3.u32;
    // Add them, and the entry that ends the list
    const uint32_t added = Source();
    Store16(entry, 2);
    Store16(entry + 2, Size(added) * Load32(added + 36));
    Store32(entry + 4, CallMethod(ctx, base, added, kGetFormat));
    Store8(entry + 8, 0);
    Store8(entry + 9, Name(added));
    Store8(entry + 10, Load32(added + 8));
    entry += kEntrySize;
    if (fillSize != 0)
    {
        Store16(entry, 2);
        Store16(entry + 2, usedSize);
        Store32(entry + 4, fill.format);
        Store8(entry + 8, 0);
        Store8(entry + 9, 0);
        Store8(entry + 10, 15);
        entry += kEntrySize;
    }
    Copy(entry, kLayoutEnd, kEntrySize);
    return ctx.r3.u32;
})

// Finds the shader for trails in the settings of the game, and notes the pass that draws them.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824623E0, trail_shaders_choose, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t last = ChooseShader(ctx, base, kTrailShaderNumber, kTrailVariant, kTrailShaderEntry, kTrailPasses, kTrailPass);
    const uint32_t wasReady = Load8(kTrailsReady);
    Store8(kTrailsChanged, 0);
    Store8(kTrailsReady, wasReady != 0 ? 1 : 0);
    return last;
})

// Makes a texture and fills it with pixels.
//   In:  r3 width: how wide
//        r4 height: how high
//        r6 the format
//        r8 textureAt: where to put it
//        r10 pixels: 0, or the pixels
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82468660, picture_make_from_pixels, {
    const uint32_t stackArgument84 = Load32(ctx.r1.u32 + 84);
    const uint32_t width = ctx.r3.u32, height = ctx.r4.u32, format = ctx.r6.u32, textureAt = ctx.r8.u32, pixels = ctx.r10.u32;
    GuestFrame frame(ctx, base, 96);
    // The head of a texture is 52 bytes, in the usual memory
    const uint32_t heap = Call(ctx, base, library_global_get);
    const uint32_t description = Call(ctx, base, RtlAllocateHeap, heap, 0u, 52u);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(4), 0);
    const uint32_t options = stackArgument84;
    const uint32_t size = Call(ctx, base, sub_825F2190, width, height, (options & 1) != 0 ? 4u : 0u, format, 0u, 0u, kNone,
        description);
    if (size == 0)
        return 0;
    uint32_t memory = 0;
    // Bit 0: use the given pixels as they are; otherwise the chip gets a copy of them
    if ((options & 1) == 0)
        memory = Call(ctx, base, texture_memory_get, size);
    else
        memory = pixels;
    if (memory == 0)
        return 0;
    // The head gets the address of the pixels
    Call(ctx, base, XGOffsetResourceAddress, description, memory);
    if ((options & 1) == 0 && pixels != 0)
        Call(ctx, base, memory_copy, memory, pixels, size);
    Store32(textureAt, description);
    return 0;
})

// Makes the particles that form the ring in the loading picture: 64 for each of the 32 * 4 squares of the ring. Each gets some numbers by
// chance: how it is turned and where it flies in from. There are always the same numbers, because "by chance" begins at the same place.
//   In:  r3 picture {the shape of the ring (a byte for each square, 256 in a row: is there a piece of the ring?), ..}
//        r4 chances: a texture with a number by chance for each particle (64 wide, 32 high, 4 deep)
//        r5 corners: gets the particles, 20 bytes each {+0 (4 bytes) the shape, deep, down, across, +4 how far it is turned, from -10 to 10
//          degrees, +8 and +12 where it comes from, -2 to 3 and -2 to 2, +16 the number by chance from the texture, 0 to 1}
//        r6 row, r7 slice: how many bytes from one row of the texture to the next, and from one slice to the next
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82453400, loading_picture_make_particles, {
    constexpr uint32_t kFirstColumn = 0x82738CDD, kFirstRow = 0x82738CDE;  // where the ring is in its picture (bytes)
    constexpr uint32_t kTenDegrees = 0x82001470, kThree = 0x820242D4, kTwo = 0x820242D8, kOneOf255 = 0x82039294;
    constexpr uint32_t kAcross = 64, kDown = 32, kDeep = 4, kParticleSize = 20;
    const uint32_t picture = ctx.r3.u32, chances = ctx.r4.u32, row = ctx.r6.u32, slice = ctx.r7.u32;
    uint32_t particle = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The next number by chance, from 0 to 254
    uint32_t seed = 0xCAFEBEEF;
    const auto Chance = [&] {
        seed = seed * 1664525 + 1013904223;
        return (seed >> 16) % 255;
    };
    // .. and as a fraction between two ends
    const auto Between = [&](uint32_t below, uint32_t above) {
        const double share = Single(double(Chance()) * Real(kOneOf255));
        return Single(share * Real(above) - Single(Single(Real(kOne) - share) * Real(below)));
    };
    for (uint32_t z = 0; z < kDeep; ++z)
        for (uint32_t y = 0; y < kDown; ++y)
            for (uint32_t x = 0; x < kAcross; ++x, particle += kParticleSize)
            {
                const uint32_t chance = chances + z * slice + y * row + x;
                Store8(chance, Chance());
                const uint32_t shape = Load8(Load32(picture) + ((Load8(kFirstRow) + z) << 8) + Load8(kFirstColumn) + y);
                Store32(particle, shape << 24 | z << 16 | y << 8 | x);
                StoreFloat(particle + 4, Between(kTenDegrees, kTenDegrees));
                StoreFloat(particle + 8, Between(kTwo, kThree));
                StoreFloat(particle + 12, Between(kTwo, kTwo));
                StoreFloat(particle + 16, Single(double(Load8(chance)) * Real(kOneOf255)));
            }
    return ctx.r3.u32;
})
