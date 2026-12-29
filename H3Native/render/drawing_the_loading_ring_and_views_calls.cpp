// Functions that draw: the ring of the loading screen, and the fog that drifts through a level in patches.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(8211A510, atan_double);
H3_GAME_FUNCTION(8214C1F0, device_set_thread_kind);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214CF40, device_set_vertex_buffer);
H3_GAME_FUNCTION(8214D200, drawing_kind_get_number);
H3_GAME_FUNCTION(8214D2D0, device_set_vertex_declaration);
H3_GAME_FUNCTION(8214E7F0, vertex_shader_set_rows);
H3_GAME_FUNCTION(8214EAB8, device_draw_vertices);
H3_GAME_FUNCTION(82167A60, device_set_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167CC8, texture_set_edge_mode);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168C18, device_set_blend_operation);
H3_GAME_FUNCTION(82168C98, device_set_source_blend);
H3_GAME_FUNCTION(82168D18, device_set_destination_blend);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(82191E70, menu_shaders_choose);
H3_GAME_FUNCTION(82192020, menu_corners_draw);
H3_GAME_FUNCTION(82196118, device_set_mixing);
H3_GAME_FUNCTION(8220ECA0, shader_set_constants);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(8244C9C8, matrix4x4_inverse);
H3_GAME_FUNCTION(82451878, loading_ring_set_camera);
H3_GAME_FUNCTION(82452B00, picture_draw_scaled_adding);
H3_GAME_FUNCTION(82454470, is_special_day_picture);
H3_GAME_FUNCTION(824544F0, lens_make_frame);
H3_GAME_FUNCTION(824569E8, drifting_fog_prepare_drawing);
H3_GAME_FUNCTION(82456B20, placement_seen_from);
H3_GAME_FUNCTION(825A31F0, D3D_SetShaderConstantB);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A5518, D3DDevice_SetRenderState_PointSpriteEnable);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using h3::native::AllOf;
    using h3::native::AllShort;
    using h3::native::AllW;
    using h3::native::AllY;
    using h3::native::AllZ;
    using h3::native::Arrange;
    using h3::native::Dot4;
    using h3::native::FirstHalves;
    using h3::native::Four;
    using h3::native::FourMode;
    using h3::native::LoadFour;
    using h3::native::LoadFourUpToEdge;
    using h3::native::MakeFour;
    using h3::native::SecondHalves;
    using h3::native::StoreFour;
    using h3::native::StoreOneOfFour;
    using h3::native::UnpackHalves;
    using objects::LoadFloat;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kOneOfPieces = 0x82000AE8;  // 1 / 32
    constexpr uint32_t kPerWholeTurn = 0x82000B20;  // 0.15915494: 1 / 2 pi
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kWholeTurn = 0x820249C8;  // 6.2831855: 2 pi, as an angle
    constexpr uint32_t kNearlyNothing = 0x8203AA78;  // 0.001
    constexpr uint32_t kScenario = 0x827CFF08;  // the data of the scenario
    // the air of the level: (byte) is there drifting fog, .., +88 a height, .., +100 how dense the fog is, +104 below which height it is
    // that dense, +108 at which height only half as dense, +112 the wind
    constexpr uint32_t kAirSettings = 0x827EA858;
    constexpr uint32_t kBlendWay = 0x8281DAB8;  // how new points are mixed with the picture now, 0 = not at all
    constexpr uint32_t kRingSeconds = 0x82833FF0;  // how long the ring of the loading screen has been there, in seconds (part of its data)
    constexpr uint32_t kRingCurves = 0x8283673C;  // the curves for its camera
    constexpr uint32_t kGraphicsDevice = 0x828C4694;  // the graphics chip's data
    constexpr uint32_t kPictureTime = 0x828C4828;  // how many seconds the last picture took

    // The ring of the loading screen: {memory, how the corners are stored: +4 the ring's, +8 the particles', +12 the light's,
    // +16 a texture with numbers by chance, +20, +24, +48, +52 and +56 pictures, +28 a round spot; +32 the faces, +36 the particles, +40
    // the round lines, +44 the straight lines, +60 and +188 a number for each of the 32 pieces, +316 for each piece when its 64 parts were
    // filled, +8512 for each piece where its six round lines begin and end}
    constexpr uint32_t kPieces = 32, kPartsOfPiece = 64;
    // The ring's colors are drawn into this picture, and then the light around it is made from that
    constexpr uint32_t kRingPicture = 17, kLightPicture = 67;
    constexpr uint32_t kLines = 2, kPoints = 1, kRectangles = 13;
    // Numbers for the shaders, in rows of four, are in the graphics chip's data: first those of the corners, then those of the pixels
    constexpr uint32_t kCornerRows = 1920, kPixelRows = 6016;

    // Gives one row of four numbers to the shaders, and marks its group of four rows as changed
    //   rows: kCornerRows or kPixelRows
    void SetRow(uint32_t rows, uint32_t row, double x, double y, double z, double w)
    {
        const uint32_t device = Load32(kGraphicsDevice), to = device + rows + row * 16, changed = device + (rows == kPixelRows ? 8 : 0);
        StoreFloat(to, x);
        StoreFloat(to + 4, y);
        StoreFloat(to + 8, z);
        StoreFloat(to + 12, w);
        Store64(changed, Load64(changed) | uint64_t(1) << (63 - row / 4));
    }

    // Sets one of the yes / no values of the shaders.  at: a free word on the stack
    void SetSwitch(PPCContext& ctx, uint8_t* base, uint32_t which, uint32_t value, uint32_t at)
    {
        Store32(at, value);
        Call(ctx, base, device_set_bool_constants, Load32(kGraphicsDevice), which, at, 1u);
    }
    // The same for the corners' and the pixels' shaders
    void SetSwitchForBoth(PPCContext& ctx, uint8_t* base, uint32_t which, uint32_t value, uint32_t at)
    {
        const uint32_t device = Load32(kGraphicsDevice);
        Store32(at, value);
        Call(ctx, base, D3D_SetShaderConstantB, device, which, at, 1u);
        Call(ctx, base, device_set_bool_constants, Load32(kGraphicsDevice), which, at, 1u);
    }

    // Chooses the shaders, how their corners are stored, and where the corners are
    void SetShape(PPCContext& ctx, uint8_t* base, uint32_t shaders, uint32_t layout, uint32_t corners, uint32_t cornerSize)
    {
        Call(ctx, base, device_set_vertex_declaration, Load32(kGraphicsDevice), layout);
        Call(ctx, base, menu_shaders_choose, shaders);
        Call(ctx, base, device_set_vertex_buffer, Load32(kGraphicsDevice), 0u, corners, 0u, cornerSize, 1u);
    }

    // Sets a texture and how it is read.  smooth: 1 or 2 with a mean of its points; edge: what is behind its edges
    void SetTexture(PPCContext& ctx, uint8_t* base, uint32_t place, uint32_t texture, uint32_t smooth, uint32_t edge)
    {
        Call(ctx, base, device_set_texture, Load32(kGraphicsDevice), place, texture, 0x80000000u >> place);
        Call(ctx, base, texture_set_edge_mode, place, smooth);
        Call(ctx, base, device_set_texture_clamp, place, edge, edge, edge);
    }

    // Where a piece of the ring is: how far around, how much of the circle it covers, and its two numbers; and how large its squares are
    void SetPiece(uint32_t ring, uint32_t piece, double part)
    {
        constexpr uint32_t kOneOf32 = 0x82058910, kSquareSize = 0x820589CC, kFour = 0x8202A1A4, kQuarter = 0x82033BC0;  // 2 pi / 32, 0.05
        SetRow(kCornerRows, 8, Single(part * Real(kWholeTurn)), Real(kOneOf32), Real(ring + 60 + piece * 4), Real(ring + 188 + piece * 4));
        SetRow(kCornerRows, 9, Real(kFour), Real(kSquareSize), Real(kQuarter), Real(kZero));
    }

    // Collects when the parts of a piece were filled, each as a row of four numbers for the shaders. One more follows: the first part of
    // the next piece
    void CollectFilled(uint32_t ring, uint32_t piece, uint32_t to)
    {
        const uint32_t next = (piece + 1) % kPieces;
        for (uint32_t part = 0; part <= kPartsOfPiece; part++, to += 16)
        {
            StoreFloat(to, Real(part == kPartsOfPiece ? ring + 316 + next * 256 : ring + 316 + piece * 256 + part * 4));
            for (uint32_t i = 4; i < 16; i += 4)
                StoreFloat(to + i, Real(kZero));
        }
    }

    // The round lines: six for each piece, and each of them has only grown up to its end
    void DrawRoundLines(PPCContext& ctx, uint8_t* base, uint32_t ring, double brightness, uint32_t switchAt)
    {
        constexpr uint32_t kFirstRow = 11, kLineCount = 6;
        SetShape(ctx, base, 3, Load32(ring + 4), Load32(ring + 40), 8);
        SetSwitchForBoth(ctx, base, 4, 0, switchAt);
        for (uint32_t piece = 0; piece < kPieces; piece++)
        {
            SetPiece(ring, piece, Single(double(piece) * Real(kOneOfPieces)));
            SetRow(kPixelRows, 9, Real(kZero), Real(kZero), brightness, Real(kZero));
            for (uint32_t line = 0; line < kLineCount; line++)
            {
                const uint32_t begin = ring + 8512 + piece * 48 + line * 4;
                SetRow(kCornerRows, kFirstRow + line, Real(begin), Real(begin + 24), Real(kZero), Real(kZero));
            }
            Call(ctx, base, device_draw_vertices, Load32(kGraphicsDevice), kLines, 0u, 768u);
        }
    }

    // The straight lines: five nets around the ring, one behind the other. The farther ones are smaller and darker
    void DrawNets(PPCContext& ctx, uint8_t* base, uint32_t ring, uint32_t switchAt)
    {
        // .., 2 pi / 48, .., 0.4
        constexpr uint32_t kOneOf48 = 0x820589A8, kStep = 0x820589C4, kMinusHalf = 0x820254E4, kPart = 0x82022DB8;
        // Half a turn, and 4, 3, 2 and 1 fifths of that
        constexpr uint32_t kAngles[] = {0x82024F00, 0x820587B8, 0x820589B8, 0x820589B4, 0x82058930};
        constexpr uint32_t kBrightness[] = {0x82022838, 0x82058650, 0x82042914, 0x82035544, 0x820334A8};  // 0.05 .. 0.01
        constexpr uint32_t kDistances[] = {0x8202164C, 0x820589C8, 0x82032900, 0x820589C0, 0x820589BC};   // 18 .. 22
        constexpr uint32_t kSizes[] = {0x82032900, 0x8202407C, 0x820589B0, 0x820589D0, 0x820589AC};       // 20, 24, 28, 32, 34
        SetShape(ctx, base, 3, Load32(ring + 4), Load32(ring + 44), 8);
        SetSwitchForBoth(ctx, base, 4, 1, switchAt);
        for (uint32_t net = 0; net < 5; net++)
        {
            const double angle = Real(kAngles[net]);
            for (uint32_t piece = 0; piece < 48; piece++)
            {
                ctx.f1.f64 = Single(angle * Real(kHalf));
                Call(ctx, base, math_sine);
                const double sine = Single(ctx.f1.f64), around = Single(Single(double(piece) * Real(kOneOf48)) * Real(kWholeTurn));
                SetRow(kCornerRows, 8, around, Real(kStep), Single(angle * Real(kMinusHalf)), angle);
                SetRow(kCornerRows, 9, Real(kDistances[net]), Single(Real(kSizes[net]) * Single(Real(kOne) / sine)),
                    Single(Real(kBrightness[net]) * Real(kPart)), Real(kZero));
                Call(ctx, base, device_draw_vertices, Load32(kGraphicsDevice), kLines, 0u, 1242u);
            }
        }
    }

    // The particles that fly in and form the ring. They are drawn twice, once with each kind of light
    void DrawParticles(PPCContext& ctx, uint8_t* base, uint32_t ring, double brightness, uint32_t filledAt, uint32_t switchAt)
    {
        SetShape(ctx, base, 4, Load32(ring + 8), Load32(ring + 36), 20);
        Call(ctx, base, D3DDevice_SetRenderState_PointSpriteEnable, Load32(kGraphicsDevice), 1u);
        SetTexture(ctx, base, 0, Load32(ring + 28), 2, 1);
        for (uint32_t piece = 0; piece < kPieces; piece++)
        {
            SetPiece(ring, piece, Single(double(piece) * Real(kOneOfPieces)));
            SetRow(kCornerRows, 11, Real(kZero), Real(kZero), brightness, Real(kRingSeconds));
            CollectFilled(ring, piece, filledAt);
            Call(ctx, base, vertex_shader_set_rows, 15u, kPartsOfPiece + 1, filledAt);
            for (uint32_t kind = 0; kind < 2; kind++)
            {
                SetSwitchForBoth(ctx, base, 4, kind, switchAt);
                Call(ctx, base, device_draw_vertices, Load32(kGraphicsDevice), kPoints, 0u, 8192u);
            }
        }
        Call(ctx, base, D3DDevice_SetRenderState_PointSpriteEnable, Load32(kGraphicsDevice), 0u);
    }

    // The faces of the ring, with their pictures
    void DrawFaces(PPCContext& ctx, uint8_t* base, uint32_t ring, double brightness, uint32_t filledAt)
    {
        constexpr uint32_t kSpecialTimes = 0x820589A4, kPictureBegin = 0x820589A0;  // 4.947, 0.483
        Call(ctx, base, device_set_thread_kind, 2u);
        SetShape(ctx, base, 2, Load32(ring + 4), Load32(ring + 32), 8);
        SetTexture(ctx, base, 0, Load32(ring + 16), 1, 0);
        SetTexture(ctx, base, 1, Load32(ring + 20), 1, 3);
        SetTexture(ctx, base, 2, Load32(ring + 24), 2, 1);
        SetTexture(ctx, base, 3, Load32(ring + 56), 1, 3);
        // On a special day there is a further picture on it, almost five times around the ring
        const double times = True(Call(ctx, base, is_special_day_picture)) ? Real(kSpecialTimes) : Real(kZero);
        for (uint32_t piece = 0; piece < kPieces; piece++)
        {
            CollectFilled(ring, piece, filledAt);
            Call(ctx, base, shader_set_constants, 15u, kPartsOfPiece + 1, filledAt);
            const double part = Single(double(piece) * Real(kOneOfPieces));
            SetPiece(ring, piece, part);
            SetRow(kCornerRows, 11, Single(part * times - Real(kPictureBegin)), Single(times * Real(kOneOfPieces)), Real(kZero),
                Real(kZero));
            SetRow(kPixelRows, 9, Real(kZero), Real(kZero), brightness, Real(kRingSeconds));
            Call(ctx, base, device_draw_vertices, Load32(kGraphicsDevice), kRectangles, 0u, 9988u);
        }
    }

    // Two pictures of light that lie over all of it, left and at the edge.  color: free space for two times four numbers
    void DrawGlow(PPCContext& ctx, uint8_t* base, uint32_t ring, double brightness, uint32_t color, uint32_t middleInPicture,
        uint32_t middle)
    {
        // 2, 1.5, ..
        constexpr uint32_t kWide = 0x820242D8, kNormal = 0x82026484, kLeft = 0x820018E8, kUp = 0x8205899C, kDown = 0x82058998;
        const double two = Real(kWide), scale = Load32(Call(ctx, base, video_mode_get) + 12) != 0 ? two : Real(kNormal);
        StoreFloat(middleInPicture, Real(kOne));
        StoreFloat(middleInPicture + 4, Real(kZero));
        StoreFloat(color + 12, Real(kOne));
        StoreFloat(middle, Real(kLeft));
        StoreFloat(middle + 4, Real(kUp));
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(color + i, brightness);
        Call(ctx, base, shader_set_constants, 11u, 1u, color);
        ctx.f1.f64 = Single(scale * two);
        Call(ctx, base, picture_draw_scaled_adding, ring, middle, middleInPicture, Load32(ring + 52));
        const uint32_t middle2 = middle + 8, middleInPicture2 = middle2 + 8;
        StoreFloat(middle2, Real(kLeft));
        StoreFloat(middleInPicture2, Real(kOne));
        StoreFloat(middleInPicture2 + 4, Real(kZero));
        StoreFloat(middle2 + 4, Real(kDown));
        ctx.f1.f64 = scale;
        Call(ctx, base, picture_draw_scaled_adding, ring, middle2, middleInPicture2, Load32(ring + 48));
    }

    // Four corners of a rectangle: {x, y, z, and the place in the picture} each
    void StoreCorners(uint32_t to, std::initializer_list<uint32_t> numbers)
    {
        for (const uint32_t number : numbers)
            StoreFloat(to, Real(number)), to += 4;
    }

    // Puts what was drawn onto the screen, with other colors
    void ShowPicture(PPCContext& ctx, uint8_t* base, uint32_t color, uint32_t corners, uint32_t firstSwitch, uint32_t secondSwitch)
    {
        constexpr uint32_t kRed = 0x82058994, kGreen = 0x820008C8, kBlue = 0x82058990, kMinusOne = 0x82032938;  // 0.5875, 0.65, 0.8333
        Call(ctx, base, surface_copy_to_memory, kRingPicture, 0u, 0u, 0u, 0u);
        Call(ctx, base, render_target_choose, 0u, 1u);
        Call(ctx, base, texture_choose_surface, 0u, kRingPicture);
        Call(ctx, base, texture_set_edge_mode, 0u, 2u);
        Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
        Call(ctx, base, device_set_texture, Load32(kGraphicsDevice), 1u, 0u, 0x40000000u);
        Call(ctx, base, device_set_texture, Load32(kGraphicsDevice), 2u, 0u, 0x20000000u);
        Call(ctx, base, menu_shaders_choose, 5u);
        StoreFloat(color + 12, Real(kOne));
        StoreFloat(color, Real(kRed));
        StoreFloat(color + 4, Real(kGreen));
        StoreFloat(color + 8, Real(kBlue));
        Call(ctx, base, shader_set_constants, 11u, 1u, color);
        // It covers what was there
        if (Load32(kBlendWay) != 0)
        {
            const uint32_t device = Load32(kGraphicsDevice);
            Store32(kBlendWay, 0);
            Call(ctx, base, device_set_mixing, device, 0u);
        }
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), 0u);
        const uint32_t layout = Call(ctx, base, drawing_kind_get_number, 7u, 0u, 0u);
        Call(ctx, base, device_set_vertex_declaration, Load32(kGraphicsDevice), layout);
        StoreCorners(corners, {kMinusOne, kMinusOne, kZero, kOne, kOne, kOne, kMinusOne, kOne, kOne, kOne, kOne, kOne, kZero, kZero,
            kZero});
        SetSwitch(ctx, base, 4, 1, firstSwitch);
        SetSwitch(ctx, base, 5, 0, secondSwitch);
        Call(ctx, base, menu_corners_draw, corners, 1u);
    }

    // Adds the light around the ring that was made from its picture, when it is seen through the camera's glass
    //   color: four numbers; corners: 4 * 20 bytes, both free
    void AddLight(PPCContext& ctx, uint8_t* base, uint32_t ring, double light, uint32_t color, uint32_t corners, uint32_t firstSwitch,
        uint32_t secondSwitch)
    {
        constexpr uint32_t kGreen = 0x820271B8, kBlue = 0x82058990;  // 0.45, 0.8333
        Call(ctx, base, render_target_choose, 0u, kLightPicture);
        Call(ctx, base, texture_choose_surface, 0u, kLightPicture);
        Call(ctx, base, texture_set_edge_mode, 0u, 1u);
        Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
        Call(ctx, base, device_set_texture, Load32(kGraphicsDevice), 1u, 0u, 0x40000000u);
        Call(ctx, base, device_set_texture, Load32(kGraphicsDevice), 2u, 0u, 0x20000000u);
        Call(ctx, base, device_set_vertex_declaration, Load32(kGraphicsDevice), Load32(ring + 12));
        Call(ctx, base, menu_shaders_choose, 6u);
        StoreFloat(color, light);
        StoreFloat(color + 4, Real(kGreen));
        StoreFloat(color + 8, Real(kBlue));
        StoreFloat(color + 12, Real(kOne));
        Call(ctx, base, shader_set_constants, 11u, 1u, color);
        if (Load32(kBlendWay) != 1)
        {
            const uint32_t device = Load32(kGraphicsDevice);
            Store32(kBlendWay, 1);
            Call(ctx, base, device_set_mixing, device, 1u);
        }
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), 0u);
        // The four corners of what the camera sees, and behind each its place in the picture
        Call(ctx, base, lens_make_frame, kRingCurves, corners, corners + 20, corners + 40, corners + 60);
        StoreCorners(corners + 12, {kZero, kOne});
        StoreCorners(corners + 32, {kOne, kOne});
        StoreCorners(corners + 52, {kOne, kZero});
        StoreCorners(corners + 72, {kZero, kZero});
        SetSwitch(ctx, base, 4, 1, firstSwitch);
        SetSwitch(ctx, base, 5, 1, secondSwitch);
        Call(ctx, base, device_draw_corners_now, Load32(kGraphicsDevice), kRectangles, 4u, corners, 20u);
    }

    // ---- The fog that drifts through a level ----

    // It is made of flat sheets that lie one behind the other, always at a right angle to where the camera looks. 100 of them take turns,
    // and up to 8 are drawn. What is kept of them: {the camera's place the last time, +12 its forward, +24 its up, +36 how far the
    // pictures are turned, +40 where the fog begins, +44 how far away the nearest sheet is, +48 its number, +52 and +452 for each sheet
    // how far its picture is shifted}
    enum : uint32_t { kTurned = 36, kFogBegin = 40, kNearest = 44, kFirstSheet = 48, kShiftX = 52, kShiftY = 452, kSheetCount = 100,
        kDrawnSheets = 8 };
    // The settings of the level's fog: {.., +16 its picture, +20 how often that repeats, +24 from one sheet to the next, +28 how softly it
    // ends at walls}
    enum : uint32_t { kPicture = 16, kRepeats = 20, kStep = 24, kSoftness = 28 };

    // Four rows of four numbers
    struct Matrix
    {
        Four rows[4];
    };
    Matrix LoadMatrix(uint32_t at) { return {{LoadFour(at), LoadFour(at + 16), LoadFour(at + 32), LoadFour(at + 48)}}; }

    // Where a point {x, y, z, 1} comes to through a matrix
    Four Through(const Matrix& m, Four point)
    {
        const Four a = FirstHalves(m.rows[0], m.rows[2]), b = FirstHalves(m.rows[1], m.rows[3]);
        const Four c = SecondHalves(m.rows[0], m.rows[2]), e = SecondHalves(m.rows[1], m.rows[3]);
        const Four x = Dot4(point, FirstHalves(a, b)), y = Dot4(point, SecondHalves(a, b));
        const Four z = Dot4(point, FirstHalves(c, e)), w = Dot4(point, SecondHalves(c, e));
        return FirstHalves(FirstHalves(x, z), FirstHalves(y, w));
    }

    // Makes the matrix that undoes another one.  lastRow: where the function that does it expects the last row; free: 16 bytes
    void Undo(PPCContext& ctx, uint8_t* base, uint32_t matrix, uint32_t to, uint32_t lastRow, uint32_t free)
    {
        Copy(lastRow, matrix + 48, 16);
        Call(ctx, base, matrix4x4_inverse, to, free, h3::native::Whole{Load64(matrix)}, h3::native::Whole{Load64(matrix + 8)},
            h3::native::Whole{Load64(matrix + 16)},
            h3::native::Whole{Load64(matrix + 24)}, h3::native::Whole{Load64(matrix + 32)}, h3::native::Whole{Load64(matrix + 40)});
    }

    // The camera has moved ahead: the sheets come closer. Those that are too close now are taken away, and then the next one is the first.
    // When the camera moves back, it is the other way round
    void MoveSheets(PPCContext& ctx, uint8_t* base, uint32_t fog, double step, double nearest, double ahead)
    {
        const double nearlyNothing = std::bit_cast<double>(Load64(0x82058B20));  // 0.000001, against numbers like 2.9999999
        const double distance = Single(Real(fog + kNearest) - ahead);
        StoreFloat(fog + kNearest, distance);
        if (distance < nearest)
        {
            ctx.f1.f64 = Single(Single(nearest - distance) / step);
            Call(ctx, base, game_ceil);
            const double count = Single(ctx.f1.f64);
            StoreFloat(fog + kNearest, Single(step * count + distance));
            Store32(fog + kFirstSheet, Remainder(Load32(fog + kFirstSheet) + ToWhole(count + nearlyNothing), kSheetCount));
        }
        else if (distance > Single(step + nearest))
        {
            ctx.f1.f64 = Single(Single(distance - nearest) / step);
            Call(ctx, base, game_floor);
            const double count = Single(ctx.f1.f64);
            StoreFloat(fog + kNearest, -Single(step * count - distance));
            Store32(fog + kFirstSheet, Remainder(Load32(fog + kFirstSheet) - ToWhole(count + nearlyNothing), kSheetCount));
        }
    }

    // How many sheets lie in front of where the fog begins. They aren't drawn
    uint32_t CountHidden(PPCContext& ctx, uint8_t* base, uint32_t fog, double step)
    {
        const double begin = Real(fog + kFogBegin), distance = Real(fog + kNearest);
        if (!(begin > distance))
            return 0;
        ctx.f1.f64 = Single(Single(begin - distance) / step);
        Call(ctx, base, game_ceil);
        return uint32_t(ppc::Fctidz(Single(ctx.f1.f64)));
    }

    // How the pictures of the sheets are turned: {cosine, sine, -sine, cosine} of an angle
    Four TurnOfPictures(PPCContext& ctx, uint8_t* base, uint32_t angleAt)
    {
        const auto Of = [&](PPCFunc* function) {
            ctx.f1.f64 = Real(angleAt);
            Call(ctx, base, function);
            return Single(ctx.f1.f64);
        };
        const double w = Of(math_cosine), z = -Of(math_sine), y = Of(math_sine), x = Of(math_cosine);
        return MakeFour(float(x), float(y), float(z), float(w));
    }

    // Gives the shaders what is the same for all sheets.  hidden: how many aren't drawn; undone: the matrix that undoes the projection
    void SetFogRows(PPCContext& ctx, uint32_t fog, uint32_t settings, uint32_t hidden, double nearest, uint32_t undone, Four turn)
    {
        const double one = Real(kOne), step = Real(settings + kStep),
            begin = nearest > Real(fog + kFogBegin) ? nearest : Real(fog + kFogBegin);
        // To make a distance out of the depth in the picture
        SetRow(kPixelRows, 32, Real(undone + 40), Real(undone + 44), Real(undone + 56), Real(undone + 60));
        SetRow(kPixelRows, 33, turn[0], turn[1], turn[2], turn[3]);

        // Higher up there is less fog: how fast that goes
        constexpr uint32_t kFarTooFast = 0x82000994, kLogOfTwo = 0x82058B18;  // 10000, 0.693
        const double low = Real(kAirSettings + 104), high = Real(kAirSettings + 108);
        const double less = high == low ? Real(kFarTooFast) : Single(Real(kLogOfTwo) / Single(high - low));
        SetRow(kPixelRows, 34, Single(Real(kAirSettings + 88) + low), less, Real(settings + kSoftness), step);

        // The first sheet appears little by little, and the last one disappears in the same way
        const double behind = Single(Single(Single(step * Single(double(hidden)) + Real(fog + kNearest)) - begin) / step);
        const float first = float(behind > one ? one : behind), last = float(Single(one - first));
        const double dense = Real(kAirSettings + 100);
        Four firstFour, lastFour;
        {
            FourMode fourMode(ctx);
            firstFour = MakeFour(first, 1.0f, 1.0f, 1.0f) * AllOf(float(dense));
            lastFour = MakeFour(1.0f, 1.0f, 1.0f, last) * AllOf(float(dense));
        }
        SetRow(kPixelRows, 40, firstFour[0], firstFour[1], firstFour[2], firstFour[3]);
        SetRow(kPixelRows, 41, lastFour[0], lastFour[1], lastFour[2], lastFour[3]);

        // How far away each of them is
        const auto Distance = [&](uint32_t sheet) { return Single(step * double(sheet) + Real(fog + kNearest)); };
        SetRow(kPixelRows, 42, Distance(0), Distance(1), Distance(2), Distance(3));
        SetRow(kPixelRows, 43, Distance(4), Distance(5), Distance(6), Distance(7));
    }

    // Tells the shaders which part of the whole picture is drawn: its middle and half its size, both as shares of the whole.
    //   window, screen: numbers of 2 bytes {top, left, bottom, right}
    void SetWindow(uint32_t window, uint32_t screen)
    {
        constexpr uint32_t kMinusHalf = 0x820254E4;
        const uint32_t top = SignedShort(window), left = SignedShort(window + 2), bottom = SignedShort(window + 4),
            right = SignedShort(window + 6);
        const double width = Single(double(Short(screen + 6))), height = Single(double(Short(screen + 4))), one = Real(kOne),
            half = Real(kHalf);
        SetRow(kPixelRows, 36, Single(Single(Single(ToReal(left + right) + one) * half) / width),
            Single(Single(Single(ToReal(top + bottom) + one) * half) / height), Single(Single(ToReal(right - left) * half) / width),
            Single(Single(ToReal(bottom - top) * Real(kMinusHalf)) / height));
    }

    // How the camera has moved since the last picture: to the right and up, and turned to the side and up or down
    struct CameraMove
    {
        double right, up, side, tilt;
    };

    // Moves the picture of one sheet, so that it seems to stay where it is while the camera moves, and tells the shaders which part of it
    //   is seen. which: 0 to 7; sheet: how many lie in front of it; projection: the matrix; halfWidth, halfHeight: the angles from the
    //   middle to the edges
    void SetSheet(PPCContext& ctx, uint32_t fog, uint32_t settings, uint32_t which, uint32_t sheet, const CameraMove& move, Four turn,
        uint32_t projection, double halfWidth, double halfHeight)
    {
        constexpr uint32_t kFirstRow = 44;
        const uint32_t number = (Load32(fog + kFirstSheet) + sheet) % kSheetCount, xAt = fog + kShiftX + number * 4,
            yAt = fog + kShiftY + number * 4;
        const double step = Real(settings + kStep), perStep = Single(Real(kOne) / step);
        const double cosine = turn[0], sine = turn[1], minusSine = turn[2], cosine2 = turn[3];
        // The camera's own steps move all of them alike
        const double x = Single(Single(cosine * move.right + Single(minusSine * move.up)) * perStep + Real(xAt));
        const double y = Single(Single(sine * move.right + Single(cosine2 * move.up)) * perStep + Real(yAt));
        // When it turns, those that are farther away move more
        const double away = Single(Single(Single(double(sheet)) * step + Real(fog + kNearest)) * perStep);
        const double newX = Single(away * Single(minusSine * -move.tilt + Single(cosine * -move.side)) + x);
        const double newY = Single(away * Single(cosine2 * -move.tilt + Single(sine * -move.side)) + y);
        StoreFloat(yAt, newY);
        StoreFloat(xAt, newX);

        // How much of the picture is seen: more of a sheet that is farther away
        const double repeats = Single(Real(settings + kRepeats) * Real(kPerWholeTurn));
        const double width = Single(Single(away * repeats) * halfWidth), height = Single(Single(away * repeats) * halfHeight);
        // The middle of what is seen isn't always in the middle of the screen
        Four middle;
        {
            FourMode fourMode(ctx);
            middle = turn * AllOf(LoadFloat(projection + 32)) * AllOf(float(width)) +
                     Arrange<"zwxy">(turn) * AllOf(LoadFloat(projection + 36)) * AllOf(float(height));
        }
        // Each sheet shows another part of the picture, so that they don't look the same
        const uint32_t chance = number * 77 % 100;
        const double moreX = Single(Single(double(chance % 10)) * Real(kTenth)), moreY = Single(Single(double(chance / 10)) * Real(kTenth));
        SetRow(kPixelRows, kFirstRow + which, Single(Single(newX * repeats + middle[0]) + moreX),
            Single(Single(newY * repeats + middle[1]) + moreY),
            width, height);
    }

    // Draws one rectangle over the whole view, with its corners in the world.  corners: 64 bytes
    uint32_t DrawWholeView(PPCContext& ctx, uint8_t* base, uint32_t projection, uint32_t toWorld, uint32_t corners)
    {
        constexpr uint32_t kShapeAt = 0x827372F0, kCornersOfShape = 0x82001D00;  // {for each shape, more for the first}
        constexpr float kEdges[4][2] = {{-1.0f, 1.0f}, {-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}};
        Four ahead;
        {
            FourMode fourMode(ctx);
            ahead = Through(LoadMatrix(projection), MakeFour(0.0f, 0.0f, -1.0f, 1.0f));
        }
        const float depth = float(Single(double(ahead[2]) / double(ahead[3])));
        {
            FourMode fourMode(ctx);
            for (uint32_t i = 0; i < 4; i++)
                StoreFour(corners + i * 16, Through(LoadMatrix(toWorld), MakeFour(kEdges[i][0], kEdges[i][1], depth, 1.0f)));
        }
        const uint32_t shape = Load32(kShapeAt), count = Load32(kCornersOfShape + shape * 8 + 4) + Load32(kCornersOfShape + shape * 8);
        return Call(ctx, base, device_draw_corners_now, Load32(kGraphicsDevice), shape, count, corners, 16u);
    }
}

// Draws the ring of the loading screen: its lines, the particles that form it, its faces, and the light around it.
//   In:  r3 ring: the ring's data (see above)
//        r8 from: where the camera is
//        r9 to: what it looks at
//        f1 size: a number for the shaders of the pixels
//        f2 glow: how bright the two pictures of light over it are, 0 to 1
//        f3 light: how bright the light in the camera's glass is, 0 for none
//        f4 brightness: how bright the ring is
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82451C20, loading_ring_draw, {
    const uint32_t ring = ctx.r3.u32, from = ctx.r8.u32, to = ctx.r9.u32;
    const double size = ctx.f1.f64;
    const double glow = ctx.f2.f64;
    const double light = ctx.f3.f64;
    const double brightness = ctx.f4.f64;
    constexpr uint32_t kRow10 = 0x82000C10, kQuarter = 0x82033BC0, kSixtyFour = 0x82058810, kThirtyTwo = 0x820589D0, kFour = 0x8202A1A4;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 3040);
    Call(ctx, base, loading_ring_set_camera, ring, from, to);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), 0u);
    // Everything is light that is added to what is there
    if (Load32(kBlendWay) != 1)
    {
        const uint32_t device = Load32(kGraphicsDevice);
        Store32(kBlendWay, 1);
        Call(ctx, base, device_set_blend_enable, device, 1u);
        Call(ctx, base, device_set_blend_operation, device, 0u);
        Call(ctx, base, device_set_source_blend, device, 1u);
        Call(ctx, base, device_set_destination_blend, device, 1u);
    }
    // Nothing hides it, and it hides nothing
    Call(ctx, base, rasterizer_set_depth_mode, 2u);
    // The ring has 64 parts for each piece, 32 pieces and 4 layers: how large one is in its texture
    SetRow(kPixelRows, 10, Real(kRow10), Real(kOneOfPieces), Real(kQuarter), size);
    SetRow(kPixelRows, 11, Real(kSixtyFour), Real(kThirtyTwo), Real(kFour), Real(kZero));
    Call(ctx, base, device_set_thread_kind, 1u);
    // The parts of the picture, one after the other
    DrawRoundLines(ctx, base, ring, brightness, frame.Address(16));
    DrawNets(ctx, base, ring, frame.Address(20));
    DrawParticles(ctx, base, ring, brightness, frame.Address(704), frame.Address(0));
    DrawFaces(ctx, base, ring, brightness, frame.Address(1744));
    DrawGlow(ctx, base, ring, glow, frame.Address(368), frame.Address(336), frame.Address(344));
    ShowPicture(ctx, base, frame.Address(384), frame.Address(544), frame.Address(96), frame.Address(160));
    if (light > Real(kZero))
        AddLight(ctx, base, ring, light, frame.Address(400), frame.Address(624), frame.Address(64), frame.Address(24));
    return Call(ctx, base, render_target_choose, 0u, 1u);
})

// Works out the sine and the cosine of an angle at the same time.
//   In:  r3 sineAt: where to put the sine
//        r4 cosineAt: where to put the cosine
//        f1 angle: the angle in radians
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(824549E8, angle_get_sine_and_cosine, {
    const uint32_t sineAt = ctx.r3.u32, cosineAt = ctx.r4.u32;
    const double angle = ctx.f1.f64;
    // How much each power counts: for the sine 1, -1/3!, 1/5!, .., for the cosine 1, -1/2!, 1/4!, .. up to the powers 23 and 22
    constexpr uint32_t kForSine[] = {0x82000F10, 0x82000F30, 0x82000E40}, kForCosine[] = {0x82000F20, 0x82000ED0, 0x82000E80};
    ppc::FlushModeOff flushModeOff(ctx);
    // Leave whole turns out, so that the rest is between -pi and pi
    const float halfTurn = std::copysign(std::bit_cast<float>(0x40490FDBu), float(angle));
    const int32_t turns = int32_t(ppc::Fctiwz(Single(Single(halfTurn + angle) * Real(kPerWholeTurn))));
    const double rest = -Single(double(turns) * Real(kWholeTurn) - angle), square = Single(rest * rest), cube = Single(square * rest);
    double sines[3], cosines[3];
    {
        // The powers of it in groups of four: 0, 2, 4, 6 and 1, 3, 5, 7; each further group has 8 more
        FourMode fourMode(ctx);
        const Four powers = MakeFour(1.0f, float(rest), float(square), float(cube));
        Four even = powers * powers, odd = even * AllY(powers);
        const Four eighth = AllW(even) * AllZ(powers);
        for (uint32_t i = 0; i < 3; i++)
        {
            sines[i] = Dot4(odd, LoadFour(kForSine[i]))[0];
            cosines[i] = Dot4(even, LoadFour(kForCosine[i]))[0];
            even = even * eighth;
            odd = odd * eighth;
        }
    }
    StoreFloat(cosineAt, Single(Single(cosines[2] + cosines[1]) + cosines[0]));
    StoreFloat(sineAt, Single(Single(sines[2] + sines[1]) + sines[0]));
    return ctx.r3.u32;
})

// Draws the fog that drifts through a level in patches: up to eight flat sheets with a picture of fog, one behind the other in front of
// the camera. When the camera moves or turns, and when the wind blows, their pictures are shifted so that the fog seems to be a part of
// the world.
//   In:  f1 nearest: how near one sees
//        r3 fog: what is kept of the sheets for this view
//        r4 place: the camera's place
//        r5 forward: where it looks
//        r6 up: its up
//        r7 window: the part of the whole picture that is drawn: numbers of 2 bytes {top, left, bottom, right}
//        r8 screen: the whole picture, in the same way
//        r9 toCamera: from the world to the camera: {scale, three directions, place}
//        r1 + 84 toScreen: the matrix from the camera to the screen, 64 bytes
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82180F18, drifting_fog_draw, {
    const double nearest = ctx.f1.f64;
    const uint32_t fog = ctx.r3.u32, place = ctx.r4.u32, forward = ctx.r5.u32, up = ctx.r6.u32, window = ctx.r7.u32, screen = ctx.r8.u32;
    const uint32_t toCamera = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t toScreen = Load32(ctx.r1.u32 + 84);
    GuestFrame frame(ctx, base, 736);
    const bool mayDraw = Load8(TlsSlot(ctx, tls::kRasterizerGameStates) + 1) != 0;
    // Not in every kind of picture, and only if the level has fog of this kind that is strong enough to be seen
    if (!mayDraw)
        return fog;
    const uint32_t tag = Load32(Load32(kScenario) + 1756), settings = tag != kNone ? TagData(tag) : 0;
    if (Load8(kAirSettings) == 0 || Load32(settings + kPicture) == kNone || !(Real(kAirSettings + 100) > Real(kNearlyNothing)))
        return fog;
    Call(ctx, base, drifting_fog_prepare_drawing, settings + 4);
    // Where the camera was in the last picture, seen from where it is now
    const uint32_t turnedBy = frame.Address(128), movedBy = frame.Address(144);
    Call(ctx, base, placement_seen_from, fog, place, forward, up, movedBy, turnedBy);
    StoreFloat(fog + kTurned, Single(Real(fog + kTurned) - Real(turnedBy + 4)));

    // The matrices from the world to the screen, and back
    const uint32_t toWorld = frame.Address(160), projection = frame.Address(368), undone = frame.Address(304), number = frame.Address(224);
    for (uint32_t row = 0; row < 4; row++)
    {
        Copy(toWorld + row * 16, toCamera + 4 + row * 12, 12);
        StoreFloat(toWorld + row * 16 + 12, row == 3 ? Real(kOne) : Real(kZero));
    }
    Copy(projection, toScreen, 64);
    {
        FourMode fourMode(ctx);
        for (uint32_t row = 0; row < 4; row++)
            StoreFour(toWorld + row * 16, Through(LoadMatrix(projection), LoadFour(toWorld + row * 16)));
    }
    Undo(ctx, base, toScreen, undone, frame.Address(0), number);
    Undo(ctx, base, toWorld, toWorld, frame.Address(0), number);
    // How far one sees to the side and up, as angles
    const auto HalfAngle = [&](uint32_t at) {
        ctx.f1.f64 = Single(Real(kOne) / Real(at));
        Call(ctx, base, atan_double);
        return Single(ctx.f1.f64);
    };
    const double halfWidth = HalfAngle(projection), halfHeight = HalfAngle(projection + 20);

    // How the camera has moved through the air, which the wind moves, too
    const double minusTime = -Real(kPictureTime);
    const double x = Single(Real(movedBy) + Single(minusTime * Real(kAirSettings + 112)));
    const double y = Single(Real(movedBy + 4) + Single(minusTime * Real(kAirSettings + 116)));
    const double z = Single(Real(movedBy + 8) + Single(minusTime * Real(kAirSettings + 120)));
    const double fx = Real(forward), fy = Real(forward + 4), fz = Real(forward + 8), ux = Real(up), uy = Real(up + 4), uz = Real(up + 8);
    const double rightX = Single(uz * fy - Single(uy * fz)), rightY = Single(ux * fz - Single(fx * uz)),
        rightZ = Single(fx * uy - Single(ux * fy));
    CameraMove move;
    move.right = Single(rightY * y + Single(rightX * x + Single(rightZ * z)));
    move.up = Single(uz * z + Single(ux * x + Single(uy * y)));
    move.side = Real(turnedBy);
    move.tilt = Real(turnedBy + 8);
    MoveSheets(ctx, base, fog, Real(settings + kStep), nearest, Single(fy * y + Single(fx * x + Single(fz * z))));

    // Sheets that lie behind the camera now aren't drawn
    const uint32_t hidden = CountHidden(ctx, base, fog, Real(settings + kStep));
    const Four turn = TurnOfPictures(ctx, base, fog + kTurned);
    SetFogRows(ctx, fog, settings, hidden, nearest, undone, turn);
    SetRow(kPixelRows, 35, Real(place), Real(place + 4), Real(place + 8), Real(kOne));
    SetWindow(window, screen);
    for (uint32_t i = 0; i < kDrawnSheets; i++)
        SetSheet(ctx, fog, settings, i, hidden + i, move, turn, projection, halfWidth, halfHeight);
    const uint32_t result = DrawWholeView(ctx, base, projection, toWorld, frame.Address(432));
    // The next picture starts from here
    Copy(fog, place, 12);
    Copy(fog + 12, forward, 12);
    Copy(fog + 24, up, 12);
    return result;
})

// Makes usual numbers (4 bytes) out of a row of small ones (2 bytes each).
//   In:  r3 to: where to put them
//        r4 stepTo: how many bytes from one to the next there
//        r5 from: the small numbers
//        r6 stepFrom: how many bytes from one to the next there
//        r7 count: how many
//   Out: r3 = r3 as it was
H3_REPLACE_INT(8217A830, halves_to_reals, {
    const uint32_t to = ctx.r3.u32, stepTo = ctx.r4.u32, from = ctx.r5.u32, stepFrom = ctx.r6.u32, count = ctx.r7.u32;
    uint32_t written = count;
    if (stepTo == 4)
    {
        // The original has a faster way for this, up to 256 numbers at once. Its last piece can go beyond the end: then it makes more than
        // were asked for
        constexpr uint32_t kLine = 128, kLeftForPiece = 512, kPiece = 1024;  // in bytes
        const uint32_t end = to + count * 4, firstLine = std::min(to + kLine - 1, end) & ~(kLine - 1);
        const uint32_t lastPiece = firstLine + ((end - firstLine) & ~(kLeftForPiece - 1));
        uint32_t at = std::max(to, firstLine);
        while (at < lastPiece)
            at += kPiece;
        written = (std::max(at, end) - to) / 4;
    }
    for (uint32_t i = 0; i < written; i++)
        StoreOneOfFour(to + i * stepTo, UnpackHalves(AllShort<0>(LoadFourUpToEdge(from + i * stepFrom))));
    return to;
})
